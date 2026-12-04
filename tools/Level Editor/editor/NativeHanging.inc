// Hanging things and wet floors, from the tools that already lay cables and water: the Cable tool's "Hang" choice
// writes CHAIN (free, or on a creature) and HUNG_SUIT; the Water tool's "Wet patch" writes WET. Ordinary records:
// picked, moved, edited and deleted as any other. Included inside struct Editor.
static constexpr int CableTool = 31;
HWND hangModeList = nullptr;
bool hangGesture(float ax, float ay, float bx, float by) {
  const int hang = tool == CableTool ? listIndex(hangModeList) : 0;
  const bool wet = tool == WaterTool && waterMode() == 3;
  if (!hang && !wet)
    return false;
  if (ghosting)
    return true;
  const float drag = std::hypot(bx - ax, by - ay), floorZ = layerElevation();
  const float top = std::max(floorZ + .6f, creationCeiling() - .05f);
  auto n = [](float v) { return nativeNumber(std::round(v * 100) / 100); };
  std::vector<std::string> f;
  std::wstring said;
  if (wet) {
    f = {"WET", std::to_string(map), n(ax), n(ay), n(drag > .2f ? std::min(drag, 24.f) : .8f), "0.8", "1"};
    said = L"A wet patch. Its radius, wetness and puddles are in the inspector.";
  } else if (hang == 1) {
    f = {"CHAIN", std::to_string(map), n(ax), n(ay), n(top), n(drag > .2f ? std::min(drag, 12.f) : 1.5f), "0.02"};
    const auto creatures = doc.records("CREATURE", map);
    said = L"A chain from the ceiling. Drag when placing to set its length.";
    for (size_t i = 0; i < creatures.size(); ++i) {
      auto c = NativeDocument::fields(doc.lines[creatures[i]]);
      if (c.size() > 4 && std::hypot(number(c[3], -99) - ax, number(c[4], -99) - ay) < .7f) {
        f.insert(f.end(), {std::to_string(i), "0", "0", "1.4"});
        said = L"A chain hanging from that creature.";
        break;
      }
    }
  } else {
    const float facing = drag > .2f ? std::atan2(by - ay, bx - ax) : 0.f;
    f = {"HUNG_SUIT", std::to_string(map), n(ax), n(ay), n(std::min(top, floorZ + 2.25f)), n(facing)};
    said = L"A suit on its hanger.";
  }
  remember();
  addAuthored(f);
  publish();
  message(said);
  return true;
}
// --hang-test: the tools' own choices and gestures.
void verifyHanging() {
  auto require = [](bool ok, const char *what) {
    if (!ok)
      throw std::runtime_error(what);
  };
  doc.newCampaign("Hanging test");
  doc.addRoom("Hanging room");
  map = 0;
  publish();
  auto count = [&](const char *kind) { return doc.records(kind, 0).size(); };
  tool = CreatureTool;
  gestureNow(14, 14, 14, 14);
  require(count("CREATURE") == 1, "no creature to hang from");
  tool = CableTool;
  SendMessageW(hangModeList, CB_SETCURSEL, 1, 0);
  gestureNow(6, 6, 6, 8);
  gestureNow(14, 14, 14, 14);
  require(count("CHAIN") == 2 && count("LEAD") == 0, "the chain choice did not write two CHAIN records");
  require(NativeDocument::fields(doc.lines[doc.records("CHAIN", 0).back()]).size() == 11, "a chain on a creature did not name it");
  SendMessageW(hangModeList, CB_SETCURSEL, 2, 0);
  gestureNow(8, 10, 10, 10);
  require(count("HUNG_SUIT") == 1, "no HUNG_SUIT");
  tool = WaterTool;
  SendMessageW(waterModeList, CB_SETCURSEL, 3, 0);
  gestureNow(10, 6, 12, 6);
  require(count("WET") == 1 && count("WATER") == 0, "no WET patch");
  require(validateDocument(true), "the engine refused the hung and wet map");
  SendMessageW(window, WM_COMMAND, Undo, 0);
  require(count("WET") == 0 && count("HUNG_SUIT") == 1, "one Undo should take back only the wet patch");
  SendMessageW(waterModeList, CB_SETCURSEL, 0, 0);
  SendMessageW(hangModeList, CB_SETCURSEL, 0, 0);
}
