  // ---- The dock. Four panels: tools, inspector, plan, 3D. The two side ones can swap sides, tuck into an
  // edge tab, close, or float off to another monitor. The two pictures can trade places and share the
  // middle however you like. layout() asks this file where everything goes; it does not argue back.
  enum { PanelTools = 0, PanelInspector = 1, PanelPlan = 2, PanelView = 3 };
  struct Dock {
    bool toolsRight = false, viewsSwapped = false, mapTab = false;
    bool tucked[2]{}, shut[2]{}, floating[2]{};
    float split = .5f;
    int width[2] = {260, 328}; // each side column, dragged by its inner edge
    RECT floatAt[2]{};         // where a floating panel was last left
    bool restore[2]{};         // float it again once the window is up
    int sizing = -1;           // the side column being dragged
    // This pass's geometry, written by dockFrame() and read by layout() and the painter.
    RECT side[2]{}, view[2]{}, splitter{};
    int dragging = -1;
    bool splitting = false;
    HWND drop = nullptr;
    bool persist = false; // only a person's session writes layout.txt; tests keep their paws off it
  } dock;
  static constexpr int SideLeast[2] = {196, 290}, SideMost[2] = {460, 640};
  // The width the panel's controls get: the column (or its floating window) less the padding.
  int sideContentWidth(int p) const {
    int width = dock.width[p];
    if (dock.floating[p] && skin::floats[p]) {
      RECT r{};
      GetClientRect(skin::floats[p], &r);
      width = std::max(int(r.right), SideLeast[p]);
    }
    return width - 16;
  }
  static constexpr int TitleHeight = 32, DockTop = 100;

  bool sideShown(int p) const { return !dock.shut[p] && !dock.tucked[p]; }
  bool sideOnRight(int p) const { return (p == PanelInspector) != dock.toolsRight; }
  // Where the content of a side panel starts. A floating panel gets pretend coordinates (see skin::rehome).
  POINT sideContent(int p) const {
    if (dock.floating[p])
      return {skin::FloatBase + p * skin::FloatStride + 8, 8 + TitleHeight + 4};
    return {dock.side[p].left + 8, dock.side[p].top + TitleHeight + 6};
  }
  int sideBottom(int p, int h) const {
    if (!dock.floating[p])
      return h - 52;
    RECT r{};
    GetClientRect(skin::floats[p], &r);
    return std::max(520L, r.bottom - 4);
  }
  void dockFrame(int w, int h) {
    int used[2]{}; // left column, right column
    for (int p : {0, 1}) {
      const bool right = sideOnRight(p);
      const int width = dock.shut[p] || dock.floating[p] ? 0 : dock.tucked[p] ? 30 : std::clamp(dock.width[p], SideLeast[p], std::max(SideLeast[p], std::min(SideMost[p], w / 3)));
      used[right] = width;
      const int x = right ? w - 8 - width : 8;
      dock.side[p] = RECT{x, DockTop, x + width, h - 46};
    }
    const int x0 = 8 + (used[0] ? used[0] + 8 : 0), x1 = w - 8 - (used[1] ? used[1] + 8 : 0);
    const int middle = std::max(200, x1 - x0), bottom = std::max(DockTop + 120, h - 108);
    dock.view[0] = dock.view[1] = dock.splitter = RECT{};
    if (viewMode == 1)
      dock.view[0] = RECT{x0, DockTop, x0 + middle, bottom};
    else if (viewMode == 2)
      dock.view[1] = RECT{x0, DockTop, x0 + middle, bottom};
    else {
      const int first = dock.viewsSwapped ? 1 : 0;
      const float share = dock.viewsSwapped ? 1.f - dock.split : dock.split;
      const int a = std::clamp(int((middle - 8) * share), 120, std::max(120, middle - 128));
      dock.view[first] = RECT{x0, DockTop, x0 + a, bottom};
      dock.view[1 - first] = RECT{x0 + a + 8, DockTop, x0 + middle, bottom};
      dock.splitter = RECT{x0 + a, DockTop, x0 + a + 8, bottom};
    }
  }
  // The tabs and the three little title buttons of both side panels, and the edge tab of a tucked one.
  void layoutDockTitles() {
    for (int p : {0, 1}) {
      const bool shown = sideShown(p);
      const POINT at = sideContent(p);
      const int y = at.y - TitleHeight - 4;
      const int tabs[2][3] = {{DockToolsTab, DockMapTab, 0}, {InspectorTab, LayerTab, MultiplayerTab}};
      const int narrow = p == PanelTools && sideContentWidth(p) < 220 ? 14 : 0;
      const int widths[2][3] = {{82 - narrow, 72 - narrow, 0}, {80, 68, 94}};
      const int span = sideContentWidth(p);
      int x = at.x - 4;
      for (int i = 0; i < 3; ++i)
        if (HWND b = tabs[p][i] ? GetDlgItem(window, tabs[p][i]) : nullptr) {
          showControl(b, shown);
          if (shown)
            placeControl(b, x, y, widths[p][i], 28, TRUE);
          x += widths[p][i];
        }
      int bx = at.x + span - (p == PanelTools ? 70 : 64);
      const int size = p == PanelTools ? 22 : 21;
      for (int base : {DockFloat0, DockTuck0, DockShut0}) {
        HWND b = GetDlgItem(window, base + p);
        showControl(b, shown);
        if (shown)
          placeControl(b, bx, y + 3, size, 22, TRUE);
        bx += size + 1;
      }
      HWND strip = GetDlgItem(window, DockStrip0 + p);
      showControl(strip, dock.tucked[p] && !dock.shut[p] && !dock.floating[p]);
      if (dock.tucked[p] && !dock.shut[p] && !dock.floating[p])
        placeControl(strip, dock.side[p].left, dock.side[p].top, 30, 130, TRUE);
    }
  }
  void paintDock(HDC dc, const RECT &client) {
    auto fill = [&](RECT r, COLORREF c) {
      auto brush = CreateSolidBrush(c);
      FillRect(dc, &r, brush);
      DeleteObject(brush);
    };
    fill(RECT{0, 0, client.right, 94}, ui::Header);
    fill(RECT{0, 30, client.right, 31}, ui::HeaderLine);
    fill(RECT{0, 94, client.right, 95}, ui::HeaderLine);
    for (int x : toolbarBreaks)
      fill(RECT{x, 42, x + 1, 82}, ui::HeaderLine);
    SetBkMode(dc, TRANSPARENT);
    auto card = [&](const RECT &r) {
      if (r.right <= r.left)
        return;
      ui::roundBox(dc, r, ui::Paper, ui::PaperEdge, 14);
      RECT strip{r.left + 1, r.top + 1, r.right - 1, r.top + TitleHeight};
      fill(strip, ui::Header);
      fill(RECT{r.left + 1, strip.bottom, r.right - 1, strip.bottom + 1}, ui::HeaderLine);
    };
    for (int p : {0, 1})
      if (sideShown(p) && !dock.floating[p])
        card(dock.side[p]);
    const wchar_t *names[2] = {L"Plan (2D)", L"3D view"};
    for (int i : {0, 1}) {
      card(dock.view[i]);
      if (dock.view[i].right <= dock.view[i].left)
        continue;
      RECT title{dock.view[i].left + 12, dock.view[i].top + 1, dock.view[i].right - 8, dock.view[i].top + TitleHeight};
      SelectObject(dc, buttonFont);
      SetTextColor(dc, ui::Ink);
      DrawTextW(dc, names[i], -1, &title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
      SIZE wide_{};
      GetTextExtentPoint32W(dc, names[i], int(wcslen(names[i])), &wide_);
      fill(RECT{title.left, title.top + 1, title.left + wide_.cx, title.top + 3}, ui::SageEdge);
    }
    ui::roundBox(dc, RECT{8, client.bottom - 41, client.right - 8, client.bottom - 7}, ui::Paper, ui::PaperEdge, 14);
  }
  void paintCaptions(HDC dc, int fromX, int toX) {
    SetBkMode(dc, TRANSPARENT);
    for (size_t i = 0; i < captions.size(); ++i) {
      auto &[box, text] = captions[i];
      if (box.left < fromX || box.left >= toX)
        continue;
      const bool heading = i == headingCaption;
      RECT q = box;
      OffsetRect(&q, -fromX, 0);
      if (heading)
        q.bottom += 8;
      SelectObject(dc, heading ? headingFont : buttonFont);
      SetTextColor(dc, heading ? ui::Ink : ui::InkSoft);
      DrawTextW(dc, text.c_str(), int(text.size()), &q, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
  }

  // Every button the dock or the top bar owns, drawn flat. Returns false for everyone else's.
  bool drawDockButton(const DRAWITEMSTRUCT *d) {
    const int id = int(d->CtlID);
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    const bool hot = ui::hotControl == d->hwndItem, pressed = d->itemState & ODS_SELECTED;
    auto fill = [&](RECT q, COLORREF c) {
      auto brush = CreateSolidBrush(c);
      FillRect(dc, &q, brush);
      DeleteObject(brush);
    };
    auto words = [&](const std::wstring &text, RECT q, COLORREF c, HFONT f, UINT how = DT_CENTER) {
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, c);
      SelectObject(dc, f);
      DrawTextW(dc, text.c_str(), int(text.size()), &q, how | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    if (id >= DockTheme0 && id < DockTheme0 + skin::ThemeCount) {
      const auto &t = skin::themes[id - DockTheme0];
      fill(r, ui::Header);
      RECT ring{r.left + 1, r.top + 1, r.right - 1, r.bottom - 1};
      const bool chosen = skin::current == id - DockTheme0;
      ui::roundBox(dc, ring, t.paper, chosen ? ui::Ink : hot ? ui::Glow : ui::HeaderLine, 8, chosen ? 2 : 1);
      const int third = (ring.right - ring.left - 8) / 3;
      RECT stripe{ring.left + 4, ring.top + 5, ring.left + 4 + third, ring.bottom - 5};
      for (COLORREF c : {t.ink, id - DockTheme0 == 4 ? t.chosen : t.accent, t.play}) {
        fill(stripe, c);
        OffsetRect(&stripe, third, 0);
      }
      return true;
    }
    // Toolbar: a line icon over a word.
    const wchar_t *tool_ = id == Undo ? L"Undo" : id == Redo ? L"Redo" : id == PlanOnly ? L"2D" : id == Dual ? L"2D+3D" : id == ViewOnly ? L"3D"
                           : id == Save ? L"Save" : id == Open ? L"Open" : id == DockLayoutMenu ? L"Layout" : id == DockWindows ? L"More"
                           : id == 960 ? (label(d->hwndItem).starts_with(L"\u25A0") ? L"Stop" : L"Simulate")
                           : id >= GroupBase && id < GroupBase + 5 ? groupNames[id - GroupBase] : nullptr;
    if (tool_) {
      fill(r, ui::Header);
      const bool on = (id == PlanOnly && viewMode == 1) || (id == Dual && viewMode == 0) || (id == ViewOnly && viewMode == 2) ||
                      (id >= GroupBase && id < GroupBase + 5 && id - GroupBase == group) || (id == 960 && std::wstring(tool_) == L"Stop");
      const bool idle = (id == Undo && history.empty()) || (id == Redo && future.empty());
      const int page = id >= GroupBase && id < GroupBase + 5 ? id - GroupBase : -1;
      const COLORREF wash = page >= 0 ? ui::mix(ui::Header, ui::pageInk(page), on ? .34f : .16f) : on ? ui::Sage : ui::SageWash;
      if (on || (hot && !idle))
        ui::roundBox(dc, r, wash, wash, 14);
      const COLORREF ink = idle ? ui::InkFaint : page >= 0 ? ui::pageInk(page) : on ? ui::SageInk : ui::Ink;
      skin::drawIcon(dc, id == PlanOnly ? L"Plan" : id == Dual ? L"Split" : tool_, RECT{r.left, r.top + 6 + pressed, r.right, r.top + 30 + pressed}, ink);
      words(tool_, RECT{r.left, r.top + 32, r.right, r.bottom - 2}, idle ? ui::InkFaint : on ? ui::SageInk : ui::InkSoft, smallFont);
      return true;
    }
    if (id >= DockMenu0 && id < DockMenu0 + 5) {
      fill(r, hot ? ui::SageWash : ui::Header);
      words(label(d->hwndItem), r, hot ? ui::Ink : ui::InkSoft, smallFont);
      return true;
    }
    const bool tabButton = id == DockToolsTab || id == DockMapTab || id == InspectorTab || id == LayerTab || id == MultiplayerTab;
    if (tabButton) {
      const bool on = id == DockToolsTab ? !dock.mapTab : id == DockMapTab ? dock.mapTab
                      : id == InspectorTab ? !layersDock && !multiplayerDock : id == LayerTab ? layersDock && !multiplayerDock : multiplayerDock;
      fill(r, ui::Header);
      if (on) {
        ui::roundBox(dc, RECT{r.left, r.top, r.right, r.bottom + 8}, ui::Paper, ui::Paper, 12);
        fill(RECT{r.left + 8, r.top, r.right - 8, r.top + 2}, ui::SageEdge);
      }
      words(label(d->hwndItem), r, on || hot ? ui::Ink : ui::InkSoft, smallFont);
      return true;
    }
    if (id >= DockFloat0 && id <= DockShut1) {
      fill(r, ui::Header);
      if (hot)
        ui::roundBox(dc, r, ui::SageWash, ui::SageWash, 6);
      auto pen = CreatePen(PS_SOLID, 1, hot ? ui::Ink : ui::InkSoft);
      auto old = SelectObject(dc, pen);
      auto hollow = SelectObject(dc, GetStockObject(NULL_BRUSH));
      const int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
      if (id < DockTuck0) { // float: two stacked windows
        Rectangle(dc, cx - 5, cy - 2, cx + 3, cy + 5);
        MoveToEx(dc, cx - 2, cy - 2, nullptr), LineTo(dc, cx - 2, cy - 5), LineTo(dc, cx + 6, cy - 5), LineTo(dc, cx + 6, cy + 2), LineTo(dc, cx + 3, cy + 2);
      } else if (id < DockShut0) { // tuck: a pin
        Rectangle(dc, cx - 3, cy - 5, cx + 4, cy + 1);
        MoveToEx(dc, cx - 5, cy + 1, nullptr), LineTo(dc, cx + 6, cy + 1);
        MoveToEx(dc, cx, cy + 1, nullptr), LineTo(dc, cx, cy + 7);
      } else { // close
        MoveToEx(dc, cx - 4, cy - 4, nullptr), LineTo(dc, cx + 5, cy + 5);
        MoveToEx(dc, cx + 4, cy - 4, nullptr), LineTo(dc, cx - 5, cy + 5);
      }
      SelectObject(dc, hollow), SelectObject(dc, old), DeleteObject(pen);
      return true;
    }
    if (id == DockStrip0 || id == DockStrip1) {
      fill(r, ui::Frame);
      ui::roundBox(dc, r, hot ? ui::SageWash : ui::Paper, ui::PaperEdge, 10);
      LOGFONTW face{};
      GetObjectW(buttonFont, sizeof face, &face);
      face.lfEscapement = face.lfOrientation = 2700;
      auto up = CreateFontIndirectW(&face);
      auto old = SelectObject(dc, up);
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, ui::Ink);
      const std::wstring text = id == DockStrip0 ? L"Tools" : L"Inspector";
      TextOutW(dc, r.left + 22, r.top + 16, text.c_str(), int(text.size()));
      SelectObject(dc, old);
      DeleteObject(up);
      return true;
    }
    if (id == DockGuide) {
      drawGuide(d);
      return true;
    }
    return false;
  }
  // The prompt bar: each "button what-it-does" pair, with the button drawn as a button.
  void drawGuide(const DRAWITEMSTRUCT *d) {
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    FillRect(dc, &r, background);
    SetBkMode(dc, TRANSPARENT);
    std::wistringstream lines(label(d->hwndItem));
    std::wstring line;
    for (int row = 0; std::getline(lines, line); ++row) {
      while (!line.empty() && line.back() == L'\r')
        line.pop_back();
      int x = r.left + 4;
      const int y = r.top + 2 + row * 23;
      auto write = [&](const std::wstring &text, COLORREF c) {
        SelectObject(dc, smallFont);
        SetTextColor(dc, c);
        SIZE size{};
        GetTextExtentPoint32W(dc, text.c_str(), int(text.size()), &size);
        TextOutW(dc, x, y + 2, text.c_str(), int(text.size()));
        x += size.cx;
      };
      for (const wchar_t *device : {L"CONTROLLER", L"KEYBOARD + MOUSE"})
        if (line.starts_with(device)) {
          write(device, ui::Ink);
          x += 12;
          line.erase(0, wcslen(device));
        }
      for (size_t from = 0; from < line.size() && x < r.right;) {
        const size_t to = line.find(L'|', from);
        std::wstring part = line.substr(from, to == std::wstring::npos ? to : to - from);
        from = to == std::wstring::npos ? line.size() : to + 1;
        part.erase(0, part.find_first_not_of(L' '));
        part.erase(part.find_last_not_of(L' ') + 1);
        const std::wstring key = part.substr(0, part.find(L' '));
        static const wchar_t *keys[] = {L"A", L"B", L"X", L"Y", L"LB", L"RB", L"LT", L"RT", L"LT/RT", L"Start", L"View", L"D-pad",
                                        L"F5", L"R", L"E", L"C", L"WASD", L"Wheel", L"Space", L"Escape"};
        if (std::any_of(std::begin(keys), std::end(keys), [&](const wchar_t *k) { return key == k; })) {
          const COLORREF face = key == L"A" ? RGB(88, 184, 100) : key == L"B" ? RGB(218, 82, 80) : key == L"X" ? RGB(74, 144, 226)
                                : key == L"Y" ? RGB(230, 192, 52) : ui::SageEdge;
          SelectObject(dc, smallFont);
          SIZE size{};
          GetTextExtentPoint32W(dc, key.c_str(), int(key.size()), &size);
          RECT chip{x, y, x + std::max(20L, size.cx + 12), y + 20};
          ui::roundBox(dc, chip, face, face, key.size() == 1 ? 20 : 8);
          SetBkMode(dc, TRANSPARENT);
          SetTextColor(dc, RGB(16, 16, 18));
          DrawTextW(dc, key.c_str(), -1, &chip, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
          x = chip.right + 5;
          part.erase(0, key.size());
          part.erase(0, part.find_first_not_of(L' '));
        }
        write(part, ui::InkSoft);
        x += r.right - r.left < 900 ? 8 : 16; // a narrow bar squeezes up rather than cutting a prompt off
      }
    }
  }
  // A tool tile: a line drawing and its name. The old emoji-on-a-biscuit chips are retired with honours.
  void drawToolTile(const DRAWITEMSTRUCT *d, int which, bool on) {
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    auto back = CreateSolidBrush(ui::Paper);
    FillRect(dc, &r, back);
    DeleteObject(back);
    const bool hot = ui::hotControl == d->hwndItem;
    const auto &t = toolInfo[which];
    const COLORREF page = ui::pageInk(t.group), ink = ui::Ink;
    ui::roundBox(dc, r, on ? ui::mix(ui::Sand, page, .32f) : hot ? ui::mix(ui::Sand, page, .14f) : ui::Sand,
                 on ? page : hot ? ui::mix(ui::SandEdge, page, .7f) : ui::SandEdge, 16, on ? 2 : 1);
    RECT picture{r.left, r.top + 8, r.right, r.top + 38};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    if (!skin::drawIcon(dc, t.name, picture, on ? ui::mix(page, ui::Ink, .35f) : page)) {
      SelectObject(dc, chipFont);
      DrawTextW(dc, t.glyph, -1, &picture, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    RECT name{r.left + 4, r.top + 40, r.right - 4, r.bottom - 3};
    SelectObject(dc, smallFont);
    auto text = label(d->hwndItem);
    DrawTextW(dc, text.c_str(), int(text.size()), &name, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  }

  void saveDock() {
    if (!dock.persist)
      return;
    std::ofstream out(root / L"layout.txt");
    out << dock.toolsRight << ' ' << dock.viewsSwapped << ' ' << dock.tucked[0] << ' ' << dock.tucked[1] << ' ' << dock.shut[0] << ' '
        << dock.shut[1] << ' ' << dock.split << ' ' << dock.width[0] << ' ' << dock.width[1];
    for (int p : {0, 1}) {
      RECT r = dock.floatAt[p];
      if (dock.floating[p] && skin::floats[p])
        GetWindowRect(skin::floats[p], &r);
      out << ' ' << (dock.floating[p] || dock.restore[p]) << ' ' << r.left << ' ' << r.top << ' ' << r.right << ' ' << r.bottom;
    }
    out << '\n';
  }
  void loadDock() {
    dock.persist = true;
    std::ifstream in(root / L"layout.txt");
    Dock read;
    if (in >> read.toolsRight >> read.viewsSwapped >> read.tucked[0] >> read.tucked[1] >> read.shut[0] >> read.shut[1] >> read.split) {
      read.persist = true;
      read.split = std::clamp(read.split, .2f, .8f);
      // Older files stop at the split; keep the defaults for whatever they never knew about.
      int width[2];
      if (in >> width[0] >> width[1]) {
        for (int p : {0, 1}) {
          read.width[p] = std::clamp(width[p], SideLeast[p], SideMost[p]);
          RECT r{};
          bool floating = false;
          if (in >> floating >> r.left >> r.top >> r.right >> r.bottom)
            read.floatAt[p] = r, read.restore[p] = floating;
        }
      }
      dock = read;
    }
  }
  void dockChanged() {
    saveDock();
    layout();
  }
  void setTheme(int index) {
    skin::apply(index);
    for (auto [brush, color] : {std::pair{&background, ui::Frame}, std::pair{&panel, ui::Paper}, std::pair{&fieldBrush, ui::Field}}) {
      DeleteObject(*brush);
      *brush = CreateSolidBrush(color);
    }
    skin::darkMenus();
    skin::dressWindow(window);
    auto each = [](HWND child, LPARAM) -> BOOL {
      skin::dressControl(child);
      skin::barSlider(child);
      // A slider remembers the background it was born with until its range is touched. Touch its range.
      wchar_t kind[32]{};
      GetClassNameW(child, kind, 32);
      if (_wcsicmp(kind, TRACKBAR_CLASSW) == 0)
        SendMessageW(child, TBM_SETRANGEMAX, TRUE, SendMessageW(child, TBM_GETRANGEMAX, 0, 0));
      return TRUE;
    };
    EnumChildWindows(window, each, 0);
    for (HWND room : skin::floats)
      if (room) {
        skin::dressWindow(room);
        EnumChildWindows(room, each, 0);
        RedrawWindow(room, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
      }
    if (dock.persist)
      std::ofstream(root / L"theme.txt") << skin::themes[skin::current].word << (skin::picked ? " picked\n" : "\n");
    SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
  }

  static LRESULT CALLBACK floatProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!e || !e->window)
      return DefWindowProcW(h, m, w, l);
    const int p = h == skin::floats[1] ? 1 : 0;
    switch (m) {
    // The controls still think the editor is their parent. Play along: pass their mail on.
    case WM_COMMAND: case WM_DRAWITEM: case WM_MEASUREITEM: case WM_CTLCOLORSTATIC: case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT: case WM_HSCROLL: case WM_NOTIFY: case WM_MOUSEWHEEL:
      return SendMessageW(e->window, m, w, l);
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      HDC dc = BeginPaint(h, &ps);
      RECT r{};
      GetClientRect(h, &r);
      FillRect(dc, &r, e->panel);
      auto band = CreateSolidBrush(ui::Header);
      RECT strip{0, 0, r.right, TitleHeight + 6};
      FillRect(dc, &strip, band);
      DeleteObject(band);
      const int base = skin::FloatBase + p * skin::FloatStride;
      e->paintCaptions(dc, base, base + skin::FloatStride);
      EndPaint(h, &ps);
      return 0;
    }
    case WM_SIZE:
      if (e->dock.floating[p] && e->mapList)
        e->layout();
      return 0;
    case WM_EXITSIZEMOVE:
      GetWindowRect(h, &e->dock.floatAt[p]);
      e->saveDock();
      return 0;
    case WM_CLOSE:
      GetWindowRect(h, &e->dock.floatAt[p]);
      e->dock.floating[p] = false;
      e->layout(); // brings the controls home before the window hides
      ShowWindow(h, SW_HIDE);
      return 0;
    }
    return DefWindowProcW(h, m, w, l);
  }
  void floatPanel(int p, POINT screen) {
    if (!skin::floats[p]) {
      WNDCLASSW wc{};
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpfnWndProc = floatProc;
      wc.lpszClassName = L"RawMetalDockFloat";
      RegisterClassW(&wc);
      skin::floats[p] = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, p ? L"Inspector" : L"Tools",
                                        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, 0, 0, 100, 100,
                                        window, nullptr, wc.hInstance, nullptr);
      SetWindowLongPtrW(skin::floats[p], GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
      skin::dressWindow(skin::floats[p]);
    }
    RECT size{0, 0, dock.width[p], 720};
    AdjustWindowRectEx(&size, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, FALSE, WS_EX_TOOLWINDOW);
    // Back where it was last left, if that is still on a monitor somebody owns.
    const RECT &was = dock.floatAt[p];
    if (was.right > was.left && MonitorFromRect(&was, MONITOR_DEFAULTTONULL)) {
      screen = {was.left, was.top};
      size = RECT{0, 0, was.right - was.left, was.bottom - was.top};
    }
    dock.floating[p] = true;
    dock.shut[p] = dock.tucked[p] = false;
    SetWindowPos(skin::floats[p], HWND_TOP, screen.x, screen.y, size.right - size.left, size.bottom - size.top, SWP_NOACTIVATE);
    ShowWindow(skin::floats[p], dock.persist ? SW_SHOW : SW_SHOWNOACTIVATE);
    layout();
    RedrawWindow(skin::floats[p], nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
  }
  void unfloat(int p) {
    if (!dock.floating[p])
      return;
    GetWindowRect(skin::floats[p], &dock.floatAt[p]);
    dock.floating[p] = false;
    layout();
    ShowWindow(skin::floats[p], SW_HIDE);
    saveDock();
  }
  void restoreFloating() {
    for (int p : {0, 1})
      if (dock.restore[p]) {
        dock.restore[p] = false;
        floatPanel(p, POINT{dock.floatAt[p].left, dock.floatAt[p].top});
      }
  }

  // ---- Dragging a panel: a see-through slab shows where it will land before you let go.
  void showDrop(const RECT &screen) {
    if (!dock.drop) {
      dock.drop = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, L"STATIC", L"",
                                  WS_POPUP | SS_WHITERECT, 0, 0, 10, 10, window, nullptr, GetModuleHandleW(nullptr), nullptr);
      SetLayeredWindowAttributes(dock.drop, 0, 70, LWA_ALPHA);
    }
    SetWindowPos(dock.drop, HWND_TOP, screen.left, screen.top, screen.right - screen.left, screen.bottom - screen.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
  }
  // Where would panel p land with the pointer here? 0 left column, 1 right column, 2 floating, 3 swap views.
  int dropAt(int p, POINT screen, RECT &shown) {
    RECT client{};
    GetClientRect(window, &client);
    POINT at = screen;
    ScreenToClient(window, &at);
    RECT target{};
    int where = -1;
    if (p >= PanelPlan) {
      const RECT &other = dock.view[p == PanelPlan ? 1 : 0];
      if (PtInRect(&other, at))
        target = other, where = 3;
    } else if (!PtInRect(&client, at)) {
      shown = RECT{screen.x - 40, screen.y - 14, screen.x - 40 + dock.width[p], screen.y + 500};
      return 2;
    } else if (at.x < client.right / 4)
      target = RECT{8, DockTop, 8 + dock.width[p], client.bottom - 46}, where = 0;
    else if (at.x > client.right * 3 / 4)
      target = RECT{client.right - 8 - dock.width[p], DockTop, client.right - 8, client.bottom - 46}, where = 1;
    if (where >= 0) {
      MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&target), 2);
      shown = target;
    }
    return where;
  }
  void startDockDrag(int p) {
    dock.dragging = p;
    SetCapture(window);
    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
  }
  void dropPanel(int p, int where, POINT screen) {
    if (where == 3)
      dock.viewsSwapped = !dock.viewsSwapped;
    else if (where == 2) {
      floatPanel(p, POINT{screen.x - 40, screen.y - 14});
      return;
    } else if (where >= 0) {
      dock.toolsRight = (p == PanelTools) == (where == 1);
      unfloat(p);
    }
    dockChanged();
  }
  // Something else grabbed the mouse mid-drag (Alt+Tab, a message box): drop nothing, tidy up.
  void cancelDockDrag() {
    dock.dragging = -1;
    dock.sizing = -1;
    dock.splitting = false;
    if (dock.drop)
      ShowWindow(dock.drop, SW_HIDE);
  }
  bool overSplitter() const {
    POINT at{};
    GetCursorPos(&at);
    ScreenToClient(window, &at);
    return PtInRect(&dock.splitter, at) || edgeAt(at) >= 0;
  }
  // The strip between a side column and the pictures.
  int edgeAt(POINT at) const {
    for (int p : {0, 1}) {
      if (!sideShown(p) || dock.floating[p])
        continue;
      const RECT &r = dock.side[p];
      const int edge = sideOnRight(p) ? r.left - 8 : r.right;
      if (at.x >= edge && at.x < edge + 8 && at.y >= r.top && at.y < r.bottom)
        return p;
    }
    return -1;
  }
  // The main window's mouse, when it is the dock's business. Returns true when it was.
  bool dockMouse(UINT m, LPARAM l) {
    POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)}, screen = at;
    ClientToScreen(window, &screen);
    if (m == WM_LBUTTONDOWN) {
      if (const int p = edgeAt(at); p >= 0) {
        dock.sizing = p;
        SetCapture(window);
        return true;
      }
      if (PtInRect(&dock.splitter, at)) {
        dock.splitting = true;
        SetCapture(window);
        return true;
      }
      for (int i : {0, 1}) {
        RECT title = dock.view[i];
        title.bottom = title.top + TitleHeight;
        if (PtInRect(&title, at)) {
          startDockDrag(PanelPlan + i);
          return true;
        }
      }
      return false;
    }
    if (dock.sizing >= 0) {
      const int p = dock.sizing;
      RECT client{};
      GetClientRect(window, &client);
      const int width = std::clamp(sideOnRight(p) ? int(client.right) - 8 - int(at.x) - 4 : int(at.x) - 8 - 4, SideLeast[p],
                                   std::max(SideLeast[p], std::min(SideMost[p], int(client.right) / 3)));
      if (m == WM_LBUTTONUP) {
        dock.width[p] = width;
        dock.sizing = -1;
        ReleaseCapture();
        if (dock.drop)
          ShowWindow(dock.drop, SW_HIDE);
        dockChanged();
      } else { // a guide line now, one relayout when you let go
        const int x = sideOnRight(p) ? client.right - 8 - width - 4 : 8 + width + 4;
        RECT line{x - 2, DockTop, x + 3, client.bottom - 46};
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&line), 2);
        showDrop(line);
      }
      return true;
    }
    if (dock.splitting) {
      const RECT &a = dock.view[dock.viewsSwapped ? 1 : 0], &b = dock.view[dock.viewsSwapped ? 0 : 1];
      const float share = std::clamp(float(at.x - a.left) / std::max(1L, b.right - a.left), .2f, .8f);
      if (m == WM_LBUTTONUP) {
        dock.split = dock.viewsSwapped ? 1.f - share : share;
        dock.splitting = false;
        ReleaseCapture();
        if (dock.drop)
          ShowWindow(dock.drop, SW_HIDE);
        dockChanged();
      } else {
        const int x = a.left + int(share * (b.right - a.left));
        RECT line{x - 2, a.top, x + 3, a.bottom};
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&line), 2);
        showDrop(line);
      }
      return true;
    }
    if (dock.dragging >= 0) {
      RECT shown{};
      const int p = dock.dragging, where = dropAt(p, screen, shown);
      if (m == WM_LBUTTONUP) {
        dock.dragging = -1;
        ReleaseCapture();
        if (dock.drop)
          ShowWindow(dock.drop, SW_HIDE);
        if (where >= 0)
          dropPanel(p, where, screen);
      } else if (where >= 0)
        showDrop(shown);
      else if (dock.drop)
        ShowWindow(dock.drop, SW_HIDE);
      return true;
    }
    return false;
  }
  // A tab is a button until you drag it, then it is a handle.
  static LRESULT CALLBACK tabDragProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR panelId, DWORD_PTR data) {
    auto *e = reinterpret_cast<Editor *>(data);
    static POINT pressed{};
    if (m == WM_LBUTTONDOWN)
      pressed = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    if (m == WM_MOUSEMOVE && (w & MK_LBUTTON)) {
      if (std::abs(GET_X_LPARAM(l) - pressed.x) + std::abs(GET_Y_LPARAM(l) - pressed.y) > 14) {
        SendMessageW(h, BM_SETSTATE, FALSE, 0);
        ReleaseCapture();
        e->startDockDrag(int(panelId));
        return 0;
      }
    }
    return DefSubclassProc(h, m, w, l);
  }

  void createDockControls() {
    for (auto [id, text] : {std::pair{DockToolsTab, L"Tools"}, std::pair{DockMapTab, L"Map"}, std::pair{DockLayoutMenu, L"Layout"},
                            std::pair{DockStrip0, L"Tools"}, std::pair{DockStrip1, L"Inspector"},
                            std::pair{DockWindows, L"More"}})
      button(text, id);
    for (int id = DockFloat0; id <= DockShut1; ++id)
      button(L"", id);
    static constexpr const wchar_t *menus[] = {L"File", L"Edit", L"View", L"Maps", L"Help"};
    for (int i = 0; i < 5; ++i)
      button(menus[i], DockMenu0 + i);
    for (int i = 0; i < skin::ThemeCount; ++i)
      button(skin::themes[i].name, DockTheme0 + i);
    for (int id : {int(DockToolsTab), int(DockMapTab)})
      SetWindowSubclass(GetDlgItem(window, id), tabDragProc, PanelTools, reinterpret_cast<DWORD_PTR>(this));
    for (int id : {int(InspectorTab), int(LayerTab), int(MultiplayerTab)})
      SetWindowSubclass(GetDlgItem(window, id), tabDragProc, PanelInspector, reinterpret_cast<DWORD_PTR>(this));
  }

  void dockMenu(int which, int anchor) {
    HMENU menu = CreatePopupMenu();
    auto add = [&](int id, const wchar_t *text, bool ticked = false) { AppendMenuW(menu, MF_STRING | (ticked ? MF_CHECKED : 0), UINT_PTR(id), text); };
    auto line = [&] { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
    const bool campaign = campaignLevel() >= 0;
    if (which == 0) {
      add(New, L"New"), add(Open, L"Open...\tCtrl+O"), add(FromCampaign, L"Open from campaign..."), add(Starter, L"Example map"), line();
      add(Save, L"Save\tCtrl+S"), add(Export, L"Save as...");
      if (campaign)
        add(IntoGame, L"Save into the game"), add(BackToOriginal, L"Back to original"), add(ExportChanges, L"Export my changes");
      if (playOut)
        line(), add(FullGame, L"Play in game");
    } else if (which == 1) {
      add(Undo, L"Undo\tCtrl+Z"), add(Redo, L"Redo\tCtrl+Y"), line(), add(Duplicate, L"Copy"), add(Remove, L"Delete\tDel"),
          add(TurnSelected, L"Turn\tR"), line(), add(MakePrefab, L"Make prefab"), add(PlacePrefab, L"Place prefab");
    } else if (which == 2 || which == 5) {
      if (which == 2) {
        add(PlanOnly, L"2D only\tF2", viewMode == 1), add(Dual, L"2D + 3D\tF3", viewMode == 0), add(ViewOnly, L"3D only\tF4", viewMode == 2), line();
        add(SoundToggle, L"Builder sounds", !sfx::muted), add(LightViewButton, L"Light view..."), add(ThirdPersonToggle, L"Play in third person", thirdPersonPlay), line();
      }
      add(DockShow0, L"Tools panel", !dock.shut[0]), add(DockShow1, L"Inspector panel", !dock.shut[1]);
      add(DockFloat0, L"Float the tools panel", dock.floating[0]), add(DockFloat1, L"Float the inspector", dock.floating[1]);
      add(DockSwapSides, L"Tools on the right", dock.toolsRight), add(DockSwapViews, L"3D on the left", dock.viewsSwapped), line();
      add(DockReset, L"Reset layout"), line();
      for (int i = 0; i < skin::ThemeCount; ++i)
        add(DockTheme0 + i, skin::themes[i].name, skin::current == i);
    } else if (which == 3) {
      add(AddMap, L"New map"), add(AddFloor, L"New upper floor"), line(), add(Furnish, L"Add lamps"), add(Outdoors, L"Make outdoors"), line();
      const wchar_t *past[] = {L"Past the edge: woods", L"Past the edge: cavern", L"Past the edge: towers", L"Past the edge: another world", L"Past the edge: nothing"};
      const int now = horizonPick();
      for (int i = 0; i < 5; ++i)
        add(PastTheEdge + i, past[i], now == i);
    } else {
      add(DockMaterials, L"Material maker"), add(DockThings, L"Things on this map"), add(DockSounds, L"Sounds"), add(DockSteps, L"History"), line();
      add(AiManager, L"AI && Entity Manager"), add(AnimatorButton, L"Animator"), add(FilmMaker, L"Filmmaker");
    }
    RECT at{};
    GetWindowRect(GetDlgItem(window, anchor), &at);
    const int picked = int(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, at.left, at.bottom, 0, window, nullptr));
    DestroyMenu(menu);
    if (picked)
      SendMessageW(window, WM_COMMAND, MAKEWPARAM(picked, BN_CLICKED), 0);
  }
  // WM_COMMAND for everything the dock owns. True when it was ours.
  bool dockCommand(int id) {
    if (id >= DockTheme0 && id < DockTheme0 + skin::ThemeCount) {
      skin::picked = true;
      setTheme(id - DockTheme0);
    } else if (id >= DockMenu0 && id < DockMenu0 + 5) {
      dockMenu(id - DockMenu0, id);
    } else if (id == DockLayoutMenu) {
      dockMenu(5, id);
    } else if (id == DockWindows) {
      dockMenu(4, id);
    } else if (id == DockMaterials) {
      openMaterialMaker();
    } else if (id == DockThings) {
      openThings();
    } else if (id == DockSounds) {
      openSounds();
    } else if (id == DockSteps) {
      openSteps();
    } else if (id == DockToolsTab || id == DockMapTab) {
      dock.mapTab = id == DockMapTab;
      layout();
    } else if (id == DockFloat0 || id == DockFloat1) {
      const int p = id - DockFloat0;
      if (dock.floating[p])
        unfloat(p);
      else {
        POINT at{dock.side[p].left, dock.side[p].top};
        ClientToScreen(window, &at);
        floatPanel(p, POINT{at.x + (sideOnRight(p) ? -60 : 60), at.y + 20});
      }
    } else if (id == DockTuck0 || id == DockTuck1) {
      const int p = id - DockTuck0;
      unfloat(p);
      dock.tucked[p] = true;
      dockChanged();
    } else if (id == DockStrip0 || id == DockStrip1) {
      dock.tucked[id - DockStrip0] = false;
      dockChanged();
    } else if (id == DockShut0 || id == DockShut1 || id == DockShow0 || id == DockShow1) {
      const int p = id == DockShut0 || id == DockShow0 ? 0 : 1;
      unfloat(p);
      dock.shut[p] = id == DockShut0 || id == DockShut1 ? true : !dock.shut[p];
      dock.tucked[p] = false;
      dockChanged();
      if (dock.shut[p])
        message(L"Panel closed. Layout or View in the top bar brings it back.");
    } else if (id == DockSwapSides) {
      dock.toolsRight = !dock.toolsRight;
      dockChanged();
    } else if (id == DockSwapViews) {
      dock.viewsSwapped = !dock.viewsSwapped;
      dockChanged();
    } else if (id == DockReset) {
      unfloat(0), unfloat(1);
      const bool persist = dock.persist;
      dock = Dock{};
      dock.persist = persist;
      dockChanged();
    } else
      return false;
    return true;
  }
  std::vector<int> toolbarBreaks;
  int simulateX = 0;
  void placeSimulate() { placeControl(GetDlgItem(window, 960 /* simulate::ButtonId */), simulateX, 36, 62, 54, TRUE); }
  void layoutTopBar(int w, const std::function<void(int, int, int, const std::wstring &)> &caption) {
    // The old row of file buttons lives in the File menu now. They still exist, so a menu pick presses them.
    for (int id : {FullGame, Starter, ExportChanges, BackToOriginal, IntoGame, Export, FromCampaign, New})
      showControl(GetDlgItem(window, id), false);
    for (int i = 0; i < 5; ++i)
      placeControl(GetDlgItem(window, DockMenu0 + i), 8 + i * 50, 3, 48, 24, TRUE);
    int right = w - 8;
    for (auto [id, width] : {std::pair{int(ThirdPersonToggle), 148}, std::pair{int(LightViewButton), 124}, std::pair{int(SoundToggle), 100}}) {
      right -= width;
      placeControl(GetDlgItem(window, id), right, 2, width, 27, TRUE);
      right -= 6;
    }
    if (historySlider) {
      const int left = 280;
      showControl(historySlider, right - left > 200);
      placeControl(historySlider, left + 62, 2, std::clamp(right - left - 80, 60, 520), 26, TRUE);
      caption(left, 6, 60, L"History");
    }
    toolbarBreaks.clear();
    int x = 8;
    auto place = [&](int id) {
      placeControl(GetDlgItem(window, id), x, 36, 54, 54, TRUE);
      x += 56;
    };
    auto gap = [&] {
      toolbarBreaks.push_back(x + 5);
      x += 13;
    };
    place(Undo), place(Redo), gap();
    for (int g = 0; g < 5; ++g)
      place(GroupBase + g);
    gap();
    place(PlanOnly), place(Dual), place(ViewOnly), gap();
    place(Open), place(Save), place(DockLayoutMenu), place(DockWindows);
    placeControl(GetDlgItem(window, Walk), w - 8 - 128, 41, 128, 44, TRUE);
    placeControl(GetDlgItem(window, PlayStart), w - 8 - 128 - 8 - 112, 43, 112, 40, TRUE);
    simulateX = w - 8 - 128 - 8 - 112 - 4 - 62;
    placeSimulate();
    int sx = simulateX - 8 - skin::ThemeCount * 34;
    for (int i = 0; i < skin::ThemeCount; ++i) {
      HWND b = GetDlgItem(window, DockTheme0 + i);
      showControl(b, sx > x);
      placeControl(b, sx + i * 34, 48, 32, 30, TRUE);
    }
  }
