  // ---- A person's other pages, and Ctrl+C / Ctrl+V (included inside Editor) ----
  // A person is one ACTOR line, a few poses and up to a dozen ACTOR_ lines about him that only somebody with the file open
  // in Notepad ever saw. Pick a person and "More about them" lists every one; the ones he has not got yet are written, with
  // sane values, when you open them.
  struct PersonPage {
    const char *kind;
    const wchar_t *name;
    bool guard; // the engine refuses this one for anybody who is not a guard (ACTOR_AI mode 3)
    std::vector<std::string> values; // after the person's number; $ is his own name for a state
  };
  static const std::vector<PersonPage> &personPages() {
    static const std::vector<PersonPage> pages{
        {"ACTOR_AI", L"What they do", false, {"1", "", "1.4", "2", "6"}},
        {"ACTOR_GUARD", L"How well they see", true, {"12", "0.5", "600", "4000", ""}},
        {"ACTOR_WEAPON", L"Gun", true, {"2", "650", "1000", "9", "18"}},
        {"ACTOR_ROLE", L"Job in the squad", true, {"1"}},
        {"ACTOR_TACTICS", L"Tactics", true, {"1", "1"}},
        {"ACTOR_FACTION", L"Side and squad", false, {"2", ""}},
        {"ACTOR_STANCE", L"What the squad thinks of you", false, {"$_stance"}},
        {"ACTOR_VOICE", L"Voice", false, {"1"}},
        {"ACTOR_HEALTH", L"Health", false, {"90", "$_damage", "$_dead"}},
        {"ACTOR_RISE", L"Knocked over", true, {"8"}},
        {"ACTOR_SUSPEND", L"Hung from above", false, {"3"}},
    };
    return pages;
  }
  HWND personPageList = nullptr;
  std::vector<int> personPageRows; // what each row of the list opens: -1 the person, or an index into personPages()
  // The person the picked record is about, on this map; -1 when it is not about one.
  int personPicked() const {
    if (record < 0 || size_t(record) >= doc.lines.size())
      return -1;
    const auto f = NativeDocument::fields(doc.lines[size_t(record)]);
    if (f.size() < 3 || f[1] != std::to_string(map))
      return -1;
    if (f[0] == "ACTOR")
      return f.size() > 7 ? int(number(f[7], -1)) : -1;
    return f[0].starts_with("ACTOR_") ? int(number(f[2], -1)) : -1;
  }
  // A name for his own states that nobody on file has. His number will not do by itself: numbers close up when somebody is
  // deleted, and two men on one health is one man dying of another's wounds.
  std::string personName(int person, const std::set<std::string> &taken = {}) const {
    const auto text = doc.text();
    for (;; ++person)
      if (auto name = "person_" + std::to_string(map) + "_" + std::to_string(person); !taken.contains(name) && text.find(name + "_") == std::string::npos)
        return name;
  }
  int personRecord(const char *what, int person) const {
    for (auto i : doc.records(what, map))
      if (auto f = NativeDocument::fields(doc.lines[i]); f.size() > 2 && int(number(f[2], -1)) == person)
        return int(i);
    return -1;
  }
  void syncPersonPages() {
    const int person = personPicked();
    const auto ai = personRecord("ACTOR_AI", person);
    const bool guard = ai >= 0 && NativeDocument::fields(doc.lines[size_t(ai)]).at(3) == "3";
    const auto here = NativeDocument::fields(doc.lines[size_t(record)])[0];
    SendMessageW(personPageList, CB_RESETCONTENT, 0, 0);
    personPageRows = {-1};
    SendMessageW(personPageList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Where they stand"));
    int at = 0;
    for (size_t i = 0; i < personPages().size(); ++i) {
      const auto &page = personPages()[i];
      const bool has = personRecord(page.kind, person) >= 0;
      if (page.guard && !guard && !has)
        continue;
      if (here == page.kind)
        at = int(personPageRows.size());
      personPageRows.push_back(int(i));
      SendMessageW(personPageList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>((std::wstring(page.name) + (has ? L"" : L"  (add)")).c_str()));
    }
    SendMessageW(personPageList, CB_SETCURSEL, at, 0);
  }
  void openPersonPage(int row) {
    const int person = personPicked();
    if (person < 0 || row < 0 || row >= int(personPageRows.size()))
      return;
    const int which = personPageRows[size_t(row)];
    int found = personRecord(which < 0 ? "ACTOR_KEY" : personPages()[size_t(which)].kind, person);
    if (which >= 0 && found < 0) {
      if (!editableRecord(size_t(record))) {
        message(L"Unlock and show this floor before editing its content.");
        return;
      }
      const auto &page = personPages()[size_t(which)];
      const std::string own = personName(person);
      auto write = [&](const PersonPage &p) {
        std::vector<std::string> f{p.kind, std::to_string(map), std::to_string(person)};
        for (const auto &value : p.values)
          f.push_back(value.starts_with("$") ? own + value.substr(1) : value);
        addAuthored(f);
      };
      remember();
      // The engine will not hear of a squad job or covering fire from a man with no gun, nor of a job in no squad. Whoever
      // opens the page means him to have it, so he gets what he needs in the same step.
      const std::string kind = page.kind;
      if (kind == "ACTOR_ROLE" || kind == "ACTOR_TACTICS")
        for (const auto &p : personPages())
          if (std::string(p.kind) == "ACTOR_WEAPON" && personRecord("ACTOR_WEAPON", person) < 0)
            write(p);
      if (kind == "ACTOR_ROLE") {
        const int side = personRecord("ACTOR_FACTION", person);
        if (side < 0)
          addAuthored({"ACTOR_FACTION", std::to_string(map), std::to_string(person), "2", own + "_squad"});
        else if (auto f = NativeDocument::fields(doc.lines[size_t(side)]); f.size() > 4 && f[4].empty())
          f[4] = own + "_squad", doc.replace(size_t(side), f);
      }
      write(page);
      found = personRecord(page.kind, person);
      publish();
      message(std::wstring(page.name) + L": added. Ctrl+Z takes it back.");
    }
    if (found >= 0)
      selectRecord(found);
    relayout();
  }
  // Ctrl+C keeps what is picked and Ctrl+V puts it down under the pointer, on this map or another, as often as you like.
  // (Ctrl+C used to make a copy there and then, which nobody's fingers expect. Ctrl+D still does.)
  std::vector<std::string> copiedLines;
  bool copyToHand() {
    auto indices = selectedNativeSet();
    if (indices.empty())
      return false;
    copiedLines.clear();
    for (auto i : indices)
      copiedLines.push_back(doc.lines[i]);
    message(L"Copied. Ctrl+V puts it down where the pointer is.");
    return true;
  }
  void pasteFromHand() {
    if (copiedLines.empty()) {
      message(L"Nothing copied yet: pick something and press Ctrl+C.");
      return;
    }
    try {
      editNativeSelection([&] {
        // The kept lines go in as they were, a proper copy is made of those (new numbers for people, new names for
        // triggers), and the first lot comes out again. It may have been deleted since, or belong to another map.
        // The engine wants people numbered 0, 1, 2 with no gaps, so the first lot takes the next numbers.
        const std::string here = std::to_string(map);
        std::map<int, int> numbers;
        const int people = int(doc.records("ACTOR", map).size());
        for (const auto &line : copiedLines)
          if (auto f = NativeDocument::fields(line); f[0] == "ACTOR" && f.size() > 7)
            numbers.emplace(int(number(f[7], 0)), people + int(numbers.size()));
        std::string clock; // he walks on a clock, and the map he lands on may not have his
        if (!numbers.empty())
          clock = ensureClock();
        auto hasClock = [&](const std::string &name) {
          for (auto i : doc.records("TIMED_SEQUENCE", map))
            if (auto f = NativeDocument::fields(doc.lines[i]); f.size() > 2 && f[2] == name)
              return true;
          return false;
        };
        std::vector<size_t> raw;
        for (const auto &line : copiedLines) {
          auto f = NativeDocument::fields(line);
          auto person = [&](size_t at, const char *nobody) {
            if (at >= f.size() || f[at].empty())
              return;
            const auto found = numbers.find(int(number(f[at], -1)));
            f[at] = found == numbers.end() ? nobody : std::to_string(found->second);
          };
          f[1] = here;
          if (f[0] == "ACTOR") {
            person(7, "0");
            if (!hasClock(f[2]))
              f[2] = clock;
          } else if (f[0].starts_with("ACTOR_"))
            person(2, "0");
          if (f[0] == "ACTOR_KEY")
            person(10, "-1");
          if (f[0] == "CREATURE")
            person(10, "");
          doc.addOnLayer(NativeDocument::withNamed(f, line), layer);
          raw.push_back(doc.records(f[0], map).back());
        }
        std::sort(raw.begin(), raw.end());
        const size_t first = raw.front();
        float l = 1e9f, r = -1e9f, t = 1e9f, b = -1e9f;
        for (auto i : raw)
          if (auto h = handleFor(i))
            l = std::min(l, h->x), r = std::max(r, h->x), t = std::min(t, h->y), b = std::max(b, h->y);
        if (l > r)
          throw std::runtime_error("There is nothing in that copy with a place on the map");
        const auto snapped = [&](float v) { return snap > 0 ? std::round(v / snap) * snap : v; };
        const float dx = hoverInside ? snapped(hoverX - (l + r) * .5f) : snap > 0 ? snap : .25f;
        const float dy = hoverInside ? snapped(hoverY - (t + b) * .5f) : snap > 0 ? snap : .25f;
        std::vector<std::string> others; // what is not a person, cables and panes before what they hang on
        for (bool hung : {true, false})
          for (auto i : raw)
            if (auto kind = NativeDocument::fields(doc.lines[i])[0]; !kind.starts_with("ACTOR") && (kind == "LEAD" || kind == "BREAKABLE") == hung)
              others.push_back(doc.lines[i]);
        // The copies are the last lines there are, so they are known by how far they stand from the end: taking the first
        // lot out renumbers people, and a line looked up by what it says would find the original it was copied from.
        std::vector<size_t> fromEnd;
        for (auto i : cloneNativeSet(raw, dx, dy, 0))
          fromEnd.push_back(doc.lines.size() - i);
        const size_t copies = *std::max_element(fromEnd.begin(), fromEnd.end()) + 1; // with the floor note above the first
        for (int n = int(numbers.size()); n-- > 0;)
          if (const int found = personRecord("ACTOR_KEY", people + n); found >= 0)
            eraseNativeObject(doc, size_t(found));
        for (const auto &line : others)
          for (size_t i = doc.lines.size() - copies; i-- > first;)
            if (doc.lines[i] == line) {
              eraseNativeObject(doc, i);
              break;
            }
        selectedRecords.clear();
        for (auto back : fromEnd)
          if (const size_t i = doc.lines.size() - back; handleFor(i))
            selectedRecords.push_back(int(i));
        record = selectedRecords.empty() ? -1 : selectedRecords.back();
        publish();
        selectRecord(record, true);
      });
      message(L"Pasted. Drag it where you want it; Ctrl+Z takes it back.");
    } catch (const std::exception &error) {
      message(L"That could not be pasted here: " + wide(error.what()));
    }
  }
