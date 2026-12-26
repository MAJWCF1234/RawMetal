  // ---- Crew kit: what a crew works with (the engine's src/game/Operations.cpp) ----
  // One tool, one click each: a med bay, medkits, a power cell and the socket it runs, a charger, a cart for the ore, the
  // lever that starts the shift, the robot that comes when the last warning is spent, and somebody to practise on alone.
  // The second box asks the one thing worth asking about whichever is picked. Everything they need wired to each other
  // is wired by the click: a cart counts for the shift, a lever starts it, a socket gets a switch of its own.
  HWND crewKindList = nullptr, crewHowList = nullptr;
  enum CrewThing { CrewBed, CrewMedkit, CrewCell, CrewSocket, CrewCharger, CrewCart, CrewOre, CrewLever, CrewHunter, CrewMate, CrewSale, CrewThings };
  struct CrewChoice { const wchar_t *text, *value; };
  // The things every map already has (the engine's src/world/Goods.h): what the store sells, and what lies about to be found.
  static const std::vector<CrewChoice> &stockGoods() {
    static const std::vector<CrewChoice> all{{L"Volt Mine (energy drink)", L"volt_mine"}, {L"Field meal", L"field_meal"}, {L"Bandage", L"bandage"}, {L"Detta beer", L"detta_beer"}, {L"Suppressor (handgun)", L"suppressor"}};
    return all;
  }
  static const std::vector<CrewChoice> &crewChoices(int thing) {
    static const std::vector<CrewChoice> all[CrewThings] = {
        {{L"In 4 seconds", L""}, {L"In 2 seconds", L"2"}, {L"In 8 seconds", L"8"}, {L"In 15 seconds", L"15"}},
        {{L"Once", L""}, {L"Back after a minute", L"60"}, {L"Back after 5 minutes", L"300"}},
        {{L"3 minutes", L"180"}, {L"1 minute", L"60"}, {L"5 minutes", L"300"}, {L"10 minutes", L"600"}},
        {{L"A new switch", L""}},
        {{L"In 20 seconds", L""}, {L"In 10 seconds", L"10"}, {L"In a minute", L"60"}},
        {{L"Anything worth something", L""}, {L"Ore only", L"ore"}},
        {{L"10", L"10"}, {L"5", L"5"}, {L"25", L"25"}, {L"50", L"50"}},
        {{L"The shift", L""}},
        {{L"The shift is lost", L""}},
        {{L"On their feet", L""}, {L"Bleeding", L"hurt"}, {L"Down", L"down"}, {L"Bleeding, again and again", L"again"}},
        stockGoods()};
    return all[std::clamp(thing, 0, int(CrewThings) - 1)];
  }
  static const wchar_t *crewAsks(int thing) {
    static const wchar_t *const asks[CrewThings] = {L"Gets you up", L"Leaves", L"Lasts", L"Runs", L"Fills one", L"Takes", L"Worth", L"Starts", L"Wakes when", L"Starts out", L"Sells"};
    return asks[std::clamp(thing, 0, int(CrewThings) - 1)];
  }
  static const wchar_t *crewHelp(int thing) {
    static const wchar_t *const help[CrewThings] = {
        L"Med bay: drag a downed teammate up to it and they get back on their feet with everything they had.",
        L"Medkit: stops a teammate's bleeding. It does nothing for whoever is carrying it.",
        L"Power cell: carry it to a socket. It runs down while it is in one, and a charger fills it.",
        L"Cell socket: a switch that is on for as long as the cell in it lasts. Lights, doors, lifts and triggers can all need that switch.",
        L"Charger: set a flat cell in it.",
        L"Drop-off cart: what is thrown in is counted for the shift.",
        L"Ore: something to carry to the cart. It is back where it was when the next shift starts.",
        L"Shift lever: pull it and the clock starts. The Multiplayer page says how long, how much, and how many warnings.",
        L"Hunter: a mining robot that sleeps until the last warning is spent.",
        L"Practice teammate: somebody to patch up and drag about when you play alone. In a match they are not there.",
        L"For sale: stands on a shelf or a counter with a price on it. The crew buys it between shifts, with what its last quota brought in."};
    return help[std::clamp(thing, 0, int(CrewThings) - 1)];
  }
  // A SHIFT value (named fields only), or what it is when nobody said.
  // SHIFT has nothing but named values, so it is no map's record and doc.records never lists it (nor MULTIPLAYER).
  std::vector<size_t> shiftRecords(const char *which = "SHIFT") const {
    std::vector<size_t> out;
    std::string_view kind;
    for (size_t i = 0; i < doc.lines.size(); ++i)
      if (NativeDocument::field(doc.lines[i], 0, kind) && kind == which) out.push_back(i);
    return out;
  }
  std::string shiftValue(const char *key, const char *otherwise) const {
    for (auto i : shiftRecords())
      for (const auto &[k, v] : NativeDocument::named(doc.lines[i]))
        if (k == key)
          return v;
    return otherwise;
  }
  std::string freeSwitch(const std::string &stem) const {
    for (int n = 1;; ++n) {
      const auto name = stem + std::to_string(n);
      if (std::none_of(doc.lines.begin(), doc.lines.end(), [&](const std::string &line) { return line.find(name) != std::string::npos; }))
        return name;
    }
  }
  int authorCrew(float x, float y) {
    const int thing = std::clamp(listIndex(crewKindList), 0, int(CrewThings) - 1);
    const auto &choices = crewChoices(thing);
    const std::string how = utf8(choices[size_t(std::clamp(listIndex(crewHowList), 0, int(choices.size()) - 1))].value);
    static constexpr float heights[] = {0.f, .9f, 1.5f, 2.1f};
    const float lift = layerElevation() + heights[std::clamp(placeHeight, 0, 3)];
    auto n = [](float v) { return nativeNumber(v); };
    const auto on = std::to_string(map), off = n(lift - bottomLayerElevation());
    std::vector<std::string> f;
    auto station = [&](const char *word) { f = {"STATION", on, word, n(x), n(y), off, "0"}; };
    switch (thing) {
    case CrewBed: station("medbay"); if (!how.empty()) f.push_back("seconds=" + how); break;
    case CrewMedkit: f = {"PICKUP", on, "9", n(x), n(y)}; if (layerElevation() > .01f) f.push_back(off); if (!how.empty()) f.push_back("respawn=" + how); break;
    case CrewCell: f = {"CLUTTER", on, "7", n(x), n(y), n(lift), "0", "358", "0.22", "0.22", "0.42", "0", "0", "", "charge=" + how, "mass=6"}; break;
    case CrewSocket: station("socket"); f.push_back("sets=" + freeSwitch("power_")); break;
    case CrewCharger: station("charger"); if (!how.empty()) f.push_back("seconds=" + how); break;
    case CrewCart: station("dropoff"); f.push_back("sets=" + shiftValue("counts", "ore_in")); if (!how.empty()) f.push_back("takes=" + how); break;
    case CrewOre: f = {"CLUTTER", on, "7", n(x), n(y), n(lift), "0", "376", "0.38", "0.38", "0.42", "0", "0", "", "group=ore", "worth=" + how, "mass=8", "health=0", "breakable=0"}; f.erase(f.end() - 2); break;
    case CrewLever: f = {"TERMINAL", on, n(x), n(y), n(lift), "1", "SHIFT", "START THE CLOCK", "", shiftValue("start", "shift_start"), "0"}; break;
    case CrewHunter: f = {"CREATURE", on, "9", n(x), n(y), n(layerElevation()), "1", "600", shiftValue("lost", "shift_lost"), "", "", "faction=enemy", "texture=631"}; break;
    case CrewMate: station("teammate"); if (how == "again") f.push_back("begins=hurt"), f.push_back("again=20"); else if (!how.empty()) f.push_back("begins=" + how); break;
    case CrewSale: station("store"); f.push_back("sells=" + how); break;
    }
    if (!ghosting) doc.ensureFormat2();
    addAuthored(f);
    if (!ghosting && thing == CrewLever && shiftRecords().empty())
      storeShift({}, false);
    const auto added = doc.records(f[0], map);
    return added.empty() ? -1 : int(added.back());
  }
  void crewControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE)
      return;
    if (id == CrewKindList) {
      fillCrewHow();
      message(crewHelp(listIndex(crewKindList)));
    }
    refreshGhost();
    relayout();
  }
  void fillCrewHow() {
    SendMessageW(crewHowList, CB_RESETCONTENT, 0, 0);
    for (const auto &c : crewChoices(listIndex(crewKindList)))
      SendMessageW(crewHowList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.text));
    SendMessageW(crewHowList, CB_SETCURSEL, 0, 0);
  }
  template <class Row> void crewRows(Row &&row) {
    row(crewKindList, L"Place");
    row(crewHowList, crewAsks(listIndex(crewKindList)));
  }
  std::vector<HWND> crewControls() const { return {crewKindList, crewHowList}; }
  template <class Choices> void makeCrewControls(Choices &&choices) {
    crewKindList = choices(CrewKindList, {L"Med bay", L"Medkit", L"Power cell", L"Cell socket", L"Charger", L"Drop-off cart", L"Ore", L"Shift lever", L"Hunter", L"Practice teammate", L"Something for sale"});
    crewHowList = choices(CrewHowList, {});
    fillCrewHow();
    mpDownedList = choices(MpDownedList, {});
    mpBleedList = choices(MpBleedList, {});
    shiftLengthList = choices(ShiftLengthList, {});
    shiftQuotaList = choices(ShiftQuotaList, {});
    shiftWarningList = choices(ShiftWarningList, {});
    shiftChaseList = choices(ShiftChaseList, {});
    mpTireList = choices(MpTireList, {});
    mpBotList = choices(MpBotList, {});
    mpAimList = choices(MpAimList, {});
    fillValues(mpBotList, {{0, L"None"}, {1, L"1 player"}, {2, L"2 players"}, {3, L"3 players"}, {4, L"4 players"}, {5, L"5 players"}, {7, L"7 players"}, {11, L"11 players"}, {15, L"15 players"}});
    fillValues(mpAimList, {{0, L"Easy"}, {1, L"Fair"}, {2, L"Deadly"}});
    shiftSayList = choices(ShiftSayList, {});
    shiftWhenList = choices(ShiftWhenList, {});
    shiftItemList = choices(ShiftItemList, {});
    shiftVoiceList = choices(ShiftVoiceList, {});
    shiftWordsBox = controlWindow(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ShiftWordsBox);
    SendMessageW(shiftWordsBox, EM_SETLIMITTEXT, 112, 0);
    std::vector<std::pair<int, std::wstring>> when;
    for (int i = 0; i < int(std::size(sayMoments)); ++i) when.push_back({i, sayMoments[i]});
    fillValues(shiftWhenList, when);
  }

  // ---- The shift, on the Multiplayer page ----
  HWND mpDownedList = nullptr, mpBleedList = nullptr, shiftLengthList = nullptr, shiftQuotaList = nullptr, shiftWarningList = nullptr, shiftChaseList = nullptr, mpTireList = nullptr, mpBotList = nullptr, mpAimList = nullptr;
  struct ShiftChoice { int seconds = 600, quota = 100, warnings = 3, chase = 150; };
  ShiftChoice shiftChoice() const {
    return {int(number(shiftValue("seconds", "600"), 600)), int(number(shiftValue("quota", "100"), 100)), int(number(shiftValue("warnings", "3"), 3)), int(number(shiftValue("chase", "150"), 150))};
  }
  // Written over in place, the names somebody gave its switches kept. seconds 0: no shift.
  void storeShift(const ShiftChoice &c, bool undoable = true) {
    const std::string text = "SHIFT|start=" + shiftValue("start", "shift_start") + "|seconds=" + std::to_string(c.seconds) + "|quota=" + std::to_string(c.quota) +
                             "|counts=" + shiftValue("counts", "ore_in") + "|credit=" + shiftValue("credit", "company_credit") + "|warnings=" + std::to_string(c.warnings) + "|lost=" + shiftValue("lost", "shift_lost") + "|chase=" + std::to_string(c.chase) +
                             "|called=" + shiftValue("called", "ORE");
    if (undoable) remember();
    const auto have = shiftRecords();
    if (c.seconds <= 0) {
      if (!have.empty()) doc.lines.erase(doc.lines.begin() + std::ptrdiff_t(have[0]));
    } else if (!have.empty())
      doc.lines[have[0]] = text + (doc.lines[have[0]].ends_with('\r') ? "\r" : "");
    else {
      doc.ensureFormat2();
      size_t under = 0;
      for (size_t i = 0; i < doc.lines.size() && !under; ++i) {
        std::string_view kind;
        if (NativeDocument::field(doc.lines[i], 0, kind) && (kind == "CAMPAIGN" || kind == "MULTIPLAYER")) under = i + 1;
      }
      doc.lines.insert(doc.lines.begin() + std::ptrdiff_t(under), text + (doc.crlf ? "\r" : ""));
    }
    doc.touch();
    repairSelection();
    if (!undoable) return;
    publish();
    syncMultiplayerPage();
    relayout();
  }
  std::vector<HWND> shiftControls() const { return {mpBotList, mpAimList, mpDownedList, mpBleedList, mpTireList, shiftLengthList, shiftQuotaList, shiftWarningList, shiftChaseList, shiftSayList, shiftWhenList, shiftWordsBox, shiftItemList, shiftVoiceList}; }

  // ---- What the supervisor says (SHIFT_SAY) ----
  // One box lists his lines; the three under it are the line that is picked: when, the words, and which recorded take is
  // heard. Emptying the words takes the line out. A voice is only ever a recorded one: words with no take go up unspoken.
  HWND shiftSayList = nullptr, shiftWhenList = nullptr, shiftWordsBox = nullptr, shiftItemList = nullptr, shiftVoiceList = nullptr;
  int sayPicked = 0;
  enum SayChoice { SayAnother = -1, SayStock = -2, SayNothing = -3 };
  static constexpr const wchar_t *sayMoments[] = {L"A shift starts", L"The quota is reached", L"One minute is left", L"A shift ends, quota met", L"A shift ends, quota missed",
                                                  L"Somebody is down", L"Everybody is down", L"The last warning", L"Somebody outlives the hunt", L"Game over",
                                                  L"There is credit nobody spends", L"Somebody comes to the store", L"Somebody buys something", L"They cannot afford it", L"The store is closed"};
  static constexpr int SayBought = int(retro::ShiftSay::When::Bought);
  static_assert(std::size(sayMoments) == retro::shiftSayWords.size());
  static std::string sayRecord(int when, const std::string &words, const std::string &voice, const std::string &sells = {}) {
    return "SHIFT_SAY|when=" + std::string(retro::shiftSayWords[size_t(when)]) + "|words=" + encoded(words) + (voice.empty() ? "" : "|voice=" + voice) + (sells.empty() || when != SayBought ? "" : "|sells=" + sells);
  }
  static int sayWhen(const std::string &line) {
    const auto when = namedValue(line, "when");
    for (size_t i = 0; i < retro::shiftSayWords.size(); ++i)
      if (when == retro::shiftSayWords[i]) return int(i);
    return 0;
  }
  // The takes that can be picked: a machine's own voice first (role 14, and only the ones made for a shift), and whatever
  // the line already uses.
  static std::vector<std::string> sayTakes() {
    std::vector<std::string> out;
    for (const auto &clip : retro::NpcVoiceClips)
      if (std::string_view(clip.line).starts_with("shift_")) out.push_back(clip.line);
    return out;
  }
  // What a "somebody buys something" line can be about: the stock goods, and whatever else this file sells.
  std::vector<std::string> sayItems() const {
    std::vector<std::string> out;
    for (const auto &c : crewChoices(CrewSale)) out.push_back(utf8(c.value));
    for (const auto &line : doc.lines)
      if (line.starts_with("STATION|") || line.starts_with("SHIFT_SAY|"))
        if (const auto v = namedValue(line, "sells"); !v.empty() && std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
    return out;
  }
  bool sayAboutItem() const {
    const auto have = shiftRecords("SHIFT_SAY");
    return !shiftRecords().empty() && size_t(sayPicked) < have.size() && sayWhen(doc.lines[have[size_t(sayPicked)]]) == SayBought;
  }
  void syncSayRows() {
    if (!shiftSayList) return;
    const auto have = shiftRecords("SHIFT_SAY");
    std::vector<std::pair<int, std::wstring>> lines;
    for (size_t i = 0; i < have.size(); ++i)
      lines.push_back({int(i), std::wstring(sayMoments[size_t(sayWhen(doc.lines[have[i]]))]) + L": " + wide(decoded(namedValue(doc.lines[have[i]], "words")))});
    if (have.empty()) lines = {{SayNothing, L"Says nothing"}, {SayStock, L"Speaks up (the stock lines)"}};
    lines.push_back({SayAnother, have.empty() ? L"One line of my own" : L"+ Another line"});
    if (!have.empty()) lines.push_back({SayNothing, L"Take them all out"});
    sayPicked = std::clamp(sayPicked, 0, std::max(0, int(have.size()) - 1));
    fillValues(shiftSayList, lines);
    chooseValue(shiftSayList, have.empty() ? int(SayNothing) : sayPicked, L"");
    const bool on = !shiftRecords().empty(), any = on && !have.empty();
    const std::string line = have.empty() ? std::string() : doc.lines[have[size_t(sayPicked)]];
    chooseValue(shiftWhenList, sayWhen(line), L"");
    {
      const auto items = sayItems();
      std::vector<std::pair<int, std::wstring>> rows{{-1, L"Whatever it is"}};
      for (size_t i = 0; i < items.size(); ++i) {
        std::wstring name = wide(items[i]);
        for (const auto &c : crewChoices(CrewSale))
          if (utf8(c.value) == items[i]) name = c.text;
        rows.push_back({int(i), name});
      }
      const auto it = std::find(items.begin(), items.end(), namedValue(line, "sells"));
      fillValues(shiftItemList, rows);
      chooseValue(shiftItemList, it == items.end() ? -1 : int(it - items.begin()), L"");
    }
    const auto words = wide(decoded(namedValue(line, "words")));
    wchar_t shown[256]{};
    GetWindowTextW(shiftWordsBox, shown, 256);
    if (words != shown) SetWindowTextW(shiftWordsBox, words.c_str()); // (left alone when it is right: the caret is in it)
    std::vector<std::pair<int, std::wstring>> takes{{-1, L"Nobody: words only"}};
    const auto all = sayTakes();
    const auto voice = namedValue(line, "voice");
    int chosen = -1;
    for (size_t i = 0; i < all.size(); ++i) {
      std::wstring name = wide(all[i]);
      for (const auto &s : retro::stockSays())
        if (s.voice == all[i]) name = wide(s.words.substr(s.words.find(':') == std::string::npos ? 0 : s.words.find(':') + 2));
      takes.push_back({int(i), name});
      if (all[i] == voice) chosen = int(i);
    }
    if (chosen < 0 && !voice.empty()) takes.push_back({chosen = int(all.size()), wide(voice)});
    fillValues(shiftVoiceList, takes);
    chooseValue(shiftVoiceList, chosen, L"");
    EnableWindow(shiftSayList, on), EnableWindow(shiftWhenList, any), EnableWindow(shiftWordsBox, any), EnableWindow(shiftItemList, any), EnableWindow(shiftVoiceList, any);
  }
  // Puts the lines after the shift itself, so they read together in the file.
  void addSays(const std::vector<std::string> &records) {
    doc.ensureFormat2();
    const auto have = shiftRecords("SHIFT_SAY"), shift = shiftRecords();
    size_t at = !have.empty() ? have.back() + 1 : !shift.empty() ? shift[0] + 1 : doc.lines.size();
    for (const auto &r : records) doc.lines.insert(doc.lines.begin() + std::ptrdiff_t(at++), r + (doc.crlf ? "\r" : ""));
  }
  void saysChanged(const std::wstring &note) {
    doc.touch();
    repairSelection();
    publish();
    syncMultiplayerPage();
    relayout();
    message(note);
  }
  void pickSay(int choice) {
    const auto have = shiftRecords("SHIFT_SAY");
    if (choice >= 0) {
      sayPicked = choice;
      syncSayRows();
      relayout(); // (a line about buying has one box more than the others)
      return;
    }
    if (choice == SayNothing && have.empty()) return;
    if (choice == SayAnother && have.size() >= retro::ShiftSay::Limit) {
      syncSayRows();
      message(L"That is all the lines one file holds (" + std::to_wstring(retro::ShiftSay::Limit) + L").");
      return;
    }
    remember();
    if (choice == SayStock) {
      std::vector<std::string> all;
      for (const auto &s : retro::stockSays()) all.push_back(sayRecord(int(s.when), s.words, s.voice, s.sells));
      addSays(all), sayPicked = 0;
      saysChanged(L"The supervisor has something to say at every turn of a shift. The words and the voice are yours to change. Ctrl+Z takes it back.");
    } else if (choice == SayAnother) {
      addSays({sayRecord(have.empty() ? 0 : sayWhen(doc.lines[have[size_t(sayPicked)]]), "SUPERVISOR: ...", "")});
      sayPicked = int(have.size());
      saysChanged(L"A new line. Say when, and type what goes up on the screens. Lines for the same moment take turns, a shift each.");
    } else {
      for (size_t n = have.size(); n-- > 0;) doc.lines.erase(doc.lines.begin() + std::ptrdiff_t(have[n]));
      saysChanged(L"Not a word from anybody. Ctrl+Z brings the lines back.");
    }
  }
  void storeSay(int when, const std::string &words, const std::string &voice, const std::string &sells, const std::wstring &note) {
    const auto have = shiftRecords("SHIFT_SAY");
    if (size_t(sayPicked) >= have.size()) return;
    const size_t at = have[size_t(sayPicked)];
    const auto text = sayRecord(when, words, voice, sells) + (doc.lines[at].ends_with('\r') ? "\r" : "");
    if (text == doc.lines[at]) return;
    remember();
    if (words.empty()) doc.lines.erase(doc.lines.begin() + std::ptrdiff_t(at));
    else doc.lines[at] = text;
    saysChanged(note);
  }
  void storeSayWords() {
    const auto have = shiftRecords("SHIFT_SAY");
    if (size_t(sayPicked) >= have.size()) return;
    const auto &line = doc.lines[have[size_t(sayPicked)]];
    wchar_t typed[256]{};
    GetWindowTextW(shiftWordsBox, typed, 256);
    std::string words = utf8(typed);
    while (words.size() > 112) words.pop_back(); // (bytes: an accent is two)
    storeSay(sayWhen(line), words, namedValue(line, "voice"), namedValue(line, "sells"), words.empty() ? L"The line is gone. Ctrl+Z brings it back." : L"The supervisor will say that.");
  }
  bool sayCommand(int id, int notification) {
    if (id == ShiftWordsBox) {
      if (notification == EN_KILLFOCUS) storeSayWords();
      return true;
    }
    if (id != ShiftSayList && id != ShiftWhenList && id != ShiftItemList && id != ShiftVoiceList) return false;
    if (notification != CBN_SELCHANGE) return true;
    const HWND list = id == ShiftSayList ? shiftSayList : id == ShiftWhenList ? shiftWhenList : id == ShiftItemList ? shiftItemList : shiftVoiceList;
    const int value = int(SendMessageW(list, CB_GETITEMDATA, SendMessageW(list, CB_GETCURSEL, 0, 0), 0));
    if (id == ShiftSayList) {
      pickSay(value);
      return true;
    }
    const auto have = shiftRecords("SHIFT_SAY");
    if (size_t(sayPicked) >= have.size()) return true;
    const auto line = doc.lines[have[size_t(sayPicked)]];
    const auto words = decoded(namedValue(line, "words"));
    const auto takes = sayTakes();
    if (id == ShiftWhenList) storeSay(value, words, namedValue(line, "voice"), namedValue(line, "sells"), std::wstring(L"Said when: ") + sayMoments[size_t(std::clamp(value, 0, int(std::size(sayMoments)) - 1))] + L".");
    else if (id == ShiftItemList) {
      const auto items = sayItems();
      storeSay(sayWhen(line), words, namedValue(line, "voice"), value < 0 || value >= int(items.size()) ? std::string() : items[size_t(value)], value < 0 ? L"Said whatever they buy, unless there is a line about that very thing." : L"Said when they buy that, and only that.");
    }
    else if (value < int(takes.size())) storeSay(sayWhen(line), words, value < 0 ? std::string() : takes[size_t(value)], namedValue(line, "sells"), value < 0 ? L"Written up, not spoken." : L"Everybody in the match hears that one.");
    return true;
  }
  void syncShiftRows(bool bleeds, float bleed, float stamina) {
    if (!mpDownedList) return;
    fillValues(mpTireList, {{0, L"For ever"}, {5, L"For 5 seconds"}, {8, L"For 8 seconds"}, {12, L"For 12 seconds"}, {20, L"For 20 seconds"}});
    chooseValue(mpTireList, int(std::lround(stamina)), L"For " + wide(nativeNumber(stamina)) + L" seconds");
    fillValues(mpDownedList, {{0, L"Come back in a moment"}, {1, L"Bleed, then wait for a med bay"}});
    chooseValue(mpDownedList, bleeds ? 1 : 0, L"");
    std::vector<std::pair<int, std::wstring>> times;
    for (int s : {30, 45, 60, 90, 120, 180, 300}) times.push_back({s, s < 60 ? std::to_wstring(s) + L" seconds" : s % 60 ? L"A minute and a half" : s == 60 ? L"A minute" : std::to_wstring(s / 60) + L" minutes"});
    fillValues(mpBleedList, times);
    chooseValue(mpBleedList, int(std::lround(bleed)), wide(nativeNumber(bleed)) + L" seconds");
    EnableWindow(mpBleedList, bleeds);
    const bool on = !shiftRecords().empty();
    const auto c = shiftChoice();
    std::vector<std::pair<int, std::wstring>> lengths{{0, L"No shifts"}};
    for (int m : {2, 5, 8, 10, 15, 20, 30, 45, 60}) lengths.push_back({m * 60, std::to_wstring(m) + L" minutes"});
    fillValues(shiftLengthList, lengths);
    chooseValue(shiftLengthList, on ? c.seconds : 0, std::to_wstring(c.seconds) + L" seconds");
    std::vector<std::pair<int, std::wstring>> quotas;
    for (int q : {50, 75, 100, 150, 200, 300, 500}) quotas.push_back({q, L"Bring in " + std::to_wstring(q)});
    fillValues(shiftQuotaList, quotas);
    chooseValue(shiftQuotaList, c.quota, L"Bring in " + std::to_wstring(c.quota));
    std::vector<std::pair<int, std::wstring>> warnings;
    for (int w = 1; w <= 5; ++w) warnings.push_back({w, w == 1 ? L"No second chance" : std::to_wstring(w) + L" missed quotas"});
    fillValues(shiftWarningList, warnings);
    chooseValue(shiftWarningList, c.warnings, std::to_wstring(c.warnings) + L" missed quotas");
    std::vector<std::pair<int, std::wstring>> chases;
    for (int s : {60, 90, 150, 300, 600}) chases.push_back({s, s < 120 ? std::to_wstring(s) + L" seconds" : s == 150 ? L"Two and a half minutes" : std::to_wstring(s / 60) + L" minutes"});
    chases.push_back({0, L"Until one is left"});
    fillValues(shiftChaseList, chases);
    chooseValue(shiftChaseList, c.chase, std::to_wstring(c.chase) + L" seconds");
    EnableWindow(shiftQuotaList, on), EnableWindow(shiftWarningList, on), EnableWindow(shiftChaseList, on);
    syncSayRows();
  }

  // ---- A cable that means something ----
  // Drag a Cable from a socket to a lamp, a door, a lift or anything in the Crew kit and that thing runs off the socket:
  // the cable is the wiring, there is no second step. Which end is which does not matter. Empty: just a cable.
  std::wstring runCable(float ax, float ay, float bx, float by) {
    if (ghosting) return {};
    std::string power;
    float tx = 0, ty = 0;
    for (auto i : doc.records("STATION", map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 5 || f[2] != "socket") continue;
      const float x = number(f[3], 0), y = number(f[4], 0), a = std::hypot(ax - x, ay - y), b = std::hypot(bx - x, by - y);
      if (std::min(a, b) > 1.3f) continue;
      power = namedValue(doc.lines[i], "sets");
      tx = a < b ? bx : ax, ty = a < b ? by : ay;
      break;
    }
    if (power.empty()) return {};
    int best = -1;
    float nearest = 1.4f;
    for (auto i : doc.onMap(map)) {
      const auto f = NativeDocument::fields(doc.lines[i]);
      float d = 99;
      if (f[0] == "LIGHT" && f.size() > 3) d = std::hypot(number(f[2], 0) - tx, number(f[3], 0) - ty);
      else if (f[0] == "STATION" && f.size() > 4 && f[2] != "socket" && f[2] != "teammate") d = std::hypot(number(f[3], 0) - tx, number(f[4], 0) - ty);
      else if (f[0] == "DOOR" && f.size() > 5) {
        const auto b = nativeDoorBox(*nativeDoor(f), 0, .3f);
        d = std::hypot(b[0] - tx, b[1] - ty) - .5f;
      } else if (f[0] == "LIFT" && f.size() > 5)
        d = std::hypot(std::max({number(f[2], 0) - tx, 0.f, tx - number(f[4], 0)}), std::max({number(f[3], 0) - ty, 0.f, ty - number(f[5], 0)}));
      if (d < nearest) nearest = d, best = int(i);
    }
    if (best < 0) return L"The cable starts at the socket, but there is nothing at its other end to run: end it at a lamp, a door, a lift or something from the Crew kit.";
    const std::string kind = NativeDocument::fields(doc.lines[size_t(best)])[0];
    if (kind == "STATION" || kind == "LIFT") setNamedValue(size_t(best), kind == "LIFT" ? "needs" : "when", power);
    else {
      // LIGHT and DOOR both keep state|value at 11 and 12; a lamp's 13 turns it round, and a wired one is never that.
      auto f = NativeDocument::fields(doc.lines[size_t(best)]);
      const size_t at = 11;
      if (f.size() < at + 2) f.resize(at + 2);
      f[at] = power, f[at + 1] = "1";
      if (kind == "LIGHT" && f.size() > at + 2 && !f[at + 2].empty()) f[at + 2] = "0";
      doc.replace(size_t(best), f);
    }
    return kind == "LIGHT" ? L"Wired: the lamp is on while there is a charged cell in the socket. Ctrl+Z takes it back."
         : kind == "DOOR"  ? L"Wired: the door opens only while there is a charged cell in the socket. Ctrl+Z takes it back."
         : kind == "LIFT"  ? L"Wired: the lift runs only while there is a charged cell in the socket. Ctrl+Z takes it back."
                           : L"Wired: it works only while there is a charged cell in the socket. Ctrl+Z takes it back.";
  }
