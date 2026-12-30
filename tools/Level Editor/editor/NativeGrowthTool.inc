  // ---- Growth brush: a building going back to green ----
  // Ivy and moss on the walls, creepers hanging from the ceiling and over the edges of ledges, grass and
  // moss through the floor and on ledge tops. Flat ground moss is a WEAR overlay. Each plant is an ordinary FIXTURE of a purchased model
  // (the low-poly ivy pack's patches, strands and crossed creepers, the LRT texture pack's moss and cave
  // vines, PSX Nature's grass and Virginia creeper), so the
  // engine, the inspector, copy, paste and prefabs treat it like any other. Hanging creepers are plants
  // with physbones (renderer/Foliage.h): they drift, part round whoever walks through and flinch when
  // shot. A stroke is one Ctrl+Z (the brush's remember() at the press, NativeOutdoorMethods.inc's
  // stroke machinery for its seed and spacing).
  HWND growthKindList = nullptr, growthModeList = nullptr, growthSizeList = nullptr, growthDensityList = nullptr, growthScaleList = nullptr,
       growthSeedBox = nullptr;
  enum GrowthKind { GrowIvy, GrowWallMoss, GrowCreepers, GrowGrass, GrowFloorMoss, GrowMix };
  static constexpr float growthSizes[] = {.5f, 1.f, 2.f, 3.f, 5.f};
  float growthRadius() const { return growthSizes[std::clamp(listIndex(growthSizeList, 2), 0, int(std::size(growthSizes)) - 1)]; }
  int growthKind() const { return std::clamp(listIndex(growthKindList), 0, int(GrowMix)); }
  static bool growthModel(int slot) {
    using namespace retro::model;
    for (int m : {ivy_wall_a, ivy_wall_b, ivy_strand, growth_ivy_creeper, growth_ivy_curtain, growth_ivy_single, creeper, growth_vine_sheet, growth_moss_wall, growth_moss_floor, growth_hanging_vine, grass_a, grass_b, grass_c,
                  grass_l, tall_grass_m, clover_patch, bracken})
      if (slot == m)
        return true;
    return false;
  }
  // A face of wall the brush can grow on: a vertical line from a0 to a1 along x (alongX) or y, at `at`
  // across, facing out along (nx, ny), from z0 to z1 (absolute metres).
  struct GrowthFace {
    bool alongX = true, header = false;
    float at = 0, a0 = 0, a1 = 0, nx = 0, ny = 1, z0 = 0, z1 = 3;
  };
  // The top of a block standing clear of the floor and the ceiling (a ledge, a parapet, a planter, a
  // partition's top): grass and moss on it, creepers over its edges.
  struct GrowthLedge {
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0, top = 0;
  };
  // Walls of the active floor near (x, y): runs of # tiles facing open floor (merged along each row and
  // column, so a patch of ivy spans tiles), the sides of tall wall blocks, and wall headers over doors.
  std::vector<GrowthFace> growthFaces(float x, float y, float reach) const {
    std::vector<GrowthFace> out;
    const float floor = layerElevation(), top = creationCeiling();
    auto wall = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < 24 && cy < 24 && doc.tile(map, layer, cx, cy) == '#'; };
    auto open = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < 24 && cy < 24 && doc.tile(map, layer, cx, cy) != '#'; };
    // Faces along x (facing north or south), row by row; then along y.
    for (int along = 0; along < 2; ++along)
      for (int line = 0; line < 24; ++line)
        for (int side = -1; side <= 1; side += 2) {
          int start = -1;
          for (int a = 0; a <= 24; ++a) {
            const bool here = a < 24 && (along == 0 ? wall(a, line) && open(a, line + side) : wall(line, a) && open(line + side, a));
            if (here && start < 0)
              start = a;
            if (!here && start >= 0) {
              GrowthFace f;
              f.alongX = along == 0, f.a0 = float(start), f.a1 = float(a), f.z0 = floor, f.z1 = top;
              f.at = float(side > 0 ? line + 1 : line);
              (f.alongX ? f.ny : f.nx) = float(side), (f.alongX ? f.nx : f.ny) = 0;
              out.push_back(f);
              start = -1;
            }
          }
        }
    for (auto i : doc.records("STRUCT", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 10 || f[8] == "1")
        continue;
      const float x1 = number(f[2], 0), y1 = number(f[3], 0), x2 = number(f[4], 0), y2 = number(f[5], 0), bottom = number(f[6], 0), high = number(f[7], 0);
      const int material = int(number(f[9], 0));
      const bool fullOrLedge = high - bottom >= 1.f && bottom <= floor + .3f && high >= floor + 1.f;
      // Include recessed beams and a tile-deep lintel, but not a raised deck.
      const bool doorHeader = bottom >= floor + 1.5f && std::min(high, top) - bottom >= .18f &&
                              std::min(x2 - x1, y2 - y1) <= 1.05f;
      if ((!fullOrLedge && !doorHeader) || material == 17 || material == 52 || material == 30)
        continue;
      const float z0 = std::max(bottom, floor), z1 = std::min(high, top);
      for (int s = 0; s < 4; ++s) {
        GrowthFace g;
        g.alongX = s < 2, g.z0 = z0, g.z1 = z1, g.header = doorHeader;
        if (doorHeader && ((g.alongX && x2 - x1 < y2 - y1) || (!g.alongX && y2 - y1 < x2 - x1)))
          continue;
        g.a0 = g.alongX ? x1 : y1, g.a1 = g.alongX ? x2 : y2;
        g.at = s == 0 ? y1 : s == 1 ? y2 : s == 2 ? x1 : x2;
        g.nx = s == 2 ? -1.f : s == 3 ? 1.f : 0.f, g.ny = s == 0 ? -1.f : s == 1 ? 1.f : 0.f;
        // A side against a wall of tiles is no face.
        const float mx = g.alongX ? (g.a0 + g.a1) * .5f : g.at + g.nx * .05f, my = g.alongX ? g.at + g.ny * .05f : (g.a0 + g.a1) * .5f;
        if (wall(int(std::floor(mx)), int(std::floor(my))) || g.a1 - g.a0 < (doorHeader ? .35f : .2f))
          continue;
        out.push_back(g);
      }
    }
    for (auto i : doc.records("DOOR", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      auto d = nativeDoor(f);
      if (!d)
        continue;
      const float doorZ = number(f.size() > 5 ? f[5] : "", 0) + bottomLayerElevation();
      if (doorZ < floor - .5f || doorZ > top - 1.f)
        continue;
      // Scene3D draws the shutter casing 12 cm proud of a tile, and only
      // builds a flush infill if the ceiling is taller. A swinging frame has
      // a 2.35-2.625 m rail and no imaginary wall up to the ceiling.
      const float cap = std::min(doorZ + d->headFoot() + .5f, top);
      const bool infill = !d->swinging && top - cap >= .25f;
      const float z0 = d->swinging ? doorZ + d->leafHeight() : infill ? cap : std::min(doorZ + d->headFoot(), cap - .44f);
      const float z1 = d->swinging ? std::min(top, doorZ + d->leafHeight() + .275f) : infill ? top : cap;
      if (z1 - z0 < .18f || d->right - d->left < .35f)
        continue;
      const float mid = (d->left + d->right) * .5f;
      const bool grille = f.size() > 18 && f[18] == "1";
      for (float side : {-1.f, 1.f}) {
        float offset = d->swinging ? .17f : infill ? .5f : .62f;
        bool built = false, jamb = false;
        for (const auto &face : out) {
          if (face.alongX == d->alongY || (face.alongX ? face.ny : face.nx) != side)
            continue;
          const float depth = side * (face.at - d->line);
          if (depth < -.01f || depth > .68f)
            continue;
          if (face.header && mid >= face.a0 && mid <= face.a1 && face.z1 >= z0 && face.z0 < z1 + .35f)
            built = true;
          if (!face.header && face.z1 > floor + 1.5f && (std::abs(face.a1 - d->left) < .55f || std::abs(face.a0 - d->right) < .55f)) {
            jamb = true;
            if (d->swinging)
              offset = std::clamp(depth, .05f, .4f) + .02f;
          }
        }
        if (built || (grille && !jamb))
          continue;
        GrowthFace g;
        g.header = true;
        g.alongX = !d->alongY;
        g.a0 = d->left, g.a1 = d->right;
        g.at = d->line + side * offset;
        g.nx = d->alongY ? side : 0.f, g.ny = d->alongY ? 0.f : side;
        g.z0 = z0, g.z1 = z1;
        out.push_back(g);
      }
    }
    // The cheek of a wall inside a doorway is where the door stands. Nothing grows there.
    for (auto i : doc.records("DOOR", map))
      if (auto d = nativeDoor(NativeDocument::fields(doc.lines[i])))
        std::erase_if(out, [&](const GrowthFace &f) {
          return !f.header && f.alongX == d->alongY && f.a1 - f.a0 <= 1.05f && d->line >= f.a0 - .05f && d->line <= f.a1 + .05f &&
                 (std::abs(f.at - d->left) < .1f || std::abs(f.at - d->right) < .1f);
        });
    std::erase_if(out, [&](const GrowthFace &f) {
      const float dx = f.alongX ? std::clamp(x, f.a0, f.a1) - x : f.at - x, dy = f.alongX ? f.at - y : std::clamp(y, f.a0, f.a1) - y;
      // Only a face the brush is in front of (or on top of the wall it bounds): you paint the side you stand on.
      const float front = f.alongX ? (y - f.at) * f.ny : (x - f.at) * f.nx;
      return std::hypot(dx, dy) > reach + (f.header ? .15f : 0.f) || front < (f.header ? -.67f : -.55f);
    });
    // When pointing at the span of a door, favour its nearest face. The
    // brush can cover both jambs, especially with the default 2 m radius.
    auto target = [&](const GrowthFace &f) {
      const float a = f.alongX ? x : y;
      return f.header && a >= f.a0 && a <= f.a1 ? std::abs((f.alongX ? y : x) - f.at) : 100.f;
    };
    auto nearest = std::min_element(out.begin(), out.end(), [&](const auto &a, const auto &b) { return target(a) < target(b); });
    if (nearest != out.end() && target(*nearest) <= std::min(reach + .15f, 1.1f))
      return {*nearest};
    return out;
  }
  std::vector<GrowthLedge> growthLedges(float x, float y, float reach) const {
    std::vector<GrowthLedge> out;
    const float floor = layerElevation(), top = creationCeiling();
    for (auto i : doc.records("STRUCT", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 10 || f[8] == "1")
        continue;
      GrowthLedge l{number(f[2], 0), number(f[3], 0), number(f[4], 0), number(f[5], 0), number(f[7], 0)};
      const int material = int(number(f[9], 0));
      if (l.top < floor + .5f || l.top > top - .4f || l.x2 - l.x1 < .2f || l.y2 - l.y1 < .2f || material == 17 || material == 52)
        continue;
      if (std::hypot(std::clamp(x, l.x1, l.x2) - x, std::clamp(y, l.y1, l.y2) - y) <= reach)
        out.push_back(l);
    }
    return out;
  }
  // What a stroke cannot reach through: tiles are asked as it goes, these are the wall blocks and shut doors.
  struct GrowthBox {
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0, z0 = 0, z1 = 0;
    bool holds(float x, float y, float slack = 0.f) const { return x > x1 - slack && x < x2 + slack && y > y1 - slack && y < y2 + slack; }
  };
  std::vector<GrowthBox> growthBlocks() const {
    std::vector<GrowthBox> out;
    const float floor = layerElevation();
    for (auto i : doc.records("STRUCT", map)) {
      auto f = NativeDocument::fields(doc.lines[i]);
      if (f.size() < 10 || f[8] == "1")
        continue;
      GrowthBox b{number(f[2], 0), number(f[3], 0), number(f[4], 0), number(f[5], 0), number(f[6], 0), number(f[7], 0)};
      const int material = int(number(f[9], 0));
      if (b.z0 <= floor + .3f && b.z1 >= floor + 2.f && material != 17 && material != 52 && material != 53)
        out.push_back(b);
    }
    for (auto i : doc.records("DOOR", map))
      if (auto d = nativeDoor(NativeDocument::fields(doc.lines[i])))
        out.push_back(d->alongY ? GrowthBox{d->line - .1f, d->left, d->line + .1f, d->right} : GrowthBox{d->left, d->line - .1f, d->right, d->line + .1f});
    return out;
  }
  // Whether the brush at (x, y) reaches (px, py) without going through a wall. The wall it is held against, and one it
  // is painting on, do not count.
  bool growthReaches(const std::vector<GrowthBox> &blocks, float x, float y, float px, float py) const {
    const int steps = std::max(1, int(std::hypot(px - x, py - y) / .1f));
    for (int i = 1; i < steps; ++i) {
      const float t = float(i) / float(steps), sx = x + (px - x) * t, sy = y + (py - y) * t;
      if ((int(sx) != int(x) || int(sy) != int(y)) && doc.tile(map, layer, std::clamp(int(sx), 0, 23), std::clamp(int(sy), 0, 23)) == '#')
        return false;
      for (const auto &b : blocks)
        if (b.holds(sx, sy) && !b.holds(x, y) && !b.holds(px, py, .02f))
          return false;
    }
    return true;
  }
  // The holes in the walls: a breach's or a window wall's, from its sill to its head.
  std::vector<GrowthBox> growthHoles() const {
    std::vector<GrowthBox> out;
    for (const char *kind : {"BREACH", "GLAZING"})
      for (auto i : doc.records(kind, map)) {
        auto f = NativeDocument::fields(doc.lines[i]);
        if (f.size() < 8)
          continue;
        const bool breach = f[0] == "BREACH";
        float sill = breach ? 0.f : .45f, head = breach ? 2.3f : 2.6f;
        for (const auto &v : f) {
          if (v.rfind("sill=", 0) == 0)
            sill = number(v.substr(5), sill);
          if (v.rfind("head=", 0) == 0)
            head = number(v.substr(5), head);
        }
        const float z = number(f[6], 0) + bottomLayerElevation();
        out.push_back({number(f[2], 0), number(f[3], 0), number(f[4], 0), number(f[5], 0), z + sill, z + head});
      }
    return out;
  }
  // Where the ground is good, 0-1, smooth over about `cell` metres. It belongs to the place and not to the stroke, so
  // going over a spot again never fills its gaps in.
  static float growthGround(float x, float y, float cell, unsigned salt) {
    auto at = [&](int i, int j) {
      unsigned h = unsigned(i) * 374761393u + unsigned(j) * 668265263u + salt * 2246822519u;
      h = (h ^ (h >> 13)) * 1274126177u;
      return float((h ^ (h >> 16)) & 0xffffu) / 65535.f;
    };
    const float u = x / cell, v = y / cell, fu = std::floor(u), fv = std::floor(v);
    const float a = (u - fu) * (u - fu) * (3 - 2 * (u - fu)), b = (v - fv) * (v - fv) * (3 - 2 * (v - fv));
    const int i = int(fu), j = int(fv);
    return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b;
  }
  // One piece: a FIXTURE of `slot` scaled by k, its footprint centre at (px, py), its base at absolute z.
  void growthPiece(int slot, float k, float px, float py, float z, float yaw) {
    const auto &size = retro::model::size[size_t(slot)];
    const float w = std::max(.02f, size[0] * k), d = std::max(.005f, size[1] * k), h = std::max(.005f, size[2] * k);
    std::vector<std::string> f{"FIXTURE", std::to_string(map), std::to_string(slot), shortNumber(px), shortNumber(py), shortNumber(z - bottomLayerElevation()),
                               shortNumber(w), shortNumber(d), shortNumber(h), shortNumber(yaw), "0"};
    // The texture pack's moss is a bright block green: tinted down to old, damp moss (a FORMAT|2 tint).
    if (slot == retro::model::growth_moss_floor || slot == retro::model::growth_moss_wall)
      doc.ensureFormat2(), f.push_back("tint=0.4,0.42,0.3");
    if (slot == retro::model::growth_moss_wall)
      f.push_back("p.growth=moss");
    addAuthored(f);
    growthPlaced.push_back({px, py, z + h * .5f});
    ++stroke.planted;
  }
  // What this stroke has already grown (and what was there), to keep pieces apart.
  std::vector<std::array<float, 3>> growthPlaced;
  bool growthCrowded(float x, float y, float z, float apart) const {
    return std::any_of(growthPlaced.begin(), growthPlaced.end(),
                       [&](const auto &p) { return std::hypot(p[0] - x, p[1] - y) < apart && std::abs(p[2] - z) < apart * 1.2f; });
  }
  // Writes or extends a WEAR|map|3 (WearMark::Decay) record scaled by sparsity/density so the engine's
  // wetness/wear bake and scene.frag biome shader blend weathering, dirt, moss and wood rot across existing finishes.
  bool growthMarkLimit = false;
  int growthMarks = 0;
  static constexpr size_t WearLimit = 512; // World.h WearMark::Limit: the engine turns the map away past it
  size_t growthStartMarks = 0;
  // `along`: 'x' or 'y' keeps a wall's mark on the line of its face; 0 is the open floor.
  void growthRecordDecay(float x, float y, float r, float amount, char along = 0) {
    const float w = std::clamp(r * 2.f, .5f, 24.f);
    const auto marks = doc.records("WEAR", map);
    struct Mark {
      std::vector<std::string> f;
      float x1, y1, x2, y2, width, amount, length, d;
    };
    auto read = [&](size_t line) -> std::optional<Mark> {
      if (doc.recordLayer(line).value_or(layer) != layer)
        return std::nullopt;
      Mark m{NativeDocument::fields(doc.lines[line])};
      if (m.f.size() < 9 || m.f[2] != "3")
        return std::nullopt;
      m.x1 = number(m.f[3], 0), m.y1 = number(m.f[4], 0), m.x2 = number(m.f[5], 0), m.y2 = number(m.f[6], 0);
      m.width = number(m.f[7], 1), m.amount = number(m.f[8], 1);
      const float dx = m.x2 - m.x1, dy = m.y2 - m.y1;
      m.length = std::hypot(dx, dy);
      const float t = m.length > 0 ? std::clamp(((x - m.x1) * dx + (y - m.y1) * dy) / (m.length * m.length), 0.f, 1.f) : 0.f;
      m.d = std::hypot(x - (m.x1 + dx * t), y - (m.y1 + dy * t));
      return m;
    };
    // Newest first, because the newest is the one on top (Wetness.cpp: the last pass wins). Already this strong here:
    // nothing to add. Something else on top of it: this dab goes over that.
    for (auto it = marks.rbegin(); it != marks.rend(); ++it) {
      auto m = read(*it);
      if (!m)
        continue;
      const bool same = std::abs(m->amount - amount) <= .01f;
      if (m->length < .001f && std::abs(m->width - w) < .05f && m->d < .08f) {
        if (!same) {
          m->f[8] = shortNumber(amount);
          doc.replace(*it, m->f);
          ++growthMarks;
        }
        return;
      }
      if (same && m->d <= .1f * r && m->width >= w)
        return;
      if (!same && m->d < (m->width + w) * .5f)
        break;
    }
    // A stroke is a line: draw this stroke's own mark out to here while it stays straight. A map has only so many (WearMark::Limit).
    for (size_t n = marks.size(); n-- > growthStartMarks;) {
      auto m = read(marks[n]);
      if (!m || std::abs(m->width - w) >= .05f || std::abs(m->amount - amount) > .02f)
        continue;
      if ((along == 'x' && std::abs(m->y1 - y) > .02f) || (along == 'y' && std::abs(m->x1 - x) > .02f) || (along && std::min(std::abs(m->x2 - m->x1), std::abs(m->y2 - m->y1)) > .02f))
        continue;
      float ex = x, ey = y;
      if (m->length >= .001f) {
        const float ux = (m->x2 - m->x1) / m->length, uy = (m->y2 - m->y1) / m->length;
        const float on = (x - m->x1) * ux + (y - m->y1) * uy, off = std::abs((x - m->x1) * uy - (y - m->y1) * ux);
        if (on <= m->length || on > m->length + r * 1.25f || off > .15f * r)
          continue;
        ex = m->x1 + ux * on, ey = m->y1 + uy * on;
      } else if (m->d > r * 1.25f)
        continue;
      m->f[5] = shortNumber(ex), m->f[6] = shortNumber(ey);
      doc.replace(marks[n], m->f);
      ++growthMarks;
      return;
    }
    if (marks.size() >= WearLimit) {
      growthMarkLimit = true;
      return;
    }
    ++growthMarks;
    addAuthored({"WEAR", std::to_string(map), "3", shortNumber(x), shortNumber(y), shortNumber(x), shortNumber(y),
                 shortNumber(w), shortNumber(amount)});
  }
  void growthDab(float x, float y) {
    if (effectiveFloorView(floorLayer(layer)).locked)
      return;
    const bool first = !stroke.active || stroke.tool != 'G';
    if (first) {
      beginOutdoorStroke(x, y, 'G');
      // A typed seed makes the stroke repeatable: the same seed, the same growth.
      wchar_t typed[32]{};
      if (growthSeedBox && GetWindowTextW(growthSeedBox, typed, 32) > 0) {
        wchar_t *end = nullptr;
        const unsigned long seed = std::wcstoul(typed, &end, 10);
        if (end != typed)
          stroke.seed = unsigned(seed);
      }
      growthPlaced.clear();
      growthMarks = 0;
      growthMarkLimit = false;
      growthStartMarks = doc.records("WEAR", map).size();
      for (auto i : doc.records("FIXTURE", map)) {
        auto f = NativeDocument::fields(doc.lines[i]);
        if (f.size() > 8 && growthModel(int(number(f[2], -1))))
          growthPlaced.push_back({number(f[3], 0), number(f[4], 0), number(f[5], 0) + bottomLayerElevation() + number(f[8], 0) * .5f});
      }
    }
    const float r = growthRadius();
    if (!first && std::hypot(x - stroke.lastX, y - stroke.lastY) < std::max(.4f, r * .5f))
      return;
    stroke.lastX = x, stroke.lastY = y;
    const bool erase = listIndex(growthModeList) == 1 || (!backgroundTest && (handKey(VK_MENU) & 0x8000));
    if (erase) {
      const float floor = layerElevation(), top = creationCeiling();
      std::vector<size_t> victims;
      for (auto i : doc.records("FIXTURE", map)) {
        auto f = NativeDocument::fields(doc.lines[i]);
        if (f.size() < 9 || !growthModel(int(number(f[2], -1))))
          continue;
        if (doc.recordLayer(i).value_or(layer) != layer)
          continue;
        const float base = number(f[5], 0) + bottomLayerElevation();
        if (std::hypot(number(f[3], 0) - x, number(f[4], 0) - y) <= r && base >= floor - .3f && base <= top + .1f)
          victims.push_back(i);
      }
      for (auto i : doc.records("WEAR", map)) {
        if (doc.recordLayer(i).value_or(layer) != layer)
          continue;
        auto f = NativeDocument::fields(doc.lines[i]);
        if (f.size() < 8 || f[2] != "3")
          continue;
        const float x1 = number(f[3], 0), y1 = number(f[4], 0), x2 = number(f[5], 0), y2 = number(f[6], 0);
        const float dx = x2 - x1, dy = y2 - y1, l2 = dx * dx + dy * dy;
        const float t = l2 > 0 ? std::clamp(((x - x1) * dx + (y - y1) * dy) / l2, 0.f, 1.f) : 0.f;
        if (std::hypot(x - (x1 + dx * t), y - (y1 + dy * t)) <= r)
          victims.push_back(i);
      }
      std::sort(victims.begin(), victims.end());
      for (auto it = victims.rbegin(); it != victims.rend(); ++it)
        eraseNativeObject(doc, *it);
      stroke.erased += int(victims.size());
      std::erase_if(growthPlaced, [&](const auto &p) { return std::hypot(p[0] - x, p[1] - y) <= r; });
    } else
      growthGrow(x, y, r);
    ++changeCount;
    if (!quiet())
      sfx::play(erase ? sfx::BreakStone : sfx::PlaceStone, .3f, .2f);
    if (liveTurn(150)) {
      publish();
      lastDragPublish = GetTickCount64();
    }
    InvalidateRect(plan, nullptr, FALSE);
  }
  void growthGrow(float x, float y, float r) {
    using namespace retro::model;
    std::mt19937 random(stroke.seed + unsigned(stroke.planted * 7919 + int(x * 131) + int(y * 977)));
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    static constexpr float densities[] = {1.6f, 1.f, .65f}, decayAmounts[] = {.32f, .62f, .92f}, scales[][2] = {{.55f, .8f}, {.8f, 1.1f}, {1.1f, 1.45f}};
    const int densityIdx = std::clamp(listIndex(growthDensityList, 1), 0, 2);
    const float density = densities[densityIdx];
    const auto scale = scales[std::clamp(listIndex(growthScaleList, 1), 0, 2)];
    auto k = [&] { return scale[0] + (scale[1] - scale[0]) * unit(random); };
    auto pick = [&](std::initializer_list<int> from) { return *(from.begin() + std::min(int(from.size()) - 1, int(unit(random) * float(from.size())))); };
    const int kind = growthKind();
    const bool mix = kind == GrowMix;
    const float floor = layerElevation(), ceiling = creationCeiling();
    const auto faces = kind == GrowGrass || kind == GrowFloorMoss ? std::vector<GrowthFace>{} : growthFaces(x, y, r);
    const bool focus = faces.size() == 1 && faces.front().header;
    const float fill = std::min(1.f, 1.f / density);
    const auto blocks = growthBlocks(), holes = growthHoles();
    auto reaches = [&](float px, float py) { return growthReaches(blocks, x, y, px, py); };
    // ---- On the walls: ivy patches and vine sheets that hug the face, moss low down where it is damp ----
    auto onWalls = [&](bool ivy, float spacing) {
      for (const auto &face : faces) {
        // The stretch of this face inside the brush.
        const float off = face.alongX ? face.at - y : face.at - x;
        const float half = face.header && focus ? r : std::sqrt(std::max(0.f, r * r - off * off)), centre = face.alongX ? x : y;
        const float lo = std::max(face.a0, centre - half), hi = std::min(face.a1, centre + half);
        if (hi - lo < .15f)
          continue;
        const float area = (hi - lo) * std::min(face.z1 - face.z0, 2.8f);
        // A header is a strip: count along it, or two metres of it get one sprig.
        const int wanted = face.header ? std::clamp(int((hi - lo) / (.62f * density) + unit(random)), 1, 8)
                                       : std::clamp(int(area * (ivy ? .48f : .55f) / (spacing * spacing) + unit(random)), 1, 18);
        for (int n = 0, tries = 0; n < wanted && tries < wanted * 4; ++tries) {
          // A tall wall takes the PSX pack's Virginia creeper too, climbing from the floor.
          const bool tall = !face.header && face.z1 - face.z0 >= 4.2f;
          const int slot = !ivy ? growth_moss_wall : tall && unit(random) < .25f ? creeper : pick({ivy_wall_a, ivy_wall_b, ivy_wall_a, growth_vine_sheet});
          const auto &size = retro::model::size[size_t(slot)];
          // Never wider or taller than the face it is on (so doorway headers take ivy too).
          const float maxW = (hi - lo) * .95f / std::max(.05f, size[0]);
          const float maxH = (face.z1 - face.z0) * (face.header ? .94f : .68f) / std::max(.05f, size[2]);
          const float s = std::min({k() * (.65f + .35f * fill), maxW, maxH}), w = size[0] * s, h = size[2] * s;
          if (w < .06f || h < .06f)
            continue;
          const float along = lo + w * .5f + (hi - lo - w) * unit(random);
          // Ivy anywhere up the wall (most from the foot and from the top); moss low, where the damp is.
          const float u = unit(random), room = face.z1 - face.z0 - h;
          const float z = face.header ? face.z1 - h - room * .15f : slot == creeper ? face.z0 : face.z0 + (ivy ? (u < .5f ? room * u * u * 2.f : room * (1.f - (1.f - u) * (1.f - u) * 2.f)) : std::min(room, 1.4f) * u * u);
          const float out = size[1] * s * .5f + .01f;
          const float px = face.alongX ? along : face.at + face.nx * out, py = face.alongX ? face.at + face.ny * out : along;
          if (growthCrowded(px, py, z + h * .5f, face.header ? w * .55f : std::max(.35f, std::max(w * .52f, h * .6f) * density)))
            continue;
          if (!face.header && !reaches(px + face.nx * .1f, py + face.ny * .1f))
            continue;
          // No leaves on thin air: a quarter of the piece may lap over the edge of a hole in the wall.
          if (std::any_of(holes.begin(), holes.end(), [&](const GrowthBox &b) {
                const float wide = std::min(along + w * .5f, face.alongX ? b.x2 : b.y2) - std::max(along - w * .5f, face.alongX ? b.x1 : b.y1);
                const float high = std::min(z + h, b.z1) - std::max(z, b.z0);
                return b.holds(px, py, w * .5f + .1f) && wide > 0 && high > 0 && wide * high > .25f * w * h;
              }))
            continue;
          growthPiece(slot, s, px, py, z, std::atan2(face.nx, face.ny));
          ++n;
        }
      }
    };
    // ---- Hanging: creepers from the ceiling, and over the edges of ledges ----
    // A drape of ivy down a face from its lip: mostly curtains of strands of uneven length, now and then a
    // single strand; its length 0.5 m up to 3 m (never to the floor), turned out from the face.
    auto drape = [&](float px0, float py0, float nx, float ny, float lip, float room, float width = 10.f) {
      const int slot = unit(random) < .25f ? growth_ivy_single : growth_ivy_curtain;
      const auto &size = retro::model::size[size_t(slot)];
      const float length = std::min(room, .5f + 2.5f * unit(random) * unit(random) + .5f * (k() - .8f));
      const float s = std::min({std::clamp(length / size[2], .24f, 1.45f), room / size[2], width / size[0]}), h = size[2] * s, out = size[1] * s * .5f + .015f;
      if (s < .065f)
        return false;
      if (h > room + .01f)
        return false;
      const float px = px0 + nx * out, py = py0 + ny * out;
      if (growthCrowded(px, py, lip - h * .5f, slot == growth_ivy_single ? .25f : .6f))
        return false;
      growthPiece(slot, s, px, py, lip + .02f - h, std::atan2(nx, ny));
      return true;
    };
    // ---- Hanging: from the ceiling's edge down the walls, and over the open edges of ledges; never from mid-air ----
    auto creepers = [&](float spacing) {
      const bool roofed = ceiling - floor <= 8.f && !onTerrain();
      // Where the ceiling meets a wall in reach: curtains down the wall's face from the top.
      if (roofed) for (const auto &face : faces) {
        if (face.header) {
          const float mid = (face.a0 + face.a1) * .5f;
          drape(face.alongX ? mid : face.at, face.alongX ? face.at : mid, face.nx, face.ny,
                face.z1 - .02f, face.z1 - face.z0 - .03f, (face.a1 - face.a0) * .94f);
          continue;
        }
        if (face.z1 < ceiling - .05f)
          continue; // a wall short of the ceiling is a ledge (below)
        for (float t = face.a0 + .3f + spacing * .5f * unit(random); t < face.a1 - .3f; t += spacing * (.6f + .7f * unit(random))) {
          const float px0 = face.alongX ? t : face.at, py0 = face.alongX ? face.at : t;
          if (std::hypot(px0 - x, py0 - y) <= r && reaches(px0 + face.nx * .1f, py0 + face.ny * .1f))
            drape(px0, py0, face.nx, face.ny, ceiling, std::min(3.f, ceiling - floor - 1.f), 2.f * std::min(t - face.a0, face.a1 - t));
        }
      }
      if (focus)
        return;
      // Over every open edge of a ledge in reach, the tops at its lip.
      for (const auto &l : growthLedges(x, y, r))
        for (int side = 0; side < 4; ++side) {
          const bool alongX = side < 2;
          const float nx = side == 2 ? -1.f : side == 3 ? 1.f : 0.f, ny = side == 0 ? -1.f : side == 1 ? 1.f : 0.f;
          const float a0 = alongX ? l.x1 : l.y1, a1 = alongX ? l.x2 : l.y2, at = side == 0 ? l.y1 : side == 1 ? l.y2 : side == 2 ? l.x1 : l.x2;
          const float probeX = alongX ? (a0 + a1) * .5f : at + nx * .3f, probeY = alongX ? at + ny * .3f : (a0 + a1) * .5f;
          if (natureBlocked(probeX, probeY, 0.f))
            continue; // that side is against a wall
          for (float t = a0 + .2f + spacing * .4f * unit(random); t < a1 - .2f; t += spacing * (.5f + .6f * unit(random))) {
            const float px0 = alongX ? t : at, py0 = alongX ? at : t;
            if (std::hypot(px0 - x, py0 - y) <= r && reaches(px0 + nx * .1f, py0 + ny * .1f))
              drape(px0, py0, nx, ny, l.top, std::min(3.f, l.top - floor - .3f));
          }
        }
    };
    // ---- Underfoot: grass tufts and moss through the floor, and on the tops of ledges ----
    auto underfoot = [&](bool grass, float spacing) {
      const auto ledges = growthLedges(x, y, r);
      if (!grass && ledges.empty())
        return; // Ground moss is a soft layer on the finish. Only raised planters need a mesh.
      const int wanted = std::clamp(int(3.14159f * r * r / (spacing * spacing) + unit(random)), 1, 90);
      // Low growth comes in patches. How much of the ground stays bare goes with the density; a small brush is
      // aimed, so it grows where it is told to.
      const float aimed = std::clamp((r - .5f) / 1.5f, 0.f, 1.f), bare = (densityIdx == 0 ? .60f : densityIdx == 1 ? .50f : .42f) * aimed;
      std::vector<GrowthBox> doorways;
      for (auto i : doc.records("DOOR", map))
        if (auto d = nativeDoor(NativeDocument::fields(doc.lines[i])))
          doorways.push_back(d->alongY ? GrowthBox{d->line, d->left, d->line, d->right} : GrowthBox{d->left, d->line, d->right, d->line});
      auto ground = [&](float px, float py) {
        float g = .7f * growthGround(px, py, 1.7f, 1) + .3f * growthGround(px, py, .6f, 2);
        if (natureBlocked(px, py, .5f))
          g += .16f; // The foot of a wall: damp, and nobody walks there.
        for (const auto &d : doorways) // Everybody walks here.
          g -= .45f * aimed * std::max(0.f, 1.f - std::hypot(px - std::clamp(px, d.x1, d.x2), py - std::clamp(py, d.y1, d.y2)) / 1.3f);
        return g;
      };
      // Bracken keeps to stands of its own.
      auto stand = [&](float px, float py) { return std::clamp((growthGround(px, py, 2.3f, 3) - .44f) / .14f, 0.f, 1.f); };
      if (grass)
        for (int tries = std::max(2, wanted); tries > 0; --tries) {
          const float a = unit(random) * 6.2831853f, d = r * std::sqrt(unit(random)), px = x + std::cos(a) * d, py = y + std::sin(a) * d;
          const float s = stand(px, py), g = ground(px, py);
          // A fern is wide. One beside a door is a fern in the doorway.
          if (std::any_of(doorways.begin(), doorways.end(), [&](const GrowthBox &b) { return std::hypot(px - std::clamp(px, b.x1, b.x2), py - std::clamp(py, b.y1, b.y2)) < 1.3f; }))
            continue;
          if (unit(random) > s || g < bare || natureBlocked(px, py, .4f) || growthCrowded(px, py, floor + .1f, spacing * 1.25f) || !reaches(px, py))
            continue;
          // Smaller at the edge of the stand, and toward the rim of the brush.
          const float in = std::min(1.f, 1.8f * (1.f - d / r));
          growthPiece(bracken, k() * (.55f + .3f * s + .3f * in), px, py, floor, unit(random) * 6.2831853f);
        }
      for (int n = 0, tries = 0; n < wanted && tries < wanted * 3; ++tries) {
        const float a = unit(random) * 6.2831853f, d = r * std::sqrt(unit(random)), in = std::min(1.f, 1.8f * (1.f - d / r)), px = x + std::cos(a) * d, py = y + std::sin(a) * d;
        float z = floor;
        bool onLedge = false;
        for (const auto &l : ledges)
          if (px > l.x1 + .08f && px < l.x2 - .08f && py > l.y1 + .08f && py < l.y2 - .08f && l.top > z)
            z = l.top, onLedge = true;
        if (!onLedge && (!grass || natureBlocked(px, py, .12f)))
          continue;
        // Thins out and gets shorter toward the rim of the brush, so a bed of it has no edge.
        if (unit(random) > .1f + in || !reaches(px, py))
          continue;
        // A planter is good ground all over. Elsewhere: short grass at the edge of a patch, the tall kinds well inside it.
        // Not grass_l at the edge: it is solid at the foot, and a small one is a green cannonball.
        const float rich = grass && !onLedge ? (ground(px, py) - bare) / .22f : 1.f;
        if (rich < unit(random) * .5f || (grass && !onLedge && unit(random) < .85f * stand(px, py)))
          continue;
        const int slot = !grass ? growth_moss_floor : rich < .55f ? pick({grass_a, grass_c, grass_c}) : pick({grass_a, grass_a, grass_c, grass_l, grass_l, tall_grass_m, tall_grass_m, grass_b});
        if (growthCrowded(px, py, z + .1f, spacing * .7f))
          continue;
        // Indoor tufts stand a little smaller than the field grass they are.
        growthPiece(slot, k() * (grass ? .85f : 1.f) * (.6f + .4f * in) * (.65f + .35f * std::clamp(rich, 0.f, 1.f)), px, py, z, unit(random) * 6.2831853f);
        ++n;
      }
    };
    switch (mix ? -1 : kind) {
    case GrowIvy: onWalls(true, 1.3f * density); break;
    case GrowWallMoss: onWalls(false, .75f * density); break;
    case GrowCreepers: creepers(.8f * density); break;
    case GrowGrass: underfoot(true, .42f * density); break;
    case GrowFloorMoss: underfoot(false, .7f * density); break;
    default:
      onWalls(true, 1.6f * density), onWalls(false, 1.1f * density), creepers(1.4f * density);
      underfoot(true, .55f * density), underfoot(false, 1.2f * density);
    }
    // Paint even when no new model fits. A repeated dab can then adjust
    // the decay on already crowded tiles. An empty wall click does nothing.
    if (kind == GrowIvy || kind == GrowWallMoss || kind == GrowCreepers) {
      for (const auto &face : faces) {
        const float a = std::clamp(face.alongX ? x : y, face.a0, face.a1);
        const float radius = face.header ? std::min(r, (face.a1 - face.a0) * .7f) : r;
        if (!face.header && !reaches((face.alongX ? a : face.at) + face.nx * .1f, (face.alongX ? face.at : a) + face.ny * .1f))
          continue;
        // A hand's width off the face, so even a thin wall has the mark on one side of it and not in it.
        growthRecordDecay(face.alongX ? a : face.at + face.nx * .15f, face.alongX ? face.at + face.ny * .15f : a, radius, decayAmounts[densityIdx], face.alongX ? 'x' : 'y');
      }
    } else
      growthRecordDecay(x, y, r, decayAmounts[densityIdx]);
  }
  void growthControlChanged(int id, int notification) {
    if (notification != CBN_SELCHANGE)
      return;
    if (id == GrowthKindList) {
      const wchar_t *how[] = {L"Ivy hugs the wall. Aim at a doorway to cover just the header.",
                              L"Wall moss: low on the wall, where the damp is.",
                              L"Creepers: curtains of ivy down the walls from the ceiling, and over the edges of ledges. They sway, and part as you walk through.",
                              L"Grass in patches with stands of bracken, and on the tops of ledges. A small brush fills in a gap.",
                              L"Floor moss weathers the existing finish. Density sets its strength.",
                              L"Overgrown: all of it at once, ivy and moss on the walls, creepers, grass and moss."};
      message(lineFor(how, growthKind()));
    } else if (id == GrowthModeList)
      message(listIndex(growthModeList) == 1 ? L"Erase: brush over growth to clear it (Alt does it too)." : L"Grow: brush where it should grow.");
    relayout();
  }
  template <class Row> void growthRows(Row &&row) {
    row(growthKindList, L"Grow");
    row(growthModeList, L"Brush");
    row(growthSizeList, L"Brush size");
    row(growthDensityList, L"Density");
    row(growthScaleList, L"Size");
    row(growthSeedBox, L"Seed", 26);
  }
  std::vector<HWND> growthControls() const { return {growthKindList, growthModeList, growthSizeList, growthDensityList, growthScaleList, growthSeedBox}; }
  template <class Choices> void makeGrowthControls(Choices &&choices) {
    growthKindList = choices(GrowthKindList, {L"Ivy on walls", L"Moss on walls", L"Hanging creepers", L"Grass and bracken", L"Moss on the floor", L"Overgrown (all of it)"}, 0);
    growthModeList = choices(GrowthModeList, {L"Grow", L"Erase"}, 0);
    growthSizeList = choices(GrowthSizeList, {L"0.5 m", L"1 m", L"2 m", L"3 m", L"5 m"}, 2);
    growthDensityList = choices(GrowthDensityList, {L"Sparse", L"Normal", L"Dense"}, 1);
    growthScaleList = choices(GrowthScaleList, {L"Small", L"Medium", L"Large"}, 1);
    growthSeedBox = controlWindow(L"EDIT", L"", ES_AUTOHSCROLL | ES_NUMBER | WS_BORDER | WS_TABSTOP, GrowthSeedBox);
    SendMessageW(growthSeedBox, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"random (type a number to repeat)"));
  }
