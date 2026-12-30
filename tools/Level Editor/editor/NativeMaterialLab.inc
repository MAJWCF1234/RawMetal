  // ---- The Material maker, after Bryce's materials lab: a ball on a stage, a row of knobs, a shelf of your own.
  // What it writes is one MATERIAL record per material per map; the engine does the same arithmetic to the real
  // texture that the preview does to its picture. If you change the sum in madeTexture, change it here too.
  struct LabState {
    HWND window = nullptr;
    int slot = -1; // the material being edited
    int red = 200, green = 90, blue = 60;
    int red2 = 60, green2 = 60, blue2 = 60;
    std::vector<std::uint32_t> ball;
    bool filling = false;
  } lab;
  static constexpr int LabBall = 360;
  enum { LabList = 1, LabName, LabBase, LabColour, LabNew, LabCopy, LabDelete, LabUse, LabPaint, LabColour2, LabWorld, LabSeamless, LabStretch, LabArt,
         LabKnob = 20 };
  static constexpr int LabDials = 12;
  struct LabDial { const wchar_t *name; float low, high, usual; };
  // The first eight are the record's first list; the last four live in its tail (second dye, then ageing).
  static constexpr LabDial labDials[LabDials] = {{L"Dye strength", 0, 1, 0}, {L"Brightness", 0, 3, 1}, {L"Contrast", 0, 3, 1}, {L"Shine", 0, 1, 0},
                                                 {L"Metal", 0, 1, 0}, {L"Glow", 0, 1, 0}, {L"Bumps", 0, 3, 1}, {L"Pattern size", .1f, 4, 1},
                                                 {L"2nd strength", 0, 1, 0}, {L"Weathering", 0, 1, 0}, {L"Dirt", 0, 1, 0}, {L"Wetness", 0, 1, 0}};

  int labLine(int slot) const {
    for (auto i : doc.records("MATERIAL", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() >= 16 && int(number(f[2], -1)) == slot)
        return int(i);
    }
    return -1;
  }
  float labDial(int i) const {
    const auto at = SendMessageW(::GetDlgItem(lab.window, LabKnob + i), TBM_GETPOS, 0, 0);
    return labDials[i].low + (labDials[i].high - labDials[i].low) * float(at) / 1000.f;
  }
  void labSetDial(int i, float value) {
    const float share = (std::clamp(value, labDials[i].low, labDials[i].high) - labDials[i].low) / (labDials[i].high - labDials[i].low);
    SendMessageW(::GetDlgItem(lab.window, LabKnob + i), TBM_SETPOS, TRUE, LPARAM(std::lround(share * 1000)));
  }
  int labBase() const {
    HWND list = ::GetDlgItem(lab.window, LabBase);
    const auto at = SendMessageW(list, CB_GETCURSEL, 0, 0);
    return at < 0 ? 15 : int(SendMessageW(list, CB_GETITEMDATA, at, 0));
  }
  // The materials of this map also appear wherever a finish is chosen.
  void syncMadeMaterials() {
    if (!materialList)
      return;
    std::vector<std::pair<int, std::wstring>> want;
    for (auto i : doc.records("MATERIAL", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() >= 16)
        want.push_back({int(number(f[2], 200)), f[2].empty() ? L"" : wide(f[2] + "  " + f[3])});
    }
    int have = 0;
    for (LRESULT i = SendMessageW(materialList, CB_GETCOUNT, 0, 0) - 1; i >= 0; --i) {
      const int id = int(SendMessageW(materialList, CB_GETITEMDATA, i, 0));
      if (id < 200)
        continue;
      std::wstring text(size_t(std::max<LRESULT>(0, SendMessageW(materialList, CB_GETLBTEXTLEN, i, 0))) + 1, L'\0');
      SendMessageW(materialList, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(text.data()));
      text.resize(text.size() - 1);
      if (std::find(want.begin(), want.end(), std::pair{id, text}) != want.end())
        ++have;
      else
        SendMessageW(materialList, CB_DELETESTRING, i, 0);
    }
    if (have == int(want.size()))
      return;
    for (const auto &[id, name] : want) {
      bool there = false;
      for (LRESULT i = 0; i < SendMessageW(materialList, CB_GETCOUNT, 0, 0); ++i)
        there |= SendMessageW(materialList, CB_GETITEMDATA, i, 0) == id;
      if (!there) {
        const auto row = SendMessageW(materialList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        SendMessageW(materialList, CB_SETITEMDATA, row, id);
      }
    }
  }
  void labList() {
    HWND list = ::GetDlgItem(lab.window, LabList);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (auto i : doc.records("MATERIAL", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 16)
        continue;
      const auto row = SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(f[3]).c_str()));
      SendMessageW(list, LB_SETITEMDATA, row, LPARAM(number(f[2], 200)));
      if (int(number(f[2], 200)) == lab.slot)
        SendMessageW(list, LB_SETCURSEL, row, 0);
    }
  }
  void labLoad(int slot) {
    lab.slot = slot;
    const int at = labLine(slot);
    lab.filling = true;
    if (at >= 0) {
      const auto f = NativeDocument::fields(doc.lines[size_t(at)]);
      SetWindowTextW(::GetDlgItem(lab.window, LabName), wide(f[3]).c_str());
      HWND base = ::GetDlgItem(lab.window, LabBase);
      for (LRESULT i = 0; i < SendMessageW(base, CB_GETCOUNT, 0, 0); ++i)
        if (SendMessageW(base, CB_GETITEMDATA, i, 0) == int(number(f[4], 15)))
          SendMessageW(base, CB_SETCURSEL, i, 0);
      lab.red = int(number(f[5], 255)), lab.green = int(number(f[6], 255)), lab.blue = int(number(f[7], 255));
      for (int i = 0; i < 8; ++i)
        labSetDial(i, number(f[size_t(8 + i)], labDials[i].usual));
      const bool tail = f.size() >= 26;
      auto at26 = [&](size_t i, float usual) { return tail ? number(f[i], usual) : usual; };
      labSetDial(8, at26(22, 0)), labSetDial(9, at26(16, 0)), labSetDial(10, at26(17, 0)), labSetDial(11, at26(18, 0));
      lab.red2 = int(at26(19, 60)), lab.green2 = int(at26(20, 60)), lab.blue2 = int(at26(21, 60));
      for (auto [id, i] : {std::pair{int(LabWorld), 23}, {int(LabSeamless), 24}, {int(LabStretch), 25}})
        SendMessageW(::GetDlgItem(lab.window, id), BM_SETCHECK, at26(size_t(i), 0) > 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    for (int id : {int(LabName), int(LabBase), int(LabColour), int(LabColour2), int(LabWorld), int(LabSeamless), int(LabStretch), int(LabArt), int(LabCopy),
                   int(LabDelete), int(LabUse), int(LabPaint)})
      EnableWindow(::GetDlgItem(lab.window, id), at >= 0);
    for (int i = 0; i < LabDials; ++i)
      EnableWindow(::GetDlgItem(lab.window, LabKnob + i), at >= 0);
    SetWindowTextW(::GetDlgItem(lab.window, LabArt), at >= 0 && !namedValue(doc.lines[size_t(at)], "art").empty() ? L"Take my picture off" : L"My own picture...");
    lab.filling = false;
    labList();
    labPreview();
  }
  // The knobs as the engine's own struct, for the preview and for writing.
  retro::MadeMaterial labMaterial() const {
    retro::MadeMaterial m;
    m.red = lab.red, m.green = lab.green, m.blue = lab.blue, m.red2 = lab.red2, m.green2 = lab.green2, m.blue2 = lab.blue2;
    float *to[8] = {&m.tint, &m.brightness, &m.contrast, &m.shine, &m.metal, &m.glow, &m.bumps, &m.size};
    for (int i = 0; i < 8; ++i)
      *to[i] = labDial(i);
    m.two = labDial(8), m.weather = labDial(9), m.dirt = labDial(10), m.wet = labDial(11);
    auto ticked = [&](int id) { return SendMessageW(::GetDlgItem(lab.window, id), BM_GETCHECK, 0, 0) == BST_CHECKED ? 1 : 0; };
    m.world = ticked(LabWorld), m.seamless = ticked(LabSeamless), m.stretch = ticked(LabStretch);
    return m;
  }
  // Writes the knobs into the map. One Undo step per hand movement, not per pixel of it.
  void labSave() {
    const int at = labLine(lab.slot);
    if (at < 0 || lab.filling)
      return;
    wchar_t typed[64]{};
    GetWindowTextW(::GetDlgItem(lab.window, LabName), typed, 64);
    std::string name = utf8(typed);
    std::erase_if(name, [](char c) { return c == '|' || c == '\n' || c == '\r'; });
    if (name.empty())
      name = "Material";
    std::vector<std::string> f{"MATERIAL", std::to_string(map), std::to_string(lab.slot), name, std::to_string(labBase()),
                               std::to_string(lab.red), std::to_string(lab.green), std::to_string(lab.blue)};
    auto rounded = [&](int i) { return std::round(labDial(i) * 100.f) / 100.f; };
    for (int i = 0; i < 8; ++i)
      f.push_back(nativeNumber(rounded(i)));
    const retro::MadeMaterial now = labMaterial();
    if (!now.plain())
      for (const std::string &v : {nativeNumber(rounded(9)), nativeNumber(rounded(10)), nativeNumber(rounded(11)), std::to_string(lab.red2),
                                   std::to_string(lab.green2), std::to_string(lab.blue2), nativeNumber(rounded(8)), std::to_string(now.world),
                                   std::to_string(now.seamless), std::to_string(now.stretch)})
        f.push_back(v);
    if (f == NativeDocument::fields(doc.lines[size_t(at)]))
      return;
    remember();
    doc.replace(size_t(at), f);
    publish();
    syncMadeMaterials();
    labList();
  }
  void labNew(bool copy) {
    int slot = 200;
    while (slot < 248 && labLine(slot) >= 0)
      ++slot;
    if (slot >= 248) {
      message(L"This map already has forty-eight materials of its own. Delete one first.");
      return;
    }
    std::vector<std::string> f;
    if (copy && labLine(lab.slot) >= 0) {
      f = NativeDocument::fields(doc.lines[size_t(labLine(lab.slot))]);
      f[2] = std::to_string(slot), f[3] += " copy";
      if (const auto own = namedValue(doc.lines[size_t(labLine(lab.slot))], "art"); !own.empty()) f.push_back("art=" + own);
    } else
      f = {"MATERIAL", std::to_string(map), std::to_string(slot), "Material " + std::to_string(slot - 199), "15", "200", "90", "60", "0.4", "1", "1", "0", "0", "0", "1", "1"};
    remember();
    addAuthored(f);
    publish();
    syncMadeMaterials();
    labLoad(slot);
  }
  void labDelete() {
    const int at = labLine(lab.slot);
    if (at < 0)
      return;
    // Anything still wearing it goes back to its base finish, or the map would point at nothing.
    const std::string slot = std::to_string(lab.slot), base = NativeDocument::fields(doc.lines[size_t(at)])[4], mine = std::to_string(map);
    remember();
    for (size_t i = 0; i < doc.lines.size(); ++i) {
      auto f = NativeDocument::fields(doc.lines[i]);
      const size_t field = f.empty() ? 0 : f[0] == "STRUCT" ? 9 : f[0] == "PRIM" ? 10 : 0;
      if (field && f.size() > field && f[1] == mine && f[field] == slot) {
        f[field] = base;
        doc.replace(i, f);
      }
    }
    doc.eraseRecord(size_t(labLine(lab.slot)));
    record = -1;
    publish();
    syncMadeMaterials();
    labLoad(-1);
  }
  // Somebody's own picture instead of the base's colours; the base still says how it shines. It is kept in the map the way a
  // sign's picture is (SIGN_ART), so whoever plays the map, or joins it, has it too.
  bool labArt(const fs::path &file) {
    const int at = labLine(lab.slot);
    SignDesign d;
    std::wstring why;
    if (at < 0) return false;
    if (!readSignPicture(file, d.art, why)) return message(why), false;
    std::string stem = utf8(file.stem().wstring());
    std::erase_if(stem, [](unsigned char c) { return c < 33 || c > 126 || c == '|' || c == '%' || c == '='; });
    d.artName = stem.empty() ? "picture" : stem.substr(0, 40);
    remember();
    ensureSignArt(d);
    setNamedValue(size_t(labLine(lab.slot)), "art", encoded(d.artName));
    // In its own colours. Whoever wants it orange can still have it orange.
    if (auto f = NativeDocument::fields(doc.lines[size_t(labLine(lab.slot))]); f.size() > 8) {
      const auto named = NativeDocument::named(doc.lines[size_t(labLine(lab.slot))]);
      f[8] = "0";
      doc.replaceNamed(size_t(labLine(lab.slot)), f, named);
    }
    publish();
    labLoad(lab.slot);
    message(L"Your picture is on it, and in the map. Pattern size is how many metres wide one of it is. Ctrl+Z takes it back.");
    return true;
  }
  void labPicture() {
    const int at = labLine(lab.slot);
    if (at < 0) return;
    if (!namedValue(doc.lines[size_t(at)], "art").empty()) {
      remember();
      setNamedValue(size_t(at), "art", "");
      pruneSignArt();
      publish();
      labLoad(lab.slot);
      return;
    }
    if (const auto file = signFileDialog(false); !file.empty()) labArt(file);
  }
  void labUse() {
    auto f = record >= 0 && record < int(doc.lines.size()) ? NativeDocument::fields(doc.lines[size_t(record)]) : std::vector<std::string>{};
    const size_t field = f.empty() ? 0 : f[0] == "STRUCT" ? 9 : f[0] == "PRIM" ? 10 : 0;
    if (!field || f.size() <= field) {
      message(L"Pick a block or a shape first, then press Use on picked.");
      return;
    }
    remember();
    f[field] = std::to_string(lab.slot);
    doc.replace(size_t(record), f);
    publish();
  }
  void labBrush() {
    syncMadeMaterials();
    SendMessageW(window, WM_COMMAND, ToolBase + 20 /* Block */, 0);
    for (LRESULT i = 0; i < SendMessageW(materialList, CB_GETCOUNT, 0, 0); ++i)
      if (SendMessageW(materialList, CB_GETITEMDATA, i, 0) == lab.slot) {
        SendMessageW(materialList, CB_SETCURSEL, i, 0);
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(materialList), CBN_SELCHANGE), reinterpret_cast<LPARAM>(materialList));
      }
    message(L"Drag a block: it is made of your material.");
  }

  // The stage: a lit ball and the ground it sits on, painted the way the engine will paint the texture.
  void labPreview() {
    int w = 0, h = 0, depth = 0;
    std::vector<unsigned char> rgb;
    {
      std::ifstream in(thumbs.folder / ("mat-" + std::to_string(labBase()) + ".ppm"), std::ios::binary);
      std::string magic;
      if (in >> magic >> w >> h >> depth && magic == "P6" && w > 0 && h > 0 && w <= 512 && h <= 512) {
        in.get();
        rgb.resize(size_t(w) * h * 3);
        in.read(reinterpret_cast<char *>(rgb.data()), std::streamsize(rgb.size()));
      }
    }
    if (const int at = labLine(lab.slot); at >= 0)
      if (const auto own = namedValue(doc.lines[size_t(at)], "art"); !own.empty())
        if (const auto art = signArtFromDoc(decoded(own))) {
          // (Twice over each way: the ball is painted from the middle of a swatch.)
          w = art->width * 2, h = art->height * 2, rgb.assign(size_t(w) * h * 3, 0);
          for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
              const auto p = art->pixels[size_t(((y + art->height / 2) % art->height) * art->width + (x + art->width / 2) % art->width)];
              for (int c = 0; c < 3; ++c) rgb[size_t(y * w + x) * 3 + c] = (unsigned char)((p >> (16 - c * 8)) & 255);
            }
        }
    if (rgb.empty())
      w = h = 8, rgb.assign(8 * 8 * 3, 128);
    const retro::MadeMaterial made = labMaterial();
    const float shine = std::max(made.shine, made.wet * .8f), metal = made.metal, glow = made.glow, bumps = made.bumps * (1 - made.wet * .35f),
                size = made.size;
    // Work from the middle of the swatch picture, which is all surface.
    const int cw = std::max(1, w / 2), ch = std::max(1, h / 2), ox = w / 4, oy = h / 4;
    double sum = 0;
    for (int y = 0; y < ch; ++y)
      for (int x = 0; x < cw; ++x) {
        const unsigned char *p = &rgb[size_t((oy + y) * w + ox + x) * 3];
        sum += p[0] * .2126 + p[1] * .7152 + p[2] * .0722;
      }
    const float mean = float(std::max(1., sum / (cw * ch)));
    auto raw = [&](float u, float v, float out[3]) {
      const int x = ox + int((u - std::floor(u)) * (cw - 1)), y = oy + int((v - std::floor(v)) * (ch - 1));
      const unsigned char *p = &rgb[size_t(y * w + x) * 3];
      for (int c = 0; c < 3; ++c)
        out[c] = float(p[c]);
    };
    auto texel = [&](float u, float v, float out[3]) {
      const float tu = u - std::floor(u), tv = v - std::floor(v);
      raw(u, v, out);
      if (made.seamless) {
        const float share = retro::madeSeamShare(tu, tv);
        if (share > 0) {
          float other[3];
          raw(u + .5f, v + .5f, other);
          for (int c = 0; c < 3; ++c)
            out[c] += (other[c] - out[c]) * share;
        }
      }
      const auto done = retro::madeTexel(made, out[0], out[1], out[2], .8f, mean, tu, tv);
      out[0] = done.r, out[1] = done.g, out[2] = done.b;
    };
    auto height = [&](float u, float v) {
      float c[3];
      texel(u, v, c);
      return (c[0] + c[1] + c[2]) / 765.f;
    };
    lab.ball.assign(size_t(LabBall) * LabBall, 0);
    const float lx = -.55f, ly = -.62f, lz = .56f; // a lamp over the left shoulder
    for (int py = 0; py < LabBall; ++py)
      for (int px = 0; px < LabBall; ++px) {
        float colour[3];
        const float sx = (px - LabBall * .5f) / (LabBall * .38f), sy = (py - LabBall * .46f) / (LabBall * .38f), rr = sx * sx + sy * sy;
        if (rr < 1.f) {
          float nx = sx, ny = sy, nz = std::sqrt(1.f - rr);
          const float u = (std::atan2(nx, nz) / 3.14159f + .5f) * 2.4f / size, v = (std::asin(ny) / 3.14159f + .5f) * 2.4f / size;
          float base[3];
          texel(u, v, base);
          const float dx = (height(u + .012f, v) - height(u - .012f, v)) * bumps * 1.6f, dy = (height(u, v + .012f) - height(u, v - .012f)) * bumps * 1.6f;
          nx -= dx, ny -= dy;
          const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
          nx /= length, ny /= length, nz /= length;
          const float lit = std::max(0.f, nx * lx + ny * ly + nz * lz);
          const float hx = lx, hy = ly, hz = lz + 1.f, hl = std::sqrt(hx * hx + hy * hy + hz * hz);
          const float spot = std::pow(std::max(0.f, (nx * hx + ny * hy + nz * hz) / hl), 6.f + shine * 90.f) * (.12f + shine);
          const float sky = std::max(0.f, -ny) * shine;
          for (int c = 0; c < 3; ++c) {
            const float tone = metal * base[c] / 255.f + (1 - metal);
            colour[c] = base[c] * (.2f + 1.05f * lit) * (1 - metal * .55f) + spot * 235.f * tone + sky * 80.f * tone + base[c] * glow;
          }
        } else {
          const float floor = LabBall * .80f;
          if (py > floor) {
            const float depthAt = 38.f / (py - floor + 10.f);
            const bool square = (int(std::floor((px - LabBall * .5f) * depthAt / 22.f)) + int(std::floor(depthAt * 3.f))) & 1;
            const float shadow = 1.f - .55f * std::exp(-(std::pow((px - LabBall * .56f) / 90.f, 2.f) + std::pow((py - floor - 22.f) / 20.f, 2.f)));
            for (int c = 0; c < 3; ++c)
              colour[c] = (square ? 62.f : 44.f) * shadow;
          } else
            for (int c = 0; c < 3; ++c)
              colour[c] = 20.f + float(py) / LabBall * (c == 2 ? 70.f : 48.f);
          if (glow > 0) {
            const float halo = std::exp(-(rr - 1.f) * 3.f) * glow;
            float base[3];
            texel(.5f, .5f, base);
            for (int c = 0; c < 3; ++c)
              colour[c] += base[c] * halo * .6f;
          }
        }
        lab.ball[size_t(py) * LabBall + px] = 0xff000000u | std::uint32_t(std::min(255.f, colour[0])) << 16 |
                                              std::uint32_t(std::min(255.f, colour[1])) << 8 | std::uint32_t(std::min(255.f, colour[2]));
      }
    RECT stage{14, 14, 14 + LabBall, 14 + LabBall};
    InvalidateRect(lab.window, &stage, FALSE);
    InvalidateRect(::GetDlgItem(lab.window, LabColour), nullptr, FALSE);
    InvalidateRect(::GetDlgItem(lab.window, LabColour2), nullptr, FALSE);
  }

  static LRESULT CALLBACK labProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!e)
      return DefWindowProcW(h, m, w, l);
    auto &lab = e->lab;
    if (m == WM_PAINT) {
      PAINTSTRUCT ps{};
      HDC dc = BeginPaint(h, &ps);
      if (!lab.ball.empty()) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER), info.bmiHeader.biWidth = LabBall, info.bmiHeader.biHeight = -LabBall;
        info.bmiHeader.biPlanes = 1, info.bmiHeader.biBitCount = 32;
        SetDIBitsToDevice(dc, 14, 14, LabBall, LabBall, 0, 0, 0, LabBall, lab.ball.data(), &info, DIB_RGB_COLORS);
      }
      EndPaint(h, &ps);
      return 0;
    }
    if (m == WM_DRAWITEM && (w == LabColour || w == LabColour2)) {
      auto *d = reinterpret_cast<DRAWITEMSTRUCT *>(l);
      FillRect(d->hDC, &d->rcItem, skin::brushFor(ui::Paper));
      ui::roundBox(d->hDC, d->rcItem, w == LabColour ? RGB(lab.red, lab.green, lab.blue) : RGB(lab.red2, lab.green2, lab.blue2), ui::FieldEdge, 10);
      return TRUE;
    }
    if (m == WM_HSCROLL) {
      if (!lab.filling) {
        e->labPreview();
        if (LOWORD(w) == TB_ENDTRACK)
          e->labSave();
      }
      return 0;
    }
    if (m == WM_COMMAND) {
      const int id = LOWORD(w), what = HIWORD(w);
      if (id == LabList && what == LBN_SELCHANGE) {
        HWND list = ::GetDlgItem(h, LabList);
        const auto row = SendMessageW(list, LB_GETCURSEL, 0, 0);
        if (row >= 0)
          e->labLoad(int(SendMessageW(list, LB_GETITEMDATA, row, 0)));
      } else if (id == LabBase && what == CBN_SELCHANGE) {
        e->labPreview();
        e->labSave();
      } else if (id == LabName && what == EN_KILLFOCUS)
        e->labSave();
      else if (id == LabWorld || id == LabSeamless || id == LabStretch) {
        e->labPreview();
        e->labSave();
      } else if (id == LabColour || id == LabColour2) {
        static COLORREF kept[16]{};
        int &red = id == LabColour ? lab.red : lab.red2, &green = id == LabColour ? lab.green : lab.green2, &blue = id == LabColour ? lab.blue : lab.blue2;
        CHOOSECOLORW pick{sizeof(pick)};
        pick.hwndOwner = h, pick.lpCustColors = kept, pick.rgbResult = RGB(red, green, blue), pick.Flags = CC_RGBINIT | CC_FULLOPEN;
        if (ChooseColorW(&pick)) {
          red = GetRValue(pick.rgbResult), green = GetGValue(pick.rgbResult), blue = GetBValue(pick.rgbResult);
          e->labPreview();
          e->labSave();
        }
      } else if (id == LabNew)
        e->labNew(false);
      else if (id == LabCopy)
        e->labNew(true);
      else if (id == LabDelete)
        e->labDelete();
      else if (id == LabArt)
        e->labPicture();
      else if (id == LabUse)
        e->labUse();
      else if (id == LabPaint)
        e->labBrush();
      return 0;
    }
    if (m == WM_ACTIVATE && LOWORD(w) != WA_INACTIVE) {
      e->labLoad(e->labLine(lab.slot) >= 0 ? lab.slot : -1); // the map, or the map's materials, may have changed
      return 0;
    }
    if (m == WM_CLOSE) {
      e->labSave();
      ShowWindow(h, SW_HIDE);
      return 0;
    }
    return DefWindowProcW(h, m, w, l);
  }
  void openMaterialMaker() {
    if (!lab.window) {
      WNDCLASSW wc{};
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpfnWndProc = labProc;
      wc.lpszClassName = L"RawMetalMaterialLab";
      RegisterClassW(&wc);
      RECT owner{}, size{0, 0, 988, 646};
      GetWindowRect(window, &owner);
      AdjustWindowRectEx(&size, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_TOOLWINDOW);
      lab.window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT, wc.lpszClassName, L"Material maker",
                                   WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, owner.left + 120, owner.top + 130,
                                   size.right - size.left, size.bottom - size.top, window, nullptr, wc.hInstance, nullptr);
      SetWindowLongPtrW(lab.window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
      auto child = [&](int id, const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int width, int height) {
        HWND made = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height, lab.window,
                                    reinterpret_cast<HMENU>(INT_PTR(id)), wc.hInstance, nullptr);
        SendMessageW(made, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return made;
      };
      child(0, L"STATIC", L"Name", 0, 392, 18, 90, 20);
      child(LabName, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 490, 14, 264, 26);
      child(0, L"STATIC", L"Made from", 0, 392, 54, 90, 20);
      HWND base = child(LabBase, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 490, 50, 264, 320);
      for (const auto &[id, name] : structureMaterials) {
        if (id >= 200 || id == 1 || id == 4 || id == 6 || id == 9 || id == 17 || id == 30 || id == 52 || id == 53)
          continue; // not finishes: collision, glass, mesh and light shafts
        const auto row = SendMessageW(base, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(name).c_str()));
        SendMessageW(base, CB_SETITEMDATA, row, id);
        if (id == 15)
          SendMessageW(base, CB_SETCURSEL, row, 0);
      }
      child(0, L"STATIC", L"Dye", 0, 392, 92, 90, 20);
      child(LabColour, L"BUTTON", L"Dye colour", BS_OWNERDRAW | WS_TABSTOP, 490, 86, 124, 30);
      child(0, L"STATIC", L"2nd", 0, 624, 92, 34, 20);
      child(LabColour2, L"BUTTON", L"Second dye", BS_OWNERDRAW | WS_TABSTOP, 660, 86, 94, 30);
      for (int i = 0; i < LabDials; ++i) {
        const int y = 126 + i * 36;
        child(0, L"STATIC", labDials[i].name, 0, 392, y + 6, 94, 20);
        HWND knob = child(LabKnob + i, TRACKBAR_CLASSW, labDials[i].name, TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 490, y, 264, 30);
        SendMessageW(knob, TBM_SETRANGE, TRUE, MAKELPARAM(0, 1000));
        SendMessageW(knob, TBM_SETPAGESIZE, 0, 50);
        labSetDial(i, labDials[i].usual);
      }
      child(0, L"STATIC", L"This map's materials", 0, 770, 18, 204, 20);
      child(LabList, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP, 770, 42, 204, 330);
      child(LabNew, L"BUTTON", L"+ New", WS_TABSTOP, 770, 380, 64, 30);
      child(LabCopy, L"BUTTON", L"Copy", WS_TABSTOP, 840, 380, 62, 30);
      child(LabDelete, L"BUTTON", L"Delete", WS_TABSTOP, 908, 380, 66, 30);
      child(LabUse, L"BUTTON", L"Use on picked", WS_TABSTOP, 14, 388, 176, 34);
      child(LabPaint, L"BUTTON", L"Build with it", WS_TABSTOP, 198, 388, 176, 34);
      child(LabArt, L"BUTTON", L"My own picture...", WS_TABSTOP, 770, 418, 204, 30);
      child(LabWorld, L"BUTTON", L"World aligned", BS_AUTOCHECKBOX | WS_TABSTOP, 392, 564, 130, 26);
      child(LabSeamless, L"BUTTON", L"Repair seams", BS_AUTOCHECKBOX | WS_TABSTOP, 530, 564, 120, 26);
      child(LabStretch, L"BUTTON", L"No stretching", BS_AUTOCHECKBOX | WS_TABSTOP, 656, 564, 110, 26);
      child(0, L"STATIC", L"World aligned and No stretching show on the map, not on the ball.", 0, 14, 616, 740, 20);
    }
    if (!backgroundTest) ShowWindow(lab.window, dock.persist ? SW_SHOW : SW_SHOWNOACTIVATE);
    skin::dressWindow(lab.window);
    skin::kit(lab.window);
    const auto mine = doc.records("MATERIAL", map);
    labLoad(labLine(lab.slot) >= 0 ? lab.slot : mine.empty() ? -1 : int(number(NativeDocument::fields(doc.lines[mine.front()])[2], 200)));
  }
