// Fair the polygonal rim in plan view. Work in the frame of each actual
// bend, so the two sides of a taper need not have the same radius.
struct CoastBend {
  Point center;
  double tx, tz, slope, inwardLimit; // Local tangent, half-angle tangent and
                                     // inward travel in world units.
  double offset(Point p) const {
    const double x = p[0] - center[0], z = p[2] - center[2];
    const double s = std::abs(x * tx + z * tz),
                 side = std::abs(z * tx - x * tz);

    constexpr double reach = 120;
    if (s >= reach || side >= 110 || std::abs(p[1] - center[1]) >= 180)
      return 0;
    auto fade = [](double u) {
      u = std::clamp(u, 0., 1.);
      return 1 - u * u * (3 - 2 * u);
    };
    // Preserve the surveyed apex and end tangents. At the apex the
    // opposite derivatives cancel the incoming and outgoing chord kink.
    double shift = -slope * s * std::pow(1 - s / reach, 2);
    // Reserve the two-unit overlap beyond the playable lane on the inside.
    if (inwardLimit > 0) {
      double u = std::min(2., std::abs(slope) * s / inwardLimit);
      shift = -std::copysign(inwardLimit * u * (1 - .25 * u), slope) *
              fade((s - 32) / 88);
    }
    return shift * fade((side - 24) / 86) *
           fade((std::abs(p[1] - center[1]) - 55) / 125);
  }
};

static void roundRoadCorners(std::vector<WorldTriangle> &road,
                              std::vector<WorldTriangle> &scenery) {
  std::map<SceneryEdge, int> counts;
  std::map<SceneryEdge, Point> inside;
  std::set<SceneryEdge> locked;
  for (const auto &t : road) {
    auto a = sceneryPoint(t.v[0]), b = sceneryPoint(t.v[1]),
         c = sceneryPoint(t.v[2]);
    double len = std::max({positionDistance(a, b), positionDistance(b, c),
                           positionDistance(c, a)});
    double area =
        std::abs((b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]));
    for (int i = 0; i < 3; i++) {
      auto e = sceneryEdge(t.v[i], t.v[(i + 1) % 3]);
      ++counts[e];
      inside[e] = sceneryPoint(t.v[(i + 2) % 3]);
      if (area < len * std::max(1.5, .025 * len))
        locked.insert(e);
    }
  }
  std::map<Point, std::vector<Point>> rim;
  for (const auto &[edge, n] : counts)
    if (n == 1) {
      rim[edge[0]].push_back(edge[1]);
      rim[edge[1]].push_back(edge[0]);
    }
  std::vector<CoastBend> bends;
  for (const auto &entry : rim) {
    const auto &p = entry.first;
    const auto &neighbors = entry.second;
    if (neighbors.size() != 2)
      continue;
    auto direction = [&](Point q) {
      Point prev = p;
      while (positionDistance(p, q) < 6) {
        const auto &links = rim.at(q);
        if (links.size() != 2)
          break;
        Point next = links[links[0] == prev];
        if (next == p)
          break;
        prev = q;
        q = next;
      }
      double d = positionDistance(p, q);
      require(d > 0, "Degenerate coast rim edge");
      return std::array<double, 2>{(q[0] - p[0]) / d, (q[2] - p[2]) / d};
    };
    auto a = direction(neighbors[0]), b = direction(neighbors[1]);
    double tx = b[0] - a[0], tz = b[1] - a[1], length = std::hypot(tx, tz);
    if (length < 1)
      continue;
    tx /= length;
    tz /= length;
    double slope = (-tz * b[0] + tx * b[1]) / (tx * b[0] + tz * b[1]);
    if (std::abs(slope) < .050 || std::abs(slope) > .7)
      continue;
    // Short survey slivers beside an apex see the same turn. Anchor
    // the patch only at the vertex whose incident chords really turn.
    auto directSlope = [&](Point q) {
      double x = q[0] - p[0], z = q[2] - p[2];
      return (-tz * x + tx * z) / (tx * x + tz * z);
    };
    if (std::abs(directSlope(neighbors[1]) - directSlope(neighbors[0])) <
        std::abs(slope))
      continue;
    SceneryEdge firstEdge{p, neighbors[0]};
    std::sort(firstEdge.begin(), firstEdge.end());
    auto q = inside.at(firstEdge);
    double ex = neighbors[0][0] - p[0], ez = neighbors[0][2] - p[2];
    double interior = ex * (q[2] - p[2]) - ez * (q[0] - p[0]);
    bool shrinks = interior * (ex * tx + ez * tz) * (-slope) > 0;
    bends.push_back({p, tx, tz, slope, shrinks ? 1.85 : 0.});
  }
  using Cell = std::pair<int, int>;
  std::map<Cell, std::vector<size_t>> grid;
  auto cell = [](double x) { return int(std::floor(x / 256)); };
  for (size_t i = 0; i < bends.size(); ++i) {
    const auto &p = bends[i].center;
    for (int x = cell(p[0] - 240); x <= cell(p[0] + 240); x++)
      for (int z = cell(p[2] - 240); z <= cell(p[2] + 240); z++)
        grid[{x, z}].push_back(i);
  }
  auto displacement = [&](Point p) {
    auto it = grid.find({cell(p[0]), cell(p[2])});
    std::array<double, 2> delta{};
    if (it != grid.end())
      for (size_t i : it->second) {
        const auto &bend = bends[i];
        double d = bend.offset(p);
        delta[0] -= bend.tz * d;
        delta[1] += bend.tx * d;
      }
    return delta;
  };
  // Mark shared edges from their endpoints alone, including texture seams.
  // Bisect only where a straight chord would flatten the fitted curve.
  auto refine = [&](std::vector<WorldTriangle> &faces) {
    std::vector<WorldTriangle> source;
    source.swap(faces);
    auto mix = [](RageRuntimeVertex a, const RageRuntimeVertex &b, double t) {
      for (int i = 0; i < 3; i++) {
        a.position[i] = float((1 - t) * a.position[i] + t * b.position[i]);
        a.normal[i] = float((1 - t) * a.normal[i] + t * b.normal[i]);
      }
      for (int i = 0; i < 2; i++)
        a.uv[i] = float((1 - t) * a.uv[i] + t * b.uv[i]);
      for (int i = 0; i < 4; i++)
        a.color[i] =
            uint8_t(std::lround((1 - t) * a.color[i] + t * b.color[i]));
      return a;
    };
    for (auto &t : source) {
      std::vector<RageRuntimeVertex> polygon;
      size_t starts[3];
      for (int i = 0; i < 3; i++) {
        starts[i] = polygon.size();
        auto a = t.v[i], b = t.v[(i + 1) % 3];
        const auto edge = sceneryEdge(a, b);
        auto found = counts.find(edge);
        bool onRim = found != counts.end() && found->second == 1;
        bool fixed = locked.count(edge) && !onRim;
        double tolerance = onRim ? .015 : .65;
        auto trace = [&](auto &&self, const RageRuntimeVertex &p,
                         const RageRuntimeVertex &q) -> void {
          if (!fixed &&
              positionDistance(sceneryPoint(p), sceneryPoint(q)) > 5) {
            auto dp = displacement(sceneryPoint(p)),
                 dq = displacement(sceneryPoint(q));
            for (double f :
                 {.03125, .0625, .125, .25, .5, .75, .875, .9375, .96875}) {
              auto m = mix(p, q, f);
              auto d = displacement(sceneryPoint(m));
              if (std::hypot(d[0] - (dp[0] * (1 - f) + dq[0] * f),
                             d[1] - (dp[1] * (1 - f) + dq[1] * f)) >
                  tolerance) {
                auto mid = mix(p, q, .5);
                self(self, p, mid);
                self(self, mid, q);
                return;
              }
            }
          }
          polygon.push_back(p);
        };
        trace(trace, a, b);
      }
      if (polygon.size() == 3) {
        std::copy(polygon.begin(), polygon.end(), t.v);
        updateSceneryCenter(t);
        faces.push_back(t);
        continue;
      }
      int refined = 0, side = 0;
      for (int i = 0; i < 3; i++)
        if ((i == 2 ? polygon.size() : starts[i + 1]) > starts[i] + 1) {
          refined++;
          side = i;
        }
      if (refined == 1) {
        for (size_t i = starts[side];
             i < (side == 2 ? polygon.size() : starts[side + 1]); i++) {
          auto face = t;
          face.v[0] = t.v[(side + 2) % 3];
          face.v[1] = polygon[i];
          face.v[2] = polygon[(i + 1) % polygon.size()];
          updateSceneryCenter(face);
          faces.push_back(face);
        }
        continue;
      }
      auto center = mix(mix(t.v[0], t.v[1], .5), t.v[2], 1. / 3);
      for (size_t i = 0; i < polygon.size(); i++) {
        WorldTriangle face{};
        face.v[0] = center;
        face.v[1] = polygon[i];
        face.v[2] = polygon[(i + 1) % polygon.size()];
        updateSceneryCenter(face);
        faces.push_back(face);
      }
    }
  };
  refine(road);
  refine(scenery);
  std::map<Point, std::array<double, 2>> shifts;
  for (auto *group : {&road, &scenery})
    for (const auto &t : *group)
      for (const auto &v : t.v) {
        auto p = sceneryPoint(v);
        if (!shifts.count(p))
          shifts[p] = displacement(p);
      }
  // Bound the displacement gradient across thin texture fragments. A
  // non-linear fit of the third vertex by itself can invert these faces.
  std::map<SceneryEdge, int> refinedEdges;
  for (auto &f : road)
    for (int k = 0; k < 3; k++)
      ++refinedEdges[sceneryEdge(f.v[k], f.v[(k + 1) % 3])];
  std::set<Point> pinned;
  for (auto &[edge, count] : refinedEdges)
    if (count == 1) {
      pinned.insert(edge[0]);
      pinned.insert(edge[1]);
    }
  struct CornerFace {
    Point p[3];
    std::array<double, 2> *delta[3];
    bool fixed[3];
    double area;
  };
  std::vector<CornerFace> local;
  for (const auto &tri : road) {
    CornerFace f{};
    for (int j = 0; j < 3; j++) {
      f.p[j] = sceneryPoint(tri.v[j]);
      f.delta[j] = &shifts.at(f.p[j]);
      f.fixed[j] = pinned.count(f.p[j]);
    }

    const auto &a = f.p[0], &b = f.p[1], &c = f.p[2];
    f.area = (double(b[2]) - a[2]) * (c[0] - a[0]) -
             (double(b[0]) - a[0]) * (c[2] - a[2]);
    local.push_back(f);
  }
  // Project each deficient signed area onto its gradient, keeping the
  // fitted silhouette fixed and sharing correction across free vertices.
  for (int pass = 0; pass < 1000; pass++) {
    int repaired = 0;
    for (auto &f : local) {
      double x[3], z[3], gx[3], gz[3], norm = 0;
      for (int j = 0; j < 3; j++) {
        x[j] = float(f.p[j][0] + (*f.delta[j])[0]);
        z[j] = float(f.p[j][2] + (*f.delta[j])[1]);
      }
      double area =
          (z[1] - z[0]) * (x[2] - x[0]) - (x[1] - x[0]) * (z[2] - z[0]);
      if (area >= .45 * f.area || f.area <= 0)
        continue;
      for (int j = 0; j < 3; j++) {
        gx[j] = z[(j + 2) % 3] - z[(j + 1) % 3];
        gz[j] = x[(j + 1) % 3] - x[(j + 2) % 3];
        if (!f.fixed[j])
          norm += gx[j] * gx[j] + gz[j] * gz[j];
      }
      if (norm < 1e-8)
        continue;
      double step =
          std::min((.6 * f.area - area) / norm, .35 / std::sqrt(norm));
      for (int j = 0; j < 3; j++)
        if (!f.fixed[j]) {
          (*f.delta[j])[0] += step * gx[j];
          (*f.delta[j])[1] += step * gz[j];
        }
      repaired++;
    }
    if (!repaired)
      break;
  }
  // When a fragment is pinned on all sides, limit the move just enough
  // to retain its handedness instead of straightening the whole bend.
  for (int pass = 0; pass < 32; pass++) {
    std::map<Point, double> limits;
    for (const auto &f : local) {
      auto areaAt = [&](double gain) {
        double x[3], z[3];
        for (int j = 0; j < 3; j++) {
          x[j] = float(f.p[j][0] + gain * (*f.delta[j])[0]);
          z[j] = float(f.p[j][2] + gain * (*f.delta[j])[1]);
        }
        return (z[1] - z[0]) * (x[2] - x[0]) - (x[1] - x[0]) * (z[2] - z[0]);
      };
      if (areaAt(1) >= .20 * f.area || f.area <= 0)
        continue;
      double lo = 0, hi = 1;
      for (int k = 0; k < 16; k++) {
        double gain = (lo + hi) * .5;
        if (areaAt(gain) >= .45 * f.area)
          lo = gain;
        else
          hi = gain;
      }
      for (auto p : f.p) {
        auto it = limits.emplace(p, lo).first;
        it->second = std::min(it->second, lo);
      }
    }
    if (limits.empty())
      break;
    for (auto &entry : shifts) {
      const auto &p = entry.first;
      auto &d = entry.second;
      if (d[0] == 0 && d[1] == 0)
        continue;
      double w = 1;
      for (auto &l : limits) {
        double t = std::min(1., double(positionDistance(p, l.first)) / 36.);
        w = std::min(w, l.second + (1 - l.second) * t * t * (3 - 2 * t));
      }
      d[0] *= w;
      d[1] *= w;
    }
  }
  // A lateral adjustment on a bank must also move along its grade.
  // Area weighting avoids unstable normals from near-collinear UV slivers.
  std::map<Point, std::array<double, 3>> normals;
  for (const auto &f : local) {
    const auto &a = f.p[0], &b = f.p[1], &c = f.p[2];
    double x = b[0] - a[0], z = b[2] - a[2], y = b[1] - a[1];
    double xx = c[0] - a[0], zz = c[2] - a[2], yy = c[1] - a[1];
    for (auto p : f.p) {
      auto &n = normals[p];
      n[0] += z * yy - y * zz;
      n[1] += f.area;
      n[2] += y * xx - x * yy;
    }
  }
  std::map<Point, double> lift;
  for (const auto &entry : normals) {
    auto p = entry.first;
    const auto &n = entry.second;
    auto d = shifts.at(p);
    if (n[1] > 0)
      lift[p] = (n[0] * d[0] + n[2] * d[1]) / n[1];
  }
  for (auto *group : {&road, &scenery})
    for (auto &t : *group) {
      for (auto &v : t.v) {
        auto p = sceneryPoint(v);
        auto d = shifts.at(p);
        v.position[0] += d[0];
        v.position[2] += d[1];
        auto h = lift.find(p);
        if (h != lift.end())
          v.position[1] += h->second;
      }
      if (group == &road) {
        auto a = sceneryPoint(t.v[0]), b = sceneryPoint(t.v[1]),
             c = sceneryPoint(t.v[2]);
        require(side(horizontal(a), horizontal(b), horizontal(c)) < 0,
                "Corner fit folded a driving face");
      }
      updateSceneryCenter(t);
    }
  std::cout << "Rounded " << bends.size() << " road rim vertices\n";
}
