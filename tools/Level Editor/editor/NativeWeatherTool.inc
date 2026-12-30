  // ---- Weathering brush: what time and other people have done to the place ----
  // Dirt, cracks, damp, rust, worn paths and oil, painted on whatever is under the pointer: floors, walls, blocks and
  // ceilings in the 3D view, floors (and the wall you press on) on the plan. Each stroke is WEAR records: any of the eight
  // kinds, with heights when it is up a wall or on a floor upstairs. The engine works the rest out (renderer/Wetness.cpp bakeWeather): dirt keeps
  // to the corners, cracks to the edges and doorways, damp and rust run down. Clean is a pass with an amount of 0.
  parts::Grid weatherGrid;
  HWND weatherSizeSlider = nullptr, weatherAmountSlider = nullptr;
  int weatherPick = 0;
  struct WeatherLook {
    const char *key;
    const wchar_t *name;
    int kind; // WearMark::Kind, or -1 to clean
    const wchar_t *how;
  };
  static constexpr WeatherLook weatherLooks[] = {
      {"wear-dirt", L"Dirt", 5, L"Dirt: thickest in corners and against things, where a broom never gets."},
      {"wear-cracks", L"Cracks", 4, L"Cracks: worst at edges and doorways. Turn it up and the face starts to come off."},
      {"wear-damp", L"Damp", 7, L"Damp: a dark stain with a tide line. Low on a wall it rises from the floor; higher up it runs down."},
      {"wear-rust", L"Rust", 6, L"Rust: eats metal, streaks down anything else, and bleeds from whatever is bolted to the wall."},
      {"wear-worn", L"Worn", 1, L"Worn: a path polished by feet, or a wall rubbed by shoulders and trolleys."},
      {"wear-oil", L"Oil", 2, L"Oil: dark and shiny. It runs down a wall."},
      {"wear-dust", L"Dust", 0, L"Dust: pale and dull, on anything flat, upstairs too. Nobody has been here."},
      {"wear-moss", L"Moss", 3, L"Moss: green in the finish of whatever it is on. Upstairs, on decks and up walls."},
      {"wear-clean", L"Clean", -1, L"Clean: wipes off any of these. Holding Alt does the same with the others."}};
  int weatherSlider(HWND slider, int otherwise) const { return slider ? int(SendMessageW(slider, TBM_GETPOS, 0, 0)) : otherwise; }
  float weatherRadius() const { return weatherSlider(weatherSizeSlider, 15) * .1f * .5f; } // the slider is decimetres across
  float weatherAmount() const { return weatherSlider(weatherAmountSlider, 60) * .01f; }
  bool weatherWipes() const { return weatherLooks[size_t(weatherPick)].kind < 0 || (!backgroundTest && (handKeyNow(VK_MENU) & 0x8000)); }

  struct WeatherSpot {
    float x = 0, y = 0, z = 0, nx = 0, ny = 0, nz = 1;
    bool ground = true; // the floor the engine's floor layer covers: its marks carry no height
  };
  // What a ray from the 3D view's camera lands on: a # wall, the side, top or underside of a block, the floor or the
  // ceiling. Rails and glass are looked through.
  std::optional<WeatherSpot> weatherHit(float ox, float oy, float oz, float dx, float dy, float dz) const {
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (length < 1e-5f)
      return std::nullopt;
    dx /= length, dy /= length, dz /= length;
    const float floor = layerElevation(), ceiling = creationCeiling(), o[3] = {ox, oy, oz}, d[3] = {dx, dy, dz};
    float best = 60.f;
    std::optional<WeatherSpot> hit;
    auto offer = [&](float t, int axis, float side, bool ground) {
      const float x = ox + dx * t, y = oy + dy * t, z = oz + dz * t;
      if (t < .02f || t >= best || x < 0 || y < 0 || x > 24 || y > 24)
        return;
      best = t;
      hit = WeatherSpot{x, y, z, axis == 0 ? side : 0.f, axis == 1 ? side : 0.f, axis == 2 ? side : 0.f, ground};
    };
    float gx = 0, gy = 0;
    bool cave = false;
    if (dz < -1e-4f && placementPoint(ox, oy, oz, dx, dy, dz, gx, gy, cave) && !cave)
      offer(std::hypot(dx, dy) > 1e-4f ? ((gx - ox) * dx + (gy - oy) * dy) / (dx * dx + dy * dy) : (floor - oz) / dz, 2, 1.f, true);
    if (dz > 1e-4f && !onTerrain())
      offer((ceiling - oz) / dz, 2, -1.f, false);
    // The # tiles, a line of the grid at a time: into one from outside it.
    for (int axis = 0; axis < 2; ++axis) {
      if (std::fabs(d[axis]) < 1e-5f)
        continue;
      const int step = d[axis] > 0 ? 1 : -1;
      for (int line = step > 0 ? std::max(0, int(std::ceil(o[axis]))) : std::min(24, int(std::floor(o[axis]))); line >= 0 && line <= 24; line += step) {
        const float t = (float(line) - o[axis]) / d[axis], along = o[1 - axis] + d[1 - axis] * t, z = oz + dz * t;
        if (t >= best)
          break;
        const int into = step > 0 ? line : line - 1, from = step > 0 ? line - 1 : line, other = int(std::floor(along));
        if (t < .02f || into < 0 || into > 23 || other < 0 || other > 23 || z < floor || z > ceiling)
          continue;
        const bool wall = doc.tile(map, layer, axis == 0 ? into : other, axis == 0 ? other : into) == '#';
        const bool open = from < 0 || from > 23 || doc.tile(map, layer, axis == 0 ? from : other, axis == 0 ? other : from) != '#';
        if (wall && open) {
          offer(t, axis, float(-step), false);
          break;
        }
      }
    }
    for (auto i : doc.records("STRUCT", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 10 || f[8] == "1")
        continue;
      const int material = int(number(f[9], 0));
      if (material == 17 || material == 52 || material == 30)
        continue;
      const float lo[3] = {number(f[2], 0), number(f[3], 0), number(f[6], 0)}, hi[3] = {number(f[4], 0), number(f[5], 0), number(f[7], 0)};
      float in = -1e9f, out = 1e9f;
      int axis = -1;
      for (int a = 0; a < 3 && in <= out; ++a) {
        if (std::fabs(d[a]) < 1e-6f) {
          if (o[a] < lo[a] || o[a] > hi[a])
            in = 1e9f;
          continue;
        }
        const float t0 = ((d[a] > 0 ? lo[a] : hi[a]) - o[a]) / d[a], t1 = ((d[a] > 0 ? hi[a] : lo[a]) - o[a]) / d[a];
        if (t0 > in)
          in = t0, axis = a;
        out = std::min(out, t1);
      }
      // A slab lying in the floor is the floor.
      if (axis >= 0 && in <= out)
        offer(in, axis, d[axis] > 0 ? -1.f : 1.f, axis == 2 && d[2] < 0 && hi[2] <= floor + .15f);
    }
    return hit;
  }
  // The plan has no heights. The floor under the pointer; pressed on a wall, the face of it nearest the pointer, at
  // chest height.
  WeatherSpot weatherPlanSpot(float x, float y) const {
    WeatherSpot spot{x, y, layerElevation()};
    const int cx = std::clamp(int(x), 0, 23), cy = std::clamp(int(y), 0, 23);
    if (doc.tile(map, layer, cx, cy) != '#')
      return spot;
    float best = 9;
    for (auto [nx, ny] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
      const int ax = cx + nx, ay = cy + ny;
      if (ax < 0 || ay < 0 || ax > 23 || ay > 23 || doc.tile(map, layer, ax, ay) == '#')
        continue;
      const float away = nx ? (nx > 0 ? cx + 1 - x : x - cx) : (ny > 0 ? cy + 1 - y : y - cy);
      if (away < best)
        best = away, spot = {nx ? float(nx > 0 ? cx + 1 : cx) : x, ny ? float(ny > 0 ? cy + 1 : cy) : y, layerElevation() + 1.3f, float(nx), float(ny), 0, false};
    }
    return spot;
  }

  size_t weatherStart = 0; // marks on the map before this stroke
  int weatherLaid = 0, weatherWiped = 0;
  bool weatherFull = false;
  float weatherLastZ = 0;
  struct WeatherMark {
    std::vector<std::string> f;
    int kind = 0;
    bool raised = false;
    std::array<float, 3> a{}, b{};
    float width = 1, amount = 1, length = 0, away = 0, along = 0; // away and along: of the point it was read for
  };
  std::optional<WeatherMark> weatherRead(size_t line, const std::array<float, 3> &p) const {
    if (doc.recordLayer(line).value_or(layer) != layer)
      return std::nullopt;
    WeatherMark m{NativeDocument::fields(doc.lines[line])};
    if (m.f.size() < 8)
      return std::nullopt;
    m.kind = int(number(m.f[2], 0)), m.raised = m.f.size() > 9 && !m.f[9].empty();
    const float z1 = m.raised ? number(m.f[9], 0) : p[2], z2 = m.f.size() > 10 && !m.f[10].empty() ? number(m.f[10], z1) : z1;
    m.a = {number(m.f[3], 0), number(m.f[4], 0), z1}, m.b = {number(m.f[5], 0), number(m.f[6], 0), z2};
    m.width = number(m.f[7], 1), m.amount = m.f.size() > 8 ? number(m.f[8], 1) : 1;
    float dot = 0, l2 = 0, d2 = 0;
    for (int i = 0; i < 3; ++i)
      dot += (p[i] - m.a[i]) * (m.b[i] - m.a[i]), l2 += (m.b[i] - m.a[i]) * (m.b[i] - m.a[i]);
    m.length = std::sqrt(l2), m.along = m.length > 1e-4f ? dot / m.length : 0;
    const float t = l2 > 0 ? std::clamp(dot / l2, 0.f, 1.f) : 0;
    for (int i = 0; i < 3; ++i) {
      const float e = p[i] - m.a[i] - (m.b[i] - m.a[i]) * t;
      d2 += e * e;
    }
    m.away = std::sqrt(d2);
    return m;
  }
  // One dab of one kind at p: nothing if it is already so, else this stroke's own mark drawn out to here while it runs
  // straight, else a new mark.
  void weatherLay(int kind, bool raised, const std::array<float, 3> &p, float r, float amount) {
    const float width = std::max(.25f, r * 2);
    const auto marks = doc.records("WEAR", map);
    for (auto it = marks.rbegin(); it != marks.rend(); ++it) {
      auto m = weatherRead(*it, p);
      if (!m || m->kind != kind || m->raised != raised || m->away >= (m->width + width) * .5f)
        continue;
      if (std::fabs(m->amount - amount) <= .01f && m->width >= width - .01f && m->away <= .12f * r)
        return;
      break; // the newest one here is the one on top
    }
    for (size_t n = marks.size(); n-- > weatherStart;) {
      auto m = weatherRead(marks[n], p);
      if (!m || m->kind != kind || m->raised != raised || std::fabs(m->width - width) > .02f || std::fabs(m->amount - amount) > .01f)
        continue;
      std::array<float, 3> end = p;
      if (m->length > 1e-3f) {
        if (m->along <= m->length || m->along > m->length + r * 1.5f || m->away > r * 1.5f)
          continue;
        float off = 0;
        for (int i = 0; i < 3; ++i) {
          end[i] = m->a[i] + (m->b[i] - m->a[i]) / m->length * m->along;
          off += (p[i] - end[i]) * (p[i] - end[i]);
        }
        if (off > .04f * r * r)
          continue;
      } else if (m->away > r * 1.5f)
        continue;
      m->f[5] = shortNumber(end[0]), m->f[6] = shortNumber(end[1]);
      if (raised)
        m->f.resize(11), m->f[10] = shortNumber(end[2]);
      doc.replace(marks[n], m->f);
      ++weatherLaid;
      return;
    }
    if (marks.size() >= WearLimit) {
      weatherFull = true;
      return;
    }
    std::vector<std::string> f{"WEAR", std::to_string(map), std::to_string(kind), shortNumber(p[0]), shortNumber(p[1]), shortNumber(p[0]), shortNumber(p[1]), shortNumber(width), shortNumber(amount)};
    if (raised)
      f.push_back(shortNumber(p[2])), f.push_back(shortNumber(p[2]));
    addAuthored(f);
    ++weatherLaid;
  }
  // Clean: marks wholly under the brush go, and the rest get a clean pass over them, so half a stain can be wiped.
  void weatherWipe(bool raised, const std::array<float, 3> &p, float r) {
    std::vector<size_t> gone;
    std::set<int> over;
    for (auto i : doc.records("WEAR", map)) {
      auto m = weatherRead(i, p);
      if (!m || m->raised != raised || (m->kind == 3 && !raised) || m->away >= m->width * .5f + r * .8f)
        continue;
      auto reach = [&](const std::array<float, 3> &e) { return std::hypot(e[0] - p[0], e[1] - p[1], e[2] - p[2]) + m->width * .5f; };
      if (std::max(reach(m->a), reach(m->b)) <= r * 1.05f)
        gone.push_back(i);
      else if (m->amount > 0)
        over.insert(m->kind);
    }
    if (!gone.empty())
      weatherStart = std::min(weatherStart, doc.records("WEAR", map).size() - gone.size());
    for (auto it = gone.rbegin(); it != gone.rend(); ++it)
      eraseNativeObject(doc, *it), ++weatherWiped;
    for (int kind : over) {
      const int before = weatherLaid;
      weatherLay(kind, raised, p, r, 0);
      weatherWiped += weatherLaid - before;
      weatherLaid = before;
    }
  }
  void weatherDab(WeatherSpot spot) {
    // The engine has one floor layer and it is the ground floor. Upstairs, a floor is a slab with a height like any other.
    if (spot.ground && layer > 0)
      spot.ground = false, spot.nx = spot.ny = 0, spot.nz = 1, spot.z = layerElevation();
    if (effectiveFloorView(floorLayer(layer)).locked)
      return;
    const bool first = !stroke.active || stroke.tool != 'W';
    if (first) {
      beginOutdoorStroke(spot.x, spot.y, 'W');
      weatherStart = doc.records("WEAR", map).size();
      weatherLaid = weatherWiped = 0, weatherFull = false;
    }
    const float r = weatherRadius();
    if (!first && std::hypot(spot.x - stroke.lastX, spot.y - stroke.lastY, spot.z - weatherLastZ) < std::max(.12f, r * .4f))
      return;
    stroke.lastX = spot.x, stroke.lastY = spot.y, weatherLastZ = spot.z;
    // Up a wall the mark hangs a hand off the face, on the side it was painted from.
    const std::array<float, 3> p = spot.ground ? std::array<float, 3>{spot.x, spot.y, layerElevation()}
                                               : std::array<float, 3>{std::clamp(spot.x + spot.nx * .15f, 0.f, 24.f), std::clamp(spot.y + spot.ny * .15f, 0.f, 24.f), spot.z + spot.nz * .15f};
    const bool wipe = weatherWipes();
    const int before = weatherLaid + weatherWiped;
    if (wipe)
      weatherWipe(!spot.ground, p, r);
    else
      weatherLay(weatherLooks[size_t(weatherPick)].kind, !spot.ground, p, r, weatherAmount());
    if (weatherLaid + weatherWiped == before)
      return;
    ++changeCount;
    if (!quiet())
      sfx::play(wipe ? sfx::BreakStone : sfx::PlaceStone, .3f, .2f);
    if (liveTurn(150)) {
      publish();
      lastDragPublish = GetTickCount64();
    }
    InvalidateRect(plan, nullptr, FALSE);
  }
  std::wstring weatherStrokeNote() const {
    if (weatherFull)
      return L"This map has all the weathering marks it can take (" + std::to_wstring(WearLimit) + L"). Clean some off to paint more.";
    if (weatherWiped)
      return L"Cleaned. Ctrl+Z puts it back.";
    if (weatherLaid)
      return std::wstring(L"Painted ") + weatherLooks[size_t(weatherPick)].name + L". Ctrl+Z takes the stroke back.";
    return weatherWipes() ? L"Nothing to clean here." : L"It is like that already.";
  }
  // The ring on the surface under the pointer, in the 3D view.
  std::optional<WeatherSpot> weatherAim;
  void weatherPointer(const std::string &text) {
    std::istringstream in(text);
    std::string tag;
    float ox, oy, oz, dx, dy, dz;
    std::optional<WeatherSpot> now;
    if (in >> tag >> ox >> oy >> oz >> dx >> dy >> dz && tag == "HOVER")
      now = weatherHit(ox, oy, oz, dx, dy, dz);
    if (now.has_value() == weatherAim.has_value() && (!now || std::hypot(now->x - weatherAim->x, now->y - weatherAim->y, now->z - weatherAim->z) < .02f))
      return;
    weatherAim = now;
    if (!session.empty())
      writeControl();
  }
  std::vector<retro::EditorGuide> weatherRing() const {
    std::vector<retro::EditorGuide> out;
    if (!weatherAim)
      return out;
    const auto &s = *weatherAim;
    const float r = weatherRadius(), ux = std::fabs(s.nx) > .5f ? 0.f : 1.f, uy = std::fabs(s.nx) > .5f ? 1.f : 0.f, vy = std::fabs(s.nz) > .5f ? 1.f : 0.f, vz = 1.f - vy;
    auto at = [&](int i) {
      const float a = float(i) * 6.2831853f / 28.f, c = std::cos(a) * r, k = std::sin(a) * r;
      return std::array<float, 3>{s.x + s.nx * .02f + ux * c, s.y + s.ny * .02f + uy * c + vy * k, s.z + s.nz * .02f + vz * k};
    };
    for (int i = 0; i < 28; ++i) {
      const auto a = at(i), b = at(i + 1);
      out.push_back({a[0], a[1], a[2], b[0], b[1], b[2], 4});
    }
    return out;
  }
  void refreshWeather() {
    std::vector<parts::Item> items;
    for (size_t i = 0; i < std::size(weatherLooks); ++i)
      items.push_back({weatherLooks[i].key, weatherLooks[i].name, int(i), 0});
    weatherGrid.set(std::move(items), weatherPick);
  }
  void pickWeather(int index) {
    if (index < 0 || index >= int(std::size(weatherLooks)))
      return;
    weatherPick = index;
    weatherGrid.selected = index;
    InvalidateRect(weatherGrid.hwnd, nullptr, FALSE);
    message(weatherLooks[size_t(index)].how);
  }
  // The pictures on the buttons: the thing itself, on a wall.
  template <class Shot> void weatherThumbnails(const NativeDocument &base, Shot &&shot) {
    for (const auto &look : weatherLooks) {
      NativeDocument d = base;
      // On the room's own wall, in office plaster: pale, and with nothing on it to mistake for the mark.
      d.add({"SURFACE", "0", "7", "7", "7"});
      d.add({"LIGHT", "0", "11.2", "20.6", "2.8", "0", "0", "2.6", "9", "4800"});
      if (look.kind == 0) { // dust lies down: a drift on the floor, looked down at
        d.add({"WEAR", "0", "0", "11.5", "21.9", "12.6", "22.1", "1.1", "1"});
        shot(look.key, d, 12, 20.7f, 1.5f, 90, .1f, 1.4f);
        continue;
      }
      if (look.kind >= 0)
        d.add({"WEAR", "0", std::to_string(look.kind), "11.8", "22.85", "12.2", "22.85", "1.7", "0.9", "1.6", "1.6"});
      shot(look.key, d, 12, 21.3f, 1.5f, 90, 1.5f, 1.7f);
    }
  }
