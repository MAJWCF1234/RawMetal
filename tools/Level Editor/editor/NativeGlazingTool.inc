  // ---- Glass and window walls (GLAZING, BREAKABLE glass; the engine's src/world/Openings.cpp) ----
  // Both tools read the wall under a drag: a run of # tiles, a wall box (STRUCT), or an opening
  // (open tiles between two walls). The Window wall tool writes one GLAZING record there: the
  // engine cuts the wall from sill to head, builds it back above and below, and stands a framed
  // grid of breakable panes in the middle of the wall; deleting the record gives the wall back.
  // The Glass tool writes a single window into a solid wall the same way (one bay), and a thin
  // pane, centred, into an opening or across open floor, with the wall closed over it.
  HWND glazingBaysList = nullptr, glazingRowsList = nullptr, glazingHeightList = nullptr, glazingLookList = nullptr,
       glazingPaneList = nullptr, glazingDoorList = nullptr, glazingColourList = nullptr;
  struct WallRun {
    bool alongX = true;
    float a0 = 0, a1 = 0;     // the run along the wall
    float c0 = 0, c1 = 0;     // across: the wall's thickness (or the pane's line, free-standing)
    enum Kind { Free, Tiles, Box, Opening } kind = Free;
  };
  // What the drag from (ax, ay) to (bx, by) lies along. The drag's longer direction is the wall's.
  WallRun wallRunAt(float ax, float ay, float bx, float by) const {
    WallRun w;
    w.alongX = std::abs(bx - ax) >= std::abs(by - ay);
    float lo = w.alongX ? std::min(ax, bx) : std::min(ay, by), hi = w.alongX ? std::max(ax, bx) : std::max(ay, by);
    if (hi - lo < .6f) {
      float mid = (lo + hi) * .5f;
      lo = mid - .5f, hi = mid + .5f;
    }
    lo = std::clamp(lo, 0.f, 23.f), hi = std::clamp(hi, lo + .6f, 24.f);
    const float across = w.alongX ? (ay + by) * .5f : (ax + bx) * .5f;
    auto tile = [&](int along, int line) { return w.alongX ? doc.tile(map, layer, along, line) : doc.tile(map, layer, line, along); };
    auto wallCells = [&](int line) {
      int n = 0;
      if (line < 0 || line > 23)
        return 0;
      for (int a = int(std::floor(lo + .01f)); a <= int(std::floor(hi - .01f)); ++a)
        n += tile(a, line) == '#';
      return n;
    };
    // # tiles under the drag, or in the row beside it (a drag along a wall's face).
    int line = std::clamp(int(std::floor(across)), 0, 23), best = -1, bestCells = 0;
    for (int l : {line, line - 1, line + 1}) {
      int n = wallCells(l);
      if (n > bestCells)
        best = l, bestCells = n;
      if (l == line && n > 0)
        break;
    }
    if (best >= 0 && bestCells * 2 >= int(std::ceil(hi - lo - .02f))) {
      w.kind = WallRun::Tiles, w.c0 = float(best), w.c1 = float(best + 1);
      // Whole tiles along, unless the drag was shorter than one.
      w.a0 = std::floor(lo + .01f), w.a1 = std::max(w.a0 + 1, std::ceil(hi - .01f));
      return w;
    }
    // A wall box the drag runs along: tall, thin across, long along.
    for (auto i : doc.records("STRUCT", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 10 || f[8] == "1")
        continue;
      float x1 = number(f[2], 0), y1 = number(f[3], 0), x2 = number(f[4], 0), y2 = number(f[5], 0), bottom = number(f[6], 0), top = number(f[7], 0);
      int material = int(number(f[9], 0));
      if (top - bottom < 1.5f || material == 17 || material == 52 || material == 30 || bottom > layerElevation() + .3f)
        continue;
      float s0 = w.alongX ? x1 : y1, s1 = w.alongX ? x2 : y2, t0 = w.alongX ? y1 : x1, t1 = w.alongX ? y2 : x2;
      if (t1 - t0 > 1.05f || s1 - s0 < t1 - t0 || across < t0 - .35f || across > t1 + .35f || s1 < lo + .3f || s0 > hi - .3f)
        continue;
      w.kind = WallRun::Box, w.c0 = t0, w.c1 = t1, w.a0 = std::max(lo, s0), w.a1 = std::min(hi, s1);
      return w;
    }
    // An opening: open tiles between two walls, along the line the drag crosses.
    if (tile(int(std::floor((lo + hi) * .5f)), line) != '#') {
      int mid = int(std::floor((lo + hi) * .5f)), left = mid, right = mid;
      while (left > 0 && tile(left - 1, line) != '#' && mid - left < 8)
        --left;
      while (right < 23 && tile(right + 1, line) != '#' && right - mid < 8)
        ++right;
      bool walled = left > 0 && right < 23 && tile(left - 1, line) == '#' && tile(right + 1, line) == '#';
      // The wall continues beyond both ends: it is a gap in a wall, not a room.
      if (walled && right - left + 1 <= 8) {
        w.kind = WallRun::Opening, w.c0 = float(line), w.c1 = float(line + 1), w.a0 = float(left), w.a1 = float(right + 1);
        return w;
      }
    }
    // Free-standing: a thin line where the drag went.
    w.a0 = lo, w.a1 = hi, w.c0 = across - .1f, w.c1 = across + .1f;
    return w;
  }
  // The kinds a pane can be, in the order of the Panes list; the list's last row is a mix of them.
  struct PaneKind {
    char letter;
    const char *word; // what a BREAKABLE's glaze= calls it; empty where only a window wall has it
    const wchar_t *name, *said;
  };
  static const std::vector<PaneKind> &paneKinds() {
    static const std::vector<PaneKind> all{{'c', "clear", L"Clear", L"clear"}, {'d', "dirty", L"Dirty", L"dirty"}, {'t', "tinted", L"Tinted", L"tinted"}, {'f', "frosted", L"Frosted", L"frosted"},
                                           {'b', "block", L"Glass block", L"glass block"}, {'l', "diamond", L"Leaded diamonds", L"leaded diamonds"}, {'o', "roundel", L"Leaded roundels", L"leaded roundels"},
                                           {'h', "honeycomb", L"Leaded honeycomb", L"leaded honeycomb"}, {'s', "stained", L"Church window", L"a church window"},
                                           {'w', "wired", L"Wired (holds)", L"wired"}, {'m', "", L"Chain-link mesh", L"chain-link mesh"}, {'x', "", L"Pre-cracked", L"pre-cracked"}, {'e', "", L"Empty frame", L"empty"}};
    return all;
  }
  static int paneMix() { return int(paneKinds().size()); }
  static int paneKindOf(char letter) {
    for (int i = 0; i < paneMix(); ++i)
      if (paneKinds()[size_t(i)].letter == letter)
        return i;
    return 0;
  }
  int panePick() const { return std::clamp(listIndex(glazingPaneList), 0, paneMix()); }
  static const std::vector<std::pair<std::string, std::wstring>> &glassColours() {
    static const std::vector<std::pair<std::string, std::wstring>> all{{"c03020", L"Red"}, {"d88a20", L"Amber"}, {"3c8f4a", L"Green"}, {"2f6fb5", L"Blue"}, {"7a4fa0", L"Violet"}, {"6a5236", L"Bottle brown"}, {"202428", L"Smoked"},
      // The ones with a job: what stops the ultraviolet, what stops the arc, what the tanks are behind, what says keep out.
      {"e6c22a", L"Laboratory yellow"}, {"1c4a2c", L"Welding green"}, {"3fa39a", L"Tank teal"}, {"e06a1c", L"Hazard orange"}};
    return all;
  }
  // The colour picked in Colour, or nothing for the glass's own.
  std::string glassColourPick() const {
    const int k = std::clamp(listIndex(glazingColourList), 0, int(glassColours().size()));
    return k ? glassColours()[size_t(k) - 1].first : std::string();
  }
  // The Glass tool's pane takes the same two lists.
  std::vector<std::pair<std::string, std::string>> glassPaneNamed() const {
    std::vector<std::pair<std::string, std::string>> out;
    if (const int k = panePick(); k && k < paneMix() && *paneKinds()[size_t(k)].word)
      out.push_back({"glaze", paneKinds()[size_t(k)].word});
    else if (k < paneMix() && paneKinds()[size_t(k)].letter == 'x')
      out.push_back({"cracked", "3"});
    if (const auto c = glassColourPick(); !c.empty())
      out.push_back({"glass", c});
    return out;
  }
  // The tool's choices as GLAZING named fields; `window` is the Glass tool's one-bay window.
  void glazingFields(std::vector<std::string> &f, const WallRun &w, float floorZ, float top, bool window) {
    const float length = w.a1 - w.a0, height = top - floorZ;
    // Heights: storefront, window, floor to ceiling, clerestory.
    static constexpr float sills[] = {.45f, .9f, 0.f, 1.8f}, heads[] = {2.6f, 2.1f, 99.f, 2.7f};
    int heightPick = window ? 1 : std::clamp(listIndex(glazingHeightList), 0, 3);
    float sill = sills[heightPick], head = std::min(heads[heightPick], height - .1f);
    if (head < sill + .4f)
      sill = std::max(0.f, head - .8f);
    std::vector<std::pair<std::string, std::string>> named;
    auto put = [&](const char *k, const std::string &v) { named.push_back({k, v}); };
    int bays = window ? std::max(1, int(std::lround(length / 1.6f))) : listIndex(glazingBaysList) <= 0 ? 0 : listIndex(glazingBaysList);
    if (bays > 0)
      put("cols", std::to_string(bays));
    if (!window) {
      int rows = std::clamp(listIndex(glazingRowsList), 0, 2) + 1;
      if (rows > 1)
        put("rows", std::to_string(rows));
    }
    put("sill", shortNumber(sill)), put("head", shortNumber(head));
    const int panes = panePick();
    if (panes == paneMix() && !window)
      put("panes", "cdcmcddmcxcd"), put("pane", "c"); // a mix, as a long-shut shopfront has
    else if (panes && panes < paneMix())
      put("pane", std::string(1, paneKinds()[size_t(panes)].letter));
    if (const auto c = glassColourPick(); !c.empty())
      put("glass", c);
    if (!window) {
      static constexpr const char *looks[] = {"aluminium", "metal", "steel", "wood"};
      int look = std::clamp(listIndex(glazingLookList), 0, 3);
      if (look)
        put("look", looks[look]);
      int doorPick = std::clamp(listIndex(glazingDoorList), 0, 3);
      if (doorPick) {
        int count = bays > 0 ? bays : std::max(1, int(std::lround(length / 1.2f)));
        int door = doorPick == 1 ? count / 2 : doorPick == 2 ? 0 : count - 1;
        if (count >= 2 || doorPick)
          put("door", std::to_string(door));
        if (head < 2.3f)
          put("head", shortNumber(std::min(height - .1f, 2.6f))), named.erase(std::find_if(named.begin(), named.end(), [](auto &n) { return n.first == "head"; }));
      }
    }
    if (w.kind == WallRun::Opening || w.kind == WallRun::Free)
      put("cut", "0");
    doc.ensureFormat2();
    for (auto &[k, v] : named)
      f.push_back(k + "=" + v);
  }
  // A GLAZING record's positional fields: the wall box, its floor and the wall's top.
  void glazingBox(std::vector<std::string> &f, const WallRun &w, float floorZ, float top) {
    f.resize(std::max<size_t>(f.size(), 8));
    f[2] = shortNumber(w.alongX ? w.a0 : w.c0), f[3] = shortNumber(w.alongX ? w.c0 : w.a0);
    f[4] = shortNumber(w.alongX ? w.a1 : w.c1), f[5] = shortNumber(w.alongX ? w.c1 : w.a1);
    f[6] = shortNumber(floorZ), f[7] = shortNumber(top);
    f.resize(8);
  }
  // Set while the Glass tool writes its one-bay window through authorKind("GLAZING").
  bool glassWindow = false;
  // The Glass tool: a window cut into a solid wall (a one-bay GLAZING), or a thin pane in an opening
  // or across the floor, the wall closed over it. Returns true when it wrote a GLAZING instead.
  bool glassIntoWall(float ax, float ay, float bx, float by) const {
    auto w = wallRunAt(ax, ay, bx, by);
    return w.kind == WallRun::Tiles || w.kind == WallRun::Box;
  }
  void glassPaneFields(std::vector<std::string> &f, float ax, float ay, float bx, float by, float floorZ) {
    auto w = wallRunAt(ax, ay, bx, by);
    const float ceiling = creationCeiling();
    // A pane is 24 mm of glass in the middle of the wall's line: floor to 2.4 m in an opening (the wall
    // is closed over it), a 2.2 m screen standing on open floor.
    const float mid = (w.c0 + w.c1) * .5f, head = std::min(ceiling - floorZ, w.kind == WallRun::Opening ? 2.4f : 2.2f);
    f[2] = shortNumber(w.alongX ? w.a0 : mid - .012f), f[3] = shortNumber(w.alongX ? mid - .012f : w.a0);
    f[4] = shortNumber(w.alongX ? w.a1 : mid + .012f), f[5] = shortNumber(w.alongX ? mid + .012f : w.a1);
    f[6] = shortNumber(floorZ), f[7] = shortNumber(floorZ + head);
    glassHeader = {};
    if (w.kind == WallRun::Opening && ceiling - (floorZ + head) > .05f)
      glassHeader = {"STRUCT", std::to_string(map), shortNumber(w.alongX ? w.a0 : w.c0), shortNumber(w.alongX ? w.c0 : w.a0),
                     shortNumber(w.alongX ? w.a1 : w.c1), shortNumber(w.alongX ? w.c1 : w.a1), shortNumber(floorZ + head), shortNumber(ceiling), "0", "3"};
  }
  std::vector<std::string> glassHeader;
  void glazingControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE)
      return;
    if (id == GlazingHeightList) {
      const wchar_t *how[] = {L"Storefront: glass from 0.45 m to 2.6 m.", L"Window: glass from 0.9 m to 2.1 m.",
                              L"Floor to ceiling: glass from the floor to just under the top.", L"Clerestory: a strip of glass from 1.8 m to 2.7 m."};
      message(lineFor(how, listIndex(glazingHeightList)));
    } else if (id == GlazingPaneList)
      message(L"Every pane breaks on its own. Mesh is chain-link: it stops you, not light or rounds. Wired glass holds together.");
    else if (id == GlazingColourList)
      message(L"Colour goes in new glass, and in any bay you click. In a church window it is the colour it has most of.");
    else if (id == GlazingDoorList)
      message(L"A doorway bay is open to the floor, with a pane over it.");
    relayout();
  }
  // The tool boxes on the right, under the tool's name.
  template <class Row> void glazingRows(Row &&row) {
    row(glazingHeightList, L"Glass");
    row(glazingBaysList, L"Bays");
    row(glazingRowsList, L"Rows");
    row(glazingPaneList, L"Panes");
    row(glazingColourList, L"Colour");
    row(glazingLookList, L"Frame");
    row(glazingDoorList, L"Doorway");
  }
  template <class Row> void glassRows(Row &&row) {
    row(glazingPaneList, L"Kind");
    row(glazingColourList, L"Colour");
  }
  std::vector<HWND> glazingControls() const {
    return {glazingBaysList, glazingRowsList, glazingHeightList, glazingLookList, glazingPaneList, glazingDoorList, glazingColourList};
  }
  template <class Choices> void makeGlazingControls(Choices &&choices) {
    glazingHeightList = choices(GlazingHeightList, {L"Storefront (0.45 - 2.6 m)", L"Window (0.9 - 2.1 m)", L"Floor to ceiling", L"Clerestory (1.8 - 2.7 m)"}, 0);
    glazingBaysList = choices(GlazingBaysList, {L"Auto (a bay every 1.2 m)", L"1", L"2", L"3", L"4", L"5", L"6", L"7", L"8"}, 0);
    glazingRowsList = choices(GlazingRowsList, {L"1 row", L"2 rows", L"3 rows"}, 0);
    glazingPaneList = choices(GlazingPaneList, {});
    for (const auto &k : paneKinds())
      SendMessageW(glazingPaneList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(k.name));
    SendMessageW(glazingPaneList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Mixed: clear, dirty, mesh, cracked"));
    SendMessageW(glazingPaneList, CB_SETCURSEL, 0, 0);
    glazingColourList = choices(GlazingColourList, {L"Its own"});
    for (const auto &c : glassColours())
      SendMessageW(glazingColourList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.second.c_str()));
    SendMessageW(glazingColourList, CB_SETCURSEL, 0, 0);
    glazingLookList = choices(GlazingLookList, {L"Aluminium", L"Painted metal", L"Steel", L"Wood"}, 0);
    glazingDoorList = choices(GlazingDoorList, {L"No doorway", L"Doorway in the middle", L"Doorway at the start", L"Doorway at the end"}, 0);
  }
  // ---- One pane at a time: a click on a bay of a storefront ----
  // The panes of a GLAZING are numbered as the engine frames them (Openings.cpp applyGlazing): bay by
  // bay along the wall, bottom to top in each, and a doorway bay has one pane (its transom) or none.
  struct GlazingBays {
    bool alongX = true;
    float a0 = 0, length = 1;
    int bays = 1, rows = 1, door = -1;
    bool transom = false;
    std::string panes;
    char pane = 'c';
    std::vector<std::string> glasses; // glasses=, a colour a pane
    // The pane numbers in bay `bay`, bottom to top.
    std::vector<int> panesIn(int bay) const {
      std::vector<int> out;
      for (int i = 0, index = 0; i < bays; ++i) {
        const int count = i == door ? (transom ? 1 : 0) : rows;
        for (int r = 0; r < count; ++r, ++index)
          if (i == bay)
            out.push_back(index);
      }
      return out;
    }
  };
  static GlazingBays glazingBays(const std::string &line) {
    auto f = NativeDocument::fields(line);
    GlazingBays g;
    float x1 = number(f.size() > 2 ? f[2] : "", 0), y1 = number(f.size() > 3 ? f[3] : "", 0), x2 = number(f.size() > 4 ? f[4] : "", 1),
          y2 = number(f.size() > 5 ? f[5] : "", 1);
    float spacing = 1.2f, head = 2.6f, doorHead = 2.1f;
    int cols = 0;
    for (auto &[k, v] : NativeDocument::named(line)) {
      if (k == "cols") cols = int(number(v, 0));
      else if (k == "spacing") spacing = number(v, 1.2f);
      else if (k == "rows") g.rows = std::max(1, int(number(v, 1)));
      else if (k == "door") g.door = int(number(v, -1));
      else if (k == "head") head = number(v, 2.6f);
      else if (k == "door_head") doorHead = number(v, 2.1f);
      else if (k == "pane" && !v.empty()) g.pane = v[0];
      else if (k == "panes") g.panes = v;
      else if (k == "glasses") {
        std::istringstream in(v);
        for (std::string one; std::getline(in, one, ',');)
          g.glasses.push_back(one);
      }
    }
    g.alongX = x2 - x1 >= y2 - y1;
    g.a0 = g.alongX ? x1 : y1, g.length = std::max(.01f, g.alongX ? x2 - x1 : y2 - y1);
    g.bays = cols > 0 ? cols : std::max(1, int(std::lround(g.length / std::max(.3f, spacing))));
    if (g.door >= g.bays)
      g.door = -1;
    g.transom = g.door >= 0 && head - doorHead > .3f;
    return g;
  }
  // A click on a storefront with the Window wall tool: the bay under it takes the pane kind picked in
  // Panes (every pane in it, or with Shift only the bottom one), written into its panes= letters. One undo.
  bool paintGlazingBay(float x, float y, bool bottomOnly) {
    for (auto i : doc.records("GLAZING", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 8)
        continue;
      float x1 = number(f[2], 0), y1 = number(f[3], 0), x2 = number(f[4], 0), y2 = number(f[5], 0);
      if (x < x1 - .3f || x > x2 + .3f || y < y1 - .3f || y > y2 + .3f)
        continue;
      auto g = glazingBays(doc.lines[i]);
      const float along = g.alongX ? x : y;
      const int bay = std::clamp(int(std::floor((along - g.a0) / g.length * float(g.bays))), 0, g.bays - 1);
      auto targets = g.panesIn(bay);
      if (targets.empty()) {
        message(L"That bay is an open doorway: it has no pane.");
        return true;
      }
      if (bottomOnly)
        targets.resize(1);
      const int pick = panePick();
      const char letter = pick == paneMix() ? "cdmx"[size_t(bay) % 4] : paneKinds()[size_t(pick)].letter;
      std::string panes = g.panes;
      const int needed = targets.back() + 1;
      while (int(panes.size()) < needed)
        panes += g.pane;
      for (int t : targets)
        panes[size_t(t)] = letter;
      auto named = NativeDocument::named(doc.lines[i]);
      bool had = false;
      for (auto &[k, v] : named)
        if (k == "panes")
          v = panes, had = true;
      if (!had)
        named.push_back({"panes", panes});
      // The colour goes in with the glass; a bay done over in "Its own" loses the one it had.
      const auto dye = glassColourPick();
      if (!dye.empty() || !g.glasses.empty()) {
        while (int(g.glasses.size()) < needed)
          g.glasses.push_back("-");
        for (int t : targets)
          g.glasses[size_t(t)] = dye.empty() ? "-" : dye;
        std::string all;
        for (const auto &one : g.glasses)
          all += (all.empty() ? "" : ",") + one;
        named.erase(std::remove_if(named.begin(), named.end(), [](const auto &n) { return n.first == "glasses"; }), named.end());
        if (all.find_first_not_of("-,") != std::string::npos)
          named.push_back({"glasses", all});
      }
      remember();
      doc.ensureFormat2();
      // ensureFormat2 may have put FORMAT|2 in above the record: find it again.
      size_t at = i;
      if (NativeDocument::fields(doc.lines[at]) != f)
        for (auto j : doc.records("GLAZING", map))
          if (NativeDocument::fields(doc.lines[j]) == f)
            at = j;
      record = int(doc.replaceNamed(at, f, named));
      publish();
      selectRecord(record);
      const wchar_t *kind = paneKinds()[size_t(paneKindOf(letter))].said;
      message(std::wstring(L"Bay ") + std::to_wstring(bay + 1) + (targets.size() == 1 ? L": its pane is " : L": its panes are ") + kind + L" now.");
      return true;
    }
    return false;
  }
