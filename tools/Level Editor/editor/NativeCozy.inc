  // The inspector for people who came here to build things, not to fill in a tax form.
  //
  // Three parts. A card that says what is in your hand, with its picture. Rows you drag: a number is a bar, a yes/no is
  // a switch, "0 shut, 1 open" is the two words. And pictures wherever a list of words used to be.
  //
  // The old text boxes are all still here, underneath. They hold the values, apply() reads them and every test types
  // into them. A bar is a nicer handle on the same box; it owns nothing.

  // ---- What a row is, worked out from the label it always had.
  struct Dial {
    enum Mode { Words, Number, Switch, Choice } mode = Words;
    bool whole = false, ranged = false, radians = false; // radians: kept that way, said in degrees
    double lo = -1e6, hi = 1e6;
    std::wstring title, unit, full;
    std::vector<std::pair<std::string, std::wstring>> choices;
  };
  std::vector<Dial> dials; // one per field box
  std::vector<HWND> poolBars;
  HWND scaleBar = nullptr;
  Dial scaleDial;
  static constexpr int ScaleSlot = 9000;
  int pickTool = 0;    // the tool in hand when the picked thing was picked
  int typingSlot = -1; // the row whose box is out to be typed in
  bool barHeld = false, barRemembered = false;
  std::string scaleFrom;   // the record as it was when the size bar was grabbed
  std::wstring scaleShown; // what the size bar says while it is held (apply puts its box back to 1)

  // "Looks like (0 screen, 1 letter, 2 note)" is a perfectly good list of choices wearing a label's clothes.
  static std::vector<std::pair<std::string, std::wstring>> wordedValues(const std::wstring &label) {
    std::vector<std::pair<std::string, std::wstring>> out;
    const size_t open = label.find(L'(');
    std::wstring text = label.substr(open == std::wstring::npos ? 0 : open + 1);
    if (auto close = text.find(L')'); close != std::wstring::npos)
      text.resize(close);
    if (text.find(L"degrees") != std::wstring::npos)
      return {};
    for (size_t from = 0; from < text.size();) {
      size_t to = text.find(L", ", from);
      std::wstring part = text.substr(from, to == std::wstring::npos ? to : to - from);
      from = to == std::wstring::npos ? text.size() : to + 2;
      size_t digits = part.starts_with(L"-") ? 1 : 0;
      while (digits < part.size() && iswdigit(part[digits]))
        ++digits;
      if (!digits || digits + 2 > part.size() || part[digits] != L' ' || !iswalpha(part[digits + 1]))
        return {};
      std::wstring words = part.substr(digits + 1);
      if (words.starts_with(L"to ") || words.find(L" - ") != std::wstring::npos)
        return {}; // "1 to 4" and "0 clear - 1 black" are ranges, not lists
      words[0] = wchar_t(towupper(words[0]));
      out.emplace_back(utf8(part.substr(0, digits)), words);
    }
    if (out.size() == 1 && out[0] != std::pair<std::string, std::wstring>{"1", L"Yes"})
      return {}; // "0 a still" explains one value of a number
    return out;
  }
  // "Does: walk / run / wait": the words are the values.
  static std::vector<std::pair<std::string, std::wstring>> wordChoices(const std::wstring &label) {
    std::vector<std::pair<std::string, std::wstring>> out;
    const size_t colon = label.find(L": ");
    if (colon == std::wstring::npos || label.find(L" / ", colon) == std::wstring::npos) return out;
    for (size_t from = colon + 2; from < label.size();) {
      const size_t to = label.find(L" / ", from);
      std::wstring word = label.substr(from, to == std::wstring::npos ? to : to - from);
      from = to == std::wstring::npos ? label.size() : to + 3;
      if (word.empty() || !std::all_of(word.begin(), word.end(), [](wchar_t c) { return c >= L'a' && c <= L'z'; })) return {};
      const std::string value = utf8(word);
      word[0] = wchar_t(towupper(word[0]));
      out.emplace_back(value, word);
    }
    return out;
  }
  static bool wordyField(const std::string &name) {
    for (const char *word : {"state", "name", "label", "text", "line", "speaker", "voice", "key", "code", "sound", "faction",
                             "style", "symbol", "title", "sky", "script", "models", "colour", "event", "locked", "needs"})
      if (name.find(word) != std::string::npos)
        return true;
    return name == "id"; // not "width", which has one in it
  }
  static bool wholeText(const std::string &value, double &v) {
    if (value.empty())
      return false;
    char *end = nullptr;
    v = std::strtod(value.c_str(), &end);
    return end == value.c_str() + value.size() && std::isfinite(v);
  }
  static Dial dialFor(const std::string &kindName, int field, const std::string &name, const std::string &key,
                      const std::string &value, const std::wstring &label) {
    Dial d;
    d.full = label;
    d.title = label;
    if (auto cut = d.title.find(L" ("); cut != std::wstring::npos && cut)
      d.title.resize(cut);
    for (auto stop : {L"; ", L": "})
      if (auto cut = d.title.find(stop); cut != std::wstring::npos && cut)
        d.title.resize(cut);
    if (!wordChoices(label).empty())
      d.title.resize(label.find(L": "));
    while (!d.title.empty() && d.title.back() == L' ')
      d.title.pop_back();
    if (auto open = label.find(L'('); open != std::wstring::npos) {
      const std::wstring in = label.substr(open + 1, label.find_first_of(L");,", open) - open - 1);
      d.unit = in == L"m" ? L" m" : in == L"s" || in == L"seconds" ? L" s" : in == L"degrees" ? L"\u00B0" : L"";
    }
    const auto *range = fieldRangeFor(kindName, key.empty() ? field : -1, key);
    double v = 0;
    const bool number = wholeText(value, v);
    if (key == "respawn") {
      d.choices = pickupWaits();
      if (std::any_of(d.choices.begin(), d.choices.end(), [&](auto &c) { return c.first == value; })) {
        d.mode = Dial::Choice;
        return d;
      }
      d.choices.clear(); // a time of their own: an ordinary bar, in seconds
    }
    // Water going somewhere: how hard, and which way on the plan. A strength of their own is an ordinary bar.
    if (key == "current" || (key == "heading" && kindName == "WATER") || key == "air" || key == "dry" || key == "land" || (key == "height" && kindName == "DOOR") || key == "rails" || key == "throws" || key == "armor" || key == "battered" || key == "boards" || key == "attached" ||
        key == "bars" || key == "zoom" || key == "zoomto") {
      if (key == "current")
        d.choices = {{"0", L"Still"}, {"0.6", L"Gentle"}, {"1.4", L"Strong"}, {"2.6", L"Fierce"}};
      else if (key == "heading")
        d.choices = {{"0", L"\u2192 Right"}, {"90", L"\u2193 Down"}, {"180", L"\u2190 Left"}, {"270", L"\u2191 Up"}};
      else if (key == "throws")
        d.choices = {{"no", L"Never"}, {"yes", L"Now and then"}, {"often", L"Every chance it gets"}};
      else if (key == "armor")
        d.choices = {{"yes", L"Twice the health"}, {"no", L"No"}};
      else if (key == "attached")
        d.choices = {{"no", L"No"}, {"loose", L"A nudge takes it"}, {"yes", L"Until taken or hit"}, {"firm", L"Only a blast or a hand"}};
      else if (key == "boards")
        d.choices = {{"0", L"None"}, {"1", L"One"}, {"2", L"Two"}, {"3", L"Three"}, {"4", L"Four"}};
      else if (key == "battered")
        d.choices = {{"0", L"As new"}, {"1", L"Knocked about"}, {"2", L"A wreck"}};
      else if (key == "bars")
        d.choices = {{"yes", L"Black bars"}, {"no", L"The whole screen"}};
      else if (key == "zoom" || key == "zoomto")
        d.choices = {{"0.7", L"Wide"}, {"1", L"As the eye sees"}, {"1.8", L"Closer"}, {"3", L"Close up"}};
      else if (key == "dry")
        d.choices = {{"no", L"No"}, {"yes", L"Dry, whatever is outside"}};
      else if (key == "land")
        d.choices = {{"1", L"Ground under everything"}, {"0", L"None: only what I build"}};
      else if (key == "height")
        d.choices = {{"1.2", L"A hatch"}, {"2.35", L"A person"}, {"3.4", L"A machine"}, {"5", L"A truck"}, {"8", L"A submarine"}};
      else if (key == "air")
        d.choices = {{"yes", L"Air"}, {"none", L"Nothing to breathe"}};
      else
        d.choices = {{"both", L"Both"}, {"left", L"Left"}, {"right", L"Right"}, {"none", L"None drawn"}};
      if (value.empty() || std::any_of(d.choices.begin(), d.choices.end(), [&](auto &c) { return c.first == value; })) {
        d.mode = Dial::Choice;
        return d;
      }
      d.choices.clear();
    }
    // Machines, and what a wall can be besides square and still.
    {
      using Words = std::vector<std::pair<std::string, std::wstring>>;
      Words words;
      if (key == "look" && kindName == "LIFT") for (const auto &[value, said] : liftLooks()) words.push_back({value, said});
      else if (key == "look" && kindName == "CHUTE") words = {{"glass", L"Glass"}, {"steel", L"Steel"}};
      else if (key == "side") words = {{"left", L"Off to its left"}, {"right", L"Off to its right"}};
      else if (key == "start" && kindName == "STORAGE") words = {{"shut", L"Shut"}, {"open", L"Open"}};
      else if (key == "glass") words = glassColours();
      else if (key == "glaze" && (kindName == "STRUCT" || kindName == "PRIM")) { for (const auto &k : paneKinds()) if (std::string_view("blohs").find(k.letter) != std::string_view::npos) words.push_back({k.word, k.name}); }
      else if (key == "glaze") { for (const auto &k : paneKinds()) if (*k.word) words.push_back({k.word, k.name}); }
      else if (key == "pane" && kindName == "GLAZING") for (const auto &k : paneKinds()) words.push_back({std::string(1, k.letter), k.name});
      else if (key == "tank") words = {{"yes", L"Its own: a room can go under it"}, {"no", L"The ground"}};
      else if (key == "fixed") words = {{"1", L"Stays where I put it"}, {"0", L"Stands on the ground"}};
      else if (key == "edgefade") words = {{"1", L"Haze closes in at the edge"}, {"0", L"Clear to the edge"}};
      else if (key == "fine") words = {{"1", L"Smooth, to ten centimetres"}, {"0", L"One-metre steps"}};
      else if (key == "legs" || key == "ease") words = {{"yes", L"Yes"}, {"no", L"No"}};
      else if (key == "loop") words = {{"yes", L"There and back, always"}, {"no", L"Only when told"}};
      else if (key == "again" && kindName == "MACHINE") words = {{"yes", L"The oldest comes back"}, {"no", L"Then it is empty"}};
      else if (key == "angle") words = {{"0", L"Square"}, {"15", L"15\u00B0"}, {"30", L"30\u00B0"}, {"45", L"45\u00B0"}, {"60", L"60\u00B0"}, {"-15", L"-15\u00B0"}, {"-30", L"-30\u00B0"}, {"-45", L"-45\u00B0"}};
      else if (key == "repeat") words = {{"3x1", L"3 along"}, {"5x1", L"5 along"}, {"10x1", L"10 along"}, {"1x5", L"5 down the plan"}, {"1x1x4", L"4 on top of each other"}, {"4x4", L"4 by 4"}, {"5x3x2", L"5 by 3, two high"}};
      if (!words.empty()) {
        if (value.empty() || std::any_of(words.begin(), words.end(), [&](auto &c) { return c.first == value; })) d.choices = std::move(words), d.mode = Dial::Choice;
        if (d.mode == Dial::Choice || key != "angle") return d; // (an angle of their own is a bar; the rest are typed)
      }
    }
    if (key == "eyeshine") {
      d.choices = {{"off", L"No"}, {"ffb347", L"Amber"}, {"7dff8a", L"Green"}, {"ff4a3c", L"Red"}, {"8fc4ff", L"Blue"}, {"ffffff", L"White"}};
      if (value.empty() || std::any_of(d.choices.begin(), d.choices.end(), [&](auto &c) { return c.first == value; }))
        d.mode = Dial::Choice;
      else
        d.choices.clear(); // a colour of their own: leave it typed
      return d;
    }
    if (auto worded = wordChoices(label); !worded.empty() && (value.empty() || std::any_of(worded.begin(), worded.end(), [&](auto &c) { return c.first == value; }))) {
      d.choices = std::move(worded);
      d.mode = Dial::Choice;
      return d;
    }
    if (!number && !value.empty())
      return d; // words, a colour, a list of models: typed
    d.choices = wordedValues(label);
    if (key == "desk" || key == "alight" || key == "frozen")
      d.choices = {{"1", L"Yes"}}; // off unless it says so
    if (!d.choices.empty()) {
      d.mode = d.choices.size() == 1 || (d.choices.size() == 2 && (d.choices[0].second == L"Yes" || d.choices[1].second == L"Yes"))
                   ? Dial::Switch : Dial::Choice;
      return d;
    }
    if (!range && (!number || wordyField(key.empty() ? name : key)))
      return d;
    d.mode = Dial::Number;
    d.radians = kindName == "ACTOR_KEY" && name == "yaw";
    if (range)
      d.ranged = true, d.lo = range->lo, d.hi = range->hi, d.whole = range->whole;
    else {
      d.whole = value.find('.') == std::string::npos && d.unit.empty() &&
                (name.find("count") != std::string::npos || name.find("steps") != std::string::npos || name == "wall" ||
                 name == "floor" || name == "ceiling" || name == "material" || name == "health" || name == "facing");
      if (name == "width" || name == "depth" || name == "height" || name == "w" || name == "d" || name == "h" || name == "scale")
        d.lo = 0;
    }
    return d;
  }

  // ---- The bar itself.
  Dial *dialOf(int slot) { return slot == ScaleSlot ? &scaleDial : slot >= 0 && slot < int(dials.size()) ? &dials[size_t(slot)] : nullptr; }
  HWND boxOf(int slot) { return slot == ScaleSlot ? modelScaleBox : slot >= 0 && slot < int(fieldInputs.size()) ? fieldInputs[size_t(slot)] : nullptr; }
  HWND barOf(int slot) { return slot == ScaleSlot ? scaleBar : slot >= 0 && slot < int(poolBars.size()) ? poolBars[size_t(slot)] : nullptr; }
  HWND makeBar(int slot) {
    static bool known = false;
    if (!known) {
      WNDCLASSW wc{};
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.lpfnWndProc = barProc;
      wc.lpszClassName = L"RawMetalBar";
      RegisterClassW(&wc);
      known = true;
    }
    HWND h = CreateWindowExW(0, L"RawMetalBar", L"", WS_CHILD | WS_TABSTOP, 0, 0, 10, 10, form,
                             reinterpret_cast<HMENU>(INT_PTR(12000 + slot)), GetModuleHandleW(nullptr), this);
    return h;
  }
  // How full the bar is. A field with limits fills between them; the rest fill towards the next round number up.
  static float barShare(const Dial &d, double v) {
    if (d.ranged && d.hi - d.lo <= 100)
      return float(std::clamp((v - d.lo) / std::max(1e-6, d.hi - d.lo), 0., 1.));
    double top = 1;
    for (int i = 0; top < std::fabs(v) * 1.15 && i < 24; ++i)
      top *= i % 3 == 1 ? 2.5 : 2;
    return float(std::clamp(std::fabs(v) / top, 0., 1.));
  }
  static double barStep(const Dial &d, double from) {
    if (d.whole)
      return 1;
    if (d.radians)
      return 3.14159265 / 12;
    if (d.ranged && d.hi - d.lo <= 2)
      return .05;
    return std::fabs(from) >= 200 ? 10 : std::fabs(from) >= 40 ? 1 : d.unit == L"\u00B0" ? 5 : .1;
  }
  static std::string barText(const Dial &d, double v) {
    v = std::clamp(v, d.lo, d.hi);
    return d.whole ? std::to_string(std::llround(v)) : trimmed(float(v));
  }
  void setBar(int slot, const std::string &value, bool final) {
    HWND box = boxOf(slot);
    if (!box)
      return;
    if (slot == ScaleSlot) {
      // Each step scales the thing as it was when grabbed, never the last step's answer, or it grows like a debt.
      if (record < 0 || scaleFrom.empty() || size_t(record) >= doc.lines.size())
        return;
      scaleShown = wide(value);
      doc.lines[size_t(record)] = scaleFrom;
      updateInspector();
      setControlText(box, scaleShown.c_str());
      apply(true);
      if (final)
        scaleFrom.clear(), scaleShown.clear();
    } else {
      setControlText(box, wide(value).c_str());
      if (record >= 0)
        apply(true);
    }
    if (HWND bar = barOf(slot))
      InvalidateRect(bar, nullptr, FALSE);
  }
  void nudgeBar(HWND bar, int step, bool fine = false) {
    const int slot = GetDlgCtrlID(bar) - 12000;
    const Dial *d = dialOf(slot);
    if (!d)
      return;
    const std::string now = utf8(label(boxOf(slot)));
    double v = 0;
    const bool number = wholeText(now, v);
    if (d->mode == Dial::Switch)
      setBar(slot, step > 0 ? "1" : "0", true);
    else if (d->mode == Dial::Choice) {
      int at = 0;
      for (size_t i = 0; i < d->choices.size(); ++i)
        if (d->choices[i].first == now)
          at = int(i) + step;
      setBar(slot, d->choices[size_t(std::clamp(at, 0, int(d->choices.size()) - 1))].first, true);
    } else if (d->mode == Dial::Number) {
      if (slot == ScaleSlot)
        scaleFrom = record >= 0 ? doc.lines[size_t(record)] : std::string{};
      const double by = barStep(*d, v) * (fine && !d->whole ? .1 : 1);
      setBar(slot, barText(*d, number ? std::round(v / by + step) * by : std::clamp(0., d->lo, d->hi)), true);
    }
  }
  void pressBar(HWND bar) {
    const int slot = GetDlgCtrlID(bar) - 12000;
    const Dial *d = dialOf(slot);
    if (!d)
      return;
    const std::string now = utf8(label(boxOf(slot)));
    if (d->mode == Dial::Switch) {
      sfx::play(sfx::Click, .6f, .05f);
      setBar(slot, number(now, 0) > 0 ? "0" : "1", true);
    } else if (d->mode == Dial::Choice) {
      if (quiet())
        return;
      HMENU menu = CreatePopupMenu();
      for (size_t i = 0; i < d->choices.size(); ++i)
        AppendMenuW(menu, MF_STRING | (d->choices[i].first == now ? MF_CHECKED : 0), i + 1, d->choices[i].second.c_str());
      RECT r{};
      GetWindowRect(bar, &r);
      const int picked = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom, 0, window, nullptr);
      DestroyMenu(menu);
      if (picked > 0 && picked <= int(d->choices.size()))
        setBar(slot, d->choices[size_t(picked) - 1].first, true);
    } else if (d->mode == Dial::Number) {
      typingSlot = slot;
      fieldLayout();
      if (HWND box = boxOf(slot); box && !backgroundTest) {
        SetFocus(box);
        SendMessageW(box, EM_SETSEL, 0, -1);
      }
    }
  }
  // A typed box goes back under its bar once you leave it.
  void doneTyping() {
    if (typingSlot < 0)
      return;
    typingSlot = -1;
    fieldLayout();
  }
  void paintBar(HWND h, HDC dc, const RECT &r) {
    const int slot = GetDlgCtrlID(h) - 12000;
    FillRect(dc, &r, panel);
    const Dial *d = dialOf(slot);
    if (!d || d->mode == Dial::Words)
      return;
    const COLORREF page = ui::pageInk(group);
    const bool hot = ui::hotControl == h || GetFocus() == h || barHeld && GetCapture() == h;
    const std::string now = utf8(label(boxOf(slot)));
    double v = 0;
    const bool number = wholeText(now, v);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, buttonFont);
    if (d->mode == Dial::Switch) {
      const bool on = number && v > 0;
      const int mid = (r.top + r.bottom) / 2;
      RECT track{r.left + 1, mid - 11, r.left + 45, mid + 11};
      ui::roundBox(dc, track, on ? page : ui::Field, hot ? page : on ? page : ui::FieldEdge, 22);
      RECT knob{on ? track.right - 20 : track.left + 3, track.top + 3, on ? track.right - 4 : track.left + 19, track.bottom - 3};
      ui::roundBox(dc, knob, on ? ui::Paper : ui::InkSoft, on ? ui::Paper : ui::InkSoft, 16);
      RECT word{track.right + 10, r.top, r.right, r.bottom};
      SetTextColor(dc, on ? ui::Ink : ui::InkSoft);
      DrawTextW(dc, on ? L"Yes" : L"No", -1, &word, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
      return;
    }
    ui::roundBox(dc, r, ui::Field, hot ? page : ui::FieldEdge, 12);
    std::wstring text;
    if (d->mode == Dial::Choice) {
      text = wide(now);
      for (const auto &[value, words] : d->choices)
        if (value == now)
          text = words;
      if (text.empty())
        text = L"As usual";
      const int cx = r.right - 15, cy = (r.top + r.bottom) / 2;
      auto pen = CreatePen(PS_SOLID, 2, hot ? page : ui::InkSoft);
      auto old = SelectObject(dc, pen);
      MoveToEx(dc, cx - 4, cy - 2, nullptr), LineTo(dc, cx, cy + 2), LineTo(dc, cx + 5, cy - 3);
      SelectObject(dc, old), DeleteObject(pen);
      RECT words{r.left + 10, r.top, r.right - 26, r.bottom};
      SetTextColor(dc, ui::Ink);
      DrawTextW(dc, text.c_str(), -1, &words, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
      return;
    }
    if (slot == ScaleSlot) {
      const std::wstring said = scaleShown.empty() ? wide(now) : scaleShown;
      v = _wtof(said.c_str());
      text = said + L"\u00D7";
    } else
      if (d->radians)
        text = number ? wide(trimmed(float(std::round(v * 57.29578)))) + L"\u00B0" : L"as usual";
      else
        text = number ? wide(trimmed(float(std::round(v * 100) / 100))) + d->unit : L"as usual"; // the box keeps every digit; nobody needs to read them
    if (number) {
      const int full = r.right - r.left - 4, at = std::max(9, int(full * (slot == ScaleSlot ? std::clamp(float(v) * .5f, 0.f, 1.f) : barShare(*d, v))));
      RECT filled{r.left + 2, r.top + 2, r.left + 2 + at, r.bottom - 2};
      if (d->ranged && d->lo < 0 && d->hi > 0 && d->hi - d->lo <= 100) { // goes both ways: fill from nought
        const int nought = r.left + 2 + int(full * barShare(*d, 0)), here = r.left + 2 + int(full * barShare(*d, v));
        filled.left = std::max(int(r.left) + 2, std::min(nought, here) - 4), filled.right = std::min(int(r.right) - 2, std::max(nought, here) + 4);
      }
      const COLORREF tone = ui::mix(ui::Field, page, hot ? .55f : .42f);
      ui::roundBox(dc, filled, tone, tone, 9);
    }
    RECT words = r;
    SetTextColor(dc, number ? ui::Ink : ui::InkSoft);
    DrawTextW(dc, text.c_str(), -1, &words, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  }
  static LRESULT CALLBACK barProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (m == WM_NCCREATE)
      SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams));
    if (!e)
      return DefWindowProcW(h, m, w, l);
    static int grabX = 0;
    static double grabV = 0;
    static bool moved = false;
    static HWND grabbed = nullptr;
    static std::string waiting;    // a value the picture has not been told yet
    static ULONGLONG told = 0;
    const int slot = GetDlgCtrlID(h) - 12000;
    const Dial *d = e->dialOf(slot);
    auto let = [&] { // the hand is off it: tell the last value, one Undo for the whole drag
      if (!e->barHeld)
        return;
      if (!waiting.empty())
        e->setBar(slot, waiting, true);
      waiting.clear();
      e->barHeld = false;
      e->scaleFrom.clear(), e->scaleShown.clear();
      InvalidateRect(h, nullptr, FALSE);
    };
    try {
      switch (m) {
      case WM_ERASEBKGND:
        return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC screen = BeginPaint(h, &ps);
        {
          DRAWITEMSTRUCT whole{};
          whole.hDC = screen;
          GetClientRect(h, &whole.rcItem);
          const skin::Buffered buffered(whole);
          e->paintBar(h, buffered.item.hDC, buffered.item.rcItem);
        }
        EndPaint(h, &ps);
        return 0;
      }
      case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, d && d->mode == Dial::Number ? IDC_SIZEWE : IDC_HAND));
        return TRUE;
      case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
      case WM_SETFOCUS:
      case WM_KILLFOCUS:
        InvalidateRect(h, nullptr, FALSE);
        return 0;
      case WM_MOUSEWHEEL:
        return SendMessageW(e->form, m, w, l);
      case WM_LBUTTONDOWN: {
        if (!d)
          return 0;
        SetFocus(h); // a box still being typed in keeps its value first
        SetCapture(h);
        grabbed = h;
        grabX = GET_X_LPARAM(l), moved = false, waiting.clear();
        grabV = std::clamp(0., d->lo, d->hi);
        wholeText(utf8(label(e->boxOf(slot))), grabV);
        return 0;
      }
      case WM_MOUSEMOVE: {
        if (ui::hotControl != h) {
          HWND old = ui::hotControl;
          ui::hotControl = h;
          if (old && IsWindow(old))
            InvalidateRect(old, nullptr, FALSE);
          InvalidateRect(h, nullptr, FALSE);
          TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, h, 0};
          TrackMouseEvent(&track);
          if (d)
            e->message(d->full + (d->mode == Dial::Number ? L".  Drag it, or click to type. Shift is finer." : L"."));
        }
        if (grabbed != h || !d || d->mode != Dial::Number)
          return 0;
        const int dx = GET_X_LPARAM(l) - grabX;
        if (!moved && std::abs(dx) < 4)
          return 0;
        if (!moved) {
          moved = true;
          e->barHeld = true, e->barRemembered = false;
          if (slot == ScaleSlot)
            e->scaleFrom = e->record >= 0 ? e->doc.lines[size_t(e->record)] : std::string{};
        }
        RECT r{};
        GetClientRect(h, &r);
        const bool fine = w & MK_SHIFT;
        // Across the bar is the whole range where there is one; otherwise across it is about the size it already is.
        const double across = d->ranged && d->hi - d->lo <= 100 ? d->hi - d->lo : std::max(1., std::fabs(grabV)) * 1.5;
        double by = d->whole ? 1 : across > 60 ? 1 : across > 3 ? .05 : .02;
        if (fine && !d->whole)
          by *= .2;
        const double v = grabV + dx * across / std::max(60L, r.right) * (fine ? .2 : 1);
        std::string next = barText(*d, std::round(v / by) * by);
        if (slot == ScaleSlot && number(next, 1) < .05f)
          next = "0.05";
        waiting = next;
        if (GetTickCount64() - told >= 45) {
          told = GetTickCount64();
          waiting.clear();
          e->setBar(slot, next, false);
          static ULONGLONG lastTick = 0;
          if (!e->quiet() && told - lastTick > 70)
            lastTick = told, sfx::play(sfx::Slider, .7f, .1f);
        }
        return 0;
      }
      case WM_LBUTTONUP: {
        if (grabbed != h)
          return 0;
        const bool click = !moved;
        grabbed = nullptr;
        let();
        ReleaseCapture();
        if (click)
          e->pressBar(h);
        return 0;
      }
      case WM_CAPTURECHANGED:
        grabbed = nullptr;
        let();
        return 0;
      case WM_MOUSELEAVE:
        if (ui::hotControl == h)
          ui::hotControl = nullptr;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
      case WM_KEYDOWN:
        if (w == VK_LEFT || w == VK_RIGHT)
          return e->nudgeBar(h, w == VK_RIGHT ? 1 : -1, GetKeyState(VK_SHIFT) < 0), 0;
        if (w == VK_RETURN || w == VK_SPACE)
          return e->pressBar(h), 0;
        break;
      }
    } catch (const std::exception &error) {
      e->barHeld = false;
      e->message(wide(error.what()));
      return 0;
    }
    return DefWindowProcW(h, m, w, l);
  }

  // A hand on the nth bar in sight, for the tests and the picture script: press, drag, let go (or stay holding).
  bool dragBar(int nth, int dx, bool release = true) {
    std::vector<HWND> shown;
    for (int slot = -1; slot < int(poolBars.size()); ++slot)
      if (HWND bar = slot < 0 ? scaleBar : poolBars[size_t(slot)]; bar && (GetWindowLongPtrW(bar, GWL_STYLE) & WS_VISIBLE))
        shown.push_back(bar);
    if (nth < 0 || nth >= int(shown.size()))
      return false;
    HWND bar = shown[size_t(nth)];
    auto at = [](int x) { return MAKELPARAM(x, 12); };
    SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, at(40));
    for (int i = 1; dx && i <= 6; ++i)
      SendMessageW(bar, WM_MOUSEMOVE, MK_LBUTTON, at(40 + dx * i / 6));
    if (release)
      SendMessageW(bar, WM_LBUTTONUP, 0, at(40 + dx));
    return true;
  }
  void verifyBars() {
    auto require = [](bool ok, const char *what) { if (!ok) throw std::runtime_error(what); };
    // Labels that hide a list give it up; labels that hold a range keep it.
    require(wordedValues(L"Looks like (0 screen, 1 letter, 2 note, 3 sticky)").size() == 4, "a list of values was not read out of its label");
    require(wordChoices(L"Does: walk / run / wait").size() == 3 && wordChoices(L"Balcony edge material (LAYER) / broken edge (BREACH)").empty(), "a list of words was not read out of its label");
    require(wordedValues(L"Murk (0 clear - 1 black)").empty() && wordedValues(L"Team (0 anyone, 1 to 4)").empty() &&
            wordedValues(L"Turn (degrees; 0 east, 90 south)").empty(), "a range was taken for a list of values");
    require(dialFor("LEAD", 0, "live", {}, "1", L"Shocks (1 yes)").mode == Dial::Switch, "a yes/no is not a switch");
    require(dialFor("FIXTURE", 6, "width", {}, "2.2", L"Width (m)").mode == Dial::Number, "a width is not a bar");
    require(dialFor("SIGN", 5, "title", {}, "12", L"Big words").mode == Dial::Words, "a sign that says 12 became a number");
    // Bigger, smaller: the first row of a picked model.
    require(record >= 0 && modelScaleShown && scaleBar, "no size bar for a model");
    const std::string before = doc.text();
    const auto was = NativeDocument::fields(doc.lines[size_t(record)]);
    const size_t steps = history.size(), at = nativeModelWidth(was);
    require(dragBar(0, 60), "no bar to drag");
    const auto now = NativeDocument::fields(doc.lines[size_t(record)]);
    const float grown = number(now[at], 0) / std::max(.001f, number(was[at], 0));
    require(grown > 1.1f && std::fabs(number(now[at + 2], 0) / std::max(.001f, number(was[at + 2], 0)) - grown) < .02f, "the size bar did not grow the model whole");
    require(history.size() == steps + 1, "one drag of the size bar was not one Undo");
    require(label(modelScaleBox) == L"1", "the size bar did not go back to 1");
    SendMessageW(window, WM_COMMAND, Undo, 0);
    require(doc.text() == before, "Undo did not take the whole drag back");
  }

  // ---- The card at the top: what you are holding, or what you picked, by its own name and picture.
  std::string pictureOf(const std::vector<std::string> &f) const {
    if (f.empty())
      return {};
    auto at = [&](const char *field) -> std::string {
      const int schema = schemaFor(f);
      if (schema < 0)
        return {};
      const auto &names = schemas[size_t(schema)].fields;
      auto it = std::find(names.begin(), names.end(), field);
      const size_t i = size_t(it - names.begin());
      return it != names.end() && i < f.size() ? f[i] : std::string{};
    };
    if (f[0] == "FIXTURE" || f[0] == "CLUTTER")
      if (auto model = at("model"); !model.empty())
        return "model-" + model;
    if (f[0] == "PRIM" && f.size() > 2)
      for (int k = 0; k < retro::prim::kindCount; ++k)
        if (f[2] == retro::prim::kinds[size_t(k)].name)
          return "prim-" + std::to_string(k);
    if (f[0] == "STRUCT")
      if (auto material = at("material"); !material.empty())
        return "mat-" + material;
    if (f[0] == "CREATURE" && f.size() > 2)
      return "beast-" + f[2];
    if (const int who = roleOf(f); who >= 0)
      return "who-" + std::to_string(people[who].visual);
    return {};
  }
  // The person an actor's pose, post or routine belongs to: a row of people[], -1 for anything else.
  int roleOf(const std::vector<std::string> &f) const {
    if (f.size() < 3 || !f[0].starts_with("ACTOR"))
      return -1;
    int visual = -1;
    if (f[0] == "ACTOR")
      visual = f.size() > 3 ? int(number(f[3], -1)) : -1;
    else
      for (auto i : doc.records("ACTOR", map)) {
        const auto a = NativeDocument::fields(doc.lines[i]);
        if (a.size() > 7 && a[7] == f[2])
          visual = int(number(a[3], -1));
      }
    for (int i = 0; i < int(std::size(people)); ++i)
      if (visual >= 0 && people[i].visual == visual)
        return i;
    return -1;
  }
  std::wstring nameOf(const std::vector<std::string> &f) const {
    if (f.empty())
      return {};
    const std::string picture = pictureOf(f);
    if (picture.starts_with("model-"))
      for (const auto &[id, name] : models)
        if (picture == "model-" + std::to_string(id))
          return parts::nice(name);
    if (picture.starts_with("prim-"))
      return parts::nice(f[2]);
    if (picture.starts_with("beast-") && creatureList) {
      const int k = int(number(f[2], -1));
      wchar_t text[64]{};
      if (k >= 0 && k < SendMessageW(creatureList, CB_GETCOUNT, 0, 0) && SendMessageW(creatureList, CB_GETLBTEXTLEN, WPARAM(k), 0) < 60)
        SendMessageW(creatureList, CB_GETLBTEXT, WPARAM(k), reinterpret_cast<LPARAM>(text));
      if (*text)
        return text;
    }
    if (const int who = roleOf(f); who >= 0)
      return people[who].label;
    return plainKind(f[0]);
  }
  struct Card {
    std::wstring name, words, icon;
    std::string picture;
    int page = 0;
  };
  Card cards[2]; // the tool, the picked thing
  Card toolCard() const {
    const auto &info = toolInfo[std::clamp(tool, 0, ToolCount - 1)];
    std::wstring words = toolHint(tool);
    for (size_t at; (at = words.find(L"on the right")) != std::wstring::npos;)
      words.replace(at, 12, L"below"); // the card sits on the right already
    return {info.name, words, info.name, {}, info.group};
  }
  Card pickedCard() const {
    Card c;
    if (record < 0 || record >= int(doc.lines.size()))
      return c;
    if (selectedRecords.size() > 1)
      return {std::to_wstring(selectedRecords.size()) + L" things", L"They move, turn, copy and delete together.", L"Copy area", {}, group};
    const auto f = NativeDocument::fields(doc.lines[size_t(record)]);
    c.name = nameOf(f), c.picture = pictureOf(f), c.page = group;
    for (const auto &info : toolInfo)
      if (*info.kind && f[0] == info.kind) {
        c.icon = info.name, c.page = info.group;
        break;
      }
    if (f[0].starts_with("ACTOR"))
      c.icon = L"Person", c.page = 2;
    const std::wstring kindName = plainKind(f[0]);
    c.words = c.name == kindName ? L"" : kindName + L". ";
    if (nativeSizedModel(f)) {
      const size_t at = nativeModelWidth(f);
      if (at + 2 < f.size())
        c.words = wide(trimmed(number(f[at], 0))) + L" \u00D7 " + wide(trimmed(number(f[at + 1], 0))) + L" m, " +
                  wide(trimmed(number(f[at + 2], 0))) + L" m tall. ";
    }
    c.words += controllerHints ? L"X grabs it, Y turns it." : L"Drag to move it, R to turn it.";
    return c;
  }
  int cardHeight(const Card &c, int width) const {
    HDC dc = GetDC(window);
    auto old = SelectObject(dc, smallFont);
    RECT words{0, 0, std::max(60, width - 92), 0};
    DrawTextW(dc, c.words.c_str(), -1, &words, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(window, dc);
    return std::clamp(int(words.bottom) + 46, 84, 172);
  }
  void drawCard(const DRAWITEMSTRUCT *d, const Card &c) {
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    FillRect(dc, &r, panel);
    const COLORREF page = ui::pageInk(c.page);
    ui::roundBox(dc, r, ui::mix(ui::Paper, page, .13f), ui::mix(ui::PaperEdge, page, .4f), 18);
    RECT frame{r.left + 10, r.top + 10, r.left + 74, r.top + 74};
    HBITMAP b = c.picture.empty() ? nullptr : thumbs.get(c.picture);
    ui::roundBox(dc, frame, b ? ui::Field : ui::mix(ui::Paper, page, .3f), ui::mix(ui::PaperEdge, page, .55f), 14);
    if (b) {
      HDC pic = CreateCompatibleDC(dc);
      auto old = SelectObject(pic, b);
      BITMAP info{};
      GetObjectW(b, sizeof info, &info);
      SetStretchBltMode(dc, HALFTONE);
      StretchBlt(dc, frame.left + 3, frame.top + 3, 58, 58, pic, 0, 0, info.bmWidth, info.bmHeight, SRCCOPY);
      SelectObject(pic, old);
      DeleteDC(pic);
    } else
      skin::drawIcon(dc, c.icon, RECT{frame.left + 13, frame.top + 13, frame.right - 13, frame.bottom - 13}, page);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ui::Ink);
    SelectObject(dc, headingFont);
    RECT name{frame.right + 12, r.top + 9, r.right - 8, r.top + 34};
    DrawTextW(dc, c.name.c_str(), -1, &name, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SetTextColor(dc, ui::InkSoft);
    SelectObject(dc, smallFont);
    RECT words{name.left, r.top + 36, r.right - 8, r.bottom - 6};
    DrawTextW(dc, c.words.c_str(), -1, &words, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
  }

  // ---- Pictures in place of a list of words. The list is still there, hidden, and still in charge.
  struct Gallery {
    parts::Grid grid;
    HWND *list = nullptr;
    int id = 0, tool = -1, least = 0, most = 0, heldTool = -1;
  };
  Gallery galleries[3]; // plants, people, creatures
  void makeGalleries(HINSTANCE instance) {
    auto fill = [&](Gallery &g, HWND *list, int id, int forTool, int cell, int least, int most, const std::function<std::string(int)> &key) {
      g.list = list, g.id = id, g.tool = forTool, g.least = least, g.most = most;
      g.grid.cache = &thumbs, g.grid.font = smallFont, g.grid.cell = cell;
      g.grid.hwnd = CreateWindowExW(0, L"RawMetalPictures", L"", WS_CHILD | WS_VSCROLL, 0, 0, 10, 10, window, nullptr, instance, &g.grid);
      std::vector<parts::Item> items;
      for (int i = 0; i < int(SendMessageW(*list, CB_GETCOUNT, 0, 0)); ++i) {
        wchar_t text[128]{};
        if (SendMessageW(*list, CB_GETLBTEXTLEN, WPARAM(i), 0) < 127)
          SendMessageW(*list, CB_GETLBTEXT, WPARAM(i), reinterpret_cast<LPARAM>(text));
        items.push_back({key(i), text, i, 0});
      }
      g.grid.set(std::move(items), listIndex(*list));
      g.grid.placeholder = [forTool](const parts::Item &) { return ui::mix(ui::Field, ui::pageInk(toolInfo[forTool].group), .3f); };
      g.grid.onPick = [this, &g](int i, bool) {
        SendMessageW(*g.list, CB_SETCURSEL, WPARAM(i), 0);
        g.grid.selected = i;
        InvalidateRect(g.grid.hwnd, nullptr, FALSE);
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(g.id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(*g.list));
      };
    };
    fill(galleries[0], &natureSetList, NatureSetList, NatureTool, 96, 240, 240, [](int i) {
      using namespace retro::model;
      static const int face[] = {pine_a, bush_b, tall_grass_l, rock_mossy, fern_a, oak_b};
      return "model-" + std::to_string(face[std::clamp(i, 0, int(std::size(face)) - 1)]);
    });
    fill(galleries[1], &roleList, RoleList, 13, 96, 190, 480, [](int i) {
      const int visual = people[std::clamp(i, 0, int(std::size(people)) - 1)].visual;
      return visual < 0 ? std::string("who-start") : "who-" + std::to_string(visual);
    });
    fill(galleries[2], &creatureList, CreatureList, CreatureTool, 96, 190, 470, [](int i) { return "beast-" + std::to_string(i); });
  }
  // Puts the held tool's pictures at y and says how tall they came out; hides the rest.
  int placeGallery(int rx, int y, int room, bool shown) {
    int used = 0;
    for (auto &g : galleries) {
      if (!g.grid.hwnd)
        continue;
      const bool on = shown && g.tool == tool && (g.tool != NatureTool || listIndex(natureModeList) == 0);
      showControl(g.grid.hwnd, on);
      if (!on) {
        g.heldTool = -1;
        continue;
      }
      const int height = std::clamp(room, g.least, g.most);
      placeControl(g.grid.hwnd, rx, y, 312, height, TRUE);
      g.grid.selected = listIndex(*g.list);
      if (g.heldTool != tool) { // just out of the box: from the top, unless the pick is further down
        g.grid.scroll = 0;
        g.grid.layoutSpots();
        for (const auto &s : g.grid.spots)
          if (s.item == g.grid.selected && s.box.bottom > height)
            g.grid.scroll = s.box.top - 8;
        g.grid.layoutSpots();
      }
      g.heldTool = tool;
      used = height + 8;
    }
    return used;
  }
  // Their portraits, taken by the same studio as the furniture.
  template <class Shot> void portraitThumbnails(const NativeDocument &base, Shot &&shot) {
    auto lamps = [](NativeDocument &d) {
      d.add({"LIGHT", "0", "14.5", "11", "3.2", "0", "0", "1.7", "16", "4600"});
      d.add({"LIGHT", "0", "13.2", "14.6", "2.6", "0", "0", "1.2", "14", "5400"});
    };
    const std::string facing = "0.785398"; // south-east, where the camera stands
    std::set<int> done;
    for (const auto &who : people) {
      if (who.visual < 0 || !done.insert(who.visual).second)
        continue;
      NativeDocument d = base;
      d.add({"TIMED_SEQUENCE", "0", "studio", "studio_done", "0", "0", "24", "24", "-100", "100", "60000", "60000", "0", "0", "0", "0", "1", "1"});
      const float tall = personHeight(who.visual);
      const bool head = who.visual == 0 || who.visual > 3; // people from the chest up; bodies and a trolley whole
      d.add({"ACTOR", "0", "studio", std::to_string(who.visual), trimmed(tall), "0", "0", "0"});
      d.add({"ACTOR_KEY", "0", "0", "0", "12", "12", "0", facing, "0", "0"});
      d.add({"ACTOR_KEY", "0", "0", "60000", "12", "12", "0", facing, "0", "1"});
      lamps(d);
      const float away = tall * (head ? .92f : 1.7f);
      shot("who-" + std::to_string(who.visual), d, 12 + away * .7071f, 12 + away * .7071f, tall * (head ? .93f : .95f), 225, tall * (head ? .74f : .42f), away);
    }
    for (int k = 0; k < 11; ++k) {
      NativeDocument d = base;
      d.add({"CREATURE", "0", std::to_string(k), "12", "12", "0", "", "", "studio_never"});
      lamps(d);
      shot("beast-" + std::to_string(k), d, 13.9f, 13.9f, 1.6f, 225, .95f, 2.7f);
    }
  }
