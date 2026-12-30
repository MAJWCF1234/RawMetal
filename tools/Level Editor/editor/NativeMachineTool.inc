  // ---- Things that move, machines, and boxes that keep things (the engine's src/world/Machinery.h) ----
  // Make it move: click something you built and it goes. There is no pivot to find and no path to draw: what it does is a word
  // in a list, and the hinge is at whichever end you clicked. Click bare floor and you get a platform that does it, because
  // half the time the platform was the whole idea.
  // Machines and Storage put one thing down each. A Cable runs all of it, the same as a lamp (NativeSignalTool.inc).
  HWND moveKindList = nullptr, moveHowList = nullptr, moveWhenList = nullptr, machineKindList = nullptr, machineHowList = nullptr, storageKindList = nullptr, storageHowList = nullptr, liftLookList = nullptr;
  struct MachineThing { const wchar_t *name; const char *word; const wchar_t *asks; std::vector<SignalHow> hows; const wchar_t *help; };
  static constexpr const wchar_t *Picked = L"The loose prop I have picked"; // how="@": its model goes where the @ is
  static const std::vector<MachineThing> &moveThings() {
    static const std::vector<MachineThing> all{
        {L"Slides", "slide", L"Which way", {{L"\u2192 Right, 3 m", L"dx=3"}, {L"\u2190 Left, 3 m", L"dx=-3"}, {L"\u2191 Up the plan, 3 m", L"dy=-3"}, {L"\u2193 Down the plan, 3 m", L"dy=3"}}, L"Slides: click what should move, or drag a box round several things and they go together. Whoever stands on it goes too."},
        {L"Goes up and down", "rise", L"How far", {{L"Up 3 m", L"dz=3"}, {L"Up 1 m", L"dz=1"}, {L"Up 6 m", L"dz=6"}, {L"Down 2.5 m", L"dz=-2.5"}}, L"Goes up and down: a gate, a platform, a ceiling with ideas. Whoever stands on it goes too."},
        {L"Swings", "swing", L"How far round", {{L"A quarter turn", L"turn=90"}, {L"A quarter, the other way", L"turn=-90"}, {L"Half way round", L"turn=180"}}, L"Swings: click near the end the hinge should be on."},
        {L"Goes round and round", "spin", L"How fast", {{L"Steadily", L"spin=45"}, {L"Slowly", L"spin=12"}, {L"Fast", L"spin=150"}, {L"Slowly, the other way", L"spin=-12"}}, L"Goes round and round, about the middle of it."}};
    return all;
  }
  static const std::vector<MachineThing> &machineThings() {
    static const std::vector<MachineThing> all{
        {L"Conveyor belt", "belt", L"Runs", {{L"At a walk", L"speed=1.2"}, {L"Slowly", L"speed=0.6"}, {L"Fast", L"speed=2.4"}}, L"Conveyor belt: drag the way it runs. Start at the end of another and they join up."},
        {L"Sorting belt", "sorter", L"Puts aside", {{Picked, L"speed=1|takes=@|side=right"}, {L"Ore", L"speed=1|takes=ore|side=right"}, {L"Bottles", L"speed=1|takes=#BOTTLE|side=right"}, {L"Crates", L"speed=1|takes=#CRATE|side=right"}}, L"Sorting belt: what it looks for goes off to its right. Everything else goes on. Pick a loose prop first to look for that."},
        {L"Rails", "plain", L"", {{L"", L""}}, L"Rails: drag them out. Start at the end of another piece and they join, at its height. 'Rests on' chest height starts them up there and brings them down to the floor."},
        {L"Powered rails", "powered", L"Pushes", {{L"At a run", L"speed=4"}, {L"At a walk", L"speed=1.6"}, {L"Hard", L"speed=8"}, {L"Backwards", L"speed=-4"}}, L"Powered rails: throw a cart along the way you dragged. With a cable to them, only while it is on."},
        {L"Brake rails", "brake", L"Holds", {{L"Always", L""}, {L"When a cable tells it", L"when=!"}}, L"Brake rails: a cart stops here."},
        {L"Mine cart", "cart", L"", {{L"", L""}}, L"Mine cart: click beside some rails. Push it, get in, fill it with things. On a hill it does not wait to be asked."},
        {L"Pipe for things", "pipe", L"Goes", {{L"Up and over, steel", L"over=1.5|look=steel"}, {L"Up and over, glass", L"over=1.5"}, {L"Straight, steel", L"look=steel"}, {L"Straight, glass", L""}}, L"Pipe for things: drag from where they go in to where they come out. Loose props only. People have tried."},
        {L"Dispenser", "dispenser", L"Hands out", {{L"A bottle, when a cable tells it", L"gives=#BOTTLE|when=!"}, {L"A crate, when a cable tells it", L"gives=#CRATE|when=!"}, {L"What I have picked, when told", L"gives=@|when=!"}, {L"What I have picked, every 10 seconds", L"gives=@|every=10"}, {L"A bottle every 5 seconds", L"gives=#BOTTLE|every=5"}}, L"Dispenser: click at a wall. It keeps eight and takes the oldest back when they are all out."},
        {L"Maker", "maker", L"Turns", {{L"2 bottles into a crate", L"gives=#CRATE|wants=#BOTTLE*2"}, {L"3 ore into a crate", L"gives=#CRATE|wants=ore*3"}, {L"2 bottles into what I have picked", L"gives=@|wants=#BOTTLE*2"}, {L"What I have picked into a bottle", L"gives=#BOTTLE|wants=@"}}, L"Maker: throw what it wants in the hopper and wait. The pictures over the hopper say what that is."}};
    return all;
  }
  static const std::vector<MachineThing> &storageThings() {
    static const std::vector<SignalHow> hows{{L"Empty", L""}, {L"A few bottles", L"holds=#BOTTLE*3"}, {L"Three of what I have picked", L"holds=@*3"}, {L"Empty, and locked until a cable opens it", L"locked=LOCKED|needs=!"}};
    static const std::vector<MachineThing> all{
        {L"Crate with a lid", "crate", L"Has in it", hows, L"Crate with a lid: opens by hand, and keeps what is put in it."},
        {L"Chest", "chest", L"Has in it", hows, L"Chest: opens by hand, and keeps what is put in it."},
        {L"Locker", "locker", L"Has in it", hows, L"Locker: two doors and three boards. Click at a wall."},
        {L"Shelves", "shelf", L"Has on it", {hows[0], hows[1], hows[2]}, L"Shelves: nothing to open. A cable from anything here says how full it is, from 0 to 100: a lamp on it gets brighter as it fills."}};
    return all;
  }
  static const std::vector<std::pair<const char *, const wchar_t *>> &liftLooks() {
    static const std::vector<std::pair<const char *, const wchar_t *>> all{{"cage", L"Cage"}, {"mine", L"Mine cage"}, {"freight", L"Freight"}, {"passenger", L"Passenger"}, {"platform", L"Open platform"}, {"scissor", L"Scissor table"},
        {"slab", L"Concrete slab"}, {"birdcage", L"Birdcage"}, {"lantern", L"Glass lantern"}, {"screw", L"Great screw"}, {"grown", L"Grown"}};
    return all;
  }
  std::string liftLook() const { return liftLooks()[size_t(std::clamp(listIndex(liftLookList), 0, int(liftLooks().size()) - 1))].first; }
  template <class T> static const T &nth(const std::vector<T> &all, int i) { return all[size_t(std::clamp(i, 0, int(all.size()) - 1))]; }
  static bool machineKind(const std::string &k) { return k == "MOVER" || k == "CONVEYOR" || k == "TRACK" || k == "CART" || k == "CHUTE" || k == "MACHINE" || k == "STORAGE"; }

  // The model of the loose prop that is picked, or nothing.
  std::string pickedModel() const {
    if (record < 0 || size_t(record) >= doc.lines.size()) return {};
    const auto f = NativeDocument::fields(doc.lines[size_t(record)]);
    if (f[0] == "MACHINE" || f[0] == "STORAGE" || f[0] == "CONVEYOR") return {};
    return nativeLooseModel(f) && f.size() > 7 && !f[7].empty() ? f[7] : std::string();
  }
  // "speed=1|takes=@" and so on, onto a record: @ is what is picked, ! a switch nobody uses yet, #WORD a model by name.
  bool addHow(std::vector<std::string> &f, const std::wstring &fields) {
    std::string all = utf8(fields);
    if (all.find('@') != std::string::npos) {
      const auto model = pickedModel();
      if (model.empty()) {
        if (!ghosting) message(L"Pick a loose prop first (Select, then click it). Then come back here.");
        return false;
      }
      for (size_t at; (at = all.find('@')) != std::string::npos;) all.replace(at, 1, model);
    }
    for (auto [word, model] : {std::pair{"#BOTTLE", int(retro::model::glass_bottle)}, {"#CRATE", 17}})
      for (size_t at; (at = all.find(word)) != std::string::npos;) all.replace(at, std::strlen(word), std::to_string(model));
    if (const auto at = all.find('!'); at != std::string::npos) all.replace(at, 1, freeSwitch("told_"));
    for (size_t from = 0; from < all.size();) {
      const auto bar = std::min(all.find('|', from), all.size());
      f.push_back(all.substr(from, bar - from)), from = bar + 1;
    }
    return true;
  }
  static constexpr float machineHeights[] = {0.f, .9f, 1.5f, 2.1f};
  float restHeight() const { return layerElevation() + machineHeights[std::clamp(placeHeight, 0, 3)]; }
  int lastOf(const char *kindName) const { const auto all = doc.records(kindName, map); return all.empty() ? -1 : int(all.back()); }

  // ---- Make it move
  static bool canMove(const std::string &k) { return k == "STRUCT" || k == "PRIM" || k == "FIXTURE" || k == "LIGHT"; }
  std::vector<size_t> movables(float ax, float ay, float bx, float by) const {
    std::vector<size_t> out;
    const bool dragged = std::hypot(bx - ax, by - ay) > .4f;
    float smallest = 1e9f;
    for (auto i : doc.onMap(map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (!canMove(f[0]) || !visibleFloorRecord(i)) continue;
      const auto box = creationBox(f);
      if (!box) continue;
      if (dragged) {
        if (box->x >= std::min(ax, bx) && box->x <= std::max(ax, bx) && box->y >= std::min(ay, by) && box->y <= std::max(ay, by)) out.push_back(i);
        continue;
      }
      const float size = box->w * box->d;
      if (std::fabs(bx - box->x) < box->halfX() + .15f && std::fabs(by - box->y) < box->halfY() + .15f && size < smallest) smallest = size, out = {i};
    }
    return out;
  }
  int moverNamed(const std::string &name) const {
    if (!name.empty())
      for (auto i : doc.records("MOVER", map)) if (namedValue(doc.lines[i], "name") == name) return int(i);
    return -1;
  }
  int authorMove(float ax, float ay, float bx, float by) {
    const auto &thing = nth(moveThings(), listIndex(moveKindList));
    const auto &how = nth(thing.hows, listIndex(moveHowList));
    const std::string word = thing.word;
    auto n = [](float v) { return nativeNumber(std::round(v * 1000) / 1000); };
    if (!ghosting) doc.ensureFormat2();
    auto parts = movables(ax, ay, bx, by);
    // Held Shift: these go with the one that is picked.
    const auto chosen = record >= 0 && size_t(record) < doc.lines.size() ? NativeDocument::fields(doc.lines[size_t(record)]) : std::vector<std::string>{};
    if (!parts.empty() && !ghosting && (handKeyNow(VK_SHIFT) & 0x8000) && !chosen.empty()) {
      const auto with = chosen[0] == "MOVER" ? namedValue(doc.lines[size_t(record)], "name") : namedValue(doc.lines[size_t(record)], "mover");
      if (const int at = moverNamed(with); at >= 0) {
        size_t further = 0;
        for (auto i : parts) { const size_t was = i + further; further += setNamedValue(was, "mover", with) - was; }
        message(L"That goes with it now.");
        return moverNamed(with);
      }
    }
    if (parts.empty()) {
      float x1 = std::min(ax, bx), x2 = std::max(ax, bx), y1 = std::min(ay, by), y2 = std::max(ay, by);
      if (x2 - x1 < .5f) x1 = std::clamp((x1 + x2) * .5f - 1, 0.f, 22.f), x2 = x1 + 2;
      if (y2 - y1 < .5f) y1 = std::clamp((y1 + y2) * .5f - 1, 0.f, 22.f), y2 = y1 + 2;
      const float z = restHeight() + .02f;
      addAuthored({"STRUCT", std::to_string(map), n(x1), n(y1), n(x2), n(y2), n(z), n(z + .18f), "0", std::to_string(structureMaterial), "1"});
      parts.push_back(size_t(lastOf("STRUCT")));
    }
    float x1 = 1e9f, y1 = 1e9f, x2 = -1e9f, y2 = -1e9f;
    for (auto i : parts)
      if (const auto b = creationBox(NativeDocument::fields(doc.lines[i]))) x1 = std::min(x1, b->x - b->halfX()), x2 = std::max(x2, b->x + b->halfX()), y1 = std::min(y1, b->y - b->halfY()), y2 = std::max(y2, b->y + b->halfY());
    float x = (x1 + x2) * .5f, y = (y1 + y2) * .5f;
    if (word == "swing") {
      if (x2 - x1 >= y2 - y1) x = bx < x ? x1 : x2;
      else y = by < y ? y1 : y2;
    }
    // It moved already: the same mover, doing this instead, on whatever cable it was on.
    const std::string had = namedValue(doc.lines[parts[0]], "mover");
    const int old = moverNamed(had);
    const std::string name = old >= 0 ? had : freeSwitch("mover_");
    std::vector<std::string> f{"MOVER", std::to_string(map), n(x), n(y), "name=" + name};
    if (!addHow(f, how.fields)) return -1;
    const std::string when = old >= 0 ? namedValue(doc.lines[size_t(old)], "when") : std::string();
    if (listIndex(moveWhenList) == 1) f.push_back("when=" + (when.empty() ? freeSwitch("told_") : when));
    else if (word != "spin") f.push_back("loop=yes"), f.push_back("wait=2");
    if (word != "spin") f.push_back("seconds=3");
    if (old >= 0) {
      NativeDocument::Named now;
      for (size_t k = 4; k < f.size(); ++k) { const auto eq = f[k].find('='); now.emplace_back(f[k].substr(0, eq), f[k].substr(eq + 1)); }
      f.resize(4);
      doc.replaceNamed(size_t(old), f, now);
    } else addAuthored(f);
    // (The first named field in a file puts its FORMAT line in, and everything after that is one further down.)
    size_t further = 0;
    for (auto i : movables(ax, ay, bx, by)) { const size_t was = i + further; further += setNamedValue(was, "mover", name) - was; }
    if (moverNamed(name) >= 0 && !ghosting)
      message(listIndex(moveWhenList) == 1 ? L"It waits to be told: run a Cable to it from a button or a signal box. Shift and click adds more to it." : L"Off it goes. Shift and click adds more to it. Ctrl+Z takes it back.");
    return moverNamed(name);
  }

  // ---- Machines
  struct RailEnd { float x = 0, y = 0, z = 0; bool found = false; };
  RailEnd railEnd(float x, float y) const {
    RailEnd out;
    float nearest = .8f;
    for (auto i : doc.records("TRACK", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 8 || !visibleFloorRecord(i)) continue;
      for (size_t e : {2, 5}) if (const float d = std::hypot(number(f[e], 0) - x, number(f[e + 1], 0) - y); d < nearest) nearest = d, out = {number(f[e], 0), number(f[e + 1], 0), number(f[e + 2], 0), true};
    }
    return out;
  }
  RailEnd beltEnd(float x, float y) const {
    RailEnd out;
    float nearest = .8f;
    for (auto i : doc.records("CONVEYOR", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 8 || !visibleFloorRecord(i)) continue;
      const float half = number(f[5], 1) * .5f, yaw = number(f[7], 0), ex = number(f[2], 0) + std::sin(yaw) * half, ey = number(f[3], 0) + std::cos(yaw) * half;
      if (const float d = std::hypot(ex - x, ey - y); d < nearest) nearest = d, out = {ex, ey, number(f[4], 0), true};
    }
    return out;
  }
  int authorMachine(float ax, float ay, float bx, float by) {
    const auto &thing = nth(machineThings(), listIndex(machineKindList));
    const auto &how = nth(thing.hows, listIndex(machineHowList));
    const std::string word = thing.word, on = std::to_string(map);
    auto n = [](float v) { return nativeNumber(std::round(v * 1000) / 1000); };
    const float floorZ = layerElevation();
    std::vector<std::string> f;
    if (word == "cart") {
      // On the rails, wherever along them is closest.
      float nearest = 3, x = 0, y = 0;
      for (auto i : doc.records("TRACK", map)) {
        const auto t = NativeDocument::fields(doc.lines[i]);
        if (t.size() < 8 || !visibleFloorRecord(i)) continue;
        const float x1 = number(t[2], 0), y1 = number(t[3], 0), dx = number(t[5], 0) - x1, dy = number(t[6], 0) - y1, at = std::clamp(((bx - x1) * dx + (by - y1) * dy) / std::max(.01f, dx * dx + dy * dy), .12f, .88f);
        if (const float d = std::hypot(x1 + dx * at - bx, y1 + dy * at - by); d < nearest) nearest = d, x = x1 + dx * at, y = y1 + dy * at;
      }
      if (nearest >= 3) {
        if (!ghosting) message(L"A cart stands on rails. Lay some first: pick Rails in the list and drag.");
        return -1;
      }
      f = {"CART", on, n(x), n(y), "name=" + freeSwitch("cart_")};
    } else if (word == "dispenser" || word == "maker") {
      const auto spot = smartSnap ? wallSpot(bx, by, word == "maker" ? 1.16f : .84f, floorZ) : WallSpot{bx, by, 0};
      f = {"MACHINE", on, word, n(spot.x), n(spot.y), n(restHeight()), n(spot.yaw), "name=" + freeSwitch(word + "_")};
    } else {
      // The long ones. A click is a short one going right.
      const float shortest = word == "belt" || word == "sorter" ? 1.f : 1.2f;
      if (std::hypot(bx - ax, by - ay) < shortest) bx = std::min(ax + 3, 23.f), by = ay, ax = bx - 3;
      if (word == "belt" || word == "sorter") {
        static constexpr float up[] = {.6f, .9f, 1.5f, 2.1f};
        float z = floorZ + up[std::clamp(placeHeight, 0, 3)];
        if (const auto end = beltEnd(ax, ay); end.found && std::hypot(bx - end.x, by - end.y) > .5f) ax = end.x, ay = end.y, z = end.z;
        const float dx = bx - ax, dy = by - ay;
        f = {"CONVEYOR", on, n((ax + bx) * .5f), n((ay + by) * .5f), n(z), n(std::clamp(std::hypot(dx, dy), .5f, 24.f)), "0.7", n(std::atan2(dx, dy))};
      } else if (word == "pipe") {
        f = {"CHUTE", on, n(ax), n(ay), n(floorZ + 1.1f), n(bx), n(by), n(floorZ + 1.1f)};
      } else {
        const auto a = railEnd(ax, ay), b = railEnd(bx, by);
        float az = restHeight(), bz = floorZ;
        if (a.found) ax = a.x, ay = a.y, az = a.z, bz = az;
        if (b.found && std::hypot(b.x - ax, b.y - ay) > .5f) bx = b.x, by = b.y, bz = b.z;
        const float run = std::hypot(bx - ax, by - ay);
        bz = std::clamp(bz, az - run * 1.2f, az + run * 1.2f); // (steeper than that and a cart will not have it)
        f = {"TRACK", on, n(ax), n(ay), n(az), n(bx), n(by), n(bz), word};
      }
    }
    if (!addHow(f, how.fields)) return -1;
    if (word == "sorter" || word == "brake" || word == "pipe" || f[0] == "MACHINE") f.push_back("sets=" + freeSwitch("done_"));
    if (!ghosting) doc.ensureFormat2();
    addAuthored(f);
    return lastOf(f[0].c_str());
  }
  int authorStorage(float x, float y) {
    const auto &thing = nth(storageThings(), listIndex(storageKindList));
    const auto &how = nth(thing.hows, listIndex(storageHowList));
    auto n = [](float v) { return nativeNumber(std::round(v * 1000) / 1000); };
    const auto spot = smartSnap ? wallSpot(x, y, nativeMachineSize("STORAGE", thing.word)[1] + .02f, layerElevation()) : WallSpot{x, y, 0};
    std::vector<std::string> f{"STORAGE", std::to_string(map), thing.word, n(spot.x), n(spot.y), n(restHeight()), n(spot.yaw), "name=" + freeSwitch("box_")};
    if (!addHow(f, how.fields)) return -1;
    f.push_back("full=" + freeSwitch("full_"));
    if (!ghosting) doc.ensureFormat2();
    addAuthored(f);
    return lastOf("STORAGE");
  }
  // How big each is, for picking it and for its ghost (this window does not link the world).
  std::optional<creation::Box> machineBox(const std::vector<std::string> &f) const {
    auto v = [&](size_t i, float other = 0) { return i < f.size() ? number(f[i], other) : other; };
    if (f[0] == "CONVEYOR" && f.size() > 7) return creation::Box{v(2), v(3), v(6, .7f), v(5, 1), v(4) - .2f, v(4) + .02f, v(7)};
    if ((f[0] == "TRACK" || f[0] == "CHUTE") && f.size() > 7) {
      const float dx = v(5) - v(2), dy = v(6) - v(3), low = std::min(v(4), v(7)), high = std::max(v(4), v(7)), wide = f[0] == "TRACK" ? 1.16f : .7f;
      return creation::Box{(v(2) + v(5)) * .5f, (v(3) + v(6)) * .5f, wide, std::max(.3f, std::hypot(dx, dy)), f[0] == "TRACK" ? low : low - .35f, high + (f[0] == "TRACK" ? .14f : .35f), std::atan2(dx, dy)};
    }
    if ((f[0] == "MACHINE" || f[0] == "STORAGE") && f.size() > 4) {
      const auto size = nativeMachineSize(f[0], f[2]);
      return creation::Box{v(3), v(4), size[0], size[1], v(5), v(5) + size[2], v(6)};
    }
    if (f[0] == "CART" && f.size() > 3) {
      const auto rail = railUnder(v(2), v(3));
      return creation::Box{v(2), v(3), 1.72f, 1.24f, rail.z + .1f, rail.z + 1.3f, rail.yaw};
    }
    if (f[0] == "MOVER" && f.size() > 3) return creation::Box{v(2), v(3), .4f, .4f, layerElevation(), layerElevation() + .4f};
    return {};
  }
  struct RailSpot { float z, yaw; };
  RailSpot railUnder(float x, float y) const {
    RailSpot out{layerElevation(), 0};
    float nearest = 1;
    for (auto i : doc.records("TRACK", map)) {
      const auto t = NativeDocument::fields(doc.lines[i]);
      if (t.size() < 8) continue;
      const float x1 = number(t[2], 0), y1 = number(t[3], 0), dx = number(t[5], 0) - x1, dy = number(t[6], 0) - y1, at = std::clamp(((x - x1) * dx + (y - y1) * dy) / std::max(.01f, dx * dx + dy * dy), 0.f, 1.f);
      if (const float d = std::hypot(x1 + dx * at - x, y1 + dy * at - y); d < nearest) nearest = d, out = {number(t[4], 0) + (number(t[7], 0) - number(t[4], 0)) * at, std::atan2(dx, dy) - 1.57079633f};
    }
    return out;
  }

  // ---- The plan: where a mover takes its parts, which way a belt runs, a row of copies, a wall as it really stands
  static constexpr COLORREF MachineColour = RGB(0xF0, 0xB4, 0x5A);
  void drawMachines(HDC dc, int ox, int oy, float cell) const {
    const auto at = [&](float px, float py) { return POINT{int(ox + px * cell), int(oy + py * cell)}; };
    auto solid = CreatePen(PS_SOLID, 2, MachineColour), dashes = ui::dashedPen(1, MachineColour);
    auto oldPen = SelectObject(dc, solid), oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    auto line = [&](float x1, float y1, float x2, float y2) { const POINT a = at(x1, y1), b = at(x2, y2); MoveToEx(dc, a.x, a.y, nullptr), LineTo(dc, b.x, b.y); };
    auto arrow = [&](float x1, float y1, float x2, float y2) {
      line(x1, y1, x2, y2);
      const float dx = x2 - x1, dy = y2 - y1, l = std::hypot(dx, dy);
      if (l < .05f) return;
      const float ux = dx / l * .3f, uy = dy / l * .3f;
      line(x2, y2, x2 - ux - uy * .6f, y2 - uy + ux * .6f), line(x2, y2, x2 - ux + uy * .6f, y2 - uy - ux * .6f);
    };
    // A footprint as somebody turned and shifted it.
    auto outline = [&](const creation::Box &b, float turn, float px, float py, float sx, float sy) {
      POINT p[5];
      const float cs = std::cos(turn), sn = std::sin(turn);
      int k = 0;
      for (auto [ex, ey] : {std::pair{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}}) {
        const float x = b.x + ex * b.halfX() - px, y = b.y + ey * b.halfY() - py;
        p[k++] = at(px + x * cs - y * sn + sx, py + x * sn + y * cs + sy);
      }
      p[4] = p[0];
      Polyline(dc, p, 5);
    };
    for (auto i : doc.onMap(map)) {
      const auto &text = doc.lines[i];
      const auto f = NativeDocument::fields(text);
      if (f[0] == "CONVEYOR" && f.size() > 7 && visibleFloorRecord(i)) {
        SelectObject(dc, solid);
        const float half = number(f[5], 1) * .4f, yaw = number(f[7], 0), x = number(f[2], 0), y = number(f[3], 0), s = std::sin(yaw), c = std::cos(yaw), way = number(namedValue(text, "speed"), 1) < 0 ? -1.f : 1.f;
        arrow(x - s * half * way, y - c * half * way, x + s * half * way, y + c * half * way);
        if (const auto side = namedValue(text, "side"); !side.empty()) { const float t = side == "right" ? -1.f : 1.f; arrow(x, y, x + c * t * .9f, y - s * t * .9f); }
      } else if (f[0] == "TRACK" && f.size() > 7 && visibleFloorRecord(i)) {
        SelectObject(dc, solid);
        const float x1 = number(f[2], 0), y1 = number(f[3], 0), x2 = number(f[5], 0), y2 = number(f[6], 0), l = std::max(.1f, std::hypot(x2 - x1, y2 - y1)), sx = -(y2 - y1) / l * .38f, sy = (x2 - x1) / l * .38f;
        line(x1 + sx, y1 + sy, x2 + sx, y2 + sy), line(x1 - sx, y1 - sy, x2 - sx, y2 - sy);
        const int ties = std::max(1, int(l / .8f));
        for (int k = 0; k <= ties; ++k) { const float t = float(k) / float(ties), x = x1 + (x2 - x1) * t, y = y1 + (y2 - y1) * t; line(x - sx * 1.4f, y - sy * 1.4f, x + sx * 1.4f, y + sy * 1.4f); }
        if (f.size() > 8 && f[8] == "powered") arrow(x1 + (x2 - x1) * .3f, y1 + (y2 - y1) * .3f, x1 + (x2 - x1) * .7f, y1 + (y2 - y1) * .7f);
      } else if (f[0] == "CHUTE" && f.size() > 7 && visibleFloorRecord(i)) {
        SelectObject(dc, solid);
        arrow(number(f[2], 0), number(f[3], 0), number(f[5], 0), number(f[6], 0));
      }
      if (!canMove(f[0]) || text.find('=') == std::string::npos) continue;
      const auto angle = namedValue(text, "angle"), mover = namedValue(text, "mover"), copies = namedValue(text, "repeat");
      if (angle.empty() && mover.empty() && copies.empty()) continue;
      const auto box = creationBox(f);
      if (!box || !visibleFloorRecord(i)) continue;
      const float turn = number(angle, 0) * .01745329f;
      if (!angle.empty()) SelectObject(dc, solid), outline(*box, turn, box->x, box->y, 0, 0);
      SelectObject(dc, dashes);
      if (!copies.empty()) {
        int nx = 1, ny = 1, nz = 1;
        std::sscanf(copies.c_str(), "%dx%dx%d", &nx, &ny, &nz);
        float sx = 0, sy = 0, sz = 0;
        std::sscanf(namedValue(text, "step").c_str(), "%f,%f,%f", &sx, &sy, &sz);
        for (int a = 0; a < std::min(nx, 64); ++a) for (int b = 0; b < std::min(ny, 64); ++b) if (a || b) outline(*box, turn, box->x, box->y, float(a) * sx, float(b) * sy);
      }
      if (const int m = moverNamed(mover); m >= 0) {
        const auto &does = doc.lines[size_t(m)];
        const auto g = NativeDocument::fields(does);
        const float px = number(g[2], 0), py = number(g[3], 0), dx = number(namedValue(does, "dx"), 0), dy = number(namedValue(does, "dy"), 0), swing = number(namedValue(does, "turn"), 0) * .01745329f, spin = number(namedValue(does, "spin"), 0);
        if (dx != 0 || dy != 0 || swing != 0) outline(*box, swing, px, py, dx, dy);
        if (dx != 0 || dy != 0) arrow(box->x, box->y, box->x + dx, box->y + dy);
        if (swing != 0 || spin != 0) { const POINT p = at(px, py); const int r = std::max(4, int(cell * .16f)); Ellipse(dc, p.x - r, p.y - r, p.x + r + 1, p.y + r + 1); }
        if (spin != 0) { const POINT p = at(px, py); const int r = std::max(8, int(cell * std::max(box->halfX(), box->halfY()))); Ellipse(dc, p.x - r, p.y - r, p.x + r + 1, p.y + r + 1); }
      }
    }
    SelectObject(dc, oldBrush), SelectObject(dc, oldPen), DeleteObject(solid), DeleteObject(dashes);
  }

  // ---- The lists
  std::vector<HWND> machineControls() const { return {moveKindList, moveHowList, moveWhenList, machineKindList, machineHowList, storageKindList, storageHowList, liftLookList}; }
  void fillHows(HWND list, const MachineThing &thing) {
    SendMessageW(list, CB_RESETCONTENT, 0, 0);
    for (const auto &h : thing.hows) SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(h.text));
    SendMessageW(list, CB_SETCURSEL, 0, 0);
  }
  void machineControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE) return;
    if (id == MoveKindList) fillHows(moveHowList, nth(moveThings(), listIndex(moveKindList))), message(nth(moveThings(), listIndex(moveKindList)).help);
    if (id == MachineKindList) fillHows(machineHowList, nth(machineThings(), listIndex(machineKindList))), message(nth(machineThings(), listIndex(machineKindList)).help);
    if (id == StorageKindList) fillHows(storageHowList, nth(storageThings(), listIndex(storageKindList))), message(nth(storageThings(), listIndex(storageKindList)).help);
    // A lift that is picked takes the look at once; there is no reason to go and find its field.
    if (id == LiftLookList && record >= 0 && size_t(record) < doc.lines.size() && doc.lines[size_t(record)].starts_with("LIFT|")) {
      remember();
      setNamedValue(size_t(record), "look", liftLook());
      publish();
    }
    refreshGhost();
    relayout();
  }
  template <class Row> void moveRows(Row &&row) { row(moveKindList, L"It"), row(moveHowList, nth(moveThings(), listIndex(moveKindList)).asks), row(moveWhenList, L"When"); }
  template <class Row> void machineRows(Row &&row) {
    row(machineKindList, L"Place");
    if (const auto &t = nth(machineThings(), listIndex(machineKindList)); t.hows.size() > 1) row(machineHowList, t.asks);
  }
  template <class Row> void storageRows(Row &&row) { row(storageKindList, L"Place"), row(storageHowList, nth(storageThings(), listIndex(storageKindList)).asks); }
  template <class Choices> void makeMachineControls(Choices &&choices) {
    auto named = [&](HWND &list, int id, const std::vector<MachineThing> &all) {
      list = choices(id, {});
      for (const auto &t : all) SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t.name));
      SendMessageW(list, CB_SETCURSEL, 0, 0);
    };
    named(moveKindList, MoveKindList, moveThings()), moveHowList = choices(MoveHowList, {}), fillHows(moveHowList, moveThings()[0]);
    moveWhenList = choices(MoveWhenList, {L"All the time", L"When a cable tells it"});
    named(machineKindList, MachineKindList, machineThings()), machineHowList = choices(MachineHowList, {}), fillHows(machineHowList, machineThings()[0]);
    named(storageKindList, StorageKindList, storageThings()), storageHowList = choices(StorageHowList, {}), fillHows(storageHowList, storageThings()[0]);
    liftLookList = choices(LiftLookList, {});
    for (const auto &l : liftLooks()) SendMessageW(liftLookList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.second));
    SendMessageW(liftLookList, CB_SETCURSEL, 0, 0);
  }

  // --multiplayer-test: every line of every list, one click or drag and one Ctrl+Z each; a wall that already moved doing something
  // else instead; cables into all of it and out again; and then the engine reads what came of it.
  template <class Pass, class Require> void verifyMachines(Pass &&pass, Require &&require) {
    auto chooseRow = [&](HWND list, int id, int row) { SendMessageW(list, CB_SETCURSEL, row, 0); SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(list)); };
    struct Snapping { bool &is, was; ~Snapping() { is = was; } } snapping{smartSnap, smartSnap};
    smartSnap = true;
    const auto others = doc.text();
    doc.newCampaign("Machines");
    for (int m = 0; m < 3; ++m) doc.addRoom("Works");
    auto once = [&](auto &&make, const std::string &what) {
      const auto before = doc.text();
      remember();
      const int at = make();
      require(at >= 0, "nothing was placed: " + what);
      publish(false);
      const auto after = doc.text();
      require(after != before, "nothing changed: " + what);
      SendMessageW(window, WM_COMMAND, Undo, 0);
      require(doc.text() == before, "Ctrl+Z did not take it back: " + what);
      SendMessageW(window, WM_COMMAND, Redo, 0);
      require(doc.text() == after, "Ctrl+Y did not bring it back: " + what);
      const auto f = NativeDocument::fields(doc.lines[size_t(at)]);
      require(machineBox(f).has_value() && schemaFor(f) >= 0, "it has no size to pick it by, or no fields to change: " + what);
      return at;
    };
    // Moving.
    map = layer = 0, record = -1;
    SendMessageW(window, WM_COMMAND, ToolBase + MoverTool, 0);
    require(tool == MoverTool && SendMessageW(moveKindList, CB_GETCOUNT, 0, 0) == int(moveThings().size()), "Make it move did not come up with its list");
    int made = 0;
    for (int k = 0; k < int(moveThings().size()); ++k)
      for (int how = 0; how < int(moveThings()[size_t(k)].hows.size()); ++how) {
        chooseRow(moveKindList, MoveKindList, k), chooseRow(moveHowList, MoveHowList, how), chooseRow(moveWhenList, MoveWhenList, how % 2);
        const float x = 3.f + 5.f * float(how), y = 3.f + 5.f * float(k);
        addAuthored({"STRUCT", "0", nativeNumber(x), nativeNumber(y), nativeNumber(x + 2), nativeNumber(y + .2f), "0", "2", "0", "15", "1"});
        const int part = lastOf("STRUCT");
        const int at = once([&] { return authorMove(x + .2f, y + .1f, x + .2f, y + .1f); }, std::string("make it move: ") + moveThings()[size_t(k)].word);
        const auto name = namedValue(doc.lines[size_t(at)], "name");
        require(namedValue(doc.lines[size_t(part)], "mover") == name || namedValue(doc.lines[size_t(lastOf("STRUCT"))], "mover") == name, "the wall does not know what moves it");
        if (std::string(moveThings()[size_t(k)].word) == "swing") require(std::fabs(number(NativeDocument::fields(doc.lines[size_t(at)])[2], 0) - x) < .01f, "the hinge is not at the end that was clicked");
        ++made;
      }
    require(int(doc.records("MOVER", 0).size()) == made, "not one mover for each thing that moves");
    chooseRow(moveKindList, MoveKindList, 3);
    const auto told = namedValue(doc.lines[size_t(moverNamed(namedValue(doc.lines[doc.records("STRUCT", 0)[1]], "mover")))], "when");
    remember();
    const int again = authorMove(8.2f, 3.1f, 8.2f, 3.1f);
    publish(false);
    require(again >= 0 && int(doc.records("MOVER", 0).size()) == made && !namedValue(doc.lines[size_t(again)], "spin").empty() && namedValue(doc.lines[size_t(again)], "dx").empty(), "a wall that already moved got a second mover, or both");
    (void)told;
    chooseRow(moveKindList, MoveKindList, 1);
    const auto blocks = doc.records("STRUCT", 0).size();
    remember();
    require(authorMove(20.5f, 21.5f, 20.5f, 21.5f) >= 0 && doc.records("STRUCT", 0).size() == blocks + 1, "a click on bare floor did not make a platform");
    publish(false);
    // Machines. The last of the lists asks what is picked, so something is.
    map = 1, layer = 0;
    addAuthored({"CLUTTER", "1", "7", "21", "21", "0", "0", std::to_string(retro::model::dress_paint_can), "0.18", "0.18", "0.25", "0", "0", ""});
    SendMessageW(window, WM_COMMAND, ToolBase + MachineTool, 0);
    require(tool == MachineTool, "the Machines tool did not come up");
    int row = 0;
    for (int k = 0; k < int(machineThings().size()); ++k)
      for (int how = 0; how < int(machineThings()[size_t(k)].hows.size()); ++how) {
        const std::string word = machineThings()[size_t(k)].word;
        chooseRow(machineKindList, MachineKindList, k), chooseRow(machineHowList, MachineHowList, how);
        record = lastOf("CLUTTER");
        const bool walled = word == "dispenser" || word == "maker";
        const float x = walled ? 3.f + 3.f * float(how) : 2.f + 5.f * float(how), y = walled ? (word == "maker" ? 21.f : 2.f) : 3.5f + 1.5f * float(row) - (word == "cart" ? 1.5f : 0.f);
        if (walled) map = 2;
        if (walled) addAuthored({"CLUTTER", "2", "7", "12", "12", "0", "0", std::to_string(retro::model::dress_paint_can), "0.18", "0.18", "0.25", "0", "0", ""}), record = lastOf("CLUTTER");
        const int at = once([&] { return authorMachine(x, y, walled || word == "cart" ? x : x + 3.4f, y); }, "machine: " + word + " " + std::to_string(how));
        require(doc.lines[size_t(at)].find_first_of("@!#") == std::string::npos, "a list's shorthand got into the map: " + doc.lines[size_t(at)]);
        map = 1;
        if (how + 1 == int(machineThings()[size_t(k)].hows.size()) && !walled) ++row;
      }
    // Boxes.
    map = 2;
    SendMessageW(window, WM_COMMAND, ToolBase + StorageTool, 0);
    require(tool == StorageTool, "the Storage tool did not come up");
    for (int k = 0; k < int(storageThings().size()); ++k)
      for (int how = 0; how < int(storageThings()[size_t(k)].hows.size()); ++how) {
        chooseRow(storageKindList, StorageKindList, k), chooseRow(storageHowList, StorageHowList, how);
        record = lastOf("CLUTTER");
        once([&] { return authorStorage(4.f + 4.f * float(how), 6.f + 3.f * float(k)); }, std::string("storage: ") + storageThings()[size_t(k)].word);
      }
    // A cable from a box to a machine, and from a dial to a belt.
    addAuthored({"SIGNAL", "2", "dial", "2", "15", "1.2", "0", "out=how_much"});
    const auto vend = doc.records("MACHINE", 2).front(), box = doc.records("STORAGE", 2).front();
    auto spot = [&](size_t i) { const auto f = NativeDocument::fields(doc.lines[i]); return std::pair{number(f[3], 0), number(f[4], 0)}; };
    const auto [vx, vy] = spot(vend);
    const auto [sx, sy] = spot(box);
    remember();
    require(!runCable(2, 15, vx, vy).empty() && namedValue(doc.lines[vend], "when") == "how_much", "a cable from a dial does not work a dispenser");
    require(!runCable(sx, sy, vx, vy).empty() && namedValue(doc.lines[vend], "when") == namedValue(doc.lines[box], "full"), "a cable from a box does not say how full it is");
    publish(false);
    // Every look a lift has.
    doc.addRoom("Lifts");
    map = 3;
    SendMessageW(window, WM_COMMAND, ToolBase + LiftTool, 0);
    for (int k = 0; k < int(liftLooks().size()); ++k) {
      chooseRow(liftLookList, LiftLookList, k);
      const float x = 2.f + 4.5f * float(k % 5), y = 3.f + 6.f * float(k / 5);
      const int at = authorKind("LIFT", x, y, x + 2, y + 2);
      require(at >= 0 && namedValue(doc.lines[size_t(at)], "look") == liftLooks()[size_t(k)].first, "the Lift tool did not make the look that was picked");
      setNamedValue(size_t(at), "stops", "0,2.5");
    }
    std::string why;
    require(validateDocument(false, &why), "the engine refused what the machine tools made: " + why);
    pass("Machines: every way to make a thing move, every machine and rail, every box, each one gesture and one Ctrl+Z; cables run them; eleven lifts; and the engine reads it all");
    // Somebody's own picture on a material: in, on the map for good, and off again.
    {
      map = 0;
      { const bool was = std::exchange(backgroundTest, true); openMaterialMaker(); backgroundTest = was; }
      SetWindowPos(lab.window, nullptr, -6000, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW); // (nobody asked to watch)
      labNew(false);
      const fs::path file = fs::absolute(L"native-editor-own-picture.bmp");
      {
        BITMAPFILEHEADER head{0x4d42, 54 + 16 * 16 * 4, 0, 0, 54};
        BITMAPINFOHEADER info{sizeof info, 16, 16, 1, 32, BI_RGB, 16 * 16 * 4, 0, 0, 0, 0};
        std::vector<std::uint32_t> dots(16 * 16);
        for (size_t i = 0; i < dots.size(); ++i) dots[i] = (i / 8 + i / 128) % 2 ? 0xff2c5460u : 0xffcabe9eu;
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char *>(&head), sizeof head).write(reinterpret_cast<const char *>(&info), sizeof info).write(reinterpret_cast<const char *>(dots.data()), std::streamsize(dots.size() * 4));
      }
      const auto pictures = doc.records("SIGN_ART").size();
      require(labArt(file) && doc.records("SIGN_ART").size() == pictures + 1, "a material did not take a picture");
      const auto line = [&] { return size_t(labLine(lab.slot)); };
      require(namedValue(doc.lines[line()], "art") == "native-editor-own-picture", "the material does not name its picture: " + doc.lines[line()]);
      require(validateDocument(false, &why), "the engine refused a material with a picture: " + why);
      captureEditorWindow(fs::absolute(L"native-editor-material-picture.bmp"), lab.window);
      labPicture();
      require(namedValue(doc.lines[line()], "art").empty() && doc.records("SIGN_ART").size() == pictures, "a picture did not come off, or was left lying in the map");
      SendMessageW(lab.window, WM_CLOSE, 0, 0);
      std::error_code gone;
      fs::remove(file, gone);
      pass("Material maker: your own picture goes on, travels in the map, and comes off");
    }
    // The lists as they were found: the last rows ask what is picked, and whoever comes next has picked nothing.
    chooseRow(machineKindList, MachineKindList, 0), chooseRow(machineHowList, MachineHowList, 0);
    chooseRow(storageKindList, StorageKindList, 0), chooseRow(storageHowList, StorageHowList, 0);
    chooseRow(moveKindList, MoveKindList, 0), chooseRow(moveHowList, MoveHowList, 0), chooseRow(moveWhenList, MoveWhenList, 0);
    doc.loadText(others);
    map = layer = 0, record = -1;
    publish(false);
  }
