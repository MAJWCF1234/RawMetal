  // ---- --shots SCRIPT: pictures of the real Builder, its 3D view live (for reviews and the
  // guide). One command a line, run in order while the window and the engine work as usual:
  //   open PATH            open a map file          map N        edit map N
  //   layer N              edit floor N             tool N       pick tool N
  //   select TEXT          pick the first record whose line contains TEXT
  //   film X Y EYE YAW PITCH   put the 3D view's camera there (degrees)
  //   view N               0 plan and 3D, 1 plan, 2 3D        wait MS
  //   shot OUT.bmp         the whole window, as on screen      quit
  //   cmd N                press button or menu item N (the dock's ids start at 29000)
  //   size W H             the window the following shots are taken at
  //   grab ID              press on a panel tab and pull until it comes loose
  //   mouse down|move|up X Y   the main window's mouse, in its own pixels
  //   glitch OUT           what the window holds now against a forced full repaint. Anything that differs
  //                        was smeared, stale or never drawn. Writes OUT-seen.bmp and OUT-true.bmp.
  //   wheel X Y NOTCHES    turn the wheel over that spot
  //   pad BUTTONS LX LY RX RY LT RT FRAMES   feed the controller that state for FRAMES frames (NativePad.inc; BUTTONS
  //                        as XInput's hex bits, sticks -32767..32767), then one released frame
  //   padat X Y            put the controller's cursor on the plan at X Y
  //   grow KIND DENSITY SIZE SCALE SEED AX AY [BX BY]   one Growth brush stroke on the plan, map metres
  //   saveas PATH          save the map there
  std::vector<std::string> shotScript;
  int shotWidth = 1600, shotHeight = 940, shotX = -6000;
  size_t shotLine = 0;
  ULONGLONG shotWaitUntil = 0;
  std::ofstream shotLog;
  void startShots(const fs::path &script) {
    std::ifstream in(script);
    for (std::string line; std::getline(in, line);)
      if (!line.empty() && line[0] != '#') shotScript.push_back(line);
    shotLog.open(root / L"native-editor-shots.txt");
    // Off the screen and never on top: the pictures are the Builder's own pixels (PrintWindow),
    // never the screen's, and nothing covers whatever the person at the machine is doing.
    ShowWindow(window, SW_SHOWNOACTIVATE);
    ShowWindow(window, SW_RESTORE);
    SetWindowPos(window, HWND_BOTTOM, -6000, 0, 1600, 940, SWP_NOACTIVATE);
    SetTimer(window, 7777, 150, nullptr);
  }
  void writeFilm(const std::string &line) {
    std::ofstream(session / L"film.txt") << line << '\n';
  }
  // The window's own buffer, as Windows composes it, not PrintWindow's: PrintWindow repaints first and so
  // can never see a smear. Reading the buffer also works off screen, so nobody's desktop gets photographed.
  void glitchCheck(const std::string &out) {
    RECT r{};
    GetClientRect(window, &r);
    const int w = r.right, h = r.bottom;
    POINT origin{0, 0};
    ClientToScreen(window, &origin);
    auto grab = [&] {
      GdiFlush();
      DwmFlush();
      HDC screen = GetDCEx(window, nullptr, DCX_CACHE), dc = CreateCompatibleDC(screen); // children included
      HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
      auto old = SelectObject(dc, bitmap);
      BitBlt(dc, 0, 0, w, h, screen, 0, 0, SRCCOPY);
      SelectObject(dc, old);
      BITMAPINFO info{};
      info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER), info.bmiHeader.biWidth = w, info.bmiHeader.biHeight = -h;
      info.bmiHeader.biPlanes = 1, info.bmiHeader.biBitCount = 32;
      std::vector<uint32_t> bits(size_t(w) * size_t(h));
      GetDIBits(dc, bitmap, 0, UINT(h), bits.data(), &info, DIB_RGB_COLORS);
      DeleteObject(bitmap), DeleteDC(dc), ReleaseDC(window, screen);
      return bits;
    };
    const auto seen = grab();
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    const auto truth = grab();
    // The 3D picture moves on its own (flickering lamps), so it is left out of the count.
    RECT live{};
    if (IsWindowVisible(viewport)) {
      GetWindowRect(viewport, &live);
      OffsetRect(&live, -origin.x, -origin.y);
    }
    int wrong = 0, left = w, top = h, right = 0, bottom = 0;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        if (x >= live.left && x < live.right && y >= live.top && y < live.bottom)
          continue;
        if ((seen[size_t(y) * w + x] ^ truth[size_t(y) * w + x]) & 0xF0F0F0) {
          ++wrong;
          left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
        }
      }
    auto write = [&](const std::string &file, const std::vector<uint32_t> &bits) {
      BITMAPINFOHEADER info{};
      info.biSize = sizeof info, info.biWidth = w, info.biHeight = -h, info.biPlanes = 1, info.biBitCount = 32;
      BITMAPFILEHEADER head{};
      head.bfType = 0x4D42, head.bfOffBits = sizeof head + sizeof info, head.bfSize = DWORD(head.bfOffBits + bits.size() * 4);
      std::ofstream f(fs::path(wide(file)), std::ios::binary);
      f.write(reinterpret_cast<const char *>(&head), sizeof head);
      f.write(reinterpret_cast<const char *>(&info), sizeof info);
      f.write(reinterpret_cast<const char *>(bits.data()), std::streamsize(bits.size() * 4));
    };
    if (wrong > 40) {
      write(out + "-seen.bmp", seen);
      write(out + "-true.bmp", truth);
    }
    shotLog << "  GLITCH " << out.substr(out.find_last_of('/') + 1) << " " << wrong << " " << left << ' ' << top << ' ' << right << ' ' << bottom << '\n';
  }
  void shotTick() {
    if (GetTickCount64() < shotWaitUntil) return;
    if (shotLine >= shotScript.size()) { KillTimer(window, 7777); PostMessageW(window, WM_CLOSE, 0, 0); return; }
    std::istringstream in(shotScript[shotLine++]);
    std::string verb;
    in >> verb;
    shotLog << verb << '\n' << std::flush;
    try {
      if (verb == "open") {
        std::string rest;
        std::getline(in >> std::ws, rest);
        NativeDocument next;
        next.open(fs::path(wide(rest)));
        adoptDocument(std::move(next), fs::path(wide(rest)), false);
        shotWaitUntil = GetTickCount64() + 2500;
      } else if (verb == "map") {
        int m = 0;
        in >> m;
        SendMessageW(mapList, LB_SETCURSEL, m, 0);
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(MapList, LBN_SELCHANGE), reinterpret_cast<LPARAM>(mapList));
        shotWaitUntil = GetTickCount64() + 2500;
      } else if (verb == "layer") {
        in >> layer;
        refresh(), relayout(), publish(false, false);
      } else if (verb == "tool") {
        int t = 0;
        in >> t;
        SendMessageW(window, WM_COMMAND, ToolBase + t, 0);
      } else if (verb == "select") {
        std::string text;
        std::getline(in >> std::ws, text);
        for (size_t i = 0; i < doc.lines.size(); ++i)
          if (doc.lines[i].find(text) != std::string::npos) { SendMessageW(window, WM_COMMAND, ToolBase + 0, 0); selectRecord(int(i)); relayout(); publish(false, false); break; }
      } else if (verb == "film") {
        float x, y, eye, yaw, pitch;
        in >> x >> y >> eye >> yaw >> pitch;
        std::ostringstream line;
        line << "FILM 1 " << x << ' ' << y << ' ' << eye << ' ' << yaw << ' ' << pitch << " 0";
        writeFilm(line.str());
        shotWaitUntil = GetTickCount64() + 2500;
      } else if (verb == "cmd") {
        int id = 0;
        in >> id;
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0);
        shotWaitUntil = GetTickCount64() + 900;
      } else if (verb == "size") {
        in >> shotWidth >> shotHeight;
        SetWindowPos(window, HWND_BOTTOM, -6000, 0, shotWidth, shotHeight, SWP_NOACTIVATE);
        shotWaitUntil = GetTickCount64() + 900;
      } else if (verb == "grab") {
        int id = 0;
        in >> id;
        HWND tab = GetDlgItem(window, id);
        SendMessageW(tab, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
        SendMessageW(tab, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(60, 10));
      } else if (verb == "mouse") {
        std::string what;
        int x = 0, y = 0;
        in >> what >> x >> y;
        SendMessageW(window, what == "down" ? WM_LBUTTONDOWN : what == "up" ? WM_LBUTTONUP : WM_MOUSEMOVE,
                     what == "up" ? 0 : MK_LBUTTON, MAKELPARAM(x, y));
      } else if (verb == "bar" || verb == "barhold") { // bar N DX: drag the nth inspector bar that far, and let go (or not)
        int nth = 0, dx = 0;
        in >> nth >> dx;
        if (!dragBar(nth, dx, verb == "bar"))
          shotLog << "  no such bar\n";
      } else if (verb == "smudge") { // draw junk nobody asked for, to prove glitch can see it
        HDC dc = GetDCEx(window, nullptr, DCX_CACHE) /* right over the buttons */;
        RECT junk{100, 300, 160, 330}; // over the tool tiles
        FillRect(dc, &junk, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        ReleaseDC(window, dc);
      } else if (verb == "popups") { // every other window the Builder has open, each to its own picture
        std::string out;
        std::getline(in >> std::ws, out);
        struct Job { Editor *e; std::string out; int n = 0; } job{this, out};
        EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM l) -> BOOL {
          auto &job = *reinterpret_cast<Job *>(l);
          if (h == job.e->window || !IsWindowVisible(h) || !(GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION))
            return TRUE;
          RECT r{};
          GetWindowRect(h, &r);
          const int w = r.right - r.left, ht = r.bottom - r.top;
          HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
          HBITMAP bitmap = CreateCompatibleBitmap(screen, w, ht);
          auto old = SelectObject(dc, bitmap);
          PrintWindow(h, dc, PW_RENDERFULLCONTENT);
          SelectObject(dc, old);
          BITMAPINFOHEADER info{};
          info.biSize = sizeof info, info.biWidth = w, info.biHeight = -ht, info.biPlanes = 1, info.biBitCount = 32;
          std::vector<char> bits(size_t(w) * size_t(ht) * 4);
          GetDIBits(dc, bitmap, 0, UINT(ht), bits.data(), reinterpret_cast<BITMAPINFO *>(&info), DIB_RGB_COLORS);
          DeleteObject(bitmap), DeleteDC(dc), ReleaseDC(nullptr, screen);
          BITMAPFILEHEADER head{};
          head.bfType = 0x4D42, head.bfOffBits = sizeof head + sizeof info, head.bfSize = DWORD(head.bfOffBits + bits.size());
          std::ofstream f(fs::path(wide(job.out + "-" + std::to_string(job.n++) + ".bmp")), std::ios::binary);
          f.write(reinterpret_cast<const char *>(&head), sizeof head);
          f.write(reinterpret_cast<const char *>(&info), sizeof info);
          f.write(bits.data(), std::streamsize(bits.size()));
          return TRUE;
        }, reinterpret_cast<LPARAM>(&job));
        shotLog << "  popups " << job.n << '\n';
      } else if (verb == "reveal") {
        EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM) -> BOOL {
          wchar_t name[48]{};
          GetClassNameW(h, name, 48);
          if (!IsWindowVisible(h) && (!wcscmp(name, L"RawMetalAnimator") || !wcscmp(name, L"RawMetalFilmmaker"))) {
            SetWindowPos(h, HWND_BOTTOM, -6000, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
            ShowWindow(h, SW_SHOWNOACTIVATE);
          }
          return TRUE;
        }, 0);
        shotWaitUntil = GetTickCount64() + 1200;
      } else if (verb == "closepopups") {
        std::vector<HWND> open;
        EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM l) -> BOOL {
          if (IsWindowVisible(h) && (GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION))
            reinterpret_cast<std::vector<HWND> *>(l)->push_back(h);
          return TRUE;
        }, reinterpret_cast<LPARAM>(&open));
        for (HWND h : open)
          if (h != window)
            PostMessageW(h, WM_CLOSE, 0, 0);
        shotWaitUntil = GetTickCount64() + 800;
      } else if (verb == "proof") { // smudge and check in one breath: if this reads zero, the detector is blind
        std::string out;
        std::getline(in >> std::ws, out);
        HDC dc = GetDCEx(window, nullptr, DCX_CACHE);
        RECT junk{300, 8, 460, 28};
        FillRect(dc, &junk, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        ReleaseDC(window, dc);
        glitchCheck(out);
      } else if (verb == "to") { // press a button in one of the other windows: class name, id
        std::string cls;
        int id = 0;
        in >> cls >> id;
        if (HWND other = FindWindowW(wide(cls).c_str(), nullptr))
          SendMessageW(other, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0);
        shotWaitUntil = GetTickCount64() + 700;
      } else if (verb == "onscreen") { // behind everything, but on the desk: off it, Windows never reuses old pixels and nothing can smear
        shotX = 40;
        SetWindowPos(window, HWND_BOTTOM, shotX, 0, shotWidth, shotHeight, SWP_NOACTIVATE);
      } else if (verb == "flick") { // X Y NOTCHES: a quick wheel, one notch at a time, looked at while it is still settling
        POINT at{};
        int notches = 0;
        in >> at.x >> at.y >> notches;
        HWND under = window;
        for (;;) { // whatever else is in front on the desk is not ours to scroll
          POINT p = at;
          MapWindowPoints(window, under, &p, 1);
          HWND next = ChildWindowFromPointEx(under, p, CWP_SKIPINVISIBLE);
          if (!next || next == under)
            break;
          under = next;
        }
        POINT screenAt = at;
        ClientToScreen(window, &screenAt);
        for (int i = 0; i < std::abs(notches); ++i) {
          SendMessageW(under, WM_MOUSEWHEEL, MAKEWPARAM(0, notches > 0 ? WHEEL_DELTA : -WHEEL_DELTA), MAKELPARAM(screenAt.x, screenAt.y));
          MSG paint{};
          while (PeekMessageW(&paint, nullptr, WM_PAINT, WM_PAINT, PM_REMOVE))
            DispatchMessageW(&paint);
        }
        shotWaitUntil = GetTickCount64() + 30;
      } else if (verb == "wheel") {
        POINT at{};
        int notches = 0;
        in >> at.x >> at.y >> notches;
        ClientToScreen(window, &at);
        if (HWND under = WindowFromPoint(at))
          SendMessageW(under, WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(at.x, at.y));
        shotWaitUntil = GetTickCount64() + 500;
      } else if (verb == "glitch") {
        std::string out;
        std::getline(in >> std::ws, out);
        glitchCheck(out);
      } else if (verb == "view") {
        int v = 0;
        in >> v;
        SendMessageW(window, WM_COMMAND, std::array<int, 3>{Dual, PlanOnly, ViewOnly}[size_t(std::clamp(v, 0, 2))], 0);
        shotWaitUntil = GetTickCount64() + 800;
      } else if (verb == "pad") {
        PadSample s;
        unsigned buttons = 0;
        int lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0, frames = 1;
        in >> std::hex >> buttons >> std::dec >> lx >> ly >> rx >> ry >> lt >> rt >> frames;
        s.buttons = WORD(buttons), s.lx = SHORT(lx), s.ly = SHORT(ly), s.rx = SHORT(rx), s.ry = SHORT(ry), s.lt = BYTE(lt), s.rt = BYTE(rt);
        for (int i = 0; i < std::max(1, frames); ++i) padStep(s, 1.f / 60.f);
        padStep(PadSample{}, 1.f / 60.f);
        shotWaitUntil = GetTickCount64() + 600;
      } else if (verb == "padat") {
        in >> padX >> padY;
        padCursorShown = true;
        setInputDevice(true);
        padStep(PadSample{}, 1.f / 60.f);
        padRepaint();
      } else if (verb == "grow") {
        // grow KIND DENSITY SIZE SCALE SEED AX AY [BX BY]: one Growth brush stroke, pressed on the plan like a
        // hand would (map metres). The lists are the panel's own rows; SEED -1 leaves the seed random.
        int kind = 0, density = 1, size = 2, scale = 1, seed = -1;
        float ax = 0, ay = 0, bx = 0, by = 0;
        in >> kind >> density >> size >> scale >> seed >> ax >> ay;
        if (!(in >> bx >> by))
          bx = ax, by = ay;
        SendMessageW(window, WM_COMMAND, ToolBase + GrowthTool, 0);
        for (auto [list, id, choice] : {std::tuple{growthKindList, int(GrowthKindList), kind}, std::tuple{growthModeList, int(GrowthModeList), 0},
                                        std::tuple{growthSizeList, int(GrowthSizeList), size}, std::tuple{growthDensityList, int(GrowthDensityList), density},
                                        std::tuple{growthScaleList, int(GrowthScaleList), scale}}) {
          SendMessageW(list, CB_SETCURSEL, choice, 0);
          SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(list));
        }
        SetWindowTextW(growthSeedBox, seed < 0 ? L"" : std::to_wstring(seed).c_str());
        auto v = planView();
        auto press = [&](UINT message, float x, float y) {
          SendMessageW(plan, message, MK_LBUTTON, MAKELPARAM(int(std::round(v.ox + x * v.cell)), int(std::round(v.oy + y * v.cell))));
        };
        const int steps = std::max(1, int(std::hypot(bx - ax, by - ay) / .25f));
        press(WM_LBUTTONDOWN, ax, ay);
        for (int i = 1; i <= steps; ++i)
          press(WM_MOUSEMOVE, ax + (bx - ax) * i / float(steps), ay + (by - ay) * i / float(steps));
        press(WM_LBUTTONUP, bx, by);
      } else if (verb == "weather") {
        // weather LOOK SIZE(dm) AMOUNT(%) OX OY OZ  AX AY AZ [BX BY BZ]: a stroke of the Weathering brush in the 3D
        // view, from an eye at O dragged from A to B. LOOK is the picture's number.
        int look = 0, size = 15, amount = 60;
        float o[3]{}, a[3]{}, b[3]{};
        in >> look >> size >> amount >> o[0] >> o[1] >> o[2] >> a[0] >> a[1] >> a[2];
        if (!(in >> b[0] >> b[1] >> b[2]))
          std::copy(a, a + 3, b);
        if (tool != WeatherTool)
          SendMessageW(window, WM_COMMAND, ToolBase + WeatherTool, 0);
        pickWeather(look);
        SendMessageW(weatherSizeSlider, TBM_SETPOS, TRUE, size), SendMessageW(weatherAmountSlider, TBM_SETPOS, TRUE, amount);
        const int serial = pickSerial + 1, steps = std::max(1, int(std::hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]) / .1f));
        for (int i = 0; i <= steps + 1; ++i) {
          const float t = std::min(1.f, float(i) / float(steps));
          std::ostringstream ray;
          ray << "PICK " << serial << ' ' << int(i <= steps) << ' ' << o[0] << ' ' << o[1] << ' ' << o[2];
          for (int k = 0; k < 3; ++k)
            ray << ' ' << a[k] + (b[k] - a[k]) * t - o[k];
          applyPick(ray.str() + " 0");
        }
      } else if (verb == "saveas") {
        std::string out;
        std::getline(in >> std::ws, out);
        saveTo(fs::path(wide(out)));
      } else if (verb == "wait") {
        int ms = 0;
        in >> ms;
        shotWaitUntil = GetTickCount64() + ULONGLONG(std::max(0, ms));
      } else if (verb == "shot" || verb == "peek") { // peek: as it is, no repaint first. A shot cleans the lens and hides the smear.
        std::string out;
        std::getline(in >> std::ws, out);
        if (IsIconic(window) || IsZoomed(window)) ShowWindow(window, SW_RESTORE);
        if (verb == "shot") {
          SetWindowPos(window, HWND_BOTTOM, shotX, 0, shotWidth, shotHeight, SWP_NOACTIVATE);
          RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        }
        static bool seen = false; // a window DWM has never drawn prints white: show it once, come back for the picture
        if (!seen) { seen = true; --shotLine; shotWaitUntil = GetTickCount64() + 1500; return; }
        // The window's own client area, as DWM composes it (the engine's 3D child included).
        RECT r{};
        GetClientRect(window, &r);
        const int w = r.right - r.left, h = r.bottom - r.top;
        if (w <= 0 || h <= 0) { shotLog << "  no client area yet; again\n"; --shotLine; shotWaitUntil = GetTickCount64() + 2000; return; }
        HDC screen = GetDC(window), dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
        auto old = SelectObject(dc, bitmap);
        if (shotX > 0) { // on the desk: the pixels really there. PrintWindow politely repaints first, smears and all gone
          HDC bare = GetDCEx(window, nullptr, DCX_CACHE);
          BitBlt(dc, 0, 0, w, h, bare, 0, 0, SRCCOPY);
          ReleaseDC(window, bare);
        } else
          PrintWindow(window, dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
        padPaintPopups(dc);   // the controller's menu and focus ring (NativePad.inc) are popups over the window
        for (HWND room : skin::floats) // a floating panel is its own window: print it and set it where it hovers
          if (room && IsWindowVisible(room)) {
            RECT where{};
            GetWindowRect(room, &where);
            POINT origin{0, 0};
            ClientToScreen(window, &origin);
            HDC part = CreateCompatibleDC(screen);
            HBITMAP print = CreateCompatibleBitmap(screen, where.right - where.left, where.bottom - where.top);
            auto before = SelectObject(part, print);
            PrintWindow(room, part, PW_RENDERFULLCONTENT);
            BitBlt(dc, where.left - origin.x, where.top - origin.y, where.right - where.left, where.bottom - where.top, part, 0, 0, SRCCOPY);
            SelectObject(part, before), DeleteObject(print), DeleteDC(part);
          }
        if (dock.drop && IsWindowVisible(dock.drop)) { // the see-through landing slab, blended by hand
          RECT where{};
          GetWindowRect(dock.drop, &where);
          POINT origin{0, 0};
          ClientToScreen(window, &origin);
          HDC white = CreateCompatibleDC(screen);
          HBITMAP dot = CreateCompatibleBitmap(screen, 1, 1);
          auto before = SelectObject(white, dot);
          SetPixel(white, 0, 0, RGB(255, 255, 255));
          AlphaBlend(dc, where.left - origin.x, where.top - origin.y, where.right - where.left, where.bottom - where.top,
                     white, 0, 0, 1, 1, BLENDFUNCTION{AC_SRC_OVER, 0, 70, 0});
          SelectObject(white, before), DeleteObject(dot), DeleteDC(white);
        }
        SelectObject(dc, old);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER), info.bmiHeader.biWidth = w, info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1, info.bmiHeader.biBitCount = 32;
        std::vector<char> bits(size_t(w) * size_t(h) * 4);
        GetDIBits(dc, bitmap, 0, UINT(h), bits.data(), &info, DIB_RGB_COLORS);
        DeleteObject(bitmap), DeleteDC(dc), ReleaseDC(window, screen);
        fs::path file = fs::path(wide(out));
        fs::create_directories(file.parent_path());
        std::ofstream f(file, std::ios::binary);
        BITMAPFILEHEADER head{};
        head.bfType = 0x4D42, head.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER), head.bfSize = DWORD(head.bfOffBits + bits.size());
        f.write(reinterpret_cast<const char *>(&head), sizeof head);
        f.write(reinterpret_cast<const char *>(&info.bmiHeader), sizeof info.bmiHeader);
        f.write(bits.data(), std::streamsize(bits.size()));
        shotLog << "  wrote " << out << " " << w << "x" << h << " (picked " << record << ", footing list " << SendMessageW(footingModeList, CB_GETCURSEL, 0, 0) << ", picked footing " << footingPicked()
                << ", planned " << (record >= 0 && footingAtLine(size_t(record)) ? footingAtLine(size_t(record))->spec.mode : -1) << " of " << footings().size()
                << ", filling " << footingFilling << ")\n";
      } else if (verb == "quit") {
        shotLine = shotScript.size();
      }
    } catch (const std::exception &error) {
      shotLog << "  FAILED: " << error.what() << '\n';
    }
  }
