  // ---- The mock-up wanted a shelf along the bottom. It got windows instead: they can sit on another screen,
  // and they do not squash the pictures. "Things" is everything on this map; "Sounds" is the sound box.
  HWND thingsWindow = nullptr, soundsWindow = nullptr, stepsWindow = nullptr;
  bool fillingSteps = false;

  // What one step did, in a few words, by laying the map before it over the map after it.
  static std::wstring stepWords(const std::string &before, const std::string &after) {
    const size_t least = std::min(before.size(), after.size());
    size_t head = size_t(std::mismatch(before.begin(), before.begin() + std::ptrdiff_t(least), after.begin()).first - before.begin());
    while (head > 0 && before[head - 1] != '\n')
      --head;
    size_t tail = 0;
    while (tail < least - head && before[before.size() - 1 - tail] == after[after.size() - 1 - tail])
      ++tail;
    while (tail > 0 && before[before.size() - tail - 1] != '\n' && before.size() - tail > head)
      --tail;
    const auto kinds = [&](const std::string &text) {
      std::vector<std::string> out;
      std::istringstream in(text.substr(head, text.size() - tail > head ? text.size() - tail - head : 0));
      for (std::string line; std::getline(in, line);)
        if (const auto bar = line.find('|'); bar != std::string::npos && line[0] != '#')
          out.push_back(line.substr(0, bar));
      return out;
    };
    const auto was = kinds(before), now = kinds(after);
    const auto &told = now.size() >= was.size() ? now : was;
    if (told.empty())
      return L"A small change";
    const bool one = std::all_of(told.begin(), told.end(), [&](const auto &k) { return k == told[0]; });
    std::wstring thing = plainKind(told[0]);
    if (!thing.empty())
      thing[0] = wchar_t(::towlower(thing[0]));
    const auto many = now.size() > was.size() ? now.size() - was.size() : was.size() > now.size() ? was.size() - now.size() : now.size();
    return (now.size() > was.size() ? L"Added " : was.size() > now.size() ? L"Took away " : L"Changed ") + thing +
           (many > 1 ? (one ? L", " + std::to_wstring(many) + L" of them" : L" and more, " + std::to_wstring(many) + L" things") : std::wstring());
  }
  void fillSteps() {
    if (!stepsWindow || fillingSteps)
      return;
    fillingSteps = true;
    HWND list = ::GetDlgItem(stepsWindow, 2);
    const std::string now = doc.text();
    std::vector<const std::string *> text;
    for (const auto &t : history)
      text.push_back(&t);
    text.push_back(&now);
    for (size_t i = future.size(); i-- > 0;)
      text.push_back(&future[i]);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(history.size() >= UndoSteps ? L"As far back as it goes" : L"When you opened it"));
    for (size_t i = 1; i < text.size(); ++i)
      SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((std::to_wstring(i) + L".  " + stepWords(*text[i - 1], *text[i])).c_str()));
    SendMessageW(list, LB_SETCURSEL, history.size(), 0);
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
    fillingSteps = false;
  }
  bool stepsOpen() const { return stepsWindow && IsWindowVisible(stepsWindow); }

  void fillThings() {
    HWND list = ::GetDlgItem(thingsWindow, 2), find = ::GetDlgItem(thingsWindow, 1);
    wchar_t typed[80]{};
    GetWindowTextW(find, typed, 80);
    std::wstring want = typed;
    std::transform(want.begin(), want.end(), want.begin(), ::towlower);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    static const std::set<std::string> shown{"LIGHT", "FIXTURE", "DOOR", "SIGN", "CREATURE", "PICKUP", "TERMINAL", "STRUCT", "PRIM",
        "STAIR", "PIPE", "WATER", "HAZARD", "CLUTTER", "ZONE", "SCRIPT_EVENT", "EMITTER", "AMBIENT", "LEAD", "SPAWN", "BREAKABLE",
        "JOINT", "CLOTH", "GLAZING", "BREACH", "COMPACTOR", "LIFT", "DARK", "STATION", "SIGNAL", "DECISION", "CHOICE", "CHASE",
        "MOVER", "CONVEYOR", "TRACK", "CART", "CHUTE", "MACHINE", "STORAGE", "CARGO_LIFT", "SEQUENCE_CUE", "VISIBLE_GROUP", "TIMED_SEQUENCE"};
    const std::string mine = std::to_string(map);
    std::map<std::string, int> counted;
    for (size_t i = 0; i < doc.lines.size(); ++i) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 2 || f[1] != mine || (!shown.contains(f[0]) && !f[0].starts_with("ACTOR")))
        continue;
      std::wstring name = plainKind(f[0]) + L" " + std::to_wstring(++counted[f[0]]);
      std::wstring low = name;
      std::transform(low.begin(), low.end(), low.begin(), ::towlower);
      if (!want.empty() && low.find(want) == std::wstring::npos)
        continue;
      const auto row = SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
      SendMessageW(list, LB_SETITEMDATA, row, LPARAM(i));
      if (int(i) == record)
        SendMessageW(list, LB_SETCURSEL, row, 0);
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
  }
  void fillSounds() {
    HWND list = ::GetDlgItem(soundsWindow, 2);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    const int count = int(SendMessageW(soundList, CB_GETCOUNT, 0, 0));
    for (int i = 0; i < count; ++i) {
      std::wstring text(size_t(std::max<LRESULT>(0, SendMessageW(soundList, CB_GETLBTEXTLEN, i, 0))) + 1, L'\0');
      SendMessageW(soundList, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(text.data()));
      SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    }
    SendMessageW(list, LB_SETCURSEL, SendMessageW(soundList, CB_GETCURSEL, 0, 0), 0);
  }

  static LRESULT CALLBACK popoutProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!e)
      return DefWindowProcW(h, m, w, l);
    const bool things = h == e->thingsWindow;
    if (m == WM_SIZE) {
      RECT r{};
      GetClientRect(h, &r);
      const int top = things ? 44 : 10;
      if (things)
        MoveWindow(::GetDlgItem(h, 1), 10, 10, r.right - 20, 26, TRUE);
      MoveWindow(::GetDlgItem(h, 2), 10, top, r.right - 20, r.bottom - top - 34, TRUE);
      MoveWindow(::GetDlgItem(h, 3), 10, r.bottom - 26, r.right - 20, 20, TRUE);
      return 0;
    }
    if (m == WM_ACTIVATE && LOWORD(w) != WA_INACTIVE) {
      things ? e->fillThings() : h == e->stepsWindow ? e->fillSteps() : e->fillSounds(); // the map may have changed while you were away
      return 0;
    }
    if (m == WM_COMMAND && LOWORD(w) == 1 && HIWORD(w) == EN_CHANGE) {
      e->fillThings();
      return 0;
    }
    if (m == WM_COMMAND && LOWORD(w) == 2 && HIWORD(w) == LBN_SELCHANGE) {
      HWND list = ::GetDlgItem(h, 2);
      const auto row = SendMessageW(list, LB_GETCURSEL, 0, 0);
      if (row < 0)
        return 0;
      if (things) {
        const auto line = int(SendMessageW(list, LB_GETITEMDATA, row, 0));
        if (line >= 0 && line < int(e->doc.lines.size())) {
          SendMessageW(e->window, WM_COMMAND, ToolBase + 0, 0);
          e->selectRecord(line);
          e->relayout();
          e->publish(false, false);
        }
      } else if (h == e->stepsWindow) {
        e->scrubTo(int(row));
      } else {
        SendMessageW(e->window, WM_COMMAND, ToolBase + SoundTool, 0);
        SendMessageW(e->soundList, CB_SETCURSEL, row, 0);
        SendMessageW(e->window, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(e->soundList), CBN_SELCHANGE), reinterpret_cast<LPARAM>(e->soundList));
      }
      return 0;
    }
    if (m == WM_CLOSE) {
      ShowWindow(h, SW_HIDE);
      return 0;
    }
    return DefWindowProcW(h, m, w, l);
  }
  void openPopout(HWND &slot, const wchar_t *title, const wchar_t *hint, bool things) {
    if (!slot) {
      WNDCLASSW wc{};
      wc.hInstance = GetModuleHandleW(nullptr);
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpfnWndProc = popoutProc;
      wc.lpszClassName = L"RawMetalPopout";
      RegisterClassW(&wc);
      RECT owner{};
      GetWindowRect(window, &owner);
      slot = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT, wc.lpszClassName, title,
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, owner.left + (things ? 290 : 590),
                             owner.top + 140, 280, 520, window, nullptr, wc.hInstance, nullptr);
      SetWindowLongPtrW(slot, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
      auto child = [&](int id, const wchar_t *cls, const wchar_t *text, DWORD style) {
        HWND made = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, slot, reinterpret_cast<HMENU>(INT_PTR(id)),
                                    wc.hInstance, nullptr);
        SendMessageW(made, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return made;
      };
      if (things) {
        HWND find = child(1, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP);
        SendMessageW(find, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Find a thing"));
      }
      child(2, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP);
      child(3, L"STATIC", hint, SS_NOPREFIX);
      SendMessageW(slot, WM_SIZE, 0, 0);
    }
    things ? fillThings() : slot == stepsWindow ? fillSteps() : fillSounds();
    ShowWindow(slot, dock.persist ? SW_SHOW : SW_SHOWNOACTIVATE);
    skin::dressWindow(slot);
    skin::kit(slot);
  }
  void openThings() { openPopout(thingsWindow, L"Things on this map", L"Click one to pick it.", true); }
  void openSteps() { openPopout(stepsWindow, L"History", L"Click a step to go back to it.", false); }
  void openSounds() { openPopout(soundsWindow, L"Sounds", L"Click one, then click the map.", false); }
