// Local attachment repairs on the existing Mythical Coast scenery. The
// drivable deck stays the same, including its collision edge.
using SceneryEdge = std::array<Point, 2>;

static Point sceneryPoint(const RageRuntimeVertex &v) {
  return {v.position[0], v.position[1], v.position[2]};
}

static SceneryEdge sceneryEdge(const RageRuntimeVertex &a,
                               const RageRuntimeVertex &b) {
  SceneryEdge edge = {sceneryPoint(a), sceneryPoint(b)};
  if (edge[1] < edge[0])
    std::swap(edge[0], edge[1]);
  return edge;
}

static void updateSceneryCenter(WorldTriangle &t) {
  for (unsigned i = 0; i < 3; i++)
    t.center[i] =
        (t.v[0].position[i] + t.v[1].position[i] + t.v[2].position[i]) / 3.0f;
}

static bool sceneryHasArea(const WorldTriangle &t) {
  Point n{};
  for (int k = 0; k < 3; ++k) {
    int j = (k + 1) % 3, h = (k + 2) % 3;
    n[k] = (t.v[1].position[j] - t.v[0].position[j]) *
               (t.v[2].position[h] - t.v[0].position[h]) -
           (t.v[1].position[h] - t.v[0].position[h]) *
               (t.v[2].position[j] - t.v[0].position[j]);
  }
  return std::hypot(n[0], n[1], n[2]) >= .01f;
}

static bool coastVergePoint(Point p) {
  return p[0] >= 42100 && p[0] <= 45200 && p[1] >= -4900 && p[1] <= -3930 &&
         p[2] >= -32900 && p[2] <= -29900;
}

static void repairCoastScenery(const std::vector<WorldTriangle> &road,
                               std::vector<WorldTriangle> &scene) {
  struct RoadEdge {
    Point inside;
    unsigned uses = 0;
  };
  std::map<SceneryEdge, RoadEdge> edgeUses;
  for (const auto &t : road) {
    for (unsigned i = 0; i < 3; i++) {
      auto edge = sceneryEdge(t.v[i], t.v[(i + 1) % 3]);
      if (coastVergePoint(edge[0]) || coastVergePoint(edge[1])) {
        auto &rim = edgeUses[edge];
        rim.inside = sceneryPoint(t.v[(i + 2) % 3]);
        ++rim.uses;
      }
    }
  }
  std::map<SceneryEdge, unsigned> verge;
  size_t signs = 0;
  for (auto &t : scene) {
    const unsigned material =
        t.v[0].material & RAGE_RUNTIME_MATERIAL_INDEX_MASK;
    const float x = t.center[0], y = t.center[1], z = t.center[2];
    // The end-of-city chevron sheets share the concrete wall plane.
    // Stand the entire strip 16 cm out from the wall into the shoulder.
    if (material == 6 && x > 52800 && x < 55650 && y > -6050 && y < -5800 &&
        z > -11660 && z < -10490) {
      for (auto &v : t.v)
        v.position[2] -= 5.0f;
      updateSceneryCenter(t);
      signs++;
    }
    if (material != 32)
      continue;
    for (unsigned i = 0; i < 3; i++) {
      const auto &a = t.v[i], &b = t.v[(i + 1) % 3];
      auto edge = sceneryEdge(a, b);
      if (coastVergePoint(edge[0]) || coastVergePoint(edge[1]))
        ++verge[edge];
    }
  }
  auto project = [&](Point p, Point &out) {
    float best = 44 * 44;
    bool found = false;
    for (const auto &[edge, rim] : edgeUses) {
      if (rim.uses != 1)
        continue;
      const auto &[a, b] = edge;
      const float dx = b[0] - a[0], dz = b[2] - a[2];
      const float length = dx * dx + dz * dz;
      if (length <= .01f)
        continue;
      const float t = std::clamp(
          ((p[0] - a[0]) * dx + (p[2] - a[2]) * dz) / length, 0.0f, 1.0f);
      Point q = {a[0] + dx * t, a[1] + (b[1] - a[1]) * t, a[2] + dz * t};
      const float gapX = q[0] - p[0], gapZ = q[2] - p[2];
      const float d = gapX * gapX + gapZ * gapZ;
      if (d >= best || std::abs(q[1] - p[1]) > 70)
        continue;
      best = d;
      // Continue under the rim so a verge edge spanning two road
      // subdivisions does not open another crack at a grazing angle.
      const float side = dx * (rim.inside[2] - a[2]) -
                         dz * (rim.inside[0] - a[0]);
      const float inset = std::copysign(2.0f / std::sqrt(length), side);
      q[0] -= dz * inset;
      q[1] -= 0.5f;
      q[2] += dx * inset;
      out = q;
      found = true;
    }
    return found;
  };
  std::map<Point, Point> fitted;
  for (const auto &[edge, uses] : verge) {
    if (uses != 1)
      continue;
    Point a{}, b{};
    if (!project(edge[0], a) || !project(edge[1], b))
      continue;
    fitted.emplace(edge[0], a);
    fitted.emplace(edge[1], b);
  }
  // Move the original grass surface with its UVs. Adding a vertical strip
  // between the old edge and the road made the crack read as a black ledge.
  for (auto &t : scene) {
    if ((t.v[0].material & RAGE_RUNTIME_MATERIAL_INDEX_MASK) != 32)
      continue;
    bool moved = false;
    for (auto &v : t.v) {
      const auto fit = fitted.find(sceneryPoint(v));
      if (fit == fitted.end())
        continue;
      std::copy(fit->second.begin(), fit->second.end(), v.position);
      moved = true;
    }
    if (!moved)
      continue;
    updateSceneryCenter(t);
    Point normal{};
    for (int i = 0; i < 3; ++i) {
      const int a = (i + 1) % 3, b = (i + 2) % 3;
      const auto *p = t.v[0].position, *q = t.v[1].position, *r = t.v[2].position;
      normal[i] = (q[a] - p[a]) * (r[b] - p[b]) -
                  (q[b] - p[b]) * (r[a] - p[a]);
    }
    const float length = std::hypot(normal[0], normal[1], normal[2]);
    if (length > 0)
      for (auto &v : t.v)
        for (int i = 0; i < 3; ++i)
          v.normal[i] = normal[i] / length;
  }
  std::cout << "Mythical Coast scenery: " << signs << " chevron triangles, "
            << fitted.size() << " fitted verge vertices\n";
}

// Split interior spans before fitting elevation so a crest can curve between
// the existing survey vertices. Shared edges use identical XYZ midpoints;
// UVs and colours are interpolated separately on each material island.
static void refineRoadDeck(std::vector<WorldTriangle> &road) {
  std::map<SceneryEdge, unsigned> uses;
  for (const auto &t : road) {
    auto a = sceneryPoint(t.v[0]), b = sceneryPoint(t.v[1]),
         c = sceneryPoint(t.v[2]);
    float longest = std::max({positionDistance(a, b), positionDistance(b, c),
                              positionDistance(c, a)});
    float twiceArea =
        std::abs((b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]));
    // Avoid bisecting wafer-thin texture fragments or their neighbours.
    if (twiceArea < 0.03f * longest * longest)
      continue;
    for (int i = 0; i < 3; ++i)
      ++uses[sceneryEdge(t.v[i], t.v[(i + 1) % 3])];
  }
  std::vector<WorldTriangle> pending;
  pending.swap(road);
  while (!pending.empty()) {
    WorldTriangle t = pending.back();
    pending.pop_back();
    int split = -1;
    float longest = 3.f * unitsPerMetre;
    for (int i = 0; i < 3; ++i) {
      auto edge = sceneryEdge(t.v[i], t.v[(i + 1) % 3]);
      float length = positionDistance(edge[0], edge[1]);
      if (length <= longest ||
          std::abs(edge[0][1] - edge[1][1]) < 0.003f * length)
        continue;
      auto original = uses.find(edge);
      if (original == uses.end() || original->second != 2)
        continue;
      longest = length;
      split = i;
    }
    if (split < 0) {
      updateSceneryCenter(t);
      road.push_back(t);
      continue;
    }
    const int end = (split + 1) % 3;
    const auto &a = t.v[split], &b = t.v[end];
    auto mid = a;
    for (int k = 0; k < 3; ++k)
      mid.position[k] = (a.position[k] + b.position[k]) * 0.5f;
    for (int k = 0; k < 2; ++k)
      mid.uv[k] = (a.uv[k] + b.uv[k]) * 0.5f;
    for (int k = 0; k < 4; ++k)
      mid.color[k] = (unsigned(a.color[k]) + b.color[k] + 1) / 2;
    WorldTriangle other = t;
    t.v[end] = mid;
    other.v[split] = mid;
    pending.push_back(t);
    pending.push_back(other);
  }
}

// Verge, cliff and wall panels can meet at one corner and diverge at the
// other. Pair oppositely wound boundaries on the same material and side.
static void stitchCoastPanels(std::vector<WorldTriangle> &faces, size_t first,
                              int bank) {
  const unsigned shift = bank >= 104 ? 1 : 0;
  const unsigned toe = bank == 128 ? 309 : 310 + shift;
  const std::set<unsigned> terrain{
      13, 32, 5, 37 + shift, 44 + shift, 64 + shift, 67 + shift, toe, toe + 1};
  struct Border {
    size_t face;
    int side;
    unsigned uses;
  };
  std::map<SceneryEdge, Border> edges;
  for (size_t i = first; i < faces.size(); ++i) {
    if (!terrain.count(faces[i].v[0].material &
                       RAGE_RUNTIME_MATERIAL_INDEX_MASK) &&
        std::abs(faces[i].v[0].normal[1]) >= .45f)
      continue;
    for (int k = 0; k < 3; ++k) {
      auto key = sceneryEdge(faces[i].v[k], faces[i].v[(k + 1) % 3]);
      ++edges.try_emplace(key, Border{i, k, 0}).first->second.uses;
    }
  }
  auto distance = [](Point a, Point b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
  };
  std::multimap<float, const Border *> endpoints;
  for (const auto &[line, e] : edges)
    if (e.uses == 1 && distance(line[0], line[1]) > 4)
      for (const auto &p : line)
        endpoints.emplace(p[0], &e);
  std::set<const Border *> joined;
  for (const auto &[line, e] : edges) {
    if (e.uses != 1 || joined.count(&e))
      continue;
    const WorldTriangle donor = faces[e.face];
    auto va = donor.v[e.side], vb = donor.v[(e.side + 1) % 3];
    Point a = sceneryPoint(va), b = sceneryPoint(vb);
    float limit = std::min(40.f, .5f * distance(a, b));
    const Border *best = nullptr;
    float score = limit * 2;
    for (Point end : line)
      for (auto it = endpoints.lower_bound(end[0] - 1);
           it != endpoints.end() && it->first <= end[0] + 1; ++it) {
        const Border *other = it->second;
        if (other->face == e.face || joined.count(other))
          continue;
        const auto &t = faces[other->face];
        if (t.v[0].material != va.material)
          continue;
        const float *n = t.v[0].normal;
        if (n[0] * va.normal[0] + n[1] * va.normal[1] + n[2] * va.normal[2] <
            .45f)
          continue;
        float da = distance(a, sceneryPoint(t.v[(other->side + 1) % 3]));
        float db = distance(b, sceneryPoint(t.v[other->side]));
        if (std::min(da, db) > 1 || std::max(da, db) > limit ||
            da + db >= score)
          continue;
        best = other;
        score = da + db;
      }
    if (!best)
      continue;
    joined.insert(&e);
    joined.insert(best);
    const auto &other = faces[best->face];
    auto farA = va, farB = vb;
    std::copy_n(other.v[(best->side + 1) % 3].position, 3, farA.position);
    std::copy_n(other.v[best->side].position, 3, farB.position);
    for (WorldTriangle t :
         {WorldTriangle{{vb, va, farA}}, WorldTriangle{{vb, farA, farB}}}) {
      if (!sceneryHasArea(t))
        continue;
      updateSceneryCenter(t);
      faces.push_back(t);
    }
  }
}
