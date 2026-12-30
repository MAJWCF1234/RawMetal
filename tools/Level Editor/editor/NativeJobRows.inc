  // ---- The supervisor's extra jobs, on the Multiplayer page (TASK; the engine's src/game/ShiftWork.cpp) ----
  // One box lists them, the ones under it are the job that is picked. What counts as done is picked from what the map can
  // already tell: a socket with a cell in it, a board somebody read, a switch a trigger throws, or ore in the cart.
  // Emptying the short line takes the job out.
  HWND jobCountList = nullptr, jobList = nullptr, jobGoalBox = nullptr, jobWordsBox = nullptr, jobDoneList = nullptr, jobPaysList = nullptr, jobTimeList = nullptr, jobVoiceList = nullptr;
  int jobPicked = 0;
  struct JobProof { std::string does; int count = 1; bool again = false; std::wstring text; };
  std::vector<JobProof> jobProofs() const {
    std::vector<JobProof> out;
    auto add = [&](std::string does, int count, bool again, std::wstring text) {
      if (does.empty() || does == shiftValue("start", "shift_start")) return;
      for (const auto &p : out)
        if (p.does == does && p.count == count) return;
      out.push_back({std::move(does), count, again, std::move(text)});
    };
    for (int n : {25, 50, 100}) add(shiftValue("counts", "ore_in"), n, false, L"They have brought in " + std::to_wstring(n));
    for (const auto &line : doc.lines) {
      const auto f = NativeDocument::fields(line);
      if (f.size() > 2 && f[0] == "STATION" && (f[2] == "socket" || f[2] == "charger")) add(namedValue(line, "sets"), 1, false, (f[2] == "socket" ? L"A cell is in its socket: " : L"A cell is full: ") + wide(namedValue(line, "sets")));
      else if (f.size() > 2 && f[0] == "SIGNAL" && !namedValue(line, "out").empty()) add(namedValue(line, "out"), 1, true, std::wstring(signalNamed(f[2]) ? signalNamed(f[2])->name : L"Signal") + L" is on: " + wide(namedValue(line, "out")));
      else if (f.size() > 9 && f[0] == "TERMINAL" && !f[9].empty()) add(f[9], 1, true, L"Somebody used the board: " + wide(decoded(f[6]))); // (it read the line above's words as the switch)
      else if (f.size() > 5 && f[0] == "SCRIPT_ACTION" && f[3] == "STATE" && f[4].find('@') == std::string::npos) add(f[4], 1, false, L"A trigger set: " + wide(f[4]));
    }
    return out;
  }
  static std::string jobRecord(const std::string &goal, const std::string &words, const std::string &voice, const JobProof &proof, int pays, int seconds, const std::string &when) {
    return "TASK|goal=" + encoded(goal) + "|words=" + encoded(words) + (voice.empty() ? "" : "|voice=" + voice) + "|does=" + proof.does + (proof.count > 1 ? "|count=" + std::to_string(proof.count) : "") + "|pays=" + std::to_string(pays) + "|seconds=" + std::to_string(seconds) +
           (when.empty() ? "" : "|when=" + when) + (proof.again ? "|again=1" : "");
  }
  struct JobChoice { std::string goal, words, voice, when; JobProof proof; int pays = 15, seconds = 60; };
  JobChoice jobChoice() const {
    JobChoice c;
    const auto have = shiftRecords("TASK");
    if (size_t(jobPicked) >= have.size()) return c;
    const auto &line = doc.lines[have[size_t(jobPicked)]];
    c.goal = decoded(namedValue(line, "goal")), c.words = decoded(namedValue(line, "words")), c.voice = namedValue(line, "voice"), c.when = namedValue(line, "when");
    c.proof = {namedValue(line, "does"), std::max(1, int(number(namedValue(line, "count"), 1))), namedValue(line, "again") == "1", {}};
    c.pays = int(number(namedValue(line, "pays"), 10)), c.seconds = int(number(namedValue(line, "seconds"), 75));
    return c;
  }
  void storeJob(const JobChoice &c, const std::wstring &note) {
    const auto have = shiftRecords("TASK");
    if (size_t(jobPicked) >= have.size()) return;
    const size_t at = have[size_t(jobPicked)];
    const auto text = jobRecord(c.goal, c.words.empty() ? c.goal : c.words, c.voice, c.proof, c.pays, c.seconds, c.when) + (doc.lines[at].ends_with('\r') ? "\r" : "");
    if (text == doc.lines[at]) return;
    remember();
    if (c.goal.empty()) doc.lines.erase(doc.lines.begin() + std::ptrdiff_t(at));
    else doc.lines[at] = text;
    saysChanged(note);
  }
  template <class Choices> void makeJobControls(Choices &&choices) {
    jobCountList = choices(JobCountList, {});
    jobList = choices(JobList, {});
    jobDoneList = choices(JobDoneList, {});
    jobPaysList = choices(JobPaysList, {});
    jobTimeList = choices(JobTimeList, {});
    jobVoiceList = choices(JobVoiceList, {});
    jobGoalBox = controlWindow(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, JobGoalBox);
    jobWordsBox = controlWindow(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, JobWordsBox);
    SendMessageW(jobGoalBox, EM_SETLIMITTEXT, 40, 0);
    SendMessageW(jobWordsBox, EM_SETLIMITTEXT, 112, 0);
  }
  std::vector<HWND> jobControls() const { return {jobCountList, jobList, jobGoalBox, jobWordsBox, jobVoiceList, jobDoneList, jobPaysList, jobTimeList}; }
  void syncJobRows() {
    if (!jobList) return;
    const auto have = shiftRecords("TASK");
    const bool on = !shiftRecords().empty(), any = on && !have.empty();
    jobPicked = std::clamp(jobPicked, 0, std::max(0, int(have.size()) - 1));
    std::vector<std::pair<int, std::wstring>> rows;
    for (size_t i = 0; i < have.size(); ++i) rows.push_back({int(i), wide(decoded(namedValue(doc.lines[have[i]], "goal")))});
    if (have.empty()) rows.push_back({-3, L"None"});
    rows.push_back({-1, have.empty() ? L"+ A job" : L"+ Another job"});
    fillValues(jobList, rows);
    chooseValue(jobList, have.empty() ? -3 : jobPicked, L"");
    const auto c = jobChoice();
    auto put = [](HWND box, const std::wstring &text) {
      wchar_t shown[256]{};
      GetWindowTextW(box, shown, 256);
      if (text != shown) SetWindowTextW(box, text.c_str());
    };
    put(jobGoalBox, wide(c.goal)), put(jobWordsBox, wide(c.words));
    fillValues(jobCountList, {{0, L"None"}, {1, L"1 a shift"}, {2, L"2 a shift"}, {3, L"3 a shift"}, {5, L"5 a shift"}, {8, L"8 a shift"}});
    const int jobs = int(number(shiftValue("jobs", "2"), 2));
    chooseValue(jobCountList, jobs, std::to_wstring(jobs) + L" a shift");
    std::vector<std::pair<int, std::wstring>> proofs;
    const auto all = jobProofs();
    int chosen = -1;
    for (size_t i = 0; i < all.size(); ++i) {
      proofs.push_back({int(i), all[i].text});
      if (all[i].does == c.proof.does && all[i].count == c.proof.count) chosen = int(i);
    }
    fillValues(jobDoneList, proofs);
    chooseValue(jobDoneList, chosen, wide(c.proof.does));
    std::vector<std::pair<int, std::wstring>> pays, times;
    for (int p : {0, 5, 10, 15, 20, 30, 50}) pays.push_back({p, p ? std::to_wstring(p) + L" credit" : L"Nothing"});
    for (int s : {30, 45, 60, 90, 120, 180}) times.push_back({s, std::to_wstring(s) + L" seconds"});
    fillValues(jobPaysList, pays), fillValues(jobTimeList, times);
    chooseValue(jobPaysList, c.pays, std::to_wstring(c.pays) + L" credit");
    chooseValue(jobTimeList, c.seconds, std::to_wstring(c.seconds) + L" seconds");
    std::vector<std::pair<int, std::wstring>> takes{{-1, L"Nobody: words only"}};
    const auto voices = sayTakes();
    int voice = -1;
    for (size_t i = 0; i < voices.size(); ++i) {
      takes.push_back({int(i), wide(voices[i])});
      if (voices[i] == c.voice) voice = int(i);
    }
    fillValues(jobVoiceList, takes);
    chooseValue(jobVoiceList, voice, L"");
    EnableWindow(jobCountList, on), EnableWindow(jobList, on);
    for (HWND box : {jobGoalBox, jobWordsBox, jobVoiceList, jobDoneList, jobPaysList, jobTimeList}) EnableWindow(box, any);
  }
  bool jobCommand(int id, int notification) {
    if (id < JobCountList || id > JobVoiceList) return false;
    auto c = jobChoice();
    if (id == JobGoalBox || id == JobWordsBox) {
      if (notification != EN_KILLFOCUS) return true;
      wchar_t typed[256]{};
      GetWindowTextW(id == JobGoalBox ? jobGoalBox : jobWordsBox, typed, 256);
      std::string text = utf8(typed);
      while (text.size() > (id == JobGoalBox ? 40u : 112u)) text.pop_back();
      (id == JobGoalBox ? c.goal : c.words) = text;
      storeJob(c, c.goal.empty() ? L"The job is off the list. Ctrl+Z brings it back." : id == JobGoalBox ? L"That is what stands under the clock." : L"That is how the supervisor asks for it.");
      return true;
    }
    if (notification != CBN_SELCHANGE) return true;
    const HWND list = GetDlgItem(window, id);
    const int value = int(SendMessageW(list, CB_GETITEMDATA, SendMessageW(list, CB_GETCURSEL, 0, 0), 0));
    const auto have = shiftRecords("TASK");
    if (id == JobCountList) {
      const auto shift = shiftRecords();
      if (shift.empty()) return true;
      remember();
      auto &line = doc.lines[shift[0]];
      const bool cr = line.ends_with('\r');
      if (cr) line.pop_back();
      if (const auto at = line.find("|jobs="); at != std::string::npos) line.erase(at, line.find('|', at + 1) == std::string::npos ? std::string::npos : line.find('|', at + 1) - at);
      line += "|jobs=" + std::to_string(value) + (cr ? "\r" : "");
      saysChanged(value ? L"The supervisor thinks of something that often. A crew that is quick about it is paid extra." : L"Nothing but the quota.");
      return true;
    }
    if (id == JobList) {
      if (value >= 0) jobPicked = value, syncJobRows();
      else if (value == -1 && have.size() < retro::ShiftJob::Limit) {
        const auto all = jobProofs();
        remember();
        doc.ensureFormat2();
        const auto rows = shiftRecords("TASK"), says = shiftRecords("SHIFT_SAY"), shift = shiftRecords(); // (looked up again: the line above may have put one in at the top)
        const size_t at = !rows.empty() ? rows.back() + 1 : !says.empty() ? says.back() + 1 : shift[0] + 1;
        doc.lines.insert(doc.lines.begin() + std::ptrdiff_t(at), jobRecord("BRING IN 25", "SUPERVISOR: ...", "", all.front(), 15, 60, "") + (doc.crlf ? "\r" : ""));
        jobPicked = int(rows.size());
        saysChanged(L"A new job. Say what it is in a few words, how the supervisor asks for it, and what tells him it is done.");
      } else syncJobRows();
      return true;
    }
    if (have.empty()) return true;
    if (id == JobDoneList) {
      const auto all = jobProofs();
      if (size_t(value) < all.size()) c.proof = all[size_t(value)];
      storeJob(c, L"Done when: " + c.proof.text + L".");
    } else if (id == JobPaysList) c.pays = value, storeJob(c, L"Paid the moment it is done, quota or no quota.");
    else if (id == JobTimeList) c.seconds = value, storeJob(c, L"After that he does it himself, and says so.");
    else if (id == JobVoiceList) {
      const auto voices = sayTakes();
      c.voice = value >= 0 && value < int(voices.size()) ? voices[size_t(value)] : std::string(), storeJob(c, value < 0 ? L"Written up, not spoken." : L"Everybody in the match hears that one.");
    }
    return true;
  }
