  // ---- Signals: small boxes on walls that answer each other (the engine's src/game/Signals.cpp) ----
  // One click hangs one on the nearest wall. A Cable dragged from one to the next is the wiring, and it lights up while what it
  // carries is on, so a machine that does not work can be followed along the wall with a torch until you find out why.
  // There is no page of nodes and there is not going to be one: the wall is the page.
  HWND signalKindList = nullptr, signalHowList = nullptr;
  struct SignalHow { const wchar_t *text, *fields; };
  struct SignalThing { const wchar_t *name; const char *word; const wchar_t *asks; std::vector<SignalHow> hows; const wchar_t *help; };
  static const std::vector<SignalThing> &signalThings() {
    static const std::vector<SignalThing> all{
        {L"Push button", "button", L"Stays on", {{L"3 seconds", L"seconds=3"}, {L"1 second", L"seconds=1"}, {L"10 seconds", L"seconds=10"}, {L"30 seconds", L"seconds=30"}}, L"Push button: on for a while when somebody presses it."},
        {L"Switch", "switch", L"Starts out", {{L"Off", L""}, {L"On", L"start=1"}}, L"Switch: on until somebody turns it off."},
        {L"Dial", "dial", L"Clicks", {{L"In fifths", L""}, {L"In tenths", L"notches=10"}, {L"In thirds", L"notches=3"}, {L"In fifths, starting half way", L"start=40"}}, L"Dial: how much, from 0 to 100. A lamp on its cable dims, a door opens part of the way, a motor slows down."},
        {L"Sound sensor", "sound", L"Hears", {{L"Across a room (8 m)", L"radius=8|seconds=4"}, {L"Only right beside it (3 m)", L"radius=3|seconds=4"}, {L"Everything (20 m)", L"radius=20|seconds=4"}}, L"Sound sensor: on for four seconds after a noise. Shots, running, things thrown and dropped. Half as far through a wall."},
        {L"Light sensor", "light", L"On when it is", {{L"Bright", L"level=45"}, {L"Lit at all", L"level=15"}, {L"Very bright", L"level=75"}}, L"Light sensor: on while there is light on it: a lamp, daylight, or somebody's torch. Put a Not after it for a box that likes the dark."},
        {L"Both", "and", L"Passes on", {{L"The weakest of them", L""}}, L"Both: on while everything cabled to it is on. Up to four cables in."},
        {L"Either", "or", L"Passes on", {{L"The strongest of them", L""}}, L"Either: on while anything cabled to it is on. Up to four cables in."},
        {L"Not", "not", L"Gives", {{L"The opposite", L""}}, L"Not: on while what is cabled to it is off."},
        {L"Wait a bit", "delay", L"Waits", {{L"2 seconds", L"seconds=2"}, {L"Half a second", L"seconds=0.5"}, {L"5 seconds", L"seconds=5"}, {L"15 seconds", L"seconds=15"}}, L"Wait a bit: passes on what it is told, later."},
        {L"Remember", "latch", L"Lets go", {{L"When told twice", L""}}, L"Remember: once on, it stays on. Tell it again and it is off. A second cable makes that one the way to let go."},
        {L"Count", "counter", L"On after", {{L"3 times", L"count=3"}, {L"2 times", L"count=2"}, {L"5 times", L"count=5"}, {L"10 times", L"count=10"}}, L"Count: on once what is cabled to it has come on that many times. A second cable starts it again from nothing."},
        {L"Clock", "clock", L"On and off", {{L"A second each", L"seconds=1"}, {L"Quickly", L"seconds=0.4"}, {L"5 seconds each", L"seconds=5"}, {L"Now and then (2 on, 20 off)", L"seconds=2|rest=20"}}, L"Clock: on, off, on, off. By itself, or only while what is cabled to it is on."},
        {L"Slowly", "fade", L"Takes", {{L"3 seconds", L"seconds=3"}, {L"1 second", L"seconds=1"}, {L"10 seconds", L"seconds=10"}, {L"A minute", L"seconds=60"}}, L"Slowly: goes up and down by degrees where others go click. Lamps come up, doors creep, motors wind down."},
        {L"Enough", "level", L"On from", {{L"Half way", L"level=50"}, {L"A quarter", L"level=25"}, {L"Three quarters", L"level=75"}, {L"All the way", L"level=100"}}, L"Enough: on once a dial, or anything else with a number to it, is at least this far up."}};
    return all;
  }
  static const SignalThing &signalThing(int i) { return signalThings()[size_t(std::clamp(i, 0, int(signalThings().size()) - 1))]; }
  static const SignalThing *signalNamed(const std::string &word) {
    for (const auto &t : signalThings()) if (word == t.word) return &t;
    return nullptr;
  }
  static bool signalByHand(const std::string &k) { return k == "button" || k == "switch" || k == "dial"; }
  static bool signalListens(const std::string &k) { return !signalByHand(k) && k != "sound" && k != "light"; }
  // As big as the engine's own signalLook (World.cpp); this window does not link the world.
  static std::array<float, 3> signalSize(const std::string &k) {
    if (k == "button") return {.12f, .03f, .44f};
    if (k == "switch") return {.31f, .2f, .32f};
    if (k == "dial") return {.24f, .09f, .34f};
    if (k == "light") return {.23f, .1f, .37f};
    if (k == "sound") return {.25f, .28f, .22f};
    return {.3f, .15f, .4f};
  }
  // The nearest wall face within a step, tile or block, and the turn that puts your back to it.
  struct WallSpot { float x, y, yaw; bool found = false; };
  WallSpot wallSpot(float x, float y, float deep, float z) const {
    WallSpot out{x, y, 0};
    float nearest = .8f;
    auto offer = [&](float x1, float y1, float x2, float y2) {
      auto face = [&](float gap, float fx, float fy, float yaw) { if (gap > -.35f && std::fabs(gap) < nearest) nearest = std::fabs(gap), out = {fx, fy, yaw, true}; };
      const float off = deep * .5f + .01f;
      if (x > x1 && x < x2) face(y - y2, x, y2 + off, 0), face(y1 - y, x, y1 - off, 3.14159265f);
      if (y > y1 && y < y2) face(x - x2, x2 + off, y, 1.57079633f), face(x1 - x, x1 - off, y, -1.57079633f);
    };
    for (int ty = std::max(0, int(y) - 1); ty <= std::min(23, int(y) + 1); ++ty)
      for (int tx = std::max(0, int(x) - 1); tx <= std::min(23, int(x) + 1); ++tx)
        if (doc.tile(map, layer, tx, ty) == '#') offer(float(tx), float(ty), float(tx + 1), float(ty + 1));
    for (auto i : doc.records("STRUCT", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 8) continue;
      const float bottom = number(f[6], 0), top = number(f[7], 0);
      if (bottom > z + .05f || top < z + .3f) continue;
      offer(std::min(number(f[2], 0), number(f[4], 0)), std::min(number(f[3], 0), number(f[5], 0)), std::max(number(f[2], 0), number(f[4], 0)), std::max(number(f[3], 0), number(f[5], 0)));
    }
    return out;
  }
  int authorSignal(float x, float y) {
    const auto &thing = signalThing(listIndex(signalKindList));
    const auto &how = thing.hows[size_t(std::clamp(listIndex(signalHowList), 0, int(thing.hows.size()) - 1))];
    // The floor is the one height nobody means for a switch.
    static constexpr float heights[] = {1.2f, .9f, 1.5f, 2.1f};
    const float up = heights[std::clamp(placeHeight, 0, 3)];
    const auto spot = smartSnap ? wallSpot(x, y, signalSize(thing.word)[1], layerElevation() + up) : WallSpot{x, y, 0};
    auto n = [](float v) { return nativeNumber(v); };
    std::vector<std::string> f{"SIGNAL", std::to_string(map), thing.word, n(std::round(spot.x * 1000) / 1000), n(std::round(spot.y * 1000) / 1000), n(layerElevation() + up - bottomLayerElevation()), n(spot.yaw), "out=" + freeSwitch("signal_")};
    const std::string fields = utf8(how.fields);
    for (size_t from = 0; from < fields.size();) {
      const auto bar = std::min(fields.find('|', from), fields.size());
      f.push_back(fields.substr(from, bar - from)), from = bar + 1;
    }
    if (!ghosting) doc.ensureFormat2();
    addAuthored(f);
    const auto added = doc.records("SIGNAL", map);
    return added.empty() ? -1 : int(added.back());
  }
  void signalControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE) return;
    if (id == SignalKindList) fillSignalHow(), message(signalThing(listIndex(signalKindList)).help);
    refreshGhost();
    relayout();
  }
  void fillSignalHow() {
    SendMessageW(signalHowList, CB_RESETCONTENT, 0, 0);
    for (const auto &c : signalThing(listIndex(signalKindList)).hows) SendMessageW(signalHowList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.text));
    SendMessageW(signalHowList, CB_SETCURSEL, 0, 0);
  }
  template <class Row> void signalRows(Row &&row) {
    row(signalKindList, L"Place");
    if (const auto &t = signalThing(listIndex(signalKindList)); t.hows.size() > 1) row(signalHowList, t.asks);
  }
  std::vector<HWND> signalControls() const { return {signalKindList, signalHowList}; }
  template <class Choices> void makeSignalControls(Choices &&choices) {
    signalKindList = choices(SignalKindList, {});
    for (const auto &t : signalThings()) SendMessageW(signalKindList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t.name));
    SendMessageW(signalKindList, CB_SETCURSEL, 0, 0);
    signalHowList = choices(SignalHowList, {});
    fillSignalHow();
  }

  // ---- A cable that means something ----
  // Drag a Cable from whatever has something to say (a socket, a signal box, a lever) to whatever ought to hear it, and that is
  // the wiring: there is no second step. The cable lights up while it is on. Empty: just a cable.
  // Between two signal boxes the way it was dragged is the way it goes. Anywhere else there is only one way it could be.
  std::string signalSource(size_t i, bool &strong) const {
    const auto f = NativeDocument::fields(doc.lines[i]);
    strong = false;
    if (f[0] == "STATION" && f.size() > 4 && f[2] == "socket") return namedValue(doc.lines[i], "sets");
    if (f[0] == "SIGNAL" && f.size() > 4) return strong = true, namedValue(doc.lines[i], "out");
    if (f[0] == "TERMINAL" && f.size() > 9) return f[9];
    // A box says how full it is, 0 to 100; a machine, how many; a belt, a pipe and a brake, that something came by.
    if (f[0] == "STORAGE") return strong = true, namedValue(doc.lines[i], "full");
    if (f[0] == "MACHINE" || f[0] == "CONVEYOR" || f[0] == "CHUTE" || f[0] == "TRACK") return strong = true, namedValue(doc.lines[i], "sets");
    return {};
  }
  float cableReach(const std::vector<std::string> &f, float x, float y) const {
    auto to = [&](size_t a, size_t b) { return std::hypot(number(f[a], 0) - x, number(f[b], 0) - y); };
    if (f[0] == "SIGNAL" && f.size() > 4) return to(3, 4) - .3f;   // (the smallest thing there is to hit: it goes first)
    if (f[0] == "STATION" && f.size() > 4 && f[2] != "teammate") return to(3, 4);
    if ((f[0] == "LIGHT" || f[0] == "TERMINAL") && f.size() > 3) return to(2, 3);
    if (f[0] == "DOOR" && f.size() > 5) {
      const auto b = nativeDoorBox(*nativeDoor(f), 0, .3f);
      return std::hypot(b[0] - x, b[1] - y) - .5f;
    }
    if (f[0] == "LIFT" && f.size() > 5) return std::hypot(std::max({number(f[2], 0) - x, 0.f, x - number(f[4], 0)}), std::max({number(f[3], 0) - y, 0.f, y - number(f[5], 0)}));
    if (f[0] == "JOINT" && f.size() > 6) return to(5, 6);
    // Machines: from the nearest side of it. A mover is wherever the things it moves are.
    auto beside = [&](const std::vector<std::string> &g) {
      const auto b = creationBox(g);
      if (!b) return 99.f;
      const float dx = x - b->x, dy = y - b->y, c = std::cos(b->yaw), s = std::sin(b->yaw);
      return std::hypot(std::max(0.f, std::fabs(dx * c - dy * s) - b->w * .5f), std::max(0.f, std::fabs(dx * s + dy * c) - b->d * .5f)) + .05f;
    };
    if (f[0] == "MOVER") return to(2, 3);
    if (machineKind(f[0])) return beside(f);
    return 99;
  }
  std::wstring runCable(float ax, float ay, float bx, float by, int cable = -1) {
    if (ghosting) return {};
    auto hears = [&](size_t i) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f[0] == "SIGNAL") return f.size() > 4 && signalListens(f[2]);
      if (f[0] == "STATION") return f.size() > 4 && f[2] != "socket";
      if (f[0] == "JOINT") return !namedValue(doc.lines[i], "motor").empty();
      if (f[0] == "TRACK") return f.size() > 8 && (f[8] == "powered" || f[8] == "brake");
      return f[0] == "LIGHT" || f[0] == "DOOR" || f[0] == "LIFT" || f[0] == "MOVER" || f[0] == "CONVEYOR" || f[0] == "CHUTE" || f[0] == "MACHINE" || f[0] == "STORAGE";
    };
    auto closest = [&](float x, float y, bool speaking) {
      int best = -1;
      float nearest = 1.4f;
      for (auto i : doc.onMap(map)) {
        bool strong;
        if (int(i) == cable || !visibleFloorRecord(i) || (speaking ? signalSource(i, strong).empty() : !hears(i))) continue;
        if (const float d = cableReach(NativeDocument::fields(doc.lines[i]), x, y); d < nearest) nearest = d, best = int(i);
      }
      return best;
    };
    int from = closest(ax, ay, true), to = closest(bx, by, false);
    const int back = closest(bx, by, true), front = closest(ax, ay, false);
    if ((from < 0 || to < 0 || from == to) && back >= 0 && front >= 0 && back != front) from = back, to = front;
    if (from < 0) from = back;
    if (from < 0) return {};
    if (to < 0 || to == from) return L"The cable starts at something that can switch things, but there is nothing at its other end to run: end it at a lamp, a door, a lift, a motor, a signal box or something from the Crew kit.";
    bool strong = false;
    const std::string power = signalSource(size_t(from), strong);
    const auto source = NativeDocument::fields(doc.lines[size_t(from)]), target = NativeDocument::fields(doc.lines[size_t(to)]);
    const std::string kind = target[0];
    const bool socket = source[0] == "STATION", degrees = strong && (source[2] == "dial" || source[2] == "fade");
    std::wstring said;
    if (kind == "SIGNAL") {
      const std::string has = namedValue(doc.lines[size_t(to)], "in"), k = target[2];
      const auto *t = signalNamed(k);
      const std::wstring name = t ? t->name : L"box";
      std::vector<std::string> all;
      for (size_t at = 0; at < has.size();) { const auto comma = std::min(has.find(',', at), has.size()); all.push_back(has.substr(at, comma - at)), at = comma + 1; }
      if (std::find(all.begin(), all.end(), power) != all.end()) said = L"It hears that already.";
      else if (k == "and" || k == "or") {
        if (all.size() >= 4) return L"Four cables is all one box takes. Put another one before it.";
        setNamedValue(size_t(to), "in", has.empty() ? power : has + "," + power);
        said = L"Wired: " + name + L" hears " + std::to_wstring(all.size() + 1) + (all.empty() ? L" thing." : L" things.");
      } else if (!has.empty() && (k == "latch" || k == "counter")) setNamedValue(size_t(to), "reset", power), said = k == "latch" ? L"Wired: that one lets it go." : L"Wired: that one starts the count again.";
      else setNamedValue(size_t(to), "in", power), said = L"Wired: " + name + (has.empty() ? L" hears it." : L" hears this now, and not what it heard before.");
    } else if (kind == "STORAGE") setNamedValue(size_t(to), "needs", power), said = L"Wired: it is locked, except while ";
    else if (kind == "MOVER" || kind == "CHUTE" || kind == "CONVEYOR" || kind == "TRACK" || kind == "MACHINE") {
      // On a dial, the things that can do a little of what they do, do. (It takes the first way it was told off again.)
      const bool some = degrees && (kind == "MOVER" || kind == "CONVEYOR");
      auto n = NativeDocument::named(doc.lines[size_t(to)]);
      std::erase_if(n, [&](const auto &v) { return v.first == "when" || v.first == "follows" || (kind == "MOVER" && v.first == "loop") || (kind == "MACHINE" && v.first == "every"); });
      n.emplace_back(some ? "follows" : "when", power);
      doc.replaceNamed(size_t(to), target, n);
      said = some ? (kind == "MOVER" ? L"Wired: it goes as far as it is told." : L"Wired: it runs as fast as it is told.")
             : kind == "MOVER" ? L"Wired: it goes there while the box is on, and comes back when it is not."
             : kind == "MACHINE" && target[2] == "dispenser" ? L"Wired: it hands one out every time that comes on." : L"Wired: it works only while ";
    } else if (kind == "STATION" || kind == "LIFT") setNamedValue(size_t(to), kind == "LIFT" ? "needs" : "when", power), said = kind == "LIFT" ? L"Wired: the lift runs only while " : L"Wired: it works only while ";
    else if (kind == "JOINT") setNamedValue(size_t(to), "drive", power), said = L"Wired: the motor turns as fast as the cable is strong.";
    else if (kind == "LIGHT" && strong) setNamedValue(size_t(to), "dims", power), said = degrees ? L"Wired: the lamp is as bright as it is told." : L"Wired: the lamp is on while the box is.";
    else if (kind == "DOOR" && strong) {
      if (target.size() > 8 && target[8] == "1") return L"That door swings, and swings by hand. A signal works a door that slides.";
      setNamedValue(size_t(to), "opens", power), said = degrees ? L"Wired: the door opens as far as it is told." : L"Wired: the door is open while the box is on, and shut while it is not.";
    } else {
      // LIGHT and DOOR both keep state|value at 11 and 12; a lamp's 13 turns it round, and a wired one is never that.
      auto f = target;
      const size_t at = 11;
      if (f.size() < at + 2) f.resize(at + 2);
      f[at] = power, f[at + 1] = "1";
      if (kind == "LIGHT" && f.size() > at + 2 && !f[at + 2].empty()) f[at + 2] = "0";
      doc.replace(size_t(to), f);
      said = kind == "LIGHT" ? L"Wired: the lamp is on while " : L"Wired: the door opens only while ";
    }
    if (said.ends_with(L"while ")) said += socket ? L"there is a charged cell in the socket." : L"that is on.";
    if (cable >= 0) {
      // Red is the ordinary cable, and a red one that is off looks a good deal like one that is on.
      auto f = NativeDocument::fields(doc.lines[size_t(cable)]);
      if (f.size() > 10 && f[10] == "8") f[10] = "7", doc.replace(size_t(cable), f);
      setNamedValue(size_t(cable), "lit", power);
    }
    if (cable >= 0) said += L" The cable lights up with it.";
    return said + L" Ctrl+Z takes it back.";
  }

  // Every box, every way it can be set, one click and one Ctrl+Z each, on a wall and facing off it; then a machine put together
  // with nothing but cables; then the engine reads what came out.
  template <class Pass, class Require> void verifySignals(Pass &&pass, Require &&require) {
    auto chooseRow = [&](HWND list, int id, int row) { SendMessageW(list, CB_SETCURSEL, row, 0); SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(list)); };
    struct Snapping { bool &is, was; ~Snapping() { is = was; } } snapping{smartSnap, smartSnap};
    smartSnap = true; // the tests before this one like it off
    const auto others = doc.text(); // and their room is full of their furniture
    doc.newCampaign("Signals");
    doc.addRoom("Board");
    map = layer = 0, record = -1;
    SendMessageW(window, WM_COMMAND, ToolBase + SignalTool, 0);
    require(tool == SignalTool && SendMessageW(signalKindList, CB_GETCOUNT, 0, 0) == int(signalThings().size()), "the Signals tool did not come up with its list");
    addAuthored({"STRUCT", "0", "1.5", "2", "22.5", "2.2", "0", "3", "0", "1", "1"});
    addAuthored({"STRUCT", "0", "1.5", "6", "22.5", "6.2", "0", "3", "0", "1", "1"});
    size_t made = doc.records("SIGNAL", 0).size();
    auto n2 = [](float v) { return nativeNumber(v); };
    auto hang = [&](int k, int how, float x, float y) {
      chooseRow(signalKindList, SignalKindList, k), chooseRow(signalHowList, SignalHowList, how);
      const auto before = doc.text();
      remember();
      const int at = authorSignal(x, y);
      require(at >= 0 && doc.records("SIGNAL", 0).size() == ++made, std::string("nothing was placed for the box called ") + signalThing(k).word);
      const auto f = NativeDocument::fields(doc.lines[size_t(at)]);
      require(creationBox(f).has_value(), "a signal box has no size to pick it by");
      publish(false);
      const auto after = doc.text();
      SendMessageW(window, WM_COMMAND, Undo, 0);
      require(doc.text() == before, "Ctrl+Z did not take a signal box back");
      SendMessageW(window, WM_COMMAND, Redo, 0);
      require(doc.text() == after, "Ctrl+Y did not bring a signal box back");
      return f;
    };
    for (int k = 0; k < int(signalThings().size()); ++k)
      for (int how = 0; how < int(signalThing(k).hows.size()); ++how) {
        const float x = 3.4f + 1.4f * float(k); // clear of the side wall, which is closer from 2.2
        const auto f = hang(k, how, x, how % 2 ? 1.7f : 2.5f);
        const float back = how % 2 ? 2.f : 2.2f, y = number(f[4], 0), half = signalSize(f[2])[1] * .5f;
        require(std::fabs(std::fabs(y - back) - half) < .02f && std::fabs(std::fabs(std::cos(number(f[6], 0))) - 1) < .01f && (std::cos(number(f[6], 0)) > 0) == (how % 2 == 0), std::string("a ") + f[2] + " did not hang on the wall with its back to it: clicked at " + n2(x) + "," + n2(how % 2 ? 1.7f : 2.5f) + ", hung at " + f[3] + "," + f[4] + " facing " + f[6]);
      }
    pass("Every signal box hangs on the wall it was clicked at, facing off it");
    // Two buttons, a Both, a Remember, a lamp, a door, a motor.
    auto placed = [&](const char *word, float x) {
      int k = 0;
      while (std::string(signalThing(k).word) != word) ++k;
hang(k, 0, x, 6.4f);
      return namedValue(doc.lines[doc.records("SIGNAL", 0).back()], "out");
    };
    const auto one = placed("button", 3), two = placed("switch", 5), both = placed("and", 7), keep = placed("latch", 9), dial = placed("dial", 11);
    addAuthored({"LIGHT", "0", "13", "7", "2.5", "0", "0", "1", "6", "4000", "0"});
    addAuthored({"DOOR", "0", "15", "17", "7", "0", "0", "0", "0", "0", "0"});
    auto cable = [&](float a, float b) {
      addAuthored({"LEAD", "0", nativeNumber(a), "6.4", "1.3", nativeNumber(b), "6.5", "1.3", "3", "0.008", "8", "0"});
      return runCable(a, 6.4f, b, 6.5f, int(doc.records("LEAD", 0).back()));
    };
    auto box = [&](const std::string &out) { for (auto i : doc.records("SIGNAL", 0)) if (namedValue(doc.lines[i], "out") == out) return doc.lines[i]; return std::string(); };
    cable(3, 7), cable(5, 7), cable(7, 9), cable(3, 9);
    require(namedValue(box(both), "in") == one + "," + two && namedValue(box(keep), "in") == both && namedValue(box(keep), "reset") == one, "cables between boxes did not wire them the way they were dragged");
    cable(11, 13), cable(11, 16);
    require(namedValue(doc.lines[doc.records("LIGHT", 0).back()], "dims") == dial && namedValue(doc.lines[doc.records("DOOR", 0).back()], "opens") == dial, "a dial's cable did not work the lamp and the door");
    require(namedValue(doc.lines[doc.records("LEAD", 0).back()], "lit") == dial, "the cable does not light up");
    cable(13, 3); // lamp to button: only one way that could go
    require(namedValue(doc.lines[doc.records("LIGHT", 0).back()], "dims") == one, "a cable dragged backwards from the lamp did not find its button");
    require(validateDocument(), "the engine refused what the Signals tool wrote");
    doc.loadText(others);
    pass("Cables between boxes are the wiring, and the engine takes the lot");
  }
