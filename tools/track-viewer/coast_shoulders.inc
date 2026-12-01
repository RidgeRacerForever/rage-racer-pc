// Close short gaps between the two independently triangulated boundaries.
// Work on the final graded positions. The road and its collision indices
// stay intact. Only the scenery draw groups gain faces.
static void joinCoastShoulders(std::vector<WorldTriangle> &faces,
                               size_t roadCount,
                               std::vector<WorldTriangle> &foundations,
                               unsigned sidewalkMaterial) {
  struct Border {
    size_t face;
    int side;
    unsigned uses;
  };
  std::map<SceneryEdge, Border> deck, scenery;
  for (size_t f = 0; f < faces.size(); ++f) {
    auto &edges = f < roadCount ? deck : scenery;
    for (int side = 0; side < 3; ++side) {
      auto key = sceneryEdge(faces[f].v[side], faces[f].v[(side + 1) % 3]);
      auto [it, added] = edges.try_emplace(key, Border{f, side, 0});
      ++it->second.uses;
    }
  }
  using Cell = std::pair<int, int>;
  std::map<Cell, std::vector<Border>> grid;
  auto cells = [](const SceneryEdge &edge, float pad, auto visit) {
    for (int x =
             int(std::floor((std::min(edge[0][0], edge[1][0]) - pad) / 256));
         x <= int(std::floor((std::max(edge[0][0], edge[1][0]) + pad) / 256));
         ++x)
      for (int z =
               int(std::floor((std::min(edge[0][2], edge[1][2]) - pad) / 256));
           z <= int(std::floor((std::max(edge[0][2], edge[1][2]) + pad) / 256));
           ++z)
        visit(Cell{x, z});
  };
  // Bring adjoining ground up to the final road edge. A long shoulder face
  // often spans several graded pavement triangles. Matching just its ends
  // leaves an opening in the middle on a crest.
  std::map<Cell, std::vector<SceneryEdge>> rims;
  for (const auto &entry : deck)
    if (entry.second.uses == 1)
      cells(entry.first, 24, [&](Cell c) { rims[c].push_back(entry.first); });
  std::map<Point, Point> weld;
  std::map<SceneryEdge, std::vector<std::pair<float, Point>>> splits;
  auto projectXZ = [](Point p, Point a, Point b) {
    const float dx = b[0] - a[0], dz = b[2] - a[2];
    return ((p[0] - a[0]) * dx + (p[2] - a[2]) * dz) /
           std::max(.0001f, dx * dx + dz * dz);
  };
  auto between = [](Point a, Point b, float t) {
    Point q;
    for (int k = 0; k < 3; k++)
      q[k] = a[k] + t * (b[k] - a[k]);
    return q;
  };
  for (const auto &entry : scenery) {
    const Border &s = entry.second;
    if (s.uses != 1)
      continue;
    const auto &face = faces[s.face];
    // The raised sidewalk already has a vertical curb down to the road.
    // Welding its tread to asphalt pulls individual corners down by a riser.
    if ((face.v[0].material & RAGE_RUNTIME_MATERIAL_INDEX_MASK) == sidewalkMaterial)
      continue;
    const bool upright = std::abs(face.v[0].normal[1]) < .6f;
    const auto &line = entry.first;
    const Point p = line[0], q = line[1];
    float length = positionDistance(p, q);
    if (length < 1)
      continue;
    // A retaining wall has no outward-facing ground triangle at its foot.
    // Match only its long lower edge, never a panel diagonal or railing top.
    if (upright) {
      const Point third = sceneryPoint(face.v[(s.side + 2) % 3]);
      const float t = projectXZ(third, p, q);
      if (length < 48.f || third[1] - between(p, q, t)[1] < 32.f ||
          std::min(positionDistance(third, p), positionDistance(third, q)) >
              .45f * length)
        continue;
    }
    float nearest[2] = {1e6f, 1e6f};
    Point ends[2]{};
    std::set<SceneryEdge> candidates;
    cells(line, 0, [&](Cell cell) {
      auto it = rims.find(cell);
      if (it != rims.end())
        candidates.insert(it->second.begin(), it->second.end());
    });
    std::vector<std::pair<float, Point>> cuts;
    for (const auto &rim : candidates) {
      Point a = rim[0], b = rim[1];
      float u = projectXZ(a, p, q), v = projectXZ(b, p, q);
      if (std::max(u, v) < -.01f || std::min(u, v) > 1.01f ||
          std::abs(v - u) * length < .985f * positionDistance(a, b))
        continue;
      Point roadInside =
          sceneryPoint(faces[deck.at(rim).face].v[(deck.at(rim).side + 2) % 3]);
      Point vergeInside = sceneryPoint(face.v[(s.side + 2) % 3]);
      if (!upright &&
          side(horizontal(a), horizontal(b), horizontal(roadInside)) *
                  side(horizontal(p), horizontal(q), horizontal(vergeInside)) *
                  (v - u) >=
              0)
        continue;
      for (int k = 0; k < 2; k++) {
        Point end = line[k];
        float t = std::clamp(projectXZ(end, a, b), 0.f, 1.f);
        Point hit = between(a, b, t);
        float d = positionDistance(hit, end), dy = std::abs(hit[1] - end[1]);
        if (d <= 18 && dy <= 48 && d + .05f * dy < nearest[k]) {
          ends[k] = hit;
          nearest[k] = d + .05f * dy;
        }
      }
      for (Point hit : rim) {
        float t = projectXZ(hit, p, q);
        if (t * length <= .1f || (1 - t) * length <= .1f)
          continue;
        Point at = between(p, q, t);
        if (positionDistance(at, hit) <= 18 && std::abs(at[1] - hit[1]) <= 48)
          cuts.emplace_back(t, hit);
      }
    }
    if (nearest[0] == 1e6f || nearest[1] == 1e6f ||
        positionDistance(ends[0], ends[1]) < .75f * length)
      continue;
    if (upright) {
      // Keep the original wall corners: moving a foot sideways opens a
      // vertical crack against the next panel. Follow each bend in the rim
      // with a short continuation of the wall below the pavement instead.
      cuts.emplace_back(0.f, ends[0]);
      cuts.emplace_back(1.f, ends[1]);
      std::sort(cuts.begin(), cuts.end());
      // Straight rim segments need only their ends; keep intermediate
      // samples where the pavement actually changes direction or grade.
      std::vector<std::pair<float, Point>> profile;
      for (const auto &cut : cuts) {
        if (!profile.empty() && cut.first == profile.back().first)
          continue;
        while (profile.size() >= 2) {
          const auto &[s0, p0] = profile[profile.size() - 2];
          const auto &[s1, p1] = profile.back();
          Point chord = between(p0, cut.second, (s1 - s0) / (cut.first - s0));
          if (std::hypot(chord[0] - p1[0], chord[1] - p1[1], chord[2] - p1[2]) >
              .05f)
            break;
          profile.pop_back();
        }
        profile.push_back(cut);
      }
      const auto &v0 = face.v[s.side], &v1 = face.v[(s.side + 1) % 3];
      RageRuntimeVertex lastTop{}, lastBase{};
      bool lastGap = false;
      float last = -1;
      for (auto [at, hit] : profile) {
        if (last >= 0 && (at - last) * length < .01f && at < 1)
          continue;
        auto top = v0;
        const float t = sceneryPoint(v0) == p ? at : 1 - at;
        Point point = between(p, q, at);
        std::copy_n(point.begin(), 3, top.position);
        for (int k = 0; k < 2; ++k)
          top.uv[k] += t * (v1.uv[k] - v0.uv[k]);
        auto base = top;
        bool gap =
            positionDistance(point, hit) > .5f || point[1] - hit[1] > .5f;
        hit[1] = std::min(hit[1], point[1]) - 2.f;
        std::copy_n(hit.begin(), 3, base.position);
        if (last >= 0 && (gap || lastGap) && (at - last) * length >= .01f) {
          for (auto patch : {WorldTriangle{{lastTop, top, base}},
                             WorldTriangle{{lastTop, base, lastBase}}}) {
            if (!sceneryHasArea(patch))
              continue;
            updateSceneryCenter(patch);
            foundations.push_back(patch);
          }
        }
        lastTop = top;
        lastBase = base;
        last = at;
        lastGap = gap;
      }
      continue;
    }
    weld.emplace(p, ends[0]);
    weld.emplace(q, ends[1]);
    std::sort(cuts.begin(), cuts.end());
    auto &keep = splits[line];
    for (auto cut : cuts)
      if ((keep.empty() || (cut.first - keep.back().first) * length > .15f) &&
          positionDistance(cut.second, ends[0]) > .15f &&
          positionDistance(cut.second, ends[1]) > .15f)
        keep.push_back(cut);
  }
  // Adjacent source sections can round the same surveyed corner to two
  // positions a quarter-unit apart. Carry the verge fit across that seam
  // before triangulating: moving just one copy opens a wedge in the grass.
  const auto fitted = weld;
  for (const auto &[line, border] : scenery) {
    if (border.uses != 1)
      continue;
    for (Point p : line) {
      if (weld.count(p))
        continue;
      Point lo = {p[0] - .5f, -std::numeric_limits<float>::infinity(),
                  -std::numeric_limits<float>::infinity()};
      float best = .5f;
      for (auto it = fitted.lower_bound(lo);
           it != fitted.end() && it->first[0] <= p[0] + .5f; ++it) {
        const Point near = it->first;
        float distance =
            std::hypot(p[0] - near[0], p[1] - near[1], p[2] - near[2]);
        if (distance > best)
          continue;
        // Preserve deliberately short edges on a single face.
        SceneryEdge link = {std::min(p, near), std::max(p, near)};
        if (scenery.count(link))
          continue;
        weld[p] = it->second;
        best = distance;
      }
    }
  }
  const size_t original = faces.size();
  for (size_t f = roadCount; f < original; f++) {
    WorldTriangle old = faces[f];
    std::vector<RageRuntimeVertex> polygon;
    for (int side = 0; side < 3; side++) {
      auto a = old.v[side], b = old.v[(side + 1) % 3];
      const auto from = sceneryPoint(a), to = sceneryPoint(b);
      auto fit = weld.find(from);
      if (fit != weld.end())
        std::copy_n(fit->second.begin(), 3, a.position);
      polygon.push_back(a);
      auto split = splits.find(sceneryEdge(old.v[side], b));
      if (split == splits.end())
        continue;
      bool reverse = to < from;
      auto &cuts = split->second;
      for (size_t i = 0; i < cuts.size(); i++) {
        auto cut = cuts[reverse ? cuts.size() - 1 - i : i];
        float t = reverse ? 1 - cut.first : cut.first;
        auto v = a;
        std::copy_n(cut.second.begin(), 3, v.position);
        for (int k = 0; k < 2; k++)
          v.uv[k] += t * (b.uv[k] - a.uv[k]);
        for (int k = 0; k < 4; k++)
          v.color[k] =
              uint8_t(std::lround(a.color[k] + t * (b.color[k] - a.color[k])));
        polygon.push_back(v);
      }
    }
    if (polygon.size() == 3)
      std::copy_n(polygon.begin(), 3, faces[f].v);
    else {
      // Fan from an interior point, including cuts on multiple sides.
      auto center = old.v[0];
      // The three corners may have moved during the weld. A fan about the
      // old centroid can fold across the road edge on narrow verge faces.
      for (int k = 0; k < 3; ++k) {
        center.position[k] = 0;
        for (const auto &corner : old.v) {
          Point p = sceneryPoint(corner);
          auto fit = weld.find(p);
          center.position[k] += (fit == weld.end() ? p[k] : fit->second[k]) / 3.f;
        }
      }
      for (int k = 0; k < 2; k++)
        center.uv[k] = (old.v[0].uv[k] + old.v[1].uv[k] + old.v[2].uv[k]) / 3.f;
      for (int k = 0; k < 4; k++)
        center.color[k] = (unsigned(old.v[0].color[k]) + old.v[1].color[k] +
                           old.v[2].color[k]) /
                          3;
      for (size_t i = 0; i < polygon.size(); i++) {
        WorldTriangle t = {
            {center, polygon[i], polygon[(i + 1) % polygon.size()]}};
        updateSceneryCenter(t);
        if (i == 0)
          faces[f] = t;
        else
          faces.push_back(t);
      }
    }
  }
  std::cout << "Mythical Coast shoulder fit: " << weld.size()
            << " boundary vertices, " << faces.size() - original
            << " subdivisions\n";
  // Rebuild scenery adjacency after the weld for remaining partial matches.
  scenery.clear();
  for (size_t f = roadCount; f < faces.size(); ++f)
    for (int side = 0; side < 3; side++) {
      auto key = sceneryEdge(faces[f].v[side], faces[f].v[(side + 1) % 3]);
      auto it = scenery.try_emplace(key, Border{f, side, 0}).first;
      ++it->second.uses;
    }
  // A guard rail can run parallel to the road with intact pavement beneath.
  // Test the original geometry before making a connector across that space.
  std::map<Cell, std::vector<size_t>> surfaces;
  for (size_t i = roadCount; i < faces.size(); ++i) {
    Point low = sceneryPoint(faces[i].v[0]), high = low;
    for (const auto &v : faces[i].v)
      for (int axis : {0, 2}) {
        low[axis] = std::min(low[axis], v.position[axis]);
        high[axis] = std::max(high[axis], v.position[axis]);
      }
    cells({low, high}, 0, [&](Cell cell) { surfaces[cell].push_back(i); });
  }
  for (const auto &item : scenery)
    cells(item.first, 0, [&](Cell c) { grid[c].push_back(item.second); });
  const size_t before = faces.size();
  for (const auto &[rim, edge] : deck) {
    if (edge.uses != 1)
      continue;
    Point a = rim[0], b = rim[1];
    float length = positionDistance(a, b);
    if (length < .01f)
      continue;
    float dx = (b[0] - a[0]) / length, dz = (b[2] - a[2]) / length;
    auto station = [&](Point p) {
      return (p[0] - a[0]) * dx + (p[2] - a[2]) * dz;
    };
    auto lateral = [&](Point p) {
      return (p[2] - a[2]) * dx - (p[0] - a[0]) * dz;
    };
    float inside =
        lateral(sceneryPoint(faces[edge.face].v[(edge.side + 2) % 3]));
    struct Match {
      float lo, hi, error;
      Border border;
    };
    std::vector<Match> matches;
    std::vector<float> cuts{0, length};
    std::set<std::pair<size_t, int>> seen;
    cells(rim, 192, [&](Cell cell) {
      auto group = grid.find(cell);
      if (group == grid.end())
        return;
      for (auto s : group->second) {
        if (!seen.emplace(s.face, s.side).second)
          continue;
        auto &t = faces[s.face];
        if ((t.v[0].material & RAGE_RUNTIME_MATERIAL_INDEX_MASK) == sidewalkMaterial &&
            std::abs(t.v[0].normal[1]) >= .45f)
          continue;
        Point p = sceneryPoint(t.v[s.side]),
              q = sceneryPoint(t.v[(s.side + 1) % 3]);
        float u = station(p), v = station(q), span = v - u;
        if (std::abs(span) < .94f * positionDistance(p, q) ||
            std::abs(span) < .01f)
          continue;
        float lo = std::max(0.f, std::min(u, v)),
              hi = std::min(length, std::max(u, v));
        if (hi - lo < .01f)
          continue;
        const Point third = sceneryPoint(t.v[(s.side + 2) % 3]);
        const float edgeHeight = p[1] + (q[1] - p[1]) * (station(third) - u) / span;
        const bool wall = std::abs(t.v[0].normal[1]) < .45f;
        const bool wallFoot = wall && third[1] > edgeHeight + 4;
        float error = 0;
        for (float at : {lo, hi}) {
          float f = (at - u) / span;
          float side = lateral(p) + f * (lateral(q) - lateral(p));
          float dy =
              p[1] + f * (q[1] - p[1]) - (a[1] + at / length * (b[1] - a[1]));
          // Ignore a verge that already extends under the pavement,
          // and the tops of kerbs, fences and nearby upper decks.
          if (side * std::copysign(1.f, inside) > .75f || std::abs(side) > (wall ? 16.f : 192.f) ||
              std::abs(dy) > 24 ||
              (std::abs(side) > 1 && wall && !wallFoot)) {
            error = 1e6f;
            break;
          }
          error = std::max(error, std::hypot(side, dy));
        }
        if (error > 195 || (s.uses != 1 && error >= .08f))
          continue;
        // A wide join must meet the near edge of an outward-facing verge.
        // Crossing an inward-facing panel would overlay its existing surface.
        const float outside = -std::copysign(1.f, inside);
        if (error > 32 && !wallFoot &&
            outside * lateral(sceneryPoint(t.v[(s.side + 2) % 3])) <=
                outside * (lateral(p) + lateral(q)) * .5f)
          continue;
        matches.push_back({lo, hi, error, s});
        cuts.push_back(lo);
        cuts.push_back(hi);
      }
    });
    std::sort(cuts.begin(), cuts.end());
    for (size_t k = 1; k < cuts.size(); ++k) {
      float lo = cuts[k - 1], hi = cuts[k];
      if (hi - lo < .01f)
        continue;
      const Match *best = nullptr;
      for (auto &m : matches)
        if (m.lo <= lo && m.hi >= hi && (!best || m.error < best->error))
          best = &m;
      if (!best || best->error < .08f)
        continue;
      auto &s = best->border;
      auto source = faces[s.face];
      auto p = source.v[s.side], q = source.v[(s.side + 1) % 3];
      auto section = [&](float at, bool onRoad) {
        float start = station(sceneryPoint(p)), end = station(sceneryPoint(q));
        float f = (at - start) / (end - start);
        auto vertex = p;
        for (int i = 0; i < 3; i++)
          vertex.position[i] =
              onRoad ? a[i] + (b[i] - a[i]) * at / length
                     : p.position[i] + (q.position[i] - p.position[i]) * f;
        for (int i = 0; i < 2; i++)
          vertex.uv[i] = p.uv[i] + (q.uv[i] - p.uv[i]) * f;
        if (onRoad) {
          // Continue the shoulder's UV gradient across the width of the join.
          const auto &third = source.v[(s.side + 2) % 3];
          const float t =
              (station(sceneryPoint(third)) - start) / (end - start);
          float across[3], delta[3], width2 = 0, projected = 0;
          for (int i = 0; i < 3; ++i) {
            float along = q.position[i] - p.position[i];
            across[i] = third.position[i] - (p.position[i] + t * along);
            delta[i] = vertex.position[i] - (p.position[i] + f * along);
            width2 += across[i] * across[i];
            projected += delta[i] * across[i];
          }
          if (width2 > 1)
            for (int i = 0; i < 2; ++i) {
              float gradient =
                  third.uv[i] - (p.uv[i] + t * (q.uv[i] - p.uv[i]));
              vertex.uv[i] = std::clamp(
                  vertex.uv[i] + projected / width2 * gradient, 0.f, 1.f);
            }
        }
        for (int i = 0; i < 4; i++)
          vertex.color[i] =
              uint8_t(std::lround(p.color[i] + (q.color[i] - p.color[i]) * f));
        return vertex;
      };
      auto l = section(lo, false), r = section(hi, false),
           dl = section(lo, true), dr = section(hi, true);
      for (WorldTriangle strip :
           {WorldTriangle{{l, r, dr}}, WorldTriangle{{l, dr, dl}}}) {
        Point n{};
        for (int i = 0; i < 3; i++) {
          int j = (i + 1) % 3, h = (i + 2) % 3;
          auto u = strip.v[0].position, v = strip.v[1].position,
               w = strip.v[2].position;
          n[i] = (v[j] - u[j]) * (w[h] - u[h]) - (v[h] - u[h]) * (w[j] - u[j]);
        }
        float size = std::hypot(n[0], n[1], n[2]);
        if (size < .001f)
          continue;
        if (n[1] < 0) {
          std::swap(strip.v[1], strip.v[2]);
          for (auto &x : n)
            x = -x;
        }
        for (auto &v : strip.v)
          for (int i = 0; i < 3; i++)
            v.normal[i] = n[i] / size;
        updateSceneryCenter(strip);
        // A verge can cover only part of a connector, especially where an
        // old section ends. Subtract its footprint instead of discarding the
        // entire connector when one sample lands on existing ground.
        // Where the pavement meets a retaining wall, continue the road's
        // texcoords to its foot. A horizontal strip cannot use wall UVs.
        if (std::abs(source.v[0].normal[1]) < .45f) {
          Face asphalt{};
          const auto &donor = faces[edge.face];
          for (int i = 0; i < 3; ++i) {
            asphalt.v[i].p = sceneryPoint(donor.v[i]);
            std::copy_n(donor.v[i].uv, 2, asphalt.v[i].uv.begin());
            std::copy_n(donor.v[i].color, 4, asphalt.v[i].color.begin());
          }
          for (auto &v : strip.v) {
            auto uv = roadVertex(asphalt, horizontal(sceneryPoint(v)));
            std::copy_n(uv.uv.begin(), 2, v.uv);
            std::copy_n(uv.color.begin(), 4, v.color);
            v.material = donor.v[0].material;
          }
        }
        Face plane{};
        for (int i = 0; i < 3; ++i) {
          plane.v[i].p = sceneryPoint(strip.v[i]);
          std::copy_n(strip.v[i].uv, 2, plane.v[i].uv.begin());
          std::copy_n(strip.v[i].color, 4, plane.v[i].color.begin());
        }
        auto outline = footprint(plane);
        if (area(outline) < .001) {
          faces.push_back(strip); // Vertical seam between coincident XZ edges.
          continue;
        }
        Point low = plane.v[0].p, high = low;
        for (auto &v : plane.v)
          for (int axis : {0, 2}) {
            low[axis] = std::min(low[axis], v.p[axis]);
            high[axis] = std::max(high[axis], v.p[axis]);
          }
        std::set<size_t> nearby;
        cells({low, high}, 0, [&](Cell cell) {
          auto it = surfaces.find(cell);
          if (it != surfaces.end())
            nearby.insert(it->second.begin(), it->second.end());
        });
        std::vector<RoadPolygon> exposed{outline};
        for (size_t id : nearby) {
          Face ground{};
          for (int i = 0; i < 3; ++i)
            ground.v[i].p = sceneryPoint(faces[id].v[i]);
          if (area(footprint(ground)) < .001) continue;
          auto overlap = intersectRoad(outline, ground);
          if (area(overlap) < .001) continue;
          // Only accept the adjoining deck, never an overpass or underpass.
          if (std::any_of(overlap.begin(), overlap.end(), [&](RoadXZ p) {
                float below = roadVertex(plane, p).p[1] - roadVertex(ground, p).p[1];
                // Lower scenery covers the map in plan view but leaves daylight
                // under the asphalt when seen from the chase camera.
                return below > .5f || below < -24.f;
              })) continue;
          subtractRoad(ground, exposed);
          if (exposed.empty()) break;
        }
        for (const auto &part : exposed)
          for (size_t k = 2; k < part.size(); ++k) {
            RoadXZ points[] = {part[0], part[k-1], part[k]};
            if (std::abs(side(points[0], points[1], points[2])) < .002) continue;
            WorldTriangle patch = strip;
            for (int j = 0; j < 3; ++j) {
              auto v = roadVertex(plane, points[j]);
              std::copy_n(v.p.begin(), 3, patch.v[j].position);
              std::copy_n(v.uv.begin(), 2, patch.v[j].uv);
              std::copy_n(v.color.begin(), 4, patch.v[j].color);
            }
            updateSceneryCenter(patch);
            faces.push_back(patch);
          }
      }
    }
  }
  std::cout << "Mythical Coast shoulder join triangles: "
            << faces.size() - before << "\n";
}

// The foot of a long tunnel panel is straight while the graded pavement
// curves between its ends. Carry the bottom row of the lining under the
// pavement along its side, including the concrete returns at the portals.
static void seatCoastTunnelWalls(std::vector<WorldTriangle> &faces,
                                 size_t roadCount, int bank) {
  auto inTunnel = [](Point p) {
    return (p[0] > 47800 && p[0] < 51100 && p[2] > -34100 && p[2] < -24500) ||
           (p[0] > 10000 && p[0] < 12400 && p[2] > -38000 && p[2] < -29600);
  };
  auto lining = [bank](const WorldTriangle &f) {
    unsigned mat = f.v[0].material & RAGE_RUNTIME_MATERIAL_INDEX_MASK;
    const unsigned offset = bank >= 104 ? 1u : 0u;
    return mat == 16 || mat == 20 || mat == 21 || mat == 24 ||
           mat == 39 + offset || (mat >= 41 + offset && mat <= 43 + offset);
  };
  std::map<SceneryEdge, unsigned> uses;
  for (size_t i = 0; i < roadCount; ++i)
    for (int k = 0; k < 3; ++k) {
      auto edge = sceneryEdge(faces[i].v[k], faces[i].v[(k + 1) % 3]);
      if (inTunnel(edge[0]) || inTunnel(edge[1]))
        ++uses[edge];
    }
  std::vector<SceneryEdge> rim;
  for (const auto &[edge, count] : uses)
    if (count == 1)
      rim.push_back(edge);
  auto foot = [&](Point p, Point &out) {
    float best = 64.f * 64.f;
    bool found = false;
    for (const auto &[a, b] : rim) {
      float dx = b[0] - a[0], dz = b[2] - a[2], len2 = dx * dx + dz * dz;
      if (len2 < .01f)
        continue;
      float t = std::clamp(((p[0] - a[0]) * dx + (p[2] - a[2]) * dz) / len2,
                           0.f, 1.f);
      Point q = {a[0] + t * dx, a[1] + t * (b[1] - a[1]), a[2] + t * dz};
      float x = q[0] - p[0], z = q[2] - p[2], dist = x * x + z * z;
      if (dist >= best || std::abs(p[1] - q[1]) > 38.f)
        continue;
      best = dist;
      out = q;
      found = true;
    }
    return found;
  };
  std::map<Point, Point> bottom;
  for (size_t i = roadCount; i < faces.size(); ++i) {
    auto &f = faces[i];
    if (!lining(f) || std::abs(f.v[0].normal[1]) > .45f)
      continue;
    for (int k = 0; k < 3; ++k) {
      Point a = sceneryPoint(f.v[k]), b = sceneryPoint(f.v[(k + 1) % 3]),
            c = sceneryPoint(f.v[(k + 2) % 3]);
      if (!inTunnel(a) || !inTunnel(b))
        continue;
      float dx = b[0] - a[0], dz = b[2] - a[2], len2 = dx * dx + dz * dz;
      if (len2 < 16)
        continue;
      float station = ((c[0] - a[0]) * dx + (c[2] - a[2]) * dz) / len2;
      if (c[1] < a[1] + station * (b[1] - a[1]) + 24)
        continue;
      Point qa, qb;
      if (!foot(a, qa) || !foot(b, qb))
        continue;
      // Pull only vertices belonging to upright panels. Road, paint and
      // shoulder surfaces may share these positions but retain their grade.
      for (auto [p, q] : {std::make_pair(a, qa), std::make_pair(b, qb)}) {
        q[1] = std::min(q[1], p[1]) - 24;
        bottom.emplace(p, q);
      }
    }
  }
  // Adjacent full-size lining panels can carry independently rounded
  // corners (one quarter of a world unit apart). Share their positions
  // across material seams while retaining each face's UVs and colour.
  std::set<Point> corners;
  for (size_t i = roadCount; i < faces.size(); ++i) {
    const auto &f = faces[i];
    if (!lining(f))
      continue;
    bool panel = true;
    for (int k = 0; k < 3; ++k) {
      Point a = sceneryPoint(f.v[k]), b = sceneryPoint(f.v[(k + 1) % 3]);
      if (!inTunnel(a) ||
          std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) < 48.f)
        panel = false;
    }
    if (panel)
      for (const auto &v : f.v)
        corners.insert(sceneryPoint(v));
  }
  std::set<Point> shared;
  std::map<Point, Point> seams;
  for (Point p : corners) {
    auto lo = p;
    lo[0] -= .5f;
    lo[1] = lo[2] = -std::numeric_limits<float>::infinity();
    auto it = shared.lower_bound(lo);
    for (; it != shared.end() && (*it)[0] <= p[0] + .5f; ++it)
      if (std::hypot((*it)[0] - p[0], (*it)[1] - p[1], (*it)[2] - p[2]) <=
          .5f) {
        seams.emplace(p, *it);
        break;
      }
    if (!seams.count(p))
      shared.insert(p);
  }
  for (size_t i = roadCount; i < faces.size(); ++i) {
    auto &f = faces[i];
    if (!lining(f))
      continue;
    for (auto &v : f.v) {
      Point p = sceneryPoint(v);
      if (!inTunnel(p))
        continue;
      auto seam = seams.find(p);
      if (seam != seams.end())
        p = seam->second;
      auto it = bottom.find(p);
      if (std::abs(f.v[0].normal[1]) <= .45f && it != bottom.end())
        p = it->second;
      std::copy_n(p.begin(), 3, v.position);
    }
    updateSceneryCenter(f);
  }
}

// The cliff foot sometimes sits on the interior of the curved deck, well
// away from its outer rim. Even a centimetre of daylight is visible when
// sighting up the grade. Seat only rock corners touching the pavement.
static void seatCoastRockFoot(std::vector<WorldTriangle>& faces, size_t roadCount,
                              unsigned rockMaterial, RageRuntimeMesh mesh) {
    std::vector<RageRuntimeMeshBounds> bounds(mesh.meshCount);
    require(RuntimeMeshPrepareBounds(&mesh,bounds.data(),bounds.size()),"Invalid rock contact bounds");
    std::map<Point,float> heights;
    for(size_t i=roadCount;i<faces.size();++i) {
        const auto& face=faces[i];
        if((face.v[0].material & RAGE_RUNTIME_MATERIAL_INDEX_MASK)!=rockMaterial) continue;
        for(const auto& v:face.v) {
            Point p=sceneryPoint(v);
            if(heights.count(p)) continue;
            RageRoadContact contact;
            if(RuntimeMeshRoadContact(&mesh,p[0],p[2],p[1],&contact) &&
               std::abs(p[1]-contact.height)<=4.0)
                heights.emplace(p,float(contact.height-3.0));
        }
    }
    // Also move coincident scenery corners on neighbouring materials.
    // Leave the collision deck and its shading data intact.
    for(size_t i=roadCount;i<faces.size();++i) {
        bool changed=false;
        for(auto& v:faces[i].v) {
            auto it=heights.find(sceneryPoint(v));
            if(it==heights.end()) continue;
            v.position[1]=std::min(v.position[1],it->second);
            changed=true;
        }
        if(changed) updateSceneryCenter(faces[i]);
    }
}
