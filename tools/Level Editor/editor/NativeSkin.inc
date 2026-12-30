// The Builder's wardrobe: themes, line icons, and the one trick that lets a panel leave home.
//
// Look credits. Monochrome follows the palette of the Monochrome KDE scheme; Enemymouse, Spectrum and
// Cinder follow the sheets of the same names in dear-imgui-styles (MIT). The docking manners are borrowed
// from watching Qt Advanced Docking, not from its code. Every icon below was drawn here, by hand, in numbers.

namespace skin {

struct Theme {
  const wchar_t *name;
  const char *word; // what theme.txt says
  COLORREF frame, header, paper, field, edge, ink, soft, faint, button, chosen, accent, chosenInk, play;
  bool flat, dark;
};
static const Theme themes[] = {
    {L"Monochrome", "dark", RGB(17, 18, 20), RGB(28, 29, 32), RGB(31, 32, 36), RGB(18, 18, 21), RGB(56, 58, 63),
     RGB(236, 236, 236), RGB(163, 166, 173), RGB(96, 99, 106), RGB(42, 44, 49), RGB(72, 75, 82), RGB(207, 211, 217),
     RGB(255, 255, 255), RGB(232, 134, 42), true, true},
    {L"Enemymouse", "enemymouse", RGB(0, 0, 0), RGB(3, 18, 20), RGB(4, 12, 14), RGB(2, 30, 32), RGB(0, 110, 112),
     RGB(120, 245, 245), RGB(40, 180, 182), RGB(0, 100, 103), RGB(3, 42, 45), RGB(0, 90, 94), RGB(0, 255, 255),
     RGB(230, 255, 255), RGB(0, 150, 160), true, true},
    {L"Spectrum", "spectrum", RGB(234, 234, 234), RGB(245, 245, 245), RGB(250, 250, 250), RGB(255, 255, 255), RGB(202, 202, 202),
     RGB(44, 44, 44), RGB(110, 110, 110), RGB(179, 179, 179), RGB(240, 240, 240), RGB(215, 230, 252), RGB(38, 128, 235),
     RGB(20, 60, 130), RGB(38, 128, 235), true, false},
    {L"Cinder", "cinder", RGB(24, 26, 32), RGB(33, 36, 43), RGB(36, 39, 47), RGB(51, 56, 69), RGB(66, 72, 88),
     RGB(219, 237, 227), RGB(140, 160, 158), RGB(90, 100, 108), RGB(48, 60, 70), RGB(112, 40, 58), RGB(235, 46, 74),
     RGB(255, 235, 238), RGB(214, 46, 74), true, true},
    // The original, for anyone who liked their level editor smelling of biscuits.
    {L"Cream", "cream", RGB(0xF2, 0xEA, 0xDB), RGB(0xE7, 0xDA, 0xC2), RGB(0xFB, 0xF7, 0xEF), RGB(0xFF, 0xFD, 0xF8), RGB(0xE2, 0xD4, 0xBC),
     RGB(0x3B, 0x31, 0x29), RGB(0x7A, 0x6B, 0x5C), RGB(0xB4, 0xA6, 0x93), RGB(0xEA, 0xDD, 0xC6), RGB(0x9F, 0xC2, 0x92),
     RGB(0x5F, 0x8F, 0x57), RGB(0x1F, 0x33, 0x1B), RGB(0xDE, 0x74, 0x4C), false, false},
    // The one you get if you never pick: a dark room with a lamp on. Same contrast as Monochrome, less dentist.
    {L"Lantern", "lantern", RGB(27, 23, 32), RGB(38, 32, 45), RGB(42, 36, 50), RGB(26, 22, 31), RGB(70, 60, 80),
     RGB(247, 238, 224), RGB(186, 172, 178), RGB(116, 103, 118), RGB(56, 48, 66), RGB(92, 74, 86), RGB(244, 190, 98),
     RGB(255, 248, 234), RGB(236, 122, 66), true, true},
};
constexpr int ThemeCount = int(std::size(themes));
inline int current = 0;
inline bool picked = false; // somebody clicked a swatch, and theme.txt says so

inline COLORREF shade(COLORREF c, int by) {
  auto f = [by](int v) { return std::clamp(v + by, 0, 255); };
  return RGB(f(GetRValue(c)), f(GetGValue(c)), f(GetBValue(c)));
}
inline void apply(int index) {
  using namespace ui;
  current = std::clamp(index, 0, ThemeCount - 1);
  const Theme &t = themes[current];
  Frame = t.frame, Header = t.header, HeaderLine = t.edge, Paper = t.paper, PaperEdge = t.edge, Field = t.field,
  FieldEdge = t.edge, Ink = t.ink, InkSoft = t.soft, InkFaint = t.faint, Sand = t.button, SandEdge = t.edge,
  SandLip = shade(t.button, -20), Sage = t.chosen, SageEdge = t.accent, SageLip = shade(t.chosen, -20),
  SageInk = t.chosenInk, SageWash = shade(t.button, t.dark ? 14 : -8), Terracotta = t.play,
  TerracottaEdge = shade(t.play, -40), TerracottaLip = shade(t.play, -30), Brick = RGB(218, 68, 83),
  Peach = shade(t.button, t.dark ? 8 : -4), PeachEdge = t.edge, PeachLip = shade(t.button, -14), Glow = t.accent,
  Bezel = t.dark ? RGB(12, 12, 14) : RGB(0x3A, 0x32, 0x2B);
  ui::flatLook = t.flat;
  ui::lightLook = !t.dark;
}
inline int fromWord(const std::string &word) {
  for (int i = 0; i < ThemeCount; ++i)
    if (word == themes[i].word)
      return i;
  return word == "Dark" ? 0 : -1;
}

// Windows paints title bars, menus and scroll bars white unless asked very nicely, three different ways.
inline void dressWindow(HWND h) {
  const BOOL dark = themes[current].dark;
  DwmSetWindowAttribute(h, 20 /* immersive dark mode */, &dark, sizeof dark);
  const COLORREF caption = ui::Header, text = ui::Ink;
  DwmSetWindowAttribute(h, 35 /* caption colour */, &caption, sizeof caption);
  DwmSetWindowAttribute(h, 36 /* caption text */, &text, sizeof text);
}
inline void dressControl(HWND h) {
  SetWindowTheme(h, themes[current].dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
}
inline void darkMenus() {
  // Ordinal 135 is the unlabelled switch Explorer uses for its own dark menus. Nobody wrote it down; everybody uses it.
  if (HMODULE theme = LoadLibraryW(L"uxtheme.dll")) {
    using SetMode = int(WINAPI *)(int);
    if (auto set = reinterpret_cast<SetMode>(GetProcAddress(theme, MAKEINTRESOURCEA(135))))
      set(themes[current].dark ? 2 : 3);
    using Flush = void(WINAPI *)();
    if (auto flush = reinterpret_cast<Flush>(GetProcAddress(theme, MAKEINTRESOURCEA(136))))
      flush();
  }
}

// ---- Line icons on a 24 x 24 grid. M move, L line, Z close, C circle (x y r), R box (x y w h), A arc (x y r from sweep).
struct Icon {
  const wchar_t *name, *path;
};
static const Icon icons[] = {
    {L"Select", L"M6 3 L6 19 L10 15 L13 21 L16 20 L13 14 L18 14 Z"},
    {L"Room", L"R4 5 16 14 M10 19 L10 14 L14 14 L14 19"},
    {L"Floor", L"M3 17 L9 8 L21 8 L15 17 Z M6 12.5 L18 12.5 M12 8 L9 17"},
    {L"Wall", L"R3 5 18 14 M3 12 L21 12 M9 5 L9 12 M15 12 L15 19"},
    {L"Erase", L"M9 19 L4 14 L13 5 L20 12 L13 19 Z M9 9 L16 16 M9 19 L21 19"},
    {L"Balcony", L"M3 9 L21 9 M3 19 L21 19 M5 9 L5 19 M10 9 L10 19 M14 9 L14 19 M19 9 L19 19"},
    {L"Lamp", L"C12 10 5 M10 15 L10 19 L14 19 L14 15 M12 1 L12 3 M3 10 L5 10 M19 10 L21 10 M5 3 L7 5 M19 3 L17 5"},
    {L"Sign", L"R4 4 16 10 M12 14 L12 21 M8 21 L16 21 M7 8 L17 8 M7 11 L14 11"},
    {L"Furniture", L"M5 12 L5 6 L19 6 L19 12 M3 12 L21 12 L21 17 L3 17 Z M5 17 L5 20 M19 17 L19 20"},
    {L"Shape", L"M12 4 L21 19 L3 19 Z"},
    {L"Pipe", L"M3 9 L21 9 M3 15 L21 15 R5 7 3 10 R16 7 3 10"},
    {L"Water", L"M3 9 L7 7 L11 9 L15 7 L19 9 L21 8 M3 14 L7 12 L11 14 L15 12 L19 14 L21 13 M3 19 L7 17 L11 19 L15 17 L19 19 L21 18"},
    {L"Stairs", L"M3 20 L3 16 L8 16 L8 12 L13 12 L13 8 L18 8 L18 4 L21 4"},
    {L"Person", L"C12 7 4 M4 21 L5 16 L9 13 L15 13 L19 16 L20 21"},
    {L"Loose prop", L"M12 3 L21 12 L12 21 L3 12 Z"},
    {L"Computer", L"R3 4 18 12 M9 20 L15 20 M12 16 L12 20"},
    {L"Copy area", L"R8 8 12 12 M5 15 L4 15 L4 4 L15 4 L15 5"},
    {L"Paste area", L"R6 5 12 16 R9 3 6 4"},
    {L"Turn copy", L"A12 12 8 20 290 M20 8 L20 14 L14 14"},
    {L"Flip copy", L"M12 3 L12 21 M9 7 L3 12 L9 17 Z M15 7 L21 12 L15 17 Z"},
    {L"Block", L"M12 3 L20 7 L20 17 L12 21 L4 17 L4 7 Z M4 7 L12 11 L20 7 M12 11 L12 21"},
    {L"Door", L"R6 3 12 18 C15 12 1"},
    {L"Hazard", L"M12 3 L22 20 L2 20 Z M12 9 L12 14 M12 17 L12 17.6"},
    {L"Grass & dirt", L"M3 20 L21 20 M6 20 L5 13 M6 20 L9 14 M12 20 L12 10 M12 20 L15 13 M18 20 L19 14"},
    {L"Flatten", L"M3 17 L21 17 M12 3 L12 12 M8 9 L12 13 L16 9"},
    {L"Player start", L"C12 12 8 C12 12 2.5"},
    {L"Room look", L"C12 12 9 M12 3 L12 21"},
    {L"Window", L"R4 4 16 16 M12 4 L12 20 M4 12 L20 12"},
    {L"Place name", L"M12 21 L6 12 L6 8 L9 4 L15 4 L18 8 L18 12 Z C12 9.5 2.5"},
    {L"Trigger", L"M13 3 L5 14 L11 14 L10 21 L19 9 L13 9 Z"},
    {L"Health & ammo", L"R3 6 18 14 M12 9 L12 17 M8 13 L16 13"},
    {L"Cable", L"M3 6 L6 14 L10 18 L14 18 L18 14 L21 6"},
    {L"Emitter", L"R8 17 8 4 M10 14 L8 10 L11 7 L9 3 M15 14 L13 10 L16 7 L14 3"},
    {L"Darkness", L"A12 12 9 60 270 A16 9 6.5 100 180"},
    {L"Crusher", L"R4 3 16 6 M8 9 L8 13 M16 9 L16 13 M3 20 L21 20 M12 11 L12 17 M9 14 L12 17 L15 14"},
    {L"Glass", L"M12 3 L20 9 L17 20 L7 20 L4 9 Z M12 3 L10 12 L17 20 M10 12 L4 9"},
    {L"Crates", L"R3 12 8 8 R13 12 8 8 R8 4 8 8"},
    {L"Creature", L"M4 20 L5 9 L9 5 L15 5 L19 9 L20 20 L16 17 L12 20 L8 17 Z C9 11 1.2 C15 11 1.2"},
    {L"Paint", L"R4 4 14 7 M18 7 L21 7 L21 13 L12 13 L12 16 R10 16 4 5"},
    {L"Draw shape", L"M4 20 L5 15 L16 4 L20 8 L9 19 Z M13 7 L17 11"},
    {L"Corridor", L"R2 8 5 8 R17 8 5 8 M7 10 L17 10 M7 14 L17 14"},
    {L"Raise & lower", L"M12 3 L12 21 M8 7 L12 3 L16 7 M8 17 L12 21 L16 17"},
    {L"Sound", L"M4 9 L8 9 L13 5 L13 19 L8 15 L4 15 Z A13 12 5 -50 100 A13 12 8.5 -50 100"},
    {L"Film camera", L"R3 8 12 10 M15 11 L21 8 L21 18 L15 15 C7 5 2.5 C12 5 2.5"},
    {L"Terrain", L"M2 19 L9 7 L13 13 L16 10 L22 19 Z"},
    {L"Nature", L"M12 3 L18 11 L14.5 11 L20 17 L4 17 L9.5 11 L6 11 Z M12 17 L12 21"},
    {L"Flooring", L"R3 5 18 14 M3 9.5 L21 9.5 M3 14.5 L21 14.5 M10 5 L10 9.5 M15 9.5 L15 14.5 M8 14.5 L8 19"},
    {L"Window wall", L"R3 4 18 16 M9 4 L9 20 M15 4 L15 20 M3 9 L21 9"},
    {L"Breach", L"M5 21 L5 11 L7 7 L10 9 L12 4 L15 7 L18 6 L19 12 L19 21 M3 21 L21 21"},
    {L"Growth", L"M12 21 L12 8 M12 12 L7 10 L6 6 L11 7 L12 12 M12 16 L17 14 L18 10 L13 11 L12 16"},
    {L"Connect", L"R3 9 10 6 R11 9 10 6"},
    {L"Cave", L"M3 20 L5 10 L12 4 L19 10 L21 20 M8 20 L9 15 L12 12 L15 15 L16 20"},
    {L"Hang cloth", L"M3 4 L21 4 M5 4 L5 18 L8 20 L11 18 L14 20 L17 18 L19 20 L19 4 M10 4 L10 17 M15 4 L15 17"},
    {L"Spawn", L"M6 21 L6 3 L19 6 L14 10 L19 14 L6 12"},
    {L"Lift", L"R5 3 14 18 M12 3 L12 21 M7.5 11 L8.5 9 L9.5 11 M14.5 11 L15.5 13 L16.5 11"},
    {L"Weathering", L"M12 3 L17 10 L17 14 L14 17 L10 17 L7 14 L7 10 Z M5 21 L8 20 M11 21 L13 20 M16 21 L19 20"},
    {L"Make it move", L"R3 13 8 6 M13 16 L20 16 M17 13 L20 16 L17 19 M7 10 L7 4 M4.5 6.5 L7 4 L9.5 6.5"},
    {L"Machines", L"C6 16 2.6 C18 16 2.6 M6 13.4 L18 13.4 M6 18.6 L18 18.6 R9 6 6 7"},
    {L"Storage", L"R4 10 16 10 M4 10 L7 4 L23 4 L20 10 M11 13 L13 13"},
    // The top bar.
    {L"Undo", L"M8 6 L4 10 L8 14 M4 10 L15 10 L19 13 L19 17 L16 19 L11 19"},
    {L"Redo", L"M16 6 L20 10 L16 14 M20 10 L9 10 L5 13 L5 17 L8 19 L13 19"},
    {L"Build", L"R4 4 7 7 R13 4 7 7 R4 13 7 7 R13 13 7 7"},
    {L"Decor", L"M4 20 L8 12 L16 12 L20 4 C4 20 1.6 C20 4 1.6"},
    {L"People", L"C12 8 4 M5 21 L6 16 L9 14 L15 14 L18 16 L19 21"},
    {L"Logic", L"R3 4 7 6 R14 14 7 6 M10 7 L17.5 7 L17.5 14"},
    {L"World", L"C12 12 9 M3 12 L21 12 M12 3 L8 8 L8 16 L12 21 L16 16 L16 8 Z"},
    {L"Plan", L"R3 4 18 16 M9 4 L9 20 M9 12 L21 12"},
    {L"Split", L"R3 4 18 16 M12 4 L12 20"},
    {L"3D", L"M12 3 L20 7 L20 17 L12 21 L4 17 L4 7 Z M4 7 L12 11 L20 7 M12 11 L12 21"},
    {L"Open", L"M3 19 L3 6 L9 6 L11 8 L20 8 L20 11 M3 19 L6 11 L22 11 L19 19 Z"},
    {L"Save", L"M4 4 L17 4 L20 7 L20 20 L4 20 Z R8 4 8 5 R7 13 10 7"},
    {L"Layout", L"R3 4 18 16 M3 9 L21 9 M9 9 L9 20"},
    {L"More", L"R3 7 13 12 M8 7 L8 4 L21 4 L21 15 L16 15 M3 11 L16 11"},
    {L"Simulate", L"C12 12 9 M10 8 L16 12 L10 16 Z"},
    {L"Stop", L"C12 12 9 R9 9 6 6"},
};
inline bool drawIcon(HDC dc, const std::wstring &name, RECT box, COLORREF color) {
  const Icon *found = nullptr;
  for (const auto &icon : icons)
    if (name == icon.name) {
      found = &icon;
      break;
    }
  if (!found)
    return false;
  ui::wakePlus();
  Gdiplus::Graphics g(dc);
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  const float size = float(std::min(box.right - box.left, box.bottom - box.top)), scale = size / 24.f;
  g.TranslateTransform((box.left + box.right - size) / 2.f, (box.top + box.bottom - size) / 2.f);
  g.ScaleTransform(scale, scale);
  Gdiplus::Pen pen(Gdiplus::Color(255, GetRValue(color), GetGValue(color), GetBValue(color)), 1.7f);
  pen.SetLineJoin(Gdiplus::LineJoinRound);
  pen.SetStartCap(Gdiplus::LineCapRound), pen.SetEndCap(Gdiplus::LineCapRound);
  std::wistringstream in(found->path);
  Gdiplus::GraphicsPath path, solid; // solid: the shapes with an inside, washed with a little of the same colour
  std::vector<Gdiplus::PointF> run;
  Gdiplus::PointF at{};
  std::wstring token0;
  while (in >> token0) {
    const wchar_t command = token0[0];
    if (command == L'Z') {
      path.CloseFigure();
      if (run.size() > 2)
        solid.AddPolygon(run.data(), int(run.size()));
      continue;
    }
    float v[5]{};
    v[0] = std::stof(token0.substr(1));
    const int count = command == L'M' || command == L'L' ? 2 : command == L'C' ? 3 : command == L'R' ? 4 : 5;
    for (int i = 1; i < count; ++i)
      in >> v[i];
    if (command == L'M') {
      path.StartFigure();
      at = {v[0], v[1]};
      run.assign(1, at);
    } else if (command == L'L') {
      path.AddLine(at, Gdiplus::PointF{v[0], v[1]});
      at = {v[0], v[1]};
      run.push_back(at);
    } else {
      path.StartFigure();
      if (command == L'C')
        path.AddEllipse(v[0] - v[2], v[1] - v[2], v[2] * 2, v[2] * 2), solid.AddEllipse(v[0] - v[2], v[1] - v[2], v[2] * 2, v[2] * 2);
      else if (command == L'R')
        path.AddRectangle(Gdiplus::RectF{v[0], v[1], v[2], v[3]}), solid.AddRectangle(Gdiplus::RectF{v[0], v[1], v[2], v[3]});
      else
        path.AddArc(v[0] - v[2], v[1] - v[2], v[2] * 2, v[2] * 2, v[3], v[4]);
      path.StartFigure();
    }
  }
  solid.SetFillMode(Gdiplus::FillModeWinding);
  Gdiplus::SolidBrush wash(Gdiplus::Color(56, GetRValue(color), GetGValue(color), GetBValue(color)));
  g.FillPath(&wash, &solid);
  g.DrawPath(&pen, &path);
  return true;
}

// ---- A floating panel is the same controls moved into a second window. layout() never has to know:
// it places a floating panel's controls thirty thousand pixels off to the right, and placeControl takes
// that as "you belong in the other window now". Silly? Yes. Did it save rewriting a hundred rows? Also yes.
constexpr int FloatBase = 30000, FloatStride = 4000;
inline HWND editor = nullptr;
inline HWND floats[2]{}; // 0 tools, 1 inspector
// The inspector's rows were all measured for a 312-wide panel. Rather than rewrite a hundred of them, a wider
// panel simply stretches everything placed while layout() is working on it.
inline float stretch = 1.f;
inline int stretchFrom = 0;
inline void widen(int &x, int &width) {
  if (stretch == 1.f)
    return;
  const int right = stretchFrom + int((x - stretchFrom + width) * stretch);
  x = stretchFrom + int((x - stretchFrom) * stretch);
  width = right - x;
}
inline void rehome(HWND h, int &x) {
  if (!editor)
    return;
  HWND parent = GetParent(h);
  if (parent != editor && parent != floats[0] && parent != floats[1])
    return; // lives inside the tool shelf or the field form: those move house with their owner
  HWND want = editor;
  if (x >= FloatBase) {
    const int which = std::min(1, (x - FloatBase) / FloatStride);
    x -= FloatBase + which * FloatStride;
    if (floats[which])
      want = floats[which];
  }
  if (parent != want)
    SetParent(h, want);
}
// A hundred places ask the main window for a button by number. A button on a floating panel is not the
// main window's child any more, so they all get told to look in the other rooms too.
inline HWND item(HWND parent, int id) {
  HWND found = ::GetDlgItem(parent, id);
  if (!found && parent == editor && editor)
    for (HWND room : floats)
      if (room && (found = ::GetDlgItem(room, id)))
        break;
  return found;
}
// ---- Smoothness. Draw into a spare bitmap and slap it on in one go, so nothing is ever seen half painted.
struct Buffered {
  DRAWITEMSTRUCT item;
  HDC real;
  HBITMAP bitmap = nullptr;
  HGDIOBJ old = nullptr;
  explicit Buffered(const DRAWITEMSTRUCT &from) : item(from), real(from.hDC) {
    const int w = from.rcItem.right - from.rcItem.left, h = from.rcItem.bottom - from.rcItem.top;
    if (w <= 0 || h <= 0)
      return;
    item.hDC = CreateCompatibleDC(real);
    bitmap = CreateCompatibleBitmap(real, w, h);
    old = SelectObject(item.hDC, bitmap);
    SetViewportOrgEx(item.hDC, -from.rcItem.left, -from.rcItem.top, nullptr);
  }
  ~Buffered() {
    if (!bitmap)
      return;
    BitBlt(real, item.rcItem.left, item.rcItem.top, item.rcItem.right - item.rcItem.left, item.rcItem.bottom - item.rcItem.top,
           item.hDC, item.rcItem.left, item.rcItem.top, SRCCOPY);
    SelectObject(item.hDC, old);
    DeleteObject(bitmap);
    DeleteDC(item.hDC);
  }
};
// While layout() is shuffling controls about, they move without painting; one repaint at the end shows the result.
inline bool arranging = false;
struct Arranging {
  bool was = arranging;
  Arranging() { arranging = true; }
  ~Arranging() { arranging = was; }
};

// ---- The kit: the other windows were each built by hand in a different decade. This dresses any of them in
// the main window's clothes: same type, flat buttons and ticks, dark fields and lists, same background.
inline HFONT kitFont(int size = 15, int weight = FW_SEMIBOLD) {
  static std::map<std::pair<int, int>, HFONT> made;
  HFONT &f = made[{size, weight}];
  if (!f)
    f = CreateFontW(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  return f;
}
inline HBRUSH brushFor(COLORREF c) {
  static std::map<COLORREF, HBRUSH> made;
  HBRUSH &b = made[c];
  if (!b)
    b = CreateSolidBrush(c);
  return b;
}
inline LRESULT CALLBACK kitButton(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_NCDESTROY)
    RemoveWindowSubclass(h, kitButton, 1);
  if (m == WM_ERASEBKGND)
    return 1;
  if (m == WM_MOUSEMOVE && ui::hotControl != h) {
    HWND old = ui::hotControl;
    ui::hotControl = h;
    if (old && IsWindow(old))
      InvalidateRect(old, nullptr, FALSE);
    InvalidateRect(h, nullptr, FALSE);
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0};
    TrackMouseEvent(&track);
  }
  if (m == WM_MOUSELEAVE && ui::hotControl == h) {
    ui::hotControl = nullptr;
    InvalidateRect(h, nullptr, FALSE);
  }
  if (m == WM_PAINT) {
    PAINTSTRUCT ps{};
    HDC screen = BeginPaint(h, &ps);
    {
      DRAWITEMSTRUCT whole{};
      whole.hDC = screen;
      GetClientRect(h, &whole.rcItem);
      const Buffered buffered(whole);
      HDC dc = buffered.item.hDC;
      RECT r = buffered.item.rcItem;
      const LONG type = GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK;
      const bool tick = type == BS_CHECKBOX || type == BS_AUTOCHECKBOX || type == BS_AUTORADIOBUTTON || type == BS_RADIOBUTTON;
      const bool hot = ui::hotControl == h, down = SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED,
                 off = !IsWindowEnabled(h), on = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED,
                 focus = GetFocus() == h;
      wchar_t text[256]{};
      GetWindowTextW(h, text, 256);
      FillRect(dc, &r, brushFor(ui::Paper));
      SetBkMode(dc, TRANSPARENT);
      const int room = r.right - r.left - (tick ? 22 : 6);
      for (int size = 14; size >= 11; --size) { // shrink before cutting a word off
        SelectObject(dc, kitFont(size, FW_NORMAL));
        SIZE need{};
        GetTextExtentPoint32W(dc, text, int(wcslen(text)), &need);
        if (need.cx <= room)
          break;
      }
      SetTextColor(dc, off ? ui::InkFaint : ui::Ink);
      if (tick) {
        const int mid = (r.bottom - r.top) / 2;
        RECT box{r.left, mid - 8, r.left + 16, mid + 8};
        ui::roundBox(dc, box, on ? ui::SageEdge : ui::Field, on ? ui::SageEdge : hot ? ui::Glow : ui::FieldEdge, 6);
        if (on) {
          auto pen = CreatePen(PS_SOLID, 2, ui::Paper);
          auto old = SelectObject(dc, pen);
          MoveToEx(dc, box.left + 4, box.top + 8, nullptr), LineTo(dc, box.left + 7, box.top + 11), LineTo(dc, box.left + 12, box.top + 5);
          SelectObject(dc, old);
          DeleteObject(pen);
        }
        RECT words{box.right + 5, r.top, r.right, r.bottom};
        DrawTextW(dc, text, -1, &words, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      } else {
        const COLORREF face = down ? ui::Sage : hot ? ui::SageWash : ui::Sand;
        ui::roundBox(dc, r, face, focus || hot ? ui::Glow : ui::SandEdge, 10);
        SetTextColor(dc, off ? ui::InkFaint : down ? ui::SageInk : ui::Ink);
        DrawTextW(dc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      }
    }
    EndPaint(h, &ps);
    return 0;
  }
  const LRESULT result = DefSubclassProc(h, m, w, l);
  if (m == BM_SETCHECK || m == BM_SETSTATE || m == WM_SETTEXT || m == WM_ENABLE || m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_LBUTTONUP)
    InvalidateRect(h, nullptr, FALSE);
  return result;
}
// A plain list box paints its pick in 1995 blue, straight to the screen, whenever it likes. So: hush its own
// drawing while it handles the click, then paint the whole list ourselves, once.
inline LRESULT CALLBACK kitList(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_NCDESTROY)
    RemoveWindowSubclass(h, kitList, 3);
  if (m == WM_ERASEBKGND)
    return 1;
  if (m == WM_PAINT) {
    PAINTSTRUCT ps{};
    HDC screen = BeginPaint(h, &ps);
    {
      DRAWITEMSTRUCT whole{};
      whole.hDC = screen;
      GetClientRect(h, &whole.rcItem);
      const Buffered buffered(whole);
      HDC dc = buffered.item.hDC;
      const RECT r = buffered.item.rcItem;
      FillRect(dc, &r, brushFor(ui::Field));
      SetBkMode(dc, TRANSPARENT);
      SelectObject(dc, kitFont(15, FW_NORMAL));
      const int count = int(SendMessageW(h, LB_GETCOUNT, 0, 0));
      for (int i = int(SendMessageW(h, LB_GETTOPINDEX, 0, 0)); i >= 0 && i < count; ++i) {
        RECT row{};
        if (SendMessageW(h, LB_GETITEMRECT, i, reinterpret_cast<LPARAM>(&row)) == LB_ERR || row.top >= r.bottom)
          break;
        const bool picked = SendMessageW(h, LB_GETSEL, i, 0) > 0;
        if (picked) {
          RECT pill{row.left + 2, row.top, row.right - 2, row.bottom};
          ui::roundBox(dc, pill, ui::Sage, ui::Sage, 8);
        }
        const int length = int(SendMessageW(h, LB_GETTEXTLEN, i, 0));
        std::wstring text(size_t(std::max(0, length)) + 1, L'\0');
        SendMessageW(h, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text.data()));
        SetTextColor(dc, picked ? ui::SageInk : ui::Ink);
        row.left += 8;
        DrawTextW(dc, text.c_str(), -1, &row, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
      }
    }
    EndPaint(h, &ps);
    return 0;
  }
  const bool draws = m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_KEYDOWN || m == LB_SETCURSEL || m == LB_SETSEL ||
                     m == WM_VSCROLL || m == WM_HSCROLL || m == WM_MOUSEWHEEL || m == WM_SETFOCUS || m == WM_KILLFOCUS ||
                     (m == WM_MOUSEMOVE && (w & MK_LBUTTON));
  if (!draws || !IsWindowVisible(h))
    return DefSubclassProc(h, m, w, l);
  DefWindowProcW(h, WM_SETREDRAW, FALSE, 0);
  const LRESULT result = DefSubclassProc(h, m, w, l);
  DefWindowProcW(h, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(h, nullptr, FALSE);
  return result;
}
// The stock slider is a groove and a pointy thumb. Ours is a bar that fills. Windows still does the dragging;
// we only paint, and we paint to where Windows thinks the thumb is, so the hand and the eye agree.
inline LRESULT CALLBACK kitSlider(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_NCDESTROY)
    RemoveWindowSubclass(h, kitSlider, 4);
  if (m == WM_ERASEBKGND)
    return 1;
  if (m == WM_PAINT) {
    PAINTSTRUCT ps{};
    HDC screen = BeginPaint(h, &ps);
    {
      DRAWITEMSTRUCT whole{};
      whole.hDC = screen;
      GetClientRect(h, &whole.rcItem);
      const Buffered buffered(whole);
      HDC dc = buffered.item.hDC;
      const RECT r = buffered.item.rcItem;
      RECT thumb{};
      SendMessageW(h, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
      // On the top bands the slider sits on header colour, elsewhere on paper.
      RECT placed = r;
      MapWindowPoints(h, GetParent(h), reinterpret_cast<POINT *>(&placed), 2);
      FillRect(dc, &r, brushFor(GetParent(h) == editor && placed.top < 94 ? ui::Header : ui::Paper));
      const COLORREF tone = placed.top < 94 ? ui::SageEdge : ui::pageInk(ui::pageNow);
      const int mid = (r.bottom + r.top) / 2, half = std::min(9L, (r.bottom - r.top) / 2);
      RECT track{r.left + 2, mid - half, r.right - 2, mid + half};
      ui::roundBox(dc, track, ui::Field, GetFocus() == h ? ui::Glow : ui::FieldEdge, 10);
      const int at = std::clamp(int((thumb.left + thumb.right) / 2), int(track.left) + 6, int(track.right) - 6);
      RECT filled{track.left + 1, track.top + 1, at, track.bottom - 1};
      if (filled.right > filled.left + 3)
        ui::roundBox(dc, filled, ui::mix(ui::Field, tone, .5f), ui::mix(ui::Field, tone, .5f), 8);
      RECT knob{at - 3, track.top - 1, at + 3, track.bottom + 1};
      ui::roundBox(dc, knob, tone, tone, 5);
    }
    EndPaint(h, &ps);
    return 0;
  }
  const LRESULT result = DefSubclassProc(h, m, w, l);
  if (m == TBM_SETPOS || m == TBM_SETRANGE || m == TBM_SETRANGEMAX || m == WM_MOUSEMOVE || m == WM_LBUTTONDOWN ||
      m == WM_LBUTTONUP || m == WM_KEYDOWN || m == WM_MOUSEWHEEL || m == WM_SETFOCUS || m == WM_KILLFOCUS)
    InvalidateRect(h, nullptr, FALSE);
  return result;
}
inline void barSlider(HWND child) {
  wchar_t kind[32]{};
  GetClassNameW(child, kind, 32);
  if (_wcsicmp(kind, TRACKBAR_CLASSW) == 0)
    SetWindowSubclass(child, kitSlider, 4, 0);
}
inline LRESULT CALLBACK kitRoom(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_NCDESTROY)
    RemoveWindowSubclass(h, kitRoom, 2);
  if (m == WM_ERASEBKGND) {
    RECT r{};
    GetClientRect(h, &r);
    FillRect(reinterpret_cast<HDC>(w), &r, brushFor(ui::Paper));
    return 1;
  }
  if (m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORBTN || m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX) {
    const bool field = m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX;
    HDC dc = reinterpret_cast<HDC>(w);
    SetTextColor(dc, field ? ui::Ink : ui::InkSoft);
    SetBkColor(dc, field ? ui::Field : ui::Paper);
    return reinterpret_cast<LRESULT>(brushFor(field ? ui::Field : ui::Paper));
  }
  return DefSubclassProc(h, m, w, l);
}
inline void kit(HWND window) {
  SetWindowSubclass(window, kitRoom, 2, 0);
  EnumChildWindows(window, [](HWND child, LPARAM) -> BOOL {
    barSlider(child);
    wchar_t kind[48]{};
    GetClassNameW(child, kind, 48);
    const LONG style = GetWindowLongW(child, GWL_STYLE);
    if (!GetPropW(child, L"RMKit")) {
      SetPropW(child, L"RMKit", reinterpret_cast<HANDLE>(1));
      if (!_wcsicmp(kind, L"Button")) {
        const LONG type = style & BS_TYPEMASK;
        if (type != BS_OWNERDRAW && type != BS_GROUPBOX)
          SetWindowSubclass(child, kitButton, 1, 0);
      } else if (!_wcsicmp(kind, L"ComboBox"))
        ui::cosy(child, 3);
      else if ((!_wcsicmp(kind, L"Edit") || !_wcsicmp(kind, L"ListBox")) && (style & WS_BORDER))
        ui::cosy(child, 2);
      if (!_wcsicmp(kind, L"ListBox") && !(style & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE)))
        SetWindowSubclass(child, kitList, 3, 0);
      if (!_wcsicmp(kind, L"Static") || !_wcsicmp(kind, L"Edit") || !_wcsicmp(kind, L"ListBox") ||
          !_wcsicmp(kind, L"ComboBox") || !_wcsicmp(kind, L"Button"))
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(kitFont(15, FW_NORMAL)), TRUE);
    }
    if (!_wcsicmp(kind, L"Edit") || !_wcsicmp(kind, L"ComboBox"))
      SetWindowTheme(child, themes[current].dark ? L"DarkMode_CFD" : L"CFD", nullptr);
    else
      dressControl(child);
    return TRUE;
  }, 0);
  SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

// ---- Every window the Builder opens gets the coat the moment it is shown. One hook beats
// remembering to do it in nine places.
inline LRESULT CALLBACK dressHook(int code, WPARAM w, LPARAM l) {
  if (code == HC_ACTION) {
    auto *m = reinterpret_cast<CWPRETSTRUCT *>(l);
    if (m->message == WM_SHOWWINDOW && m->wParam && !(GetWindowLongPtrW(m->hwnd, GWL_STYLE) & WS_CHILD) &&
        (GetWindowLongPtrW(m->hwnd, GWL_STYLE) & WS_CAPTION)) {
      dressWindow(m->hwnd);
      wchar_t name[48]{};
      GetClassNameW(m->hwnd, name, 48);
      // The main window and its floating panels dress themselves; system dialogs keep their own manners.
      if (std::wstring_view(name).starts_with(L"RawMetal") && std::wstring_view(name) != L"RawMetalNativeEditor" &&
          std::wstring_view(name) != L"RawMetalDockFloat")
        kit(m->hwnd);
    }
  }
  return CallNextHookEx(nullptr, code, w, l);
}
inline void dressEverything() {
  static thread_local HHOOK hook = nullptr;
  if (!hook)
    hook = SetWindowsHookExW(WH_CALLWNDPROCRET, dressHook, nullptr, GetCurrentThreadId());
}

// ---- The card you look at while the Builder builds itself. Better than watching 150 buttons arrive one by one.
inline HWND splash = nullptr;
inline std::wstring splashStep;
inline LRESULT CALLBACK splashProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_PAINT) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(h, &ps);
    RECT r{};
    GetClientRect(h, &r);
    ui::roundBox(dc, r, ui::Paper, ui::PaperEdge, 2);
    RECT band{1, 1, r.right - 1, 5};
    auto accent = CreateSolidBrush(ui::Terracotta);
    FillRect(dc, &band, accent);
    DeleteObject(accent);
    SetBkMode(dc, TRANSPARENT);
    auto big = CreateFontW(-28, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    auto minor = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    auto old = SelectObject(dc, big);
    SetTextColor(dc, ui::Ink);
    RECT title{28, 34, r.right - 20, 74};
    DrawTextW(dc, L"Raw Metal Campaign Builder", -1, &title, DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, minor);
    SetTextColor(dc, ui::InkSoft);
    RECT step{28, 86, r.right - 20, 112};
    DrawTextW(dc, splashStep.c_str(), -1, &step, DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(big);
    DeleteObject(minor);
    EndPaint(h, &ps);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
inline void boot(const wchar_t *step) {
  splashStep = step;
  if (!splash) {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_APPSTARTING);
    wc.lpfnWndProc = splashProc;
    wc.lpszClassName = L"RawMetalSplash";
    RegisterClassW(&wc);
    const int w = 520, h = 150;
    splash = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"Raw Metal Campaign Builder", WS_POPUP,
                             (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h,
                             nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(splash, SW_SHOW);
  }
  RedrawWindow(splash, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
  MSG msg{};
  while (PeekMessageW(&msg, splash, 0, 0, PM_REMOVE))
    DispatchMessageW(&msg); // keeps Windows from calling us "Not responding" over a one-second wait
}
inline void booted() {
  if (splash)
    DestroyWindow(splash);
  splash = nullptr;
}
} // namespace skin
#define GetDlgItem skin::item
