// The Animator: named animation clips for any rig, keyed on a scrubbed timeline, previewed in the live 3D view, and
// placed in the map to play (ANIM, ANIM_KEY, ANIM_SPAWN: ordinary records, one Ctrl+Z a change; world/Animation.h).
// Included inside struct Editor.
HWND an = nullptr, anLine = nullptr, anClips = nullptr, anSpawns = nullptr;
std::string anClip;
float anTime = 0, anSpot[4] = {12, 12, 0, 90};
int anChannel = 0;
bool anPlaying = false, anDrag = false, anFilling = false;
std::string anSent;
enum : int {
  AnClipList = 2900, AnNew, AnDelete, AnName, AnRig, AnSeconds, AnLoop, AnApply, AnPicked,
  AnChannelList, AnTime, AnEase, AnValue0, AnText = AnValue0 + 6, AnSetKey, AnDropKey, AnPlay, AnPreviewBox,
  AnSpawnList, AnSpawnName, AnX, AnY, AnZ, AnYaw, AnState, AnStateValue, AnRadius, AnDelay, AnLife, AnScale, AnOnce, AnFace,
  AnHere, AnSaveSpawn, AnDropSpawn, AnStatus,
  AnMoveList, AnWho, AnMoment, AnMoveState, AnMoveValue, AnSaveMove, AnDropMove, AnNumber, AnNumberValue, AnSetNumber, AnLabel0 = 2970
};
std::string anGet(int id) const {
  wchar_t t[256]{};
  GetWindowTextW(GetDlgItem(an, id), t, 256);
  return utf8(t);
}
void anPut(int id, const std::string &v) { SetWindowTextW(GetDlgItem(an, id), wide(v).c_str()); }
bool anChecked(int id) const { return SendMessageW(GetDlgItem(an, id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
void anCheck(int id, bool on) { SendMessageW(GetDlgItem(an, id), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
float anNumber(int id, float fallback) const { return number(anGet(id), fallback); }
void anSay(const std::wstring &s) {
  message(s);
  if (an)
    SetWindowTextW(GetDlgItem(an, AnStatus), s.c_str());
}
// A record's field, "" past its end.
static std::string anField(const std::vector<std::string> &f, size_t i) { return i < f.size() ? f[i] : std::string(); }
std::optional<size_t> anRecord(const char *kind, const std::string &name) const {
  for (auto i : doc.records(kind, map)) {
    auto f = NativeDocument::fields(doc.lines[i]);
    if (f.size() > 2 && decoded(f[2]) == name)
      return i;
  }
  return {};
}
struct AnKeyRow {
  size_t line;
  int channel;
  float time;
  std::vector<std::string> f;
};
std::vector<AnKeyRow> anKeys(const std::string &clip) const {
  std::vector<AnKeyRow> out;
  for (auto i : doc.records("ANIM_KEY", map)) {
    auto f = NativeDocument::fields(doc.lines[i]);
    if (f.size() > 5 && decoded(f[2]) == clip) {
      const int c = retro::animChannel(f[3]);
      if (c >= 0)
        out.push_back({i, c, number(f[4], 0), f});
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const AnKeyRow &a, const AnKeyRow &b) { return a.time < b.time; });
  return out;
}
float anSeconds() const {
  if (auto r = anRecord("ANIM", anClip)) {
    auto f = NativeDocument::fields(doc.lines[*r]);
    return std::max(.05f, number(anField(f, 4), 2));
  }
  return 2;
}
std::string anRigNow() const {
  if (auto r = anRecord("ANIM", anClip))
    return anField(NativeDocument::fields(doc.lines[*r]), 3);
  return "skinbot";
}
// The lanes: the channels this rig can show, and any other that already has keys.
std::vector<int> anLanes() const {
  using C = retro::AnimChannel;
  const std::string rig = anRigNow();
  std::vector<int> lanes{int(C::Root)};
  if (rig == "skinbot")
    for (C c : {C::Head, C::ArmL, C::ArmR, C::LegL, C::LegR})
      lanes.push_back(int(c));
  if (rig.rfind("creature:", 0) == 0 || rig.rfind("person:", 0) == 0)
    lanes.push_back(int(C::Clip));
  if (rig.rfind("model:", 0) == 0)
    lanes.push_back(int(C::Size));
  for (C c : {C::Sound, C::State, C::Shake, C::View})
    lanes.push_back(int(c));
  for (auto &k : anKeys(anClip))
    if (std::find(lanes.begin(), lanes.end(), k.channel) == lanes.end())
      lanes.push_back(k.channel);
  // The joint being posed has a lane before it has a key.
  if (anJointed(rig) && (anChannel == int(C::Head) || anChannel >= int(C::Chest)) && std::find(lanes.begin(), lanes.end(), anChannel) == lanes.end())
    lanes.push_back(anChannel);
  return lanes;
}
static bool anJointed(const std::string &rig) { return rig.rfind("creature:", 0) == 0 || rig.rfind("person:", 0) == 0; }
// What the list offers: the lanes, and every joint a body has. Twelve empty lanes would push the ones in use off the bottom.
std::vector<int> anOffers() const {
  using C = retro::AnimChannel;
  auto offers = anLanes();
  if (anJointed(anRigNow())) {
    offers.erase(std::remove_if(offers.begin(), offers.end(), [](int c) { return c == int(C::Head) || c >= int(C::Chest); }), offers.end());
    for (C c : {C::Head, C::Chest, C::Waist, C::ShoulderL, C::ElbowL, C::ShoulderR, C::ElbowR, C::HipL, C::KneeL, C::FootL, C::HipR, C::KneeR, C::FootR})
      offers.push_back(int(c));
  }
  return offers;
}
static std::wstring anWord(int channel) {
  static constexpr const wchar_t *joints[] = {L"chest", L"waist", L"left shoulder", L"right shoulder", L"left elbow", L"right elbow", L"left hip", L"right hip", L"left knee", L"right knee", L"left foot", L"right foot"};
  const int joint = channel - int(retro::AnimChannel::Chest);
  return joint >= 0 && joint < retro::AnimJoints ? joints[joint] : wide(retro::AnimChannelNames[channel]);
}
static std::array<const wchar_t *, 6> anValueNames(int channel) {
  using C = retro::AnimChannel;
  switch (C(channel)) {
  case C::Root: return {L"Right", L"Forward", L"Up", L"Turn", L"Nose up", L"Roll"};
  case C::Head: return {L"Turn", L"Up", L"Cock", L"", L"", L""};
  case C::ArmL: case C::ArmR: case C::LegL: case C::LegR: return {L"Right", L"Forward", L"Up", L"", L"", L""};
  case C::Clip: return {L"Clip", L"Phase", L"", L"", L"", L""};
  case C::Sound: return {L"Sound no.", L"Gain", L"", L"", L"", L""};
  case C::State: return {L"Value", L"", L"", L"", L"", L""};
  case C::Shake: return {L"Strength", L"", L"", L"", L"", L""};
  case C::View: return {L"Pull 0-1", L"", L"", L"", L"", L""};
  case C::Size: return {L"Width", L"Height", L"Depth", L"", L"", L""};
  case C::ElbowL: case C::ElbowR: case C::KneeL: case C::KneeR: return {L"Twist", L"Bend", L"Out", L"", L"", L""};
  case C::Chest: case C::Waist: return {L"Turn", L"Lean back", L"Lean right", L"", L"", L""};
  case C::ShoulderL: case C::ShoulderR: case C::HipL: case C::HipR: return {L"Twist", L"Raise", L"Out", L"", L"", L""};
  case C::FootL: case C::FootR: return {L"Twist", L"Toes up", L"Out", L"", L"", L""};
  default: return {L"", L"", L"", L"", L"", L""};
  }
}
std::optional<AnKeyRow> anKeyHere() const {
  for (auto &k : anKeys(anClip))
    if (k.channel == anChannel && std::fabs(k.time - anTime) < .005f)
      return k;
  return {};
}
// The boxes at the playhead: the key under it, else what the channel reads there (so Set key starts from the pose).
// A number as a person writes it (0.4, not 0.40000001).
static std::string anShort(float v) {
  char t[32];
  std::snprintf(t, sizeof t, "%.6g", double(v));
  return t;
}
void anFields() {
  anFilling = true;
  auto names = anValueNames(anChannel);
  retro::AnimClip clip;
  clip.seconds = anSeconds();
  for (auto &k : anKeys(anClip)) {
    retro::AnimKey key;
    key.channel = retro::AnimChannel(k.channel), key.time = k.time, key.ease = number(anField(k.f, 5), 0) != 0;
    for (size_t i = 0; i < 6; ++i)
      key.v[i] = number(anField(k.f, 6 + i), 0);
    clip.keys.push_back(key);
  }
  std::array<float, 6> v{};
  if (anChannel == int(retro::AnimChannel::Size))
    v = {1, 1, 1, 0, 0, 0};
  retro::sampleAnimChannel(clip, retro::AnimChannel(anChannel), anTime, v);
  auto here = anKeyHere();
  for (int i = 0; i < 6; ++i) {
    SetWindowTextW(GetDlgItem(an, AnLabel0 + i), names[size_t(i)]);
    const int show = *names[size_t(i)] ? SW_SHOW : SW_HIDE;
    ShowWindow(GetDlgItem(an, AnLabel0 + i), show);
    ShowWindow(GetDlgItem(an, AnValue0 + i), show);
    anPut(AnValue0 + i, anShort(here ? number(anField(here->f, 6 + size_t(i)), 0) : v[size_t(i)]));
  }
  const bool state = anChannel == int(retro::AnimChannel::State);
  ShowWindow(GetDlgItem(an, AnText), state ? SW_SHOW : SW_HIDE);
  if (state)
    anPut(AnText, here ? decoded(anField(here->f, 7)) : std::string());
  anCheck(AnEase, here && number(anField(here->f, 5), 0) != 0);
  anPut(AnTime, anShort(std::round(anTime * 100) / 100));
  anFilling = false;
}
void anRefresh() {
  if (!an)
    return;
  anFilling = true;
  SendMessageW(anClips, LB_RESETCONTENT, 0, 0);
  std::vector<std::string> names;
  for (auto i : doc.records("ANIM", map)) {
    auto f = NativeDocument::fields(doc.lines[i]);
    if (f.size() > 3)
      names.push_back(decoded(f[2]));
  }
  if (std::find(names.begin(), names.end(), anClip) == names.end())
    anClip = names.empty() ? std::string() : names.front();
  for (size_t i = 0; i < names.size(); ++i) {
    SendMessageW(anClips, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(names[i]).c_str()));
    if (names[i] == anClip)
      SendMessageW(anClips, LB_SETCURSEL, i, 0);
  }
  if (auto r = anRecord("ANIM", anClip)) {
    auto f = NativeDocument::fields(doc.lines[*r]);
    anPut(AnName, anClip), anPut(AnRig, anField(f, 3)), anPut(AnSeconds, anField(f, 4));
    anCheck(AnLoop, number(anField(f, 5), 0) != 0);
  }
  const auto lanes = anOffers();
  if (std::find(lanes.begin(), lanes.end(), anChannel) == lanes.end())
    anChannel = lanes.front();
  HWND channels = GetDlgItem(an, AnChannelList);
  SendMessageW(channels, CB_RESETCONTENT, 0, 0);
  for (size_t i = 0; i < lanes.size(); ++i) {
    SendMessageW(channels, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(anWord(lanes[i]).c_str()));
    if (lanes[i] == anChannel)
      SendMessageW(channels, CB_SETCURSEL, i, 0);
  }
  SendMessageW(anSpawns, CB_RESETCONTENT, 0, 0);
  for (auto i : doc.records("ANIM_SPAWN", map)) {
    auto f = NativeDocument::fields(doc.lines[i]);
    if (f.size() > 3)
      SendMessageW(anSpawns, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(decoded(f[2])).c_str()));
  }
  SendMessageW(anSpawns, CB_SELECTSTRING, WPARAM(-1), reinterpret_cast<LPARAM>(wide(anGet(AnSpawnName)).c_str()));
  anMoves();
  anShowNumber();
  anFilling = false;
  anFields();
  anMoved(false);
}
// The pose at the playhead, to the live 3D view (EditorPreview.cpp reads anim.txt).
std::string anPreviewText() const {
  if (anClip.empty() || !an || !anChecked(AnPreviewBox))
    return "ANIM 0\n";
  std::ostringstream out;
  out << "ANIM " << encoded(anClip) << ' ' << anTime << ' ' << anSpot[0] << ' ' << anSpot[1] << ' ' << anSpot[2] << ' ' << anSpot[3] << '\n';
  return out.str();
}
void anSend(bool off = false) {
  if (control.empty())
    return;
  const auto text = off ? std::string("ANIM 0\n") : anPreviewText();
  if (text == anSent)
    return;
  anSent = text;
  try {
    channelPut(control.parent_path() / L"anim.txt", text);
  } catch (...) {
  }
}
void anMoved(bool fields = true) {
  if (!an)
    return;
  anSpot[0] = anNumber(AnX, anSpot[0]), anSpot[1] = anNumber(AnY, anSpot[1]), anSpot[2] = anNumber(AnZ, anSpot[2]), anSpot[3] = anNumber(AnYaw, anSpot[3]);
  if (fields && !anPlaying)
    anFields();
  else if (anPlaying)
    anPut(AnTime, anShort(std::round(anTime * 100) / 100));
  InvalidateRect(anLine, nullptr, FALSE);
  anSend();
}
// ---- Edits: each one Undo ----
void anNewClip() {
  const std::string name = uniqueName("ANIM", 2, "anim_");
  std::string rig = anGet(AnRig);
  rig = rig.substr(0, rig.find(' '));
  if (rig.empty())
    rig = "skinbot";
  remember();
  doc.add({"ANIM", std::to_string(map), encoded(name), rig, "2", "0"});
  anClip = name, anTime = 0, anChannel = 0;
  publish();
  anRefresh();
  anSay(L"New animation " + wide(name) + L". Scrub the timeline, set values, press Set key.");
}
void anDeleteClip() {
  auto r = anRecord("ANIM", anClip);
  if (!r)
    return;
  std::vector<size_t> gone{*r};
  for (auto &k : anKeys(anClip))
    gone.push_back(k.line);
  for (auto i : doc.records("ANIM_SPAWN", map))
    if (decoded(anField(NativeDocument::fields(doc.lines[i]), 3)) == anClip)
      gone.push_back(i);
  std::sort(gone.rbegin(), gone.rend());
  remember();
  for (auto i : gone)
    doc.eraseRecord(i);
  anSay(L"Animation " + wide(anClip) + L", its keys and its places are deleted. Ctrl+Z brings them back.");
  anClip.clear();
  publish();
  anRefresh();
}
// Name, rig, length and loop from the boxes; a rename takes its keys and places with it.
void anApplyClip() {
  auto r = anRecord("ANIM", anClip);
  if (!r)
    return;
  std::string name = anGet(AnName), rig = anGet(AnRig);
  rig = rig.substr(0, rig.find(' '));
  retro::AnimClip check;
  if (name.empty() || (name != anClip && anRecord("ANIM", name)))
    return anSay(L"Give the animation a name no other one on this map has.");
  if (!retro::readAnimRig(rig, check))
    return anSay(L"Rig is skinbot, creature:K, person:V, model:N or none.");
  const std::string seconds = nativeNumber(std::clamp(anNumber(AnSeconds, 2), .05f, 600.f)), old = anClip;
  remember();
  auto keys = anKeys(old);
  doc.replace(*r, {"ANIM", std::to_string(map), encoded(name), rig, seconds, anChecked(AnLoop) ? "1" : "0"});
  if (name != old) {
    for (auto &k : keys) {
      k.f[2] = encoded(name);
      doc.replace(k.line, k.f);
    }
    for (auto i : doc.records("ANIM_SPAWN", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() > 3 && decoded(f[3]) == old) {
        f[3] = encoded(name);
        doc.replace(i, f);
      }
    }
  }
  anClip = name;
  publish();
  anRefresh();
}
void anSetKey() {
  if (!anRecord("ANIM", anClip))
    return anSay(L"Make an animation first (+ New).");
  std::vector<std::string> f{"ANIM_KEY", std::to_string(map), encoded(anClip), retro::AnimChannelNames[anChannel],
                             anShort(std::round(anTime * 100) / 100), anChecked(AnEase) ? "1" : "0"};
  if (anChannel == int(retro::AnimChannel::State)) {
    const std::string name = anGet(AnText);
    if (name.empty())
      return anSay(L"Name the state this key sets.");
    f.push_back(std::to_string(int(anNumber(AnValue0, 1))));
    f.push_back(encoded(name));
  } else
    for (int i = 0; i < 6; ++i)
      f.push_back(anShort(anNumber(AnValue0 + i, 0)));
  auto here = anKeyHere();
  remember();
  if (here)
    doc.replace(here->line, f);
  else
    doc.add(f);
  publish();
  anRefresh();
  anSay(L"Keyed " + anWord(anChannel) + L" at " + wide(f[4]) + L" s.");
}
void anDeleteKey() {
  auto here = anKeyHere();
  if (!here)
    return anSay(L"No key under the playhead on this channel.");
  remember();
  doc.eraseRecord(here->line);
  publish();
  anRefresh();
}
void anShowSpawn(const std::string &name) {
  auto r = anRecord("ANIM_SPAWN", name);
  if (!r)
    return;
  auto f = NativeDocument::fields(doc.lines[*r]);
  anFilling = true;
  const int boxes[] = {AnX, AnY, AnZ, AnYaw, AnState, AnStateValue, AnRadius, AnDelay, AnLife};
  anPut(AnSpawnName, name);
  for (size_t i = 0; i < 9; ++i)
    anPut(boxes[i], i == 4 ? decoded(anField(f, 4 + i)) : anField(f, 4 + i));
  anCheck(AnOnce, anField(f, 13).empty() || number(f[13], 1) != 0);
  anCheck(AnFace, number(anField(f, 14), 0) != 0);
  anPut(AnScale, anField(f, 15).empty() ? "1" : f[15]);
  anClip = decoded(anField(f, 3));
  anFilling = false;
  anRefresh();
}
// "From the 3D view": two metres ahead of the free camera, on its floor, facing back at it.
void anHere() {
  auto v = fmViewCamera();
  if (!v)
    return anSay(L"The 3D view is not running; type the place instead.");
  const float a = (*v)[3] * 3.14159265f / 180;
  anPut(AnX, nativeNumber(std::round(((*v)[0] + std::cos(a) * 3) * 4) / 4));
  anPut(AnY, nativeNumber(std::round(((*v)[1] + std::sin(a) * 3) * 4) / 4));
  anPut(AnZ, nativeNumber(layerElevation()));
  anPut(AnYaw, nativeNumber(std::round(std::fmod((*v)[3] + 540, 360.f))));
  anMoved(false);
}
void anSaveSpawn() {
  if (!anRecord("ANIM", anClip))
    return anSay(L"Make an animation first.");
  std::string name = anGet(AnSpawnName);
  if (name.empty())
    name = uniqueName("ANIM_SPAWN", 2, "spawn_");
  std::vector<std::string> f{"ANIM_SPAWN", std::to_string(map), encoded(name), encoded(anClip)};
  for (int id : {AnX, AnY, AnZ, AnYaw})
    f.push_back(nativeNumber(anNumber(id, 0)));
  f.push_back(encoded(anGet(AnState)));
  f.push_back(std::to_string(int(anNumber(AnStateValue, 1))));
  for (int id : {AnRadius, AnDelay, AnLife})
    f.push_back(nativeNumber(std::max(0.f, anNumber(id, 0))));
  f.push_back(anChecked(AnOnce) ? "1" : "0");
  f.push_back(anChecked(AnFace) ? "1" : "0");
  f.push_back(nativeNumber(std::clamp(anNumber(AnScale, 1), .05f, 20.f)));
  auto r = anRecord("ANIM_SPAWN", name);
  remember();
  if (r)
    doc.replace(*r, f);
  else
    doc.add(f);
  anPut(AnSpawnName, name);
  publish();
  anRefresh();
  anSay(L"Place " + wide(name) + L" plays " + wide(anClip) + L".");
}
void anDeleteSpawn() {
  auto r = anRecord("ANIM_SPAWN", anGet(AnSpawnName));
  if (!r)
    return;
  remember();
  doc.eraseRecord(*r);
  anPut(AnSpawnName, "");
  publish();
  anRefresh();
}
// ---- Moves: a creature plays an animation in its place at a moment (CREATURE_MOVE) ----
static constexpr const char *AnNumbers[] = {"sight", "reach", "stare", "jump", "windup", "lunge", "hold", "damage", "speed"};
static constexpr const char *AnUsual[] = {"10", "1.95", "1", "3", "0.32", "0.9", "1.45", "68", "1"};
void anMoves() {
  HWND list = GetDlgItem(an, AnMoveList);
  SendMessageW(list, CB_RESETCONTENT, 0, 0);
  for (auto i : doc.records("CREATURE_MOVE", map)) {
    auto f = NativeDocument::fields(doc.lines[i]);
    if (f.size() < 5)
      continue;
    std::string line = decoded(f[2]) + "  " + f[3] + "  >  " + decoded(f[4]);
    if (!anField(f, 5).empty())
      line += "   when " + decoded(f[5]) + " = " + anField(f, 6);
    SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(line).c_str()));
  }
}
std::optional<size_t> anMovePicked() const {
  const auto at = SendMessageW(GetDlgItem(an, AnMoveList), CB_GETCURSEL, 0, 0);
  const auto records = doc.records("CREATURE_MOVE", map);
  if (at < 0 || size_t(at) >= records.size())
    return {};
  return records[size_t(at)];
}
void anSaveMove() {
  if (!anRecord("ANIM", anClip))
    return anSay(L"Pick the animation the move plays first.");
  std::string who = anGet(AnWho), moment = anGet(AnMoment);
  who = who.substr(0, who.find(' '));
  if (who.empty())
    return anSay(L"Who makes the move: skinbot, kind:K or a creature's name.");
  std::vector<std::string> f{"CREATURE_MOVE", std::to_string(map), encoded(who), moment, encoded(anClip), encoded(anGet(AnMoveState)),
                             std::to_string(int(anNumber(AnMoveValue, 1)))};
  remember();
  doc.add(f);
  publish();
  anRefresh();
  anSay(wide(who) + L" now plays " + wide(anClip) + L" at " + wide(moment) + L". The first move whose state holds is the one played.");
}
void anDeleteMove() {
  auto at = anMovePicked();
  if (!at)
    return anSay(L"Pick a move in the list first.");
  remember();
  doc.eraseRecord(*at);
  publish();
  anRefresh();
}
std::optional<size_t> anSkinbot() const {
  for (auto i : doc.records("FIXTURE", map)) {
    auto f = NativeDocument::fields(doc.lines[i]);
    if (f.size() > 2 && f[2] == "622")
      return i;
  }
  return {};
}
// One of the skinbot's numbers onto its fixture, as a named field (an empty value takes it back to its own).
void anSetNumber() {
  auto at = anSkinbot();
  if (!at)
    return anSay(L"This map has no skinbot (model 622).");
  const auto pick = SendMessageW(GetDlgItem(an, AnNumber), CB_GETCURSEL, 0, 0);
  if (pick < 0)
    return;
  const std::string key = std::string("skinbot.") + AnNumbers[pick], value = anGet(AnNumberValue);
  auto fields = NativeDocument::named(doc.lines[*at]);
  fields.erase(std::remove_if(fields.begin(), fields.end(), [&](const auto &n) { return n.first == key; }), fields.end());
  if (!value.empty())
    fields.push_back({key, value});
  remember();
  doc.replaceNamed(*at, NativeDocument::fields(doc.lines[*at]), fields);
  publish();
  anSay(L"The skinbot's " + wide(AnNumbers[pick]) + (value.empty() ? L" is its own again." : L" is " + wide(value) + L"."));
}
void anShowNumber() {
  const auto pick = SendMessageW(GetDlgItem(an, AnNumber), CB_GETCURSEL, 0, 0);
  auto at = anSkinbot();
  std::string value;
  if (at && pick >= 0)
    for (const auto &n : NativeDocument::named(doc.lines[*at]))
      if (n.first == std::string("skinbot.") + AnNumbers[pick])
        value = n.second;
  anPut(AnNumberValue, value);
  if (pick >= 0)
    SendMessageW(GetDlgItem(an, AnNumberValue), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(wide(std::string("usually ") + AnUsual[pick]).c_str()));
}
// ---- The timeline: a lane a channel, a diamond a key; click or drag to scrub, click a key to pick it ----
static constexpr int AnGutter = 96, AnRuler = 22, AnLane = 20;
float anX(float t, int width) const { return AnGutter + t / anSeconds() * float(std::max(1, width - AnGutter - 10)); }
void anPaintLine(HDC target) {
  RECT rc{};
  GetClientRect(anLine, &rc);
  HDC dc = CreateCompatibleDC(target);
  HBITMAP bitmap = CreateCompatibleBitmap(target, std::max(1L, rc.right), std::max(1L, rc.bottom));
  auto old = SelectObject(dc, bitmap);
  auto fill = [&](RECT r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
  };
  fill(rc, RGB(30, 32, 36));
  SelectObject(dc, font);
  SetBkMode(dc, TRANSPARENT);
  const auto lanes = anLanes();
  const float seconds = anSeconds(), step = seconds <= 3 ? .25f : seconds <= 12 ? 1.f : seconds <= 60 ? 5.f : 30.f;
  for (size_t i = 0; i < lanes.size(); ++i) {
    const int y = AnRuler + int(i) * AnLane;
    fill({0, y, rc.right, y + AnLane - 1}, lanes[i] == anChannel ? RGB(58, 66, 80) : RGB(42, 45, 51));
    SetTextColor(dc, RGB(220, 222, 226));
    const auto label = anWord(lanes[i]);
    TextOutW(dc, 6, y + 2, label.c_str(), int(label.size()));
  }
  for (float t = 0; t <= seconds + .001f; t += step) {
    const int x = int(anX(t, rc.right));
    fill({x, AnRuler - 6, x + 1, rc.bottom}, RGB(74, 78, 86));
    SetTextColor(dc, RGB(170, 174, 180));
    const auto label = wide(nativeNumber(t));
    TextOutW(dc, x + 2, 2, label.c_str(), int(label.size()));
  }
  for (auto &k : anKeys(anClip)) {
    const auto at = std::find(lanes.begin(), lanes.end(), k.channel);
    const int y = AnRuler + int(at - lanes.begin()) * AnLane + AnLane / 2 - 1, x = int(anX(k.time, rc.right));
    const bool picked = k.channel == anChannel && std::fabs(k.time - anTime) < .005f;
    POINT p[] = {{x, y - 6}, {x + 6, y}, {x, y + 6}, {x - 6, y}};
    HBRUSH b = CreateSolidBrush(picked ? RGB(255, 214, 90) : RGB(236, 132, 70));
    auto was = SelectObject(dc, b);
    Polygon(dc, p, 4);
    SelectObject(dc, was);
    DeleteObject(b);
  }
  const int head = int(anX(anTime, rc.right));
  fill({head, 0, head + 2, rc.bottom}, RGB(255, 70, 60));
  BitBlt(target, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, old);
  DeleteObject(bitmap);
  DeleteDC(dc);
}
void anScrub(int x, int y, bool pick) {
  RECT rc{};
  GetClientRect(anLine, &rc);
  const auto lanes = anLanes();
  float t = float(x - AnGutter) / float(std::max(1L, rc.right - AnGutter - 10)) * anSeconds();
  t = std::clamp(std::round(t * 20) / 20, 0.f, anSeconds());
  if (pick && y >= AnRuler && size_t((y - AnRuler) / AnLane) < lanes.size()) {
    anChannel = lanes[size_t((y - AnRuler) / AnLane)];
    for (auto &k : anKeys(anClip))
      if (k.channel == anChannel && std::fabs(anX(k.time, rc.right) - float(x)) <= 7)
        t = k.time;
    SendMessageW(GetDlgItem(an, AnChannelList), CB_SETCURSEL, [&] { const auto offers = anOffers(); return std::find(offers.begin(), offers.end(), anChannel) - offers.begin(); }(), 0);
  }
  anTime = t;
  anPlaying = false;
  SetWindowTextW(GetDlgItem(an, AnPlay), L"▶ Play");
  anMoved();
}
void anTick() {
  if (!anPlaying)
    return;
  anTime += .033f;
  if (anTime > anSeconds())
    anTime = 0;
  anMoved(false);
}
void anCommand(int id, int code) {
  if (anFilling)
    return;
  switch (id) {
  case AnNew: anNewClip(); break;
  case AnDelete: anDeleteClip(); break;
  case AnApply: anApplyClip(); break;
  case AnPicked: {
    if (record < 0 || NativeDocument::fields(doc.lines[size_t(record)])[0] != "FIXTURE")
      return anSay(L"Pick a model in the map first, then press this.");
    anPut(AnRig, "model:" + NativeDocument::fields(doc.lines[size_t(record)])[2]);
    anSay(L"Rig set from the picked model; Apply, or + New.");
    break;
  }
  case AnClipList:
    if (code == LBN_SELCHANGE) {
      const auto at = SendMessageW(anClips, LB_GETCURSEL, 0, 0);
      if (at >= 0) {
        wchar_t t[128]{};
        SendMessageW(anClips, LB_GETTEXT, at, reinterpret_cast<LPARAM>(t));
        anClip = utf8(t), anTime = 0;
        anRefresh();
      }
    }
    break;
  case AnChannelList:
    if (code == CBN_SELCHANGE) {
      const auto lanes = anOffers();
      const auto at = SendMessageW(GetDlgItem(an, AnChannelList), CB_GETCURSEL, 0, 0);
      if (at >= 0 && size_t(at) < lanes.size())
        anChannel = lanes[size_t(at)];
      anMoved();
    }
    break;
  case AnTime:
    if (code == EN_KILLFOCUS) {
      anTime = std::clamp(anNumber(AnTime, anTime), 0.f, anSeconds());
      anMoved();
    }
    break;
  case AnSetKey: anSetKey(); break;
  case AnDropKey: anDeleteKey(); break;
  case AnPlay:
    anPlaying = !anPlaying;
    SetWindowTextW(GetDlgItem(an, AnPlay), anPlaying ? L"■ Stop" : L"▶ Play");
    anMoved(!anPlaying);
    break;
  case AnPreviewBox: anSend(); break;
  case AnX: case AnY: case AnZ: case AnYaw:
    if (code == EN_CHANGE)
      anMoved(false);
    break;
  case AnSpawnList:
    if (code == CBN_SELCHANGE) {
      wchar_t t[128]{};
      const auto at = SendMessageW(anSpawns, CB_GETCURSEL, 0, 0);
      if (at >= 0) {
        SendMessageW(anSpawns, CB_GETLBTEXT, at, reinterpret_cast<LPARAM>(t));
        anShowSpawn(utf8(t));
      }
    }
    break;
  case AnHere: anHere(); break;
  case AnSaveSpawn: anSaveSpawn(); break;
  case AnDropSpawn: anDeleteSpawn(); break;
  case AnSaveMove: anSaveMove(); break;
  case AnDropMove: anDeleteMove(); break;
  case AnSetNumber: anSetNumber(); break;
  case AnNumber:
    if (code == CBN_SELCHANGE)
      anShowNumber();
    break;
  }
}
static LRESULT CALLBACK animLineProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (m == WM_NCCREATE) {
    e = static_cast<Editor *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(e));
  }
  if (!e)
    return DefWindowProcW(h, m, w, l);
  switch (m) {
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    e->anPaintLine(dc);
    EndPaint(h, &ps);
    return 0;
  }
  case WM_ERASEBKGND:
    return 1;
  case WM_LBUTTONDOWN:
    SetCapture(h);
    e->anDrag = true;
    e->anScrub(short(LOWORD(l)), short(HIWORD(l)), true);
    return 0;
  case WM_MOUSEMOVE:
    if (e->anDrag)
      e->anScrub(short(LOWORD(l)), short(HIWORD(l)), false);
    return 0;
  case WM_LBUTTONUP:
    e->anDrag = false;
    ReleaseCapture();
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
static LRESULT CALLBACK animatorProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (m == WM_NCCREATE) {
    e = static_cast<Editor *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(e));
  }
  if (!e)
    return DefWindowProcW(h, m, w, l);
  switch (m) {
  case WM_COMMAND:
    if (e->an)
      e->anCommand(LOWORD(w), HIWORD(w));
    return 0;
  case WM_TIMER:
    e->anTick();
    return 0;
  case WM_ACTIVATE: // the map may have changed under it (Undo, another map)
    if (LOWORD(w) != WA_INACTIVE && e->an)
      e->anRefresh();
    return 0;
  case WM_CLOSE:
    e->anSend(true);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    e->an = nullptr, e->anPlaying = false;
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
void openAnimator() {
  if (an) {
    ShowWindow(an, SW_SHOWNORMAL);
    SetForegroundWindow(an);
    return anRefresh();
  }
  static bool registered = false;
  HINSTANCE instance = GetModuleHandleW(nullptr);
  if (!registered) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = animatorProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(ui::Paper);
    wc.lpszClassName = L"RawMetalAnimator";
    RegisterClassW(&wc);
    wc.lpfnWndProc = animLineProc;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"RawMetalAnimTimeline";
    RegisterClassW(&wc);
    registered = true;
  }
  RECT owner{};
  GetWindowRect(window, &owner);
  an = CreateWindowExW(WS_EX_CONTROLPARENT, L"RawMetalAnimator", L"Raw Metal Animator", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                       owner.left + 60, owner.top + 40, 1016, 756, window, nullptr, instance, this);
  if (!an)
    return;
  anFilling = true;
  auto child = [&](const wchar_t *cls, const wchar_t *text, DWORD style, int id, int x, int y, int width, int height) {
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height, an, reinterpret_cast<HMENU>(INT_PTR(id)), instance,
                             nullptr);
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return h;
  };
  auto label = [&](const wchar_t *text, int x, int y, int width) { child(L"STATIC", text, 0, -1, x, y + 4, width, 20); };
  auto edit = [&](int id, int x, int y, int width) { return child(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, id, x, y, width, 24); };
  auto push = [&](int id, const wchar_t *text, int x, int y, int width) { child(L"BUTTON", text, BS_PUSHBUTTON | WS_TABSTOP, id, x, y, width, 28); };
  auto tick = [&](int id, const wchar_t *text, int x, int y, int width) { child(L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP, id, x, y, width, 24); };
  label(L"Animations", 10, 8, 180);
  anClips = child(L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP, AnClipList, 10, 34, 180, 214);
  push(AnNew, L"+ New", 10, 254, 88);
  push(AnDelete, L"Delete", 102, 254, 88);
  label(L"Name", 10, 292, 60), edit(AnName, 70, 292, 120);
  label(L"Rig", 10, 322, 60);
  HWND rig = child(L"COMBOBOX", L"", CBS_DROPDOWN | WS_VSCROLL | WS_TABSTOP, AnRig, 70, 322, 120, 300);
  std::vector<std::wstring> rigs{L"skinbot", L"none"};
  static constexpr const wchar_t *creatures[] = {L"Huntsman", L"Wasp", L"Brute", L"Warden", L"Mutant", L"Snatcher", L"Chimera", L"Transformed", L"Machine", L"Mining robot", L"Pointer"};
  for (int i = 0; i < 10; ++i)
    rigs.push_back(L"creature:" + std::to_wstring(i) + L"  " + creatures[i]);
  static constexpr const wchar_t *people[] = {L"Worker", L"Wasp", L"Huntsman", L"Cargo", L"Cleanup", L"Cleanup Engineer", L"Sharpshooter", L"Heavy",
                                              L"Medic", L"Rusher", L"Scientist", L"Senior Scientist", L"Female Scientist", L"Female Doctor", L"Lab Tech", L"Investigator", L"Incinerator", L"Riot guard"};
  for (int i = 0; i < int(std::size(people)); ++i)
    rigs.push_back(L"person:" + std::to_wstring(i) + L"  " + people[i]);
  rigs.push_back(L"model:17  (any model number)");
  for (auto &r : rigs)
    SendMessageW(rig, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(r.c_str()));
  SendMessageW(rig, CB_SETDROPPEDWIDTH, 230, 0);
  SetWindowTextW(rig, L"skinbot");
  push(AnPicked, L"Rig from picked model", 10, 352, 180);
  label(L"Seconds", 10, 388, 60), edit(AnSeconds, 70, 388, 60), tick(AnLoop, L"Loop", 136, 388, 56);
  push(AnApply, L"Apply to animation", 10, 418, 180);

  push(AnPlay, L"▶ Play", 204, 6, 90);
  label(L"Time", 304, 8, 40), edit(AnTime, 346, 8, 60);
  tick(AnPreviewBox, L"Show in 3D view", 420, 8, 140), anCheck(AnPreviewBox, true);
  anLine = CreateWindowExW(WS_EX_CLIENTEDGE, L"RawMetalAnimTimeline", L"", WS_CHILD | WS_VISIBLE, 204, 40, 786, 268, an, nullptr, instance, this);
  label(L"Channel", 204, 318, 60);
  child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, AnChannelList, 268, 318, 110, 300);
  tick(AnEase, L"Ease out of this key", 390, 318, 170);
  for (int i = 0; i < 6; ++i) {
    child(L"STATIC", L"", 0, AnLabel0 + i, 204 + i * 112, 350, 108, 18);
    edit(AnValue0 + i, 204 + i * 112, 370, 104);
  }
  edit(AnText, 316, 370, 220);
  SendMessageW(GetDlgItem(an, AnText), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"state name"));
  push(AnSetKey, L"◆ Set key here", 204, 402, 140);
  push(AnDropKey, L"Delete key", 350, 402, 100);

  label(L"Places in this map (where and when it plays)", 10, 456, 330);
  anSpawns = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, AnSpawnList, 344, 456, 180, 300);
  label(L"Name", 534, 456, 44), edit(AnSpawnName, 580, 456, 150);
  const int ids[] = {AnX, AnY, AnZ, AnYaw, AnScale};
  const wchar_t *names[] = {L"East", L"South", L"Feet", L"Facing", L"Scale"};
  for (int i = 0; i < 5; ++i)
    label(names[i], 10 + i * 130, 490, 52), edit(ids[i], 64 + i * 130, 490, 62);
  push(AnHere, L"From the 3D view", 664, 488, 150);
  label(L"When state", 10, 522, 76), edit(AnState, 90, 522, 150);
  label(L"=", 246, 522, 12), edit(AnStateValue, 262, 522, 40);
  label(L"Player within (m)", 314, 522, 112), edit(AnRadius, 430, 522, 50);
  label(L"Delay (s)", 492, 522, 62), edit(AnDelay, 558, 522, 50);
  label(L"Despawn after (s)", 620, 522, 118), edit(AnLife, 742, 522, 50);
  tick(AnOnce, L"Only once", 10, 554, 110), tick(AnFace, L"Face the player", 126, 554, 140);
  push(AnSaveSpawn, L"Save place", 280, 552, 120);
  push(AnDropSpawn, L"Delete place", 406, 552, 120);
  child(L"STATIC", L"Click or drag the timeline to scrub. Click a lane to pick its channel, a diamond to pick its key.", 0, AnStatus, 10, 686, 980, 22);
  label(L"Creature moves (this animation, in a creature's place)", 10, 590, 330);
  child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, AnMoveList, 344, 590, 520, 300);
  push(AnDropMove, L"Delete move", 874, 588, 116);
  label(L"Who", 10, 622, 36);
  HWND who = child(L"COMBOBOX", L"", CBS_DROPDOWN | WS_VSCROLL | WS_TABSTOP, AnWho, 50, 622, 150, 260);
  for (auto w : {L"skinbot", L"kind:0  Huntsman", L"kind:2  Brute", L"kind:5  Snatcher", L"kind:6  Chimera", L"kind:9  Mining robot", L"kind:10  Pointer"})
    SendMessageW(who, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(w));
  SetWindowTextW(who, L"skinbot");
  label(L"at", 208, 622, 20);
  HWND moment = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, AnMoment, 232, 622, 92, 220);
  for (auto m : retro::AnimMoments)
    SendMessageW(moment, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(m).c_str()));
  SendMessageW(moment, CB_SETCURSEL, 1, 0);
  label(L"only when", 334, 622, 70), edit(AnMoveState, 408, 622, 130);
  label(L"=", 544, 622, 12), edit(AnMoveValue, 560, 622, 40), anPut(AnMoveValue, "1");
  push(AnSaveMove, L"Add move", 610, 620, 110);
  label(L"Skinbot number", 10, 654, 100);
  HWND numbers = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, AnNumber, 114, 654, 110, 240);
  for (auto n : AnNumbers)
    SendMessageW(numbers, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(n).c_str()));
  SendMessageW(numbers, CB_SETCURSEL, 0, 0);
  edit(AnNumberValue, 232, 654, 110);
  push(AnSetNumber, L"Set", 350, 652, 70);
  anPut(AnX, nativeNumber(anSpot[0])), anPut(AnY, nativeNumber(anSpot[1])), anPut(AnZ, nativeNumber(anSpot[2])), anPut(AnYaw, nativeNumber(anSpot[3]));
  anPut(AnStateValue, "1"), anPut(AnRadius, "6"), anPut(AnDelay, "0"), anPut(AnLife, "0"), anPut(AnScale, "1");
  anCheck(AnOnce, true);
  anFilling = false;
  anRefresh();
  SetTimer(an, 1, 33, nullptr);
  ShowWindow(an, quiet() ? SW_HIDE : SW_SHOWNORMAL);
}
// --animator-test PROJECT: the window's own buttons make an animation, key two channels and a state, scrub, place it,
// undo and redo, save; the engine reads the file back. animator-window.bmp in the folder shows it.
void verifyAnimator(const fs::path &folder, const fs::path &project) {
  auto require = [](bool ok, const char *what) {
    if (!ok)
      throw std::runtime_error(what);
  };
  std::ifstream in(project, std::ios::binary);
  require(bool(in), "cannot open the test room");
  doc.loadText(std::string(std::istreambuf_iterator<char>(in), {}));
  map = 0;
  publish();
  openAnimator();
  require(an != nullptr, "the window did not open");
  auto press = [&](int id) { SendMessageW(an, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(an, id))); };
  const size_t clips = doc.records("ANIM", map).size(), keys = doc.records("ANIM_KEY", map).size();
  anPut(AnRig, "skinbot");
  press(AnNew);
  require(doc.records("ANIM", map).size() == clips + 1, "+ New made no ANIM");
  anPut(AnName, "pounce"), anPut(AnSeconds, "1.5");
  press(AnApply);
  require(anClip == "pounce" && std::fabs(anSeconds() - 1.5f) < .001f, "Apply did not name and size the clip");
  auto key = [&](retro::AnimChannel channel, float t, std::array<float, 3> v) {
    anChannel = int(channel), anTime = t;
    anFields();
    for (int i = 0; i < 3; ++i)
      anPut(AnValue0 + i, nativeNumber(v[size_t(i)]));
    press(AnSetKey);
  };
  using C = retro::AnimChannel;
  key(C::Root, 0, {0, 0, 0});
  key(C::Root, 1.f, {0, 2, .3f});
  key(C::ArmL, 0, {0, 0, 0});
  key(C::ArmL, .8f, {-.4f, .5f, 1.5f});
  key(C::ArmR, .8f, {.4f, .5f, 1.5f});
  anChannel = int(C::State), anTime = 1.f;
  anFields();
  anPut(AnValue0, "3"), anPut(AnText, "pounced");
  press(AnSetKey);
  require(doc.records("ANIM_KEY", map).size() == keys + 6, "Set key did not add six keys");
  key(C::Root, 1.f, {0, 2.5f, .3f});
  require(doc.records("ANIM_KEY", map).size() == keys + 6, "setting a key where one is should change it");
  SendMessageW(window, WM_COMMAND, Undo, 0);
  require(std::fabs(number(anField(NativeDocument::fields(doc.lines[anKeys("pounce")[2].line]), 7), 0)) >= 0, "undo broke the keys");
  anPut(AnSpawnName, "by_door"), anPut(AnX, "12"), anPut(AnY, "9"), anPut(AnZ, "0"), anPut(AnYaw, "90"), anPut(AnRadius, "6"), anPut(AnLife, "2");
  press(AnSaveSpawn);
  // A move for the skinbot, and one of its numbers on the room's skinbot.
  doc.add({"FIXTURE", "0", "622", "12", "6", "0", "2.36", "3.1", "2.4", "0", "0"});
  publish(), anRefresh();
  anPut(AnWho, "skinbot"), anPut(AnMoveState, "calm"), anPut(AnMoveValue, "1");
  press(AnSaveMove);
  require(doc.records("CREATURE_MOVE", map).size() == 1, "Add move wrote no CREATURE_MOVE");
  SendMessageW(GetDlgItem(an, AnNumber), CB_SETCURSEL, 7, 0);
  anPut(AnNumberValue, "20");
  press(AnSetNumber);
  require(doc.text().find("skinbot.damage=20") != std::string::npos, "the skinbot number was not written on its fixture");
  anRefresh();
  SendMessageW(GetDlgItem(an, AnMoveList), CB_SETCURSEL, 0, 0);
  require(anRecord("ANIM_SPAWN", "by_door").has_value(), "Save place wrote no ANIM_SPAWN");
  RECT line{};
  GetClientRect(anLine, &line);
  anScrub(int(anX(.8f, line.right)), AnRuler + AnLane * 2 + 8, true);
  require(anChannel == int(C::ArmL) && std::fabs(anTime - .8f) < .03f && anKeyHere().has_value(), "a click on a diamond did not pick its key");
  // Somebody waves, one joint at a time: a person offers joints, and no blades.
  anPut(AnRig, "person:0");
  press(AnNew);
  anPut(AnName, "wave");
  press(AnApply);
  const auto offered = anOffers();
  const auto offers = [&](C c) { return std::find(offered.begin(), offered.end(), int(c)) != offered.end(); };
  require(offers(C::ElbowR) && offers(C::FootL) && offers(C::Clip) && !offers(C::ArmL), "a person's channels are not a person's");
  key(C::ShoulderR, 0, {0, 0, 0});
  key(C::ShoulderR, .4f, {0, 20, 85});
  key(C::ElbowR, .4f, {0, 90, 0});
  require(doc.text().find("ANIM_KEY|0|wave|elbowR|0.4") != std::string::npos, "the elbow was not keyed");
  require(validateDocument(true), "the engine refused the animated map");
  const auto file = folder / L"animator-test.rmc";
  {
    std::ofstream out(file, std::ios::binary);
    out << doc.text();
  }
  require(doc.text().find("ANIM_KEY|0|pounce|state|1|0|3|pounced") != std::string::npos, "the state key was not saved as written");
  // The picture.
  SetWindowPos(an, nullptr, -6000, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
  ShowWindow(an, SW_SHOWNOACTIVATE);
  RedrawWindow(an, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  RECT r{};
  GetClientRect(an, &r);
  HDC screen = GetDC(an), dc = CreateCompatibleDC(screen);
  auto bitmap = CreateCompatibleBitmap(screen, r.right, r.bottom);
  auto old = SelectObject(dc, bitmap);
  PrintWindow(an, dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER), info.bmiHeader.biWidth = r.right, info.bmiHeader.biHeight = -r.bottom;
  info.bmiHeader.biPlanes = 1, info.bmiHeader.biBitCount = 32;
  std::vector<char> bits(size_t(r.right) * size_t(r.bottom) * 4);
  SelectObject(dc, old);
  GetDIBits(dc, bitmap, 0, UINT(r.bottom), bits.data(), &info, DIB_RGB_COLORS);
  std::ofstream out(folder / L"animator-window.bmp", std::ios::binary);
  BITMAPFILEHEADER head{};
  head.bfType = 0x4D42, head.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
  head.bfSize = DWORD(head.bfOffBits + bits.size());
  out.write(reinterpret_cast<const char *>(&head), sizeof head);
  out.write(reinterpret_cast<const char *>(&info.bmiHeader), sizeof info.bmiHeader);
  out.write(bits.data(), std::streamsize(bits.size()));
  DeleteObject(bitmap), DeleteDC(dc), ReleaseDC(an, screen);
  DestroyWindow(an);
}
