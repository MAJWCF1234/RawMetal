  // The Weathering brush (NativeWeatherTool.inc) as a hand works it: a straight stroke on the plan is one mark on the
  // floor, the 3D view's pointer paints the side of the wall it lands on and never the far one, one Undo a stroke, Clean
  // takes whole marks off and wipes half of the others, and the engine takes the file. --weather-test runs it alone.
  void verifyWeather() {
    auto require = [](bool okay, const std::string &message) {
      if (!okay)
        throw std::runtime_error("Weathering regression: " + message);
    };
    NativeDocument blank;
    blank.newCampaign("Weather");
    blank.addRoom("Plant room");
    adoptDocument(std::move(blank), {}, true);
    autoDressingEnabled = false;
    remember();
    for (int x = 1; x < 23; ++x)
      doc.paint(map, 0, x, 12, '#');
    addAuthored({"STRUCT", std::to_string(map), "4", "4", "6", "6", "0", "1.2", "0", "5"});
    publish();
    fitPlan();
    SendMessageW(window, WM_COMMAND, ToolBase + WeatherTool, 0);
    require(tool == WeatherTool && brushTool(), "the tool did not take");
    require(weatherGrid.items.size() == std::size(weatherLooks), "the pictures are not there");
    auto slide = [&](HWND slider, int at) {
      SendMessageW(slider, TBM_SETPOS, TRUE, at);
      SendMessageW(window, WM_HSCROLL, MAKEWPARAM(TB_THUMBTRACK, at), reinterpret_cast<LPARAM>(slider));
    };
    slide(weatherSizeSlider, 20), slide(weatherAmountSlider, 80);
    require(std::fabs(weatherRadius() - 1) < .001f && std::fabs(weatherAmount() - .8f) < .001f && std::fabs(brushRadius() - 1) < .001f, "the sliders do not set the brush");
    auto mouse = [&](UINT message, float x, float y) {
      auto v = planView();
      SendMessageW(plan, message, MK_LBUTTON, MAKELPARAM(int(std::round(v.ox + x * v.cell)), int(std::round(v.oy + y * v.cell))));
    };
    auto marks = [&] {
      std::vector<std::vector<std::string>> out;
      for (auto i : doc.records("WEAR", map))
        out.push_back(NativeDocument::fields(doc.lines[i]));
      return out;
    };
    const auto clean = doc.text();
    // ---- The floor, on the plan ----
    pickWeather(0);
    mouse(WM_LBUTTONDOWN, 8, 8);
    for (int i = 1; i <= 16; ++i)
      mouse(WM_MOUSEMOVE, 8 + i * .5f, 8);
    mouse(WM_LBUTTONUP, 16, 8);
    auto m = marks();
    require(m.size() == 1 && m[0][2] == "5" && m[0].size() == 9 && number(m[0][7], 0) == 2 && number(m[0][8], 0) == .8f, "a straight stroke of dirt is not one floor mark");
    require(std::fabs(number(m[0][5], 0) - 16) < .5f, "the mark does not reach the end of the stroke");
    const auto dirty = doc.text();
    SendMessageW(window, WM_COMMAND, Undo, 0);
    require(doc.text() == clean, "one Undo does not take the stroke back");
    SendMessageW(window, WM_COMMAND, Redo, 0);
    require(doc.text() == dirty, "Redo does not bring it back");
    // ---- The wall, in 3D: from the south side of it, dragged sideways at 1.6 m ----
    int serial = pickSerial + 1;
    auto pick = [&](bool held, float ox, float oy, float oz, float tx, float ty, float tz) {
      std::ostringstream ray;
      ray << "PICK " << serial << ' ' << int(held) << ' ' << ox << ' ' << oy << ' ' << oz << ' ' << tx - ox << ' ' << ty - oy << ' ' << tz - oz << " 0";
      applyPick(ray.str());
    };
    pickWeather(3);
    for (int i = 0; i <= 12; ++i)
      pick(true, 10, 9, 1.6f, 8 + i * .35f, 12, 1.6f);
    pick(false, 10, 9, 1.6f, 12.2f, 12, 1.6f);
    m = marks();
    require(m.size() == 2 && m[1][2] == "6" && m[1].size() == 11, "rust on a wall is not one mark with heights");
    require(std::fabs(number(m[1][4], 0) - 11.85f) < .02f && std::fabs(number(m[1][6], 0) - 11.85f) < .02f, "the mark is not on the side it was painted from");
    require(std::fabs(number(m[1][9], 0) - 1.6f) < .02f && std::fabs(number(m[1][5], 0) - 12.2f) < .5f, "the mark is not where the pointer was");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    require(doc.text() == dirty, "one Undo does not take the wall back");
    SendMessageW(window, WM_COMMAND, Redo, 0);
    // The far side, the block's side and its top, the floor and the ceiling.
    auto hit = weatherHit(10, 15, 1.6f, 0, -1, 0);
    require(hit && std::fabs(hit->y - 13) < .001f && hit->ny == 1 && !hit->ground, "the far side of the wall");
    hit = weatherHit(5, 9, .6f, 0, -1, 0);
    require(hit && std::fabs(hit->y - 6) < .001f && hit->ny == 1, "the side of a block");
    hit = weatherHit(5, 5, 2.f, 0, 0, -1);
    require(hit && std::fabs(hit->z - 1.2f) < .001f && hit->nz == 1 && !hit->ground, "the top of a block");
    hit = weatherHit(8, 8, 1.6f, 0, 0, -1);
    require(hit && hit->ground, "the floor");
    hit = weatherHit(8, 8, 1.6f, 0, 0, 1);
    require(hit && hit->nz == -1 && !hit->ground, "the ceiling");
    std::ostringstream hover;
    hover << "HOVER 10 9 1.6 0 1 0";
    weatherPointer(hover.str());
    require(!hoverGuides().empty(), "no ring under the pointer");
    weatherPointer("CLEAR");
    require(hoverGuides().empty(), "the ring stays after the pointer leaves");
    require(validateDocument(), "the engine does not take the marks");
    // ---- Clean: half of the dirt, then all of a small mark ----
    pickWeather(int(std::size(weatherLooks)) - 1);
    const auto before = marks().size();
    mouse(WM_LBUTTONDOWN, 15, 8), mouse(WM_LBUTTONUP, 15, 8);
    m = marks();
    require(m.size() == before + 1 && m.back()[2] == "5" && number(m.back()[8], 1) == 0, "Clean over half a mark is not a clean pass");
    pickWeather(5), slide(weatherSizeSlider, 5);
    mouse(WM_LBUTTONDOWN, 20, 20), mouse(WM_LBUTTONUP, 20, 20);
    require(marks().size() == before + 2, "a dab of oil");
    pickWeather(int(std::size(weatherLooks)) - 1), slide(weatherSizeSlider, 30);
    mouse(WM_LBUTTONDOWN, 20, 20), mouse(WM_LBUTTONUP, 20, 20);
    require(marks().size() == before + 1, "Clean does not take a whole mark off");
    require(validateDocument(), "the engine does not take the cleaned map");
    const auto saved = doc.text();
    mouse(WM_LBUTTONDOWN, 3, 20), mouse(WM_LBUTTONUP, 3, 20);
    require(doc.text() == saved, "Clean changes a clean floor");
    // ---- Upstairs: the floor painted is the one stood on, not the one under it ----
    slide(weatherSizeSlider, 15), slide(weatherAmountSlider, 60), pickWeather(0);
    layer = createFloorLayer("Upper");
    for (int y = 1; y < 23; ++y)
      for (int x = 1; x < 23; ++x)
        doc.paint(map, layer, x, y, '=');
    publish();
    require(layerElevation() > 1, "no floor upstairs to paint");
    mouse(WM_LBUTTONDOWN, 6, 18), mouse(WM_LBUTTONUP, 6, 18);
    m = marks();
    require(m.back().size() == 11 && std::fabs(number(m.back()[9], -9) - layerElevation() - .15f) < .02f, "dirt painted upstairs is not on the floor upstairs");
    require(validateDocument(), "the engine does not take a mark upstairs");
    layer = 0;
  }
