  // Companions in the AI & Entity Manager. A companion is a CREATURE that is on your side and follows you. Everything
  // it can do is already in the record (docs/Systems/map-format.md: parts=, orders=, talk=, wrecked=), so nothing here
  // is kept anywhere else. D4 is written exactly the way these buttons write one. He was just written by hand first.
  struct AiCompanion {
    int line = -1;
    std::string name, wake, orders, wrecked, talk;
    std::vector<std::pair<std::string, std::string>> parts;   // what it is called, the state that says it is on
    bool knows(const std::string &state) const {
      return !state.empty() && (state == wake || state == orders || state == wrecked ||
                                std::any_of(parts.begin(), parts.end(), [&](const auto &p) { return p.second == state; }));
    }
  };
  AiCompanion aiCompanionAt(size_t line) const {
    AiCompanion found;
    const auto fields = NativeDocument::fields(doc.lines[line]);
    if (fields.size() < 6 || fields[0] != "CREATURE") return found;
    const auto faction = aiNamed(line, "faction"), ai = aiNamed(line, "ai");
    found.orders = aiNamed(line, "orders");
    if (found.orders.empty() && !((faction == "ally" || faction == "player") && ai == "follow")) return found;
    found.line = int(line);
    found.name = aiNamed(line, "display");
    if (found.name.empty()) found.name = "COMPANION";
    found.wrecked = aiNamed(line, "wrecked");
    found.talk = aiNamed(line, "talk");
    if (fields.size() > 8) found.wake = decoded(fields[8]);
    std::istringstream parts(aiNamed(line, "parts"));
    for (std::string one; std::getline(parts, one, ',');) {
      const auto a = one.find(':'), b = a == std::string::npos ? a : one.find(':', a + 1);
      if (a != std::string::npos) found.parts.emplace_back(one.substr(0, a), one.substr(a + 1, b == std::string::npos ? b : b - a - 1));
    }
    return found;
  }
  std::vector<AiCompanion> aiCompanions() const {
    std::vector<AiCompanion> all;
    for (auto line : doc.records("CREATURE", map))
      if (auto one = aiCompanionAt(line); one.line >= 0) all.push_back(std::move(one));
    return all;
  }
  // The one picked under AIs, or under Placed things, or the only one there is.
  AiCompanion aiPickedCompanion() const {
    for (int id : {AiOwners, AiEntities})
      if (const int line = aiListRecord(id); line >= 0 && size_t(line) < doc.lines.size())
        if (auto one = aiCompanionAt(size_t(line)); one.line >= 0) return one;
    auto all = aiCompanions();
    if (all.size() == 1) return all.front();
    throw std::runtime_error(all.empty() ? "Pick a creature in Placed things and use Make it a companion first."
                                         : "Pick which companion under AIs first.");
  }
  static std::string aiCompanionPrefix(const AiCompanion &one) {
    std::string slug = "companion_";
    for (unsigned char c : one.name) slug += std::isalnum(c) ? char(std::tolower(c)) : '_';
    return slug + "_rule_";
  }
  // What a companion's switch is for, in words: "D4's head is on", not "eng_d4_head".
  std::wstring aiCompanionState(const std::string &state) const {
    for (const auto &one : aiCompanions()) {
      if (!one.knows(state)) continue;
      const auto name = wide(one.name);
      if (state == one.wake) return name + L" is working";
      if (state == one.orders) return name + L"'s orders";
      if (state == one.wrecked) return name + L" is wrecked";
      for (const auto &[part, own] : one.parts) if (own == state) return name + L"'s " + wide(part) + L" is on";
    }
    return {};
  }
  bool aiRuleIsAbout(const AiCompanion &one, const std::string &event) const {
    if (event.starts_with(aiCompanionPrefix(one))) return true;
    for (const auto *tag : {"SCRIPT_REQUIRE", "SCRIPT_ACTION"})
      for (auto line : doc.records(tag, map)) {
        const auto f = NativeDocument::fields(doc.lines[line]);
        if (f.size() < 5 || f[2] != event) continue;
        if (f[0] == "SCRIPT_REQUIRE" ? one.knows(f[3]) : (f[3] == "STATE" || f[3] == "LATER") ? one.knows(f[4])
              : f[3] == "MESSAGE" && decoded(f[4]).starts_with(one.name + ":")) return true;
      }
    return false;
  }
  // A rule nobody has named, read off its own record name; "director_0_1_rule_3" tells nobody anything.
  static std::wstring aiRuleTitle(const std::string &event, int number) {
    if (event.find("_rule_") != std::string::npos) return L"Rule " + std::to_wstring(number);
    auto title = wide(event);
    std::replace(title.begin(), title.end(), L'_', L' ');
    if (!title.empty()) CharUpperBuffW(title.data(), 1);
    return title;
  }
  static void aiPutNamed(NativeDocument::Named &named, const std::string &key, const std::string &value) {
    for (auto &[have, old] : named) if (have == key) { old = value; return; }
    named.emplace_back(key, value);
  }
  std::string aiFreshState(const std::string &stem) const {
    const auto text = doc.text();
    for (int n = 1;; ++n)
      if (auto name = stem + std::to_string(n); text.find(name) == std::string::npos) return name;
  }
  // Blocks 16 and 17 change the things themselves, so they need no rule open.
  void aiMakeCompanion() {
    const int picked = aiListRecord(AiEntities);
    if (picked < 0 || size_t(picked) >= doc.lines.size() || !editableRecord(size_t(picked)) ||
        NativeDocument::fields(doc.lines[size_t(picked)])[0] != "CREATURE")
      throw std::runtime_error("Pick a creature in Placed things first, on an unlocked floor.");
    if (aiCompanionAt(size_t(picked)).line >= 0) throw std::runtime_error("It is already a companion.");
    const auto mi = std::to_string(map);
    const auto stem = aiFreshState("companion_" + mi + "_");
    auto named = NativeDocument::named(doc.lines[size_t(picked)]);
    auto name = aiNamed(size_t(picked), "display");
    if (name.empty()) name = "COMPANION " + std::to_string(aiCompanions().size() + 1);
    aiPutNamed(named, "faction", "ally");
    aiPutNamed(named, "ai", "follow");
    aiPutNamed(named, "display", encoded(name));
    aiPutNamed(named, "orders", stem + "_order");
    const bool talks = aiNamed(size_t(picked), "talk").empty();
    if (talks) aiPutNamed(named, "talk", stem + "_menu");
    remember();
    const auto fields = NativeDocument::fields(doc.lines[size_t(picked)]);
    const auto now = doc.replaceNamed(size_t(picked), fields, named);
    if (talks) {
      // What E opens. The artist rewrites the words; the three orders are the ones the engine knows.
      doc.add({"DIALOGUE", mi, stem + "_menu", name, "WHAT DO YOU NEED?", ""});
      const std::array<std::array<const char *, 4>, 3> orders{{{"_follow", "FOLLOW ME", "RIGHT BEHIND YOU.", "1"},
        {"_stay", "STAY HERE", "I WILL BE HERE.", "2"}, {"_guard", "WATCH MY BACK", "I HAVE YOUR BACK.", "3"}}};
      for (const auto &order : orders)
        doc.add({"DIALOGUE_REPLY", mi, stem + "_menu", order[1], stem + order[0], "", "0", "", stem + "_order=" + order[3], ""});
      for (const auto &order : orders) doc.add({"DIALOGUE", mi, stem + order[0], name, order[2], ""});
    }
    aiManagerChanged();
    aiRestoreRow(AiOwners, int(now));
    refreshAiManager();
  }
  void aiMakePart() {
    const int picked = aiListRecord(AiEntities);
    if (picked < 0 || size_t(picked) >= doc.lines.size() || !editableRecord(size_t(picked)) ||
        NativeDocument::fields(doc.lines[size_t(picked)])[0] != "CLUTTER")
      throw std::runtime_error("Pick a loose prop in Placed things first: the piece the player will carry.");
    if (!aiNamed(size_t(picked), "part").empty()) throw std::runtime_error("That prop is already somebody's part.");
    auto one = aiPickedCompanion();
    if (one.parts.size() >= 8) throw std::runtime_error("A companion can have eight parts.");
    if (!editableRecord(size_t(one.line))) throw std::runtime_error("Unlock the companion's floor first.");
    auto body = NativeDocument::fields(doc.lines[size_t(one.line)]);
    auto bodyNamed = NativeDocument::named(doc.lines[size_t(one.line)]);
    int number = 1;
    auto taken = [&](const std::string &part) { return std::any_of(one.parts.begin(), one.parts.end(), [&](const auto &p) { return p.first == part; }); };
    while (taken("part " + std::to_string(number))) ++number;
    const auto part = "part " + std::to_string(number);
    body.resize(std::max<size_t>(body.size(), 9));
    // The last one listed only goes in when the rest are on, and it is the one that wakes the body. So the first piece
    // an artist picks stays last: start with the heart.
    auto parts = aiNamed(size_t(one.line), "parts");
    if (one.parts.empty()) {
      if (body[8].empty()) body[8] = aiFreshState("companion_" + std::to_string(map) + "_works_");
      parts = part + ":" + body[8];
    } else {
      const auto last = parts.rfind(',') == std::string::npos ? 0 : parts.rfind(',') + 1;
      parts.insert(last, part + ":" + aiFreshState("companion_" + std::to_string(map) + "_part_") + ",");
    }
    aiPutNamed(bodyNamed, "parts", parts);
    if (one.wrecked.empty()) aiPutNamed(bodyNamed, "wrecked", aiFreshState("companion_" + std::to_string(map) + "_wreck_"));
    auto propNamed = NativeDocument::named(doc.lines[size_t(picked)]);
    aiPutNamed(propNamed, "part", part);
    remember();
    const auto propFields = NativeDocument::fields(doc.lines[size_t(picked)]);
    const auto before = doc.lines.size();
    const auto prop = doc.replaceNamed(size_t(picked), propFields, propNamed);
    doc.replaceNamed(size_t(one.line) + (doc.lines.size() - before), body, bodyNamed);
    aiManagerChanged();
    aiRestoreRow(AiEntities, int(prop));
    aiShowUsage();
  }
  // Renaming one renames who speaks: the name over its head, its lines, and the messages that begin with it.
  void aiRenameCompanion(const AiCompanion &one, const std::string &name) {
    if (name.size() > 40) throw std::runtime_error("A companion's name is at most 40 characters.");
    remember();
    for (auto line : doc.records("DIALOGUE", map)) {
      auto f = NativeDocument::fields(doc.lines[line]);
      if (f.size() > 3 && decoded(f[3]) == one.name) { f[3] = encoded(name); doc.replace(line, f); }
    }
    for (auto line : doc.records("SCRIPT_ACTION", map)) {
      auto f = NativeDocument::fields(doc.lines[line]);
      if (f.size() < 5 || f[3] != "MESSAGE") continue;
      const auto said = decoded(f[4]);
      if (said.starts_with(one.name + ":")) { f[4] = encoded(name + said.substr(one.name.size())); doc.replace(line, f); }
    }
    // Rules filed under the old name move with it.
    const auto from = aiCompanionPrefix(one);
    auto renamed = one;
    renamed.name = name;
    const auto to = aiCompanionPrefix(renamed);
    if (from != to)
      for (const auto *tag : {"SCRIPT_EVENT", "SCRIPT_TRIGGER", "SCRIPT_REQUIRE", "SCRIPT_ACTION"})
        for (auto line : doc.records(tag, map)) {
          auto f = NativeDocument::fields(doc.lines[line]);
          if (f.size() > 2 && f[2].starts_with(from)) { f[2] = to + f[2].substr(from.size()); doc.replace(line, f); }
        }
    const auto fields = NativeDocument::fields(doc.lines[size_t(one.line)]);
    auto named = NativeDocument::named(doc.lines[size_t(one.line)]);
    aiPutNamed(named, "display", encoded(name));
    doc.replaceNamed(size_t(one.line), fields, named);
    aiRenameLine = -1;
    aiManagerChanged();
  }
  // One built from nothing with the manager's own buttons, loaded by the engine, renamed, and all of it undone.
  void verifyAiCompanions(const fs::path &folder) {
    auto need = [](bool good, const char *what) { if (!good) throw std::runtime_error(what); };
    auto refused = [&](int id) { try { aiManagerCommand(id, 0); } catch (const std::runtime_error &) { return true; } return false; };
    const auto before = doc.text();
    const auto undone = history;
    doc.add({"CREATURE", "0", "9", "12", "12", "0", "", "400", ""});
    for (const char *x : {"8", "9", "10"}) doc.add({"CLUTTER", "0", "7", x, "8", "0.1", "0", "631", "0.15", "0.44", "0.23", "0", "0", "#0"});
    refreshAiManager();
    const auto start = doc.text();
    aiCategoryOpen.fill(true);
    aiRefreshPalette(-100);
    int steps = 0;
    auto snap = [&](int block) { aiRestoreRow(AiPalette, block); need(aiListRecord(AiPalette) == block, "A companion block is missing"); aiManagerCommand(AiAddStep, 0); ++steps; };
    aiRestoreRow(AiEntities, int(doc.records("CLUTTER", 0).front()));
    aiRestoreRow(AiPalette, 16);
    need(refused(AiAddStep), "A crate was made a companion");
    aiRestoreRow(AiEntities, int(doc.records("CREATURE", 0).back()));
    snap(16);
    need(aiCompanions().size() == 1 && aiCompanionAt(size_t(aiListRecord(AiOwners))).line >= 0, "The companion is not listed and picked under AIs");
    need(doc.records("DIALOGUE", 0).size() == 4 && doc.records("DIALOGUE_REPLY", 0).size() == 3, "The companion cannot be spoken to");
    for (int i = 0; i < 3; ++i) { aiRestoreRow(AiEntities, int(doc.records("CLUTTER", 0)[size_t(i)])); snap(17); }
    auto one = aiCompanions().front();
    need(one.parts.size() == 3 && one.parts.back().first == "part 1" && one.parts.back().second == one.wake && !one.wrecked.empty(),
         "The first part picked is not the one that wakes it");
    aiRestoreRow(AiOwners, one.line);
    refreshAiManager();
    aiManagerCommand(AiAddRule, 0); ++steps;
    for (int block : {18, 19, 20, 21}) snap(block);
    // The order is picked from a list of the three the engine obeys.
    int order = -1;
    for (int row = 0, rows = int(SendMessageW(aiControl(AiSteps), LB_GETCOUNT, 0, 0)); row < rows; ++row) {
      SendMessageW(aiControl(AiSteps), LB_SETCURSEL, row, 0);
      const auto f = NativeDocument::fields(doc.lines[size_t(aiListRecord(AiSteps))]);
      if (f.size() > 5 && f[3] == "STATE" && f[4] == one.orders) { order = aiListRecord(AiSteps); break; }
    }
    need(order >= 0, "No order in the rule");
    aiBeginChip(1);
    HWND combo = aiControl(AiTarget);
    need(aiChipListed && SendMessageW(combo, CB_GETCOUNT, 0, 0) == 3, "The order has no pick list");
    SendMessageW(combo, CB_SETCURSEL, 2, 0);
    captureEditorWindow(folder / L"companion-rule.bmp", aiManagerWindow);
    aiApplyChip(); ++steps;
    need(NativeDocument::fields(doc.lines[size_t(order)])[5] == "3", "Watch your back was not written");
    aiRestoreRow(AiOwners, one.line);
    aiManagerCommand(AiOwners, LBN_DBLCLK);
    SetWindowTextW(aiControl(AiName), L"UNIT 7");
    aiManagerCommand(AiRename, BN_CLICKED); ++steps;
    one = aiCompanions().front();
    need(one.name == "UNIT 7" && doc.text().find("COMPANION 1") == std::string::npos, "The old name is still spoken");
    need(SendMessageW(aiControl(AiRules), LB_GETCOUNT, 0, 0) == 1 && aiRuleIsAbout(one, aiRuleName()), "Its rule was lost with the old name");
    // The skin stealer waits for a switch the same way, though it is a fixture.
    doc.add({"FIXTURE", "0", "622", "5", "5", "0", "2.363", "3.099", "2.4", "0", "0"});
    const auto stealer = [&] { for (auto line : doc.records("FIXTURE", 0)) if (NativeDocument::fields(doc.lines[line])[2] == "622") return line; return size_t(0); };
    aiManagerChanged();
    aiRestoreRow(AiEntities, int(stealer()));
    snap(10);
    need(!aiNamed(stealer(), "skinbot.wake").empty() && aiNamed(stealer(), "skinbot.hunt") == aiNamed(stealer(), "skinbot.wake"), "The skin stealer was not given a switch");
    std::string why;
    if (!validateDocument(true, &why)) throw std::runtime_error("The engine refused the companion: " + why);
    doc.save(folder / L"companion.rmc");
    for (int i = 0; i < steps; ++i) aiManagerCommand(AiUndo, 0);
    need(doc.text() == start, "Undo did not take the companion apart again");
    doc.loadText(before);
    history = undone;
    future.clear();
    refreshAiManager();
  }
  // D4, as the campaign ships him.
  void verifyCampaignCompanion(const fs::path &folder) {
    const CampaignEntry entry{192, 2, L"Deep Research Services", L"Engineering / Robotics Hall", L"Engineering", true};
    std::wstring why;
    if (!openCampaignMap(entry, why)) throw std::runtime_error(utf8(why));
    openAiManager();
    const auto all = aiCompanions();
    if (all.size() != 1 || all.front().name != "D4" || all.front().parts.size() != 4 || all.front().wrecked.empty())
      throw std::runtime_error("D4 is not read as a companion with four parts");
    aiRestoreRow(AiOwners, all.front().line);
    refreshAiManager();
    const int rules = int(SendMessageW(aiControl(AiRules), LB_GETCOUNT, 0, 0));
    if (rules < 5) throw std::runtime_error("D4 has " + std::to_string(rules) + " rules; his parts, his waking and his second line make five");
    for (int row = 0; row < rules; ++row)
      if (aiRowText(AiRules, row).starts_with(L"Rule ")) throw std::runtime_error("One of D4's rules has no readable name");
    captureEditorWindow(folder / L"d4-companion.bmp", aiManagerWindow);
  }
