  // ---- Chase: the line something comes along behind whoever is on it (the engine's src/game/ai/enemy/Chase.cpp) ----
  // The first click is where it waits, and puts the thing itself there. Every click after it is the next bend. The first
  // bend also gets the box that starts it all, so two clicks are already a chase and nobody has had to name anything.
  HWND chaseDoList = nullptr, chaseHowList = nullptr;
  static bool chaseKind(const std::string &k) { return k == "CHASE_POINT"; }
  struct ChasePace { const wchar_t *text; const char *slow, *fast; };
  static const std::vector<ChasePace> &chasePaces() {
    static const std::vector<ChasePace> all{{L"Keeps up with you", "1.4", "3.4"}, {L"Slow: you can rest", "1.1", "2.4"}, {L"Fast: do not stop", "1.6", "4.5"}};
    return all;
  }
  // The points of one chase in the order they are walked: the order they are written.
  std::vector<size_t> chasePoints(const std::string &name) const {
    std::vector<size_t> out;
    for (auto i : doc.records("CHASE_POINT", map))
      if (const auto f = NativeDocument::fields(doc.lines[i]); f.size() > 5 && f[2] == name) out.push_back(i);
    return out;
  }
  std::optional<size_t> chaseNamed(const std::string &name) const {
    for (auto i : doc.records("CHASE", map))
      if (const auto f = NativeDocument::fields(doc.lines[i]); f.size() > 4 && f[2] == name) return i;
    return std::nullopt;
  }
  // The chase the next click goes on with: the picked bend's, else the last one on this map.
  std::string chaseFor() const {
    if (record >= 0 && record < int(doc.lines.size()))
      if (const auto f = NativeDocument::fields(doc.lines[size_t(record)]); f.size() > 4 && (f[0] == "CHASE" || chaseKind(f[0])) && f[1] == std::to_string(map)) return f[2];
    const auto all = doc.records("CHASE", map);
    return all.empty() ? std::string() : NativeDocument::fields(doc.lines[all.back()])[2];
  }
  int authorChase(float x, float y) {
    auto n = [](float v) { return nativeNumber(v); };
    const auto on = std::to_string(map);
    const float floor = onTerrain() && layer == 0 ? 0.f : layerElevation();
    std::string name = listIndex(chaseDoList) == 0 ? std::string() : chaseFor();
    if (!ghosting) doc.ensureFormat2();
    if (name.empty()) {
      name = freeSwitch("chase_");
      const auto &pace = chasePaces()[size_t(std::clamp(listIndex(chaseHowList), 0, int(chasePaces().size()) - 1))];
      addAuthored({"CREATURE", on, "9", n(x), n(y), n(floor), "", "400", name + "_on", "name=" + name + "_it"});
      addAuthored({"CHASE", on, name, name + "_it", name + "_on", std::string("slow=") + pace.slow, std::string("fast=") + pace.fast});
    } else if (chasePoints(name).size() == 1)
      if (const auto at = chaseNamed(name)) {
        const auto start = NativeDocument::fields(doc.lines[*at])[4];
        const std::string rule = name + "_begins";
        if (std::none_of(doc.lines.begin(), doc.lines.end(), [&](const std::string &l) { return l.starts_with("SCRIPT_EVENT|") && l.find(rule) != std::string::npos; })) {
          addAuthored({"SCRIPT_EVENT", on, rule, n(x - 1.f), n(y - 1.f), n(x + 1.f), n(y + 1.f), n(floor - .5f), n(floor + 2.5f), "", "1", "0", "editorlabel=The chase starts here"});
          addAuthored({"SCRIPT_ACTION", on, rule, "STATE", start, "1"});
        }
      }
    addAuthored({"CHASE_POINT", on, name, n(x), n(y), n(floor)});
    if (!ghosting && listIndex(chaseDoList) == 0) SendMessageW(chaseDoList, CB_SETCURSEL, 1, 0);
    const auto added = doc.records("CHASE_POINT", map);
    return added.empty() ? -1 : int(added.back());
  }
  std::wstring chasePlaced(int made) const {
    if (made < 0 || made >= int(doc.lines.size())) return {};
    const auto points = chasePoints(NativeDocument::fields(doc.lines[size_t(made)])[2]);
    if (points.size() < 2) return L"It waits here. Now click the first bend, where somebody will be when it starts.";
    if (points.size() == 2) return L"It sets off when somebody gets this far. Keep clicking the bends, all the way to where they get out.";
    float along = 0;
    for (size_t k = 1; k < points.size(); ++k) {
      const auto a = NativeDocument::fields(doc.lines[points[k - 1]]), b = NativeDocument::fields(doc.lines[points[k]]);
      along += std::hypot(number(a[3], 0) - number(b[3], 0), number(a[4], 0) - number(b[4], 0), number(a[5], 0) - number(b[5], 0));
    }
    return std::to_wstring(int(along + .5f)) + L" m, about " + std::to_wstring(int(along / 1.65f + .5f)) + L" seconds on hands and knees. Keep clicking, or pick A new chase.";
  }
  void chaseControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE) return;
    if (id == ChaseDoList) message(listIndex(chaseDoList) ? L"The next bend: click where the way turns." : L"A new chase: click where it waits.");
    refreshGhost();
    relayout();
  }
  template <class Row> void chaseRows(Row &&row) {
    row(chaseDoList, L"Click adds");
    if (listIndex(chaseDoList) == 0) row(chaseHowList, L"It");
  }
  std::vector<HWND> chaseControls() const { return {chaseDoList, chaseHowList}; }
  template <class Choices> void makeChaseControls(Choices &&choices) {
    chaseDoList = choices(ChaseDoList, {L"A new chase", L"The next bend"});
    chaseHowList = choices(ChaseHowList, {});
    for (const auto &p : chasePaces()) SendMessageW(chaseHowList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.text));
    SendMessageW(chaseHowList, CB_SETCURSEL, 0, 0);
  }
  std::optional<creation::Box> chaseBox(const std::vector<std::string> &f) const {
    if (f.size() < 6 || !chaseKind(f[0])) return std::nullopt;
    const float z = number(f[5], 0);
    return creation::Box{number(f[3], 0), number(f[4], 0), .5f, .5f, z, z + 1.f, 0};
  }
  // Every line on this map as places, with the ghost's bend on the end of the one it would join.
  template <class Each> void eachChase(Each &&each) const {
    std::map<std::string, std::vector<std::pair<std::vector<std::string>, int>>> lines;
    for (auto i : doc.records("CHASE_POINT", map))
      if (const auto f = NativeDocument::fields(doc.lines[i]); f.size() > 5) lines[f[2]].push_back({f, int(i)});
    for (const auto &line : ghostLines)
      if (const auto f = NativeDocument::fields(line); f.size() > 5 && chaseKind(f[0])) lines[f[2]].push_back({f, -1});
    for (const auto &[name, points] : lines) each(points);
  }
  // The 3D view: a line at crawling height with an arrow on every stretch, and a post at each bend.
  void chaseGuides(std::vector<retro::EditorGuide> &out) const {
    eachChase([&](const auto &points) {
      bool lit = false;
      for (const auto &p : points) lit |= p.second >= 0 && p.second == record;
      for (size_t k = 0; k < points.size(); ++k) {
        const auto b = worldBox(points[k].first);
        if (!b) continue;
        out.push_back({b->x, b->y, b->bottom + .05f, b->x, b->y, b->bottom + .7f, points[k].second >= 0 && points[k].second == record ? 1 : 0});
        if (!k) continue;
        const auto a = worldBox(points[k - 1].first);
        if (!a) continue;
        const float az = a->bottom + .5f, bz = b->bottom + .5f, dx = b->x - a->x, dy = b->y - a->y, l = std::max(.01f, std::hypot(dx, dy));
        const float mx = (a->x + b->x) * .5f, my = (a->y + b->y) * .5f, mz = (az + bz) * .5f, ux = dx / l * .25f, uy = dy / l * .25f;
        const int as = lit ? 4 : 0;
        out.push_back({a->x, a->y, az, b->x, b->y, bz, as});
        out.push_back({mx, my, mz, mx - ux - uy * .6f, my - uy + ux * .6f, mz, as});
        out.push_back({mx, my, mz, mx - ux + uy * .6f, my - uy - ux * .6f, mz, as});
      }
    });
  }
  static constexpr COLORREF ChaseColour = RGB(0xE0, 0x5A, 0x4A);
  void drawChases(HDC dc, int ox, int oy, float cell) const {
    const auto at = [&](const std::vector<std::string> &f) { return POINT{int(ox + number(f[3], 0) * cell), int(oy + number(f[4], 0) * cell)}; };
    auto pen = CreatePen(PS_SOLID, 2, ChaseColour), dashed = ui::dashedPen(2, ChaseColour);
    auto oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    eachChase([&](const auto &points) {
      for (size_t k = 0; k < points.size(); ++k) {
        const POINT b = at(points[k].first);
        SelectObject(dc, points[k].second < 0 ? dashed : pen);
        const int r = std::max(3, int(cell * (k ? .14f : .3f)));
        Ellipse(dc, b.x - r, b.y - r, b.x + r + 1, b.y + r + 1);
        if (!k) continue;
        const POINT a = at(points[k - 1].first);
        MoveToEx(dc, a.x, a.y, nullptr), LineTo(dc, b.x, b.y);
        const float dx = float(b.x - a.x), dy = float(b.y - a.y), l = std::hypot(dx, dy);
        if (l < 14) continue;
        const float ux = dx / l * 8, uy = dy / l * 8, mx = (a.x + b.x) * .5f, my = (a.y + b.y) * .5f;
        MoveToEx(dc, int(mx - ux - uy * .6f), int(my - uy + ux * .6f), nullptr), LineTo(dc, int(mx), int(my)), LineTo(dc, int(mx - ux + uy * .6f), int(my - uy - ux * .6f));
      }
    });
    SelectObject(dc, oldBrush), SelectObject(dc, oldPen), DeleteObject(pen), DeleteObject(dashed);
  }
  // --multiplayer-test: three clicks are a chase the engine takes, each one Ctrl+Z.
  template <class Pass, class Require> void verifyChases(Pass &&pass, Require &&require) {
    SendMessageW(window, WM_COMMAND, ToolBase + ChaseTool, 0);
    require(tool == ChaseTool && SendMessageW(chaseDoList, CB_GETCOUNT, 0, 0) == 2, "the Chase tool did not come up with its list");
    SendMessageW(chaseDoList, CB_SETCURSEL, 0, 0);
    selectRecord(-1);
    const float where[][2] = {{4, 4}, {9, 4}, {9, 10}, {15, 10}};
    int made = -1;
    for (const auto &p : where) {
      const auto before = doc.text();
      remember();
      made = authorChase(p[0], p[1]);
      require(made >= 0 && worldBox(NativeDocument::fields(doc.lines[size_t(made)])), "a bend cannot be picked");
      publish(false);
      const auto after = doc.text();
      SendMessageW(window, WM_COMMAND, Undo, 0);
      require(doc.text() == before, "Ctrl+Z did not take a bend back");
      SendMessageW(window, WM_COMMAND, Redo, 0);
      require(doc.text() == after, "Ctrl+Y did not bring a bend back");
    }
    const auto all = doc.records("CHASE", map);
    const auto name = NativeDocument::fields(doc.lines[all.back()])[2];
    require(all.size() == 1 && chasePoints(name).size() == 4, "four clicks are not one chase of four bends");
    require(doc.text().find("SCRIPT_ACTION|" + std::to_string(map) + "|" + name + "_begins|STATE|" + name + "_on|1") != std::string::npos, "nothing starts it");
    std::vector<retro::EditorGuide> guides;
    chaseGuides(guides);
    require(guides.size() == 4 + 3 * 3, "the 3D view does not show the bends and the line between them (" + std::to_string(guides.size()) + ")");
    std::string why;
    require(validateDocument(true, &why), "the engine will not read a chase as the Builder wrote it: " + why);
    pass("Chase: the first click puts it where it waits, the second starts it, the rest are the way; one line with arrows in both views, one Ctrl+Z each, and the engine reads it");
  }
