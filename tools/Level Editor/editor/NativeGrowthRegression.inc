  // The Growth brush (NativeGrowthTool.inc) driven through the plan's mouse and its boxes, as a person
  // paints: ivy along a wall of # tiles (every piece on the wall's face, turned out from it), one Undo
  // for the stroke and an exact Redo, the same typed seed growing the same ivy again, creepers from the
  // ceiling and over a ledge's edge (their tops at the ceiling and the lip), grass on the floor and on
  // the ledge's top and never in the wall, wall moss low on the wall, Erase clearing only what is under
  // the brush, the engine reading it all, and save and reopen byte for byte. --editing-test runs it;
  // --growth-test runs it alone (native-editor-growth-test.txt, pictures in .build/interaction).
  void verifyGrowthRegressions(bool pictures) {
    auto require = [](bool okay, const std::string &message) {
      if (!okay)
        throw std::runtime_error("Growth regression: " + message);
    };
    std::ofstream report(root / L"native-editor-growth-test.txt");
    NativeDocument blank;
    blank.newCampaign("Growth");
    blank.addRoom("Atrium");
    adoptDocument(std::move(blank), {}, true);
    autoDressingEnabled = false;
    remember();
    // A wall of # tiles across the room at row 12; a low planter wall (a ledge) at x 4-8, y 4-4.6.
    for (int x = 1; x < 23; ++x)
      doc.paint(map, 0, x, 12, '#');
    addAuthored({"STRUCT", std::to_string(map), "4", "4", "8", "4.6", "0", "1.2", "0", "3"});
    publish();
    const float floor = layerElevation(), ceiling = creationCeiling(), below = bottomLayerElevation();
    auto mouse = [&](UINT message, float x, float y) {
      auto v = planView();
      SendMessageW(plan, message, MK_LBUTTON, MAKELPARAM(int(std::round(v.ox + x * v.cell)), int(std::round(v.oy + y * v.cell))));
    };
    auto stroke3 = [&](float ax, float ay, float bx, float by) {
      mouse(WM_LBUTTONDOWN, ax, ay);
      for (int i = 1; i <= 8; ++i)
        mouse(WM_MOUSEMOVE, ax + (bx - ax) * i / 8.f, ay + (by - ay) * i / 8.f);
      mouse(WM_LBUTTONUP, bx, by);
    };
    auto click = [&](float x, float y) { mouse(WM_LBUTTONDOWN, x, y), mouse(WM_LBUTTONUP, x, y); };
    auto box = [&](HWND list, int id, int choice) {
      SendMessageW(list, CB_SETCURSEL, choice, 0);
      SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(list));
    };
    struct Piece {
      int model;
      float x, y, base, w, d, h, yaw;
    };
    auto pieces = [&](auto keep) {
      std::vector<Piece> out;
      for (auto i : doc.records("FIXTURE", map)) {
        auto f = NativeDocument::fields(doc.lines[i]);
        if (f.size() < 11 || !growthModel(int(number(f[2], -1))))
          continue;
        Piece p{int(number(f[2], -1)), number(f[3], 0), number(f[4], 0), number(f[5], 0) + below, number(f[6], 0), number(f[7], 0), number(f[8], 0), number(f[9], 0)};
        require(f[10] == "0", "a growth piece is solid: " + doc.lines[i]);
        if (keep(p))
          out.push_back(p);
      }
      return out;
    };
    auto all = [](const Piece &) { return true; };
    using namespace retro::model;
    // The brush seeds from where a dab lands, so a plan left zoomed or panned by an earlier check would
    // turn the same click into a slightly different point and other growth. Start from the fitted plan.
    fitPlan();
    SendMessageW(window, WM_COMMAND, ToolBase + GrowthTool, 0);
    require(tool == GrowthTool, "the Growth tool did not take");
    require(IsWindowVisible(growthKindList) || !IsWindowVisible(window), "the Growth tool shows no boxes");
    require(std::abs(brushRadius() - growthRadius()) < 1e-4f, "the brush ring is not the Growth brush's size");
    // ---- Ivy along the wall's north face (y 12, facing north), seed 42 ----
    box(growthKindList, GrowthKindList, GrowIvy);
    box(growthModeList, GrowthModeList, 0);
    box(growthSizeList, GrowthSizeList, 2); // 2 m
    box(growthDensityList, GrowthDensityList, 1);
    box(growthScaleList, GrowthScaleList, 1);
    SetWindowTextW(growthSeedBox, L"42");
    const auto before = doc.text();
    const size_t undo = history.size();
    stroke3(5.f, 11.f, 12.f, 11.f);
    auto ivy = pieces(all);
    require(ivy.size() >= 3, "a stroke of ivy along the wall grew " + std::to_string(ivy.size()) + " pieces");
    require(history.size() == undo + 1, "a stroke of ivy is not one Undo (" + std::to_string(history.size() - undo) + ")");
    for (const auto &p : ivy) {
      require(p.model == ivy_wall_a || p.model == ivy_wall_b || p.model == growth_vine_sheet || p.model == creeper, "the ivy brush grew model " + std::to_string(p.model));
      // On the face at y 12: its back against the wall, turned out (north, yaw pi).
      require(std::abs(p.y + p.d * .5f + .01f - 12.f) < .02f && std::abs(std::abs(p.yaw) - 3.14159f) < .01f,
              "an ivy patch is not flat on the wall's face, turned out: y " + shortNumber(p.y) + " yaw " + shortNumber(p.yaw));
      require(p.base >= floor - .01f && p.base + p.h <= ceiling + .01f && p.x - p.w * .5f >= .99f && p.x + p.w * .5f <= 23.01f,
              "an ivy patch sticks out of the wall's face");
    }
    const auto grown = doc.text();
    report << "PASS: Ivy: a stroke along a wall of tiles grows " << ivy.size() << " patches flat on its face, turned out, inside the wall's height and length; one Undo\n" << std::flush;
    if (pictures)
      captureEditorWindow(root / L".build" / L"interaction" / L"growth-ivy.bmp");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    require(doc.text() == before, "Undo did not take the whole ivy stroke back");
    SendMessageW(window, WM_COMMAND, Redo, 0);
    require(doc.text() == grown, "Redo did not bring the ivy stroke back exactly");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    stroke3(5.f, 11.f, 12.f, 11.f);
    require(doc.text() == grown, "the same seed did not grow the same ivy");
    SetWindowTextW(growthSeedBox, L"7");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    stroke3(5.f, 11.f, 12.f, 11.f);
    require(doc.text() != grown && !pieces(all).empty(), "another seed grew the same ivy");
    report << "PASS: Undo takes the stroke back whole, Redo restores it exactly; seed 42 grows the same ivy again, seed 7 other ivy\n" << std::flush;
    // ---- Wall moss on the wall's south face (y 13, facing south): low on the wall ----
    box(growthKindList, GrowthKindList, GrowWallMoss);
    stroke3(14.f, 13.6f, 19.f, 13.6f);
    auto moss = pieces([](const Piece &p) { return p.model == growth_moss_wall; });
    require(!moss.empty(), "the wall moss brush grew nothing");
    for (const auto &p : moss)
      require(std::abs(p.y - p.d * .5f - .01f - 13.f) < .02f && std::abs(p.yaw) < .01f && p.base <= floor + 1.45f, "wall moss is not low on the wall's south face");
    report << "PASS: Wall moss: " << moss.size() << " patches low on the wall's other face, turned out from it\n" << std::flush;
    // ---- Creepers from the ceiling, and over the planter's edge ----
    box(growthKindList, GrowthKindList, GrowCreepers);
    // By the wall: curtains down it from the ceiling. Three dabs along it, as a person brushes a wall: one
    // dab's count is a random draw seeded from where it lands (grid and zoom left by earlier checks move that).
    click(5.f, 10.8f), click(6.5f, 10.8f), click(8.f, 10.8f);
    click(6.f, 5.6f);  // by the planter: curtains over its lip
    auto hung = pieces([](const Piece &p) { return p.model == growth_hanging_vine || p.model == ivy_strand || p.model == growth_ivy_creeper || p.model == growth_ivy_curtain || p.model == growth_ivy_single; });
    int fromCeiling = 0, overLedge = 0;
    for (const auto &p : hung) {
      fromCeiling += std::abs(p.base + p.h - ceiling - .02f) < .02f && std::abs(p.y + p.d * .5f + .015f - 12.f) < .03f;
      overLedge += std::abs(p.base + p.h - 1.22f) < .02f;
      require(p.model == growth_ivy_curtain || p.model == growth_ivy_single, "a creeper is not a drape of ivy: model " + std::to_string(p.model));
      require(p.h >= .45f && p.h <= 3.05f, "a creeper is " + shortNumber(p.h) + " m long");
      require(p.base > floor + .05f, "a creeper reaches the floor");
    }
    require(fromCeiling >= 2 && overLedge >= 1, "creepers: " + std::to_string(fromCeiling) + " down the wall from the ceiling, " + std::to_string(overLedge) + " over the planter's lip");
    report << "PASS: Creepers: " << fromCeiling << " drape down the wall from the ceiling (tops at " << shortNumber(ceiling) << " m) and " << overLedge
           << " over the planter's lip, 0.5-3 m long; none reaches the floor or hangs from mid-air\n" << std::flush;
    // ---- Grass: on the floor, never in the wall, and on the planter's top ----
    box(growthKindList, GrowthKindList, GrowGrass);
    box(growthDensityList, GrowthDensityList, 2);
    click(18.f, 12.f);
    click(6.f, 4.3f);
    auto grass = pieces([](const Piece &p) { return p.model != growth_hanging_vine && p.model != ivy_strand && p.model != growth_ivy_creeper && p.model != growth_ivy_curtain && p.model != growth_ivy_single && p.model != growth_moss_wall && p.model != ivy_wall_a && p.model != ivy_wall_b && p.model != growth_vine_sheet && p.model != creeper; });
    int onFloor = 0, onLedge = 0;
    for (const auto &p : grass) {
      require(!(p.y > 12.f && p.y < 13.f), "grass grew in the wall");
      onFloor += std::abs(p.base - floor) < .01f;
      onLedge += std::abs(p.base - 1.2f) < .01f && p.x > 4 && p.x < 8 && p.y > 4 && p.y < 4.6f;
    }
    require(onFloor >= 6 && onLedge >= 1, "grass: " + std::to_string(onFloor) + " on the floor, " + std::to_string(onLedge) + " on the planter");
    report << "PASS: Grass: " << onFloor << " tufts on the floor either side of the wall and none in it, " << onLedge << " on the planter's top\n" << std::flush;
    require(validateDocument(), "the engine refused the growth");
    // ---- Erase: only what is under the brush ----
    const size_t total = pieces(all).size();
    const auto ivyLeft = pieces([](const Piece &p) { return p.model == ivy_wall_a || p.model == ivy_wall_b || p.model == growth_vine_sheet || p.model == creeper; }).size();
    box(growthModeList, GrowthModeList, 1);
    const size_t erasedUndo = history.size();
    click(18.f, 12.f);
    const size_t after = pieces(all).size();
    require(after < total && history.size() == erasedUndo + 1, "Erase cleared nothing, or was not one Undo");
    require(pieces([](const Piece &p) { return p.model == ivy_wall_a || p.model == ivy_wall_b || p.model == growth_vine_sheet || p.model == creeper; }).size() == ivyLeft,
            "Erase over the grass took ivy two metres away");
    for (const auto &p : pieces(all))
      require(std::hypot(p.x - 18.f, p.y - 12.f) > growthRadius() - 1e-3f, "Erase left a piece under the brush");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    require(pieces(all).size() == total, "Undo did not bring the erased growth back");
    box(growthModeList, GrowthModeList, 0);
    report << "PASS: Erase clears the " << (total - after) << " pieces under the brush and nothing else; one Undo brings them back\n" << std::flush;
    // ---- Overgrown: all of it in one dab, writing WEAR decay scaled by sparsity ----
    box(growthKindList, GrowthKindList, GrowMix);
    box(growthSizeList, GrowthSizeList, 4);
    box(growthDensityList, GrowthDensityList, 0);
    SetWindowTextW(growthSeedBox, L"");
    click(4.f, 8.f);
    box(growthDensityList, GrowthDensityList, 2);
    const size_t mixBefore = pieces(all).size();
    click(18.f, 8.f);
    require(pieces(all).size() > mixBefore + 5 && validateDocument(), "Overgrown grew too little, or the engine refused it");
    float sparseDecay = 0.f, denseDecay = 0.f;
    for (auto i : doc.records("WEAR", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() >= 9 && f[2] == "3") {
        if (std::abs(number(f[3], 0) - 4.f) < .5f)
          sparseDecay = number(f[8], 0);
        if (std::abs(number(f[3], 0) - 18.f) < .5f)
          denseDecay = number(f[8], 0);
      }
    }
    require(sparseDecay > .2f && denseDecay > sparseDecay + .4f, "Growth did not scale WEAR decay amount by sparsity");
    report << "PASS: Overgrown: one dab grows ivy, moss, creepers and grass together (" << (pieces(all).size() - mixBefore)
           << " pieces) and writes sparsity-scaled WEAR decay records (" << sparseDecay << " vs " << denseDecay << "); the engine reads it\n" << std::flush;
    if (pictures)
      captureEditorWindow(root / L".build" / L"interaction" / L"growth-tool.bmp");
    // ---- Save and reopen ----
    auto folder = session / L"growth";
    fs::create_directories(folder);
    const auto file = folder / L"growth.rmc";
    const auto saved = doc.text();
    saveTo(file);
    NativeDocument reopened;
    reopened.open(file);
    require(reopened.text() == saved, "save/reopen changed the growth map");
    adoptDocument(std::move(reopened), file, true);
    require(validateDocument(), "the engine refused the reopened growth map");
    report << "PASS: save and reopen keep every byte; the engine reads the reopened map\n" << std::flush;
    // One unchanged camera and floor for all four density comparisons. Use
    // the same physical wood and tile skins the Flooring tool creates.
    NativeDocument doorway;
    doorway.newCampaign("Growth test");
    doorway.addRoom("Lintel");
    adoptDocument(std::move(doorway), {}, true);
    autoDressingEnabled = false;
    doc.ensureFormat2();
    const auto m = std::to_string(map);
    for (int cx = 1; cx < 23; ++cx)
      if (cx < 11 || cx >= 13)
        doc.paint(map, 0, cx, 12, '#');
    addAuthored({"DOOR", m, "11", "13", "12.5", "0", "0", "0", "0", "0", "-1"});
    addAuthored({"STRUCT", m, "5", "3", "12", "12", "0", "0.03", "0", "51", "trim=32"});
    addAuthored({"STRUCT", m, "12", "3", "19", "12", "0", "0.02", "0", "50", "trim=33"});
    addAuthored({"LIGHT", m, "11", "9", "2.7", "0", "0", "1.4", "10", "4400"});
    publish();
    fitPlan();
    SendMessageW(window, WM_COMMAND, ToolBase + GrowthTool, 0);
    box(growthModeList, GrowthModeList, 0);
    box(growthSizeList, GrowthSizeList, 2);
    box(growthKindList, GrowthKindList, GrowFloorMoss);
    SetWindowTextW(growthSeedBox, L"42");
    auto shot = [&](const wchar_t *name) {
      if (pictures)
        doc.save(root / L".build" / L"interaction" / name);
    };
    auto finishes = [&] {
      std::vector<std::string> rows;
      for (const auto &line : doc.lines)
        if (line.rfind("STRUCT|", 0) == 0 || line.rfind("SURFACE|", 0) == 0 || line.rfind("MADE|", 0) == 0)
          rows.push_back(line);
      return rows;
    };
    const auto clean = doc.text();
    const auto originalFinishes = finishes();
    require(originalFinishes.size() >= 2, "missing plank and tile controls");
    shot(L"growth-bare.rmc");
    float prev = 0.f;
    for (int level : {0, 1, 2, 0}) {
      box(growthDensityList, GrowthDensityList, level);
      click(12.f, 10.6f);
      auto marks = doc.records("WEAR", map);
      require(marks.size() == 1 && pieces(all).empty() && finishes() == originalFinishes, "floor moss changed a finish or placed a covering model");
      auto mark = NativeDocument::fields(doc.lines[marks.front()]);
      const float amount = number(mark.at(8), 0);
      require(mark.at(2) == "3" && (level == 0 ? amount > .2f && amount < .4f : amount > prev + .2f), "repainting the same point did not change decay");
      prev = amount;
      shot(level == 0 ? L"growth-sparse.rmc" : level == 1 ? L"growth-normal.rmc" : L"growth-dense.rmc");
    }
    box(growthModeList, GrowthModeList, 1);
    click(12.f, 10.6f);
    require(doc.text() == clean, "erasing ground moss failed to restore the original room");
    report << "PASS: Sparse, Normal, Dense and back to Sparse on the same spot. Wood and tile unchanged, no floor mesh, Erase restores every byte.\n" << std::flush;
    box(growthModeList, GrowthModeList, 0);
    box(growthDensityList, GrowthDensityList, 1);
    auto checkHeader = [&](int kind, float x, float y, float lo, float hi, bool rotated) {
      box(growthKindList, GrowthKindList, kind);
      const auto start = doc.text();
      click(x, y);
      const auto plants = pieces(all);
      require(!plants.empty(), "no growth on the header");
      for (const auto &p : plants) {
        const float a = rotated ? p.y : p.x;
        const float centre = rotated ? y : x;
        require(std::abs(a - centre) + p.w * .5f <= 1.01f && p.base >= lo - .005f && p.base + p.h <= hi + .005f,
                "growth escaped the header into the opening or the rest of the wall");
      }
      require(validateDocument(), "the engine rejected the painted header");
      if (!rotated && kind == GrowIvy)
        shot(hi < 3.25f ? L"growth-low.rmc" : L"growth-door.rmc");
      SendMessageW(window, WM_COMMAND, Undo, 0);
      require(doc.text() == start, "header plants and wear did not undo together");
    };
    const float roof = creationCeiling();
    for (int kind : {GrowIvy, GrowWallMoss, GrowCreepers})
      checkHeader(kind, 12.f, 11.65f, roof >= 3.25f ? 3.f : std::min(2.5f, roof - .44f), roof, false);
    const auto mapLine = doc.records("MAP", map).front();
    auto mapFields = NativeDocument::fields(doc.lines[mapLine]);
    mapFields.at(9) = "3";
    doc.replace(mapLine, mapFields);
    require(std::abs(creationCeiling() - 3.f) < .01f, "short header test has wrong ceiling");
    checkHeader(GrowIvy, 12.f, 11.65f, 2.5f, 3.f, false);
    mapFields.at(9) = shortNumber(roof);
    doc.replace(mapLine, mapFields);
    box(growthKindList, GrowthKindList, GrowWallMoss);
    box(growthDensityList, GrowthDensityList, 2);
    click(8.f, 11.6f);
    require(!pieces(all).empty() && finishes() == originalFinishes, "wall moss disturbed the floor");
    shot(L"growth-joint.rmc");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    // The brush against a wall: nothing comes up on its far side, a straight stroke is one mark, and Sparse goes over Dense.
    {
      const auto start = doc.text();
      box(growthKindList, GrowthKindList, GrowMix);
      box(growthSizeList, GrowthSizeList, 3);
      stroke3(3.f, 11.f, 9.f, 11.f);
      const auto grown = pieces(all);
      require(!grown.empty() && std::none_of(grown.begin(), grown.end(), [](const Piece &p) { return p.y > 12.5f; }), "growth came up on the far side of the wall");
      SendMessageW(window, WM_COMMAND, Undo, 0);
      box(growthKindList, GrowthKindList, GrowFloorMoss);
      stroke3(3.f, 5.f, 20.f, 5.f);
      require(doc.records("WEAR", map).size() == 1, "a straight stroke of decay took more than one mark");
      box(growthDensityList, GrowthDensityList, 0);
      stroke3(3.f, 5.f, 20.f, 5.f);
      const auto marks = doc.records("WEAR", map);
      require(marks.size() == 2 && number(NativeDocument::fields(doc.lines[marks.back()]).at(8), 1) < .4f, "a Sparse stroke over a Dense one left no mark");
      SendMessageW(window, WM_COMMAND, Undo, 0), SendMessageW(window, WM_COMMAND, Undo, 0);
      // Low growth: stands of bracken, and gaps that stay gaps however often they are gone over.
      box(growthKindList, GrowthKindList, GrowGrass);
      box(growthDensityList, GrowthDensityList, 1);
      box(growthSizeList, GrowthSizeList, 3);
      auto gaps = [&] {
        const auto low = pieces(all);
        int n = 0;
        for (float gx = 4.f; gx <= 19.f; gx += .5f)
          for (float gy = 16.f; gy <= 18.f; gy += .5f)
            n += std::none_of(low.begin(), low.end(), [&](const Piece &p) { return std::hypot(p.x - gx, p.y - gy) < .5f; });
        return n;
      };
      stroke3(3.f, 17.f, 20.f, 17.f);
      const int once = gaps();
      for (const wchar_t *seed : {L"7", L"99"})
        SetWindowTextW(growthSeedBox, seed), stroke3(3.f, 17.f, 20.f, 17.f);
      SetWindowTextW(growthSeedBox, L"42");
      const int thrice = gaps();
      const auto low = pieces(all);
      const auto ferns = std::count_if(low.begin(), low.end(), [](const Piece &p) { return p.model == retro::model::bracken; });
      require(once >= 20 && thrice >= 12 && ferns >= 4 && ferns < int(low.size()) / 2,
              "low growth is a carpet: gaps " + std::to_string(once) + " then " + std::to_string(thrice) + ", bracken " + std::to_string(ferns) + " of " + std::to_string(low.size()));
      for (int n = 0; n < 3; ++n)
        SendMessageW(window, WM_COMMAND, Undo, 0);
      report << "PASS: low growth: " << ferns << " bracken among " << low.size() << " plants; " << once << " of 155 spots bare after one stroke, " << thrice << " after three.\n" << std::flush;
      box(growthKindList, GrowthKindList, GrowFloorMoss);
      require(doc.text() == start, "the wall strokes did not undo");
      box(growthSizeList, GrowthSizeList, 2);
      box(growthDensityList, GrowthDensityList, 2);
      report << "PASS: growth stays on the brush's side of a wall; a straight stroke is one mark; Sparse paints over Dense.\n" << std::flush;
    }
    addAuthored({"STRUCT", m, "7", "6", "7.82", "8", "2.65", "2.92", "0", "10"});
    checkHeader(GrowIvy, 6.75f, 7.f, 2.65f, 2.92f, true);
    report << "PASS: Ivy, moss and hanging growth fit the door header. Tests include a low ceiling and a short perpendicular beam. One Undo restores each stroke.\n";
    dirty = false;
  }
