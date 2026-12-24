  // ---- What next: a place where somebody makes up their mind (the engine's src/world/Decisions.cpp) ----
  // The first click puts the point down. Every click after it adds something they can do from there, until the list says
  // to start another one. What belongs to what is joined by a line in both views, so nobody ever has to read an id.
  HWND decisionDoList = nullptr, decisionHowList = nullptr;
  struct DecisionHow { const wchar_t *text, *field; };
  static const std::vector<DecisionHow> &decisionHows(int thing) {
    static const std::vector<DecisionHow> who{{L"Everybody", L""}, {L"Computer players", L"who=players"}, {L"Guards", L"who=guards"}, {L"Creatures", L"who=creatures"}};
    static const std::vector<DecisionHow> how{{L"Sometimes", L""}, {L"Often", L"chance=3"}, {L"Rarely", L"chance=0.3"}, {L"Only when hurt", L"only=hurt"}, {L"Only when not hurt", L"only=fit"}, {L"Only on a hunt", L"only=hunting"}, {L"Only when all is calm", L"only=calm"}};
    return thing ? how : who;
  }
  static bool decisionKind(const std::string &k) { return k == "DECISION" || k == "CHOICE"; }
  // The point somebody clicking now is adding to: the picked one (or the picked choice's), else the nearest on this floor.
  std::optional<size_t> decisionFor(float x, float y) const {
    std::string id;
    if (record >= 0 && record < int(doc.lines.size()))
      if (const auto f = NativeDocument::fields(doc.lines[size_t(record)]); f.size() > 5 && decisionKind(f[0]) && f[1] == std::to_string(map)) id = f[2];
    std::optional<size_t> best;
    float nearest = 1e9f;
    for (auto i : doc.records("DECISION", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 5 || !visibleFloorRecord(i) || (!id.empty() && f[2] != id)) continue;
      if (const float d = std::hypot(number(f[3], 0) - x, number(f[4], 0) - y); d < nearest) nearest = d, best = i;
    }
    return best;
  }
  // The point a choice is joined to, as the engine joins them: same id, nearest.
  std::optional<size_t> decisionOf(const std::vector<std::string> &choice) const {
    std::optional<size_t> best;
    float nearest = 1e9f;
    for (auto i : doc.records("DECISION", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 5 || f[2] != choice[2]) continue;
      if (const float d = std::hypot(number(f[3], 0) - number(choice[4], 0), number(f[4], 0) - number(choice[5], 0)); d < nearest) nearest = d, best = i;
    }
    return best;
  }
  int authorDecision(float x, float y) {
    static constexpr const char *words[] = {"", "walk", "run", "wait", "hide", "look", "leave"};
    int thing = std::clamp(listIndex(decisionDoList), 0, 6);
    const auto owner = decisionFor(x, y);
    if (!owner) thing = 0; // nothing to add it to yet, so this is the point itself
    const auto &hows = decisionHows(thing);
    const std::string how = utf8(hows[size_t(owner || !listIndex(decisionDoList) ? std::clamp(listIndex(decisionHowList), 0, int(hows.size()) - 1) : 0)].field);
    auto n = [](float v) { return nativeNumber(v); };
    const auto on = std::to_string(map), z = n(onTerrain() && layer == 0 ? 0.f : layerElevation());
    std::vector<std::string> f;
    if (!thing) {
      // Choices whose point was deleted get this one: it is the likeliest thing the click meant.
      std::string id;
      for (auto i : doc.records("CHOICE", map))
        if (const auto c = NativeDocument::fields(doc.lines[i]); id.empty() && c.size() > 5 && !decisionOf(c)) id = c[2];
      f = {"DECISION", on, id.empty() ? freeSwitch("choice_") : id, n(x), n(y), z};
    } else {
      const auto d = NativeDocument::fields(doc.lines[*owner]);
      const float yaw = std::atan2(y - number(d[4], 0), x - number(d[3], 0));
      f = {"CHOICE", on, d[2], words[thing], n(x), n(y), z, n(std::round(yaw * 1000.f) / 1000.f)};
    }
    if (!how.empty()) f.push_back(how);
    if (!ghosting) doc.ensureFormat2();
    addAuthored(f);
    if (!ghosting && !thing && listIndex(decisionDoList) == 0) {
      SendMessageW(decisionDoList, CB_SETCURSEL, 1, 0);
      fillDecisionHow();
    }
    const auto added = doc.records(f[0], map);
    return added.empty() ? -1 : int(added.back());
  }
  std::wstring decisionPlaced(int made) const {
    if (made < 0 || made >= int(doc.lines.size())) return {};
    const auto f = NativeDocument::fields(doc.lines[size_t(made)]);
    if (f[0] == "DECISION") return L"Somebody will make up their mind here. Now click the places they can go from it.";
    int others = 0;
    for (auto i : doc.records("CHOICE", map)) others += NativeDocument::fields(doc.lines[i])[2] == f[2];
    return others < 2 ? L"One thing to do from here. With only one, it is not much of a decision: click another." : std::to_wstring(others) + L" things to do from here. Keep clicking, or pick A new point to start another.";
  }
  void fillDecisionHow() {
    SendMessageW(decisionHowList, CB_RESETCONTENT, 0, 0);
    for (const auto &h : decisionHows(listIndex(decisionDoList))) SendMessageW(decisionHowList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(h.text));
    SendMessageW(decisionHowList, CB_SETCURSEL, 0, 0);
  }
  void decisionControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE) return;
    if (id == DecisionDoList) {
      static constexpr const wchar_t *help[] = {
          L"A new point: click where they stop to think.", L"They walk to where you click, then carry on.", L"They run there, then carry on.", L"They go there and stand a while.",
          L"They go there, get down and wait for somebody to come past.", L"They stay where they are and look at where you click.", L"They do nothing and carry on. It makes the others less certain."};
      fillDecisionHow();
      message(help[std::clamp(listIndex(decisionDoList), 0, 6)]);
    }
    refreshGhost();
    relayout();
  }
  template <class Row> void decisionRows(Row &&row) {
    row(decisionDoList, L"Click adds");
    row(decisionHowList, listIndex(decisionDoList) ? L"How often" : L"For");
  }
  std::vector<HWND> decisionControls() const { return {decisionDoList, decisionHowList}; }
  template <class Choices> void makeDecisionControls(Choices &&choices) {
    decisionDoList = choices(DecisionDoList, {L"A new point", L"Walk there", L"Run there", L"Wait there", L"Hide there", L"Look that way", L"Carry on"});
    decisionHowList = choices(DecisionHowList, {});
    fillDecisionHow();
  }
  std::optional<creation::Box> decisionBox(const std::vector<std::string> &f) const {
    if (f.size() < 6 || !decisionKind(f[0])) return std::nullopt;
    const size_t at = f[0] == "DECISION" ? 3 : 4;
    const float z = f.size() > at + 2 ? number(f[at + 2], 0) : 0.f;
    return creation::Box{number(f[at], 0), number(f[at + 1], 0), .5f, .5f, z, z + 1.f, 0};
  }
  float decisionRadius(const std::vector<std::string> &f) const {
    for (size_t i = 5; i < f.size(); ++i)
      if (f[i].starts_with("radius=")) return number(f[i].substr(7), 1.5f);
    return 1.5f;
  }
  // The 3D view: a ring on the floor and a post at the point, a flag at each thing to do, and the lines between them.
  void decisionGuides(std::vector<retro::EditorGuide> &out) const {
    const auto put = [&](size_t i, const std::vector<std::string> &f, int kind) {
      auto b = worldBox(f);
      if (!b) return;
      // Picked: all of it lights up, and only the post has handles on it. (A ring with one at every joint is a necklace.)
      const auto draw = [&](float ax, float ay, float az, float bx, float by, float bz, int as) { out.push_back({ax, ay, az, bx, by, bz, as}); };
      const auto line = [&](float ax, float ay, float az, float bx, float by, float bz) { draw(ax, ay, az, bx, by, bz, kind ? 4 : 0); };
      const float z = b->bottom + .05f;
      if (f[0] == "DECISION") {
        const float r = decisionRadius(allFieldsOf(i, f));
        for (int k = 0; k < 24; ++k) line(b->x + std::cos(k * .2618f) * r, b->y + std::sin(k * .2618f) * r, z, b->x + std::cos((k + 1) * .2618f) * r, b->y + std::sin((k + 1) * .2618f) * r, z);
        draw(b->x, b->y, z, b->x, b->y, z + 1.1f, kind);
        for (int k = 0; k < 4; ++k) { // a diamond on the post
          const float a = k * 1.5708f, c = a + 1.5708f;
          line(b->x + std::cos(a) * .2f, b->y, z + 1.3f + std::sin(a) * .2f, b->x + std::cos(c) * .2f, b->y, z + 1.3f + std::sin(c) * .2f);
          line(b->x, b->y + std::cos(a) * .2f, z + 1.3f + std::sin(a) * .2f, b->x, b->y + std::cos(c) * .2f, z + 1.3f + std::sin(c) * .2f);
        }
        return;
      }
      draw(b->x, b->y, z, b->x, b->y, z + .9f, kind);
      line(b->x, b->y, z + .9f, b->x + .35f, b->y, z + .75f);
      line(b->x + .35f, b->y, z + .75f, b->x, b->y, z + .6f);
      if (const auto owner = decisionOf(f))
        if (auto a = worldBox(NativeDocument::fields(doc.lines[*owner]))) line(a->x, a->y, a->bottom + .4f, b->x, b->y, z + .35f);
    };
    for (const char *k : {"DECISION", "CHOICE"})
      for (auto i : doc.records(k, map))
        if (visibleFloorRecord(i)) put(i, NativeDocument::fields(doc.lines[i]), int(i) == record ? 1 : 0);
    for (const auto &line : ghostLines)
      if (const auto f = NativeDocument::fields(line); decisionKind(f[0])) put(size_t(-1), f, 0);
  }
  // Named fields too: radius is one.
  std::vector<std::string> allFieldsOf(size_t i, const std::vector<std::string> &otherwise) const { return i < doc.lines.size() ? NativeDocument::allFields(doc.lines[i]) : otherwise; }
  static constexpr COLORREF DecisionColour = RGB(0x6F, 0xD6, 0xC4);
  void drawDecision(HDC dc, int ox, int oy, float cell, const std::vector<std::string> &f, size_t line, COLORREF colour, bool dashed) const {
    if (f.size() < 6) return;
    const auto at = [&](float px, float py) { return POINT{int(ox + px * cell), int(oy + py * cell)}; };
    auto pen = dashed ? ui::dashedPen(2, colour) : CreatePen(PS_SOLID, 2, colour);
    auto oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    SetBkMode(dc, TRANSPARENT), SetTextColor(dc, colour);
    auto oldFont = SelectObject(dc, smallFont ? smallFont : font);
    if (f[0] == "DECISION") {
      const POINT c = at(number(f[3], 0), number(f[4], 0));
      const int r = std::max(6, int(cell * decisionRadius(allFieldsOf(line, f)))), d = std::max(5, int(cell * .25f));
      auto ring = ui::dashedPen(1, colour);
      SelectObject(dc, ring);
      Ellipse(dc, c.x - r, c.y - r, c.x + r + 1, c.y + r + 1);
      SelectObject(dc, pen), DeleteObject(ring);
      const POINT p[5] = {{c.x, c.y - d}, {c.x + d, c.y}, {c.x, c.y + d}, {c.x - d, c.y}, {c.x, c.y - d}};
      Polyline(dc, p, 5);
    } else {
      const float x = number(f[4], 0), y = number(f[5], 0);
      const POINT c = at(x, y);
      const int h = std::max(8, int(cell * .5f));
      if (const auto owner = decisionOf(f)) {
        const auto d = NativeDocument::fields(doc.lines[*owner]);
        const POINT a = at(number(d[3], 0), number(d[4], 0));
        auto thin = ui::dashedPen(1, colour);
        SelectObject(dc, thin);
        MoveToEx(dc, a.x, a.y, nullptr), LineTo(dc, c.x, c.y);
        SelectObject(dc, pen), DeleteObject(thin);
      }
      const POINT p[4] = {{c.x, c.y}, {c.x, c.y - h}, {c.x + h * 3 / 4, c.y - h * 3 / 4}, {c.x, c.y - h / 2}};
      Polyline(dc, p, 4);
      const std::wstring label = wide(f[3]);
      if (cell > 14) TextOutW(dc, c.x + h * 3 / 4 + 3, c.y - h - 2, label.c_str(), int(label.size()));
    }
    SelectObject(dc, oldFont), SelectObject(dc, oldBrush), SelectObject(dc, oldPen), DeleteObject(pen);
  }
  void drawDecisionMarkers(HDC dc, int ox, int oy, float cell) const {
    for (const char *k : {"CHOICE", "DECISION"})
      for (auto i : doc.records(k, map))
        if (visibleFloorRecord(i)) drawDecision(dc, ox, oy, cell, NativeDocument::fields(doc.lines[i]), i, DecisionColour, false);
  }
  // --multiplayer-test: a point, then all it can offer, each a click and one Ctrl+Z, joined up as the engine joins them.
  template <class Pass, class Require> void verifyDecisions(Pass &&pass, Require &&require) {
    auto chooseRow = [&](HWND list, int id, int row) { SendMessageW(list, CB_SETCURSEL, row, 0); SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(list)); };
    SendMessageW(window, WM_COMMAND, ToolBase + DecisionTool, 0);
    require(tool == DecisionTool && SendMessageW(decisionDoList, CB_GETCOUNT, 0, 0) == 7, "the What next tool's list is not one line for each thing to do");
    record = -1;
    chooseRow(decisionDoList, DecisionDoList, 2);
    remember();
    const int point = authorDecision(12, 12);
    require(point >= 0 && doc.lines[size_t(point)].starts_with("DECISION|0|choice_"), "with nothing to add to, a click did not make the point itself");
    publish(false), selectRecord(point);
    int made = 0;
    for (int k = 1; k < 7; ++k)
      for (int how = 0; how < int(decisionHows(k).size()); ++how) {
        chooseRow(decisionDoList, DecisionDoList, k), chooseRow(decisionHowList, DecisionHowList, how);
        const auto before = doc.text();
        remember();
        const int at = authorDecision(2.f + k * 3.f, 3.f + how * 2.6f);
        const auto f = NativeDocument::fields(doc.lines[size_t(at)]);
        require(f[0] == "CHOICE" && decisionOf(f) == doc.records("DECISION", 0).front() && worldBox(f), "a thing to do is not joined to its point, or cannot be picked: " + doc.lines[size_t(at)]);
        ++made;
        publish(false);
        const auto after = doc.text();
        SendMessageW(window, WM_COMMAND, Undo, 0);
        require(doc.text() == before, "Ctrl+Z did not take a thing to do back");
        SendMessageW(window, WM_COMMAND, Redo, 0);
        require(doc.text() == after, "Ctrl+Y did not bring a thing to do back");
      }
    std::vector<retro::EditorGuide> guides;
    decisionGuides(guides);
    require(int(guides.size()) == 24 + 1 + 8 + made * 4, "the 3D view does not show the point, its flags and the lines between them (" + std::to_string(guides.size()) + ")");
    std::string why;
    require(validateDocument(true, &why), "the engine will not read them as the Builder wrote them: " + why);
    // The point deleted, the next one put down takes its orphans in.
    doc.lines.erase(doc.lines.begin() + std::ptrdiff_t(doc.records("DECISION", 0).front()));
    publish(false);
    record = -1;
    chooseRow(decisionDoList, DecisionDoList, 0);
    const int again = authorDecision(11, 11);
    require(again >= 0 && decisionOf(NativeDocument::fields(doc.lines[doc.records("CHOICE", 0).front()])) == size_t(again), "a new point did not take in the choices the last one left");
    pass("What next: a click puts a point down, each click after it adds one of six things to do, joined by a line in both views; one Ctrl+Z each, and the engine reads the lot (" + std::to_string(made) + " choices)");
  }
