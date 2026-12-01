// Fit the rendered and collidable deck together, carrying nearby verge points
// with it. Coast also stores a route chart for its painted road markings.
struct PaintStation {
  Point p;
  float distance, left, right;
};
struct PaintProjection {
  float distance, lateral, left, right;
};
static float positionDistance(Point a, Point b) {
  return std::hypot(a[0] - b[0], a[2] - b[2]);
}

static void bakeRoadGrade(Bytes &bytes, RageRuntimeMesh mesh,
                          const cgltf_scene &scene, size_t roadVertices, bool paintCoast) {
  const char *extras = scene.extras.data;
  std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> metadata(
      extras ? yyjson_read(extras, strlen(extras), 0) : nullptr,
      yyjson_doc_free);
  if (!metadata)
    return;
  auto *track = yyjson_obj_get(yyjson_doc_get_root(metadata.get()), "rrTrack");
  auto *path = yyjson_obj_get(track, "inspectionPath");
  if (!path && !paintCoast) return; // Optional for newly authored courses.
  const size_t count = yyjson_arr_size(path);
  require(count >= (paintCoast ? 261u : 3u) && count <= 4096,
          "Road grading requires a closed route chart");
  std::vector<PaintStation> route(count);
  std::vector<RageRuntimeMeshBounds> bounds(mesh.meshCount);
  require(RuntimeMeshPrepareBounds(&mesh, bounds.data(), bounds.size()),
          "Cannot prepare road bounds");
  for (size_t i = 0; i < count; i++) {
    auto *p = yyjson_arr_get(path, i);
    require(yyjson_arr_size(p) == 3, "Invalid course station");
    for (size_t k = 0; k < 3; k++)
      route[i].p[k] =
          float(yyjson_get_num(yyjson_arr_get(p, k))) * unitsPerMetre;
    if (i)
      route[i].distance =
          route[i - 1].distance +
          positionDistance(route[i - 1].p, route[i].p) / unitsPerMetre;
  }
  const float lap =
      route.back().distance +
      positionDistance(route.front().p, route.back().p) / unitsPerMetre;
  require(lap > 0, "Invalid total road length");
  for (size_t i = 0; i < count; i++) {
    auto &at = route[i];
    const auto &before = route[(i + count - 1) % count].p;
    const auto &after = route[(i + 1) % count].p;
    const float tangentX = after[0] - before[0],
                tangentZ = after[2] - before[2];
    const float length = std::hypot(tangentX, tangentZ);
    double left, right;
    require(length > 0 && RuntimeMeshRoadSpan(&mesh, at.p[0], at.p[2], at.p[1],
                                              -tangentZ / length,
                                              tangentX / length, &left, &right),
            "Road grade station is outside the driving deck");
    at.left = float(left / unitsPerMetre);
    at.right = float(right / unitsPerMetre);
  }
  auto project = [&](Point p, size_t i, PaintProjection &out) {
    const auto &a = route[i], &b = route[(i + 1) % count];
    const float dx = b.p[0] - a.p[0], dz = b.p[2] - a.p[2];
    const float length2 = dx * dx + dz * dz;
    if (length2 < 1.0f)
      return std::numeric_limits<float>::infinity();
    const float t = std::clamp(
        ((p[0] - a.p[0]) * dx + (p[2] - a.p[2]) * dz) / length2, 0.f, 1.f);
    const float x = p[0] - (a.p[0] + t * dx), z = p[2] - (a.p[2] + t * dz);
    const float y = p[1] - (a.p[1] + t * (b.p[1] - a.p[1]));
    out.distance = a.distance + t * std::sqrt(length2) / unitsPerMetre;
    out.lateral = (-x * dz + z * dx) / (std::sqrt(length2) * unitsPerMetre);
    out.left = a.left + t * (b.left - a.left);
    out.right = a.right + t * (b.right - a.right);
    return x * x + z * z + 3.0f * y * y;
  };
  // Snap shared positions to the same chart, regardless of material or UV
  // islands. Unwrap a whole triangle together across the start of the lap.
  std::map<Point, PaintProjection> coordinates;
  auto chart = [&](Point p) {
    auto [it, inserted] = coordinates.try_emplace(p);
    if (inserted) {
      float best = std::numeric_limits<float>::infinity();
      for (size_t i = 0; i < count; i++) {
        PaintProjection q{};
        float distance = project(p, i, q);
        if (distance < best) {
          best = distance;
          it->second = q;
        }
      }
    }
    return it->second;
  };
  // Measure the driving deck along the complete loop. A symmetric filter
  // rounds grade changes while preserving constant inclines and crossfall.
  const int samples = int(std::ceil(lap));
  std::vector<float> heights(samples), corrections(samples);
  constexpr float rail = 4.0f;
  std::vector<std::array<float, 3>> rails(samples), filtered(samples);
  size_t segment = 0;
  for (int i = 0; i < samples; ++i) {
    const float station = lap * i / samples;
    while (segment + 1 < count && route[segment + 1].distance <= station)
      ++segment;
    const auto &a = route[segment], &b = route[(segment + 1) % count];
    float end = segment + 1 == count ? lap : b.distance;
    float t = (station - a.distance) / (end - a.distance);
    Point p;
    for (int k = 0; k < 3; ++k) p[k] = a.p[k] + (b.p[k] - a.p[k]) * t;
    float dx = b.p[0] - a.p[0], dz = b.p[2] - a.p[2];
    float length = std::hypot(dx, dz);
    for (int k = 0; k < 3; ++k) {
      float offset = (k - 1) * rail * unitsPerMetre / length;
      RageRoadContact hit;
      require(RuntimeMeshRoadContact(&mesh, p[0] - dz * offset, p[2] + dx * offset,
                                     p[1], &hit), "Missing elevation rail");
      rails[i][k] = hit.height;
    }
    heights[i] = rails[i][1];
  }
  for (int i = 0; i < samples; ++i) {
    double weights = 0;
    for (int j = -18; j <= 18; ++j) {
      double w = std::exp(-j * j / 84.5);
      for (int k = 0; k < 3; ++k)
        filtered[i][k] += float(w * rails[(i + j + samples) % samples][k]);
      weights += w;
    }
    for (auto &h : filtered[i]) h /= weights;
    corrections[i] = filtered[i][1] - heights[i];
  }
  Bytes paint;
  if (paintCoast) {
    constexpr char tag[] = "RRPAINT1";
    paint.insert(paint.end(), tag, tag + 8);
    word(paint, uint32_t(roadVertices));
    // Store lap progress in dash cycles, so the phase closes across the lap.
    const float cycles = std::round(lap / 12.0f);
    const float factor = cycles / lap;
    for (size_t i = 0; i < roadVertices; i += 3) {
      PaintProjection q[3];
      for (size_t j = 0; j < 3; j++) {
        RageRuntimeVertex v{};
        require(RuntimeMeshVertex(&mesh, uint32_t(i + j), &v),
                "Invalid road paint vertex");
        q[j] = chart({v.position[0], v.position[1], v.position[2]});
      }
      for (auto &p : q) {
        float distance = p.distance;
        if (distance - q[0].distance > lap * .5f)
          distance -= lap;
        if (q[0].distance - distance > lap * .5f)
          distance += lap;
        // At the open fork, the shoulder doubles as the entry to the
        // adjacent pavement. End the edge stripe clear of the mouth.
        float opening = 0;
        if (p.distance >= route[254].distance &&
            p.distance <= route[260].distance) {
          const float from = p.distance - route[254].distance;
          const float to = route[260].distance - p.distance;
          opening = std::clamp(std::min(from, to) / 4.0f, 0.f, 1.f);
        }
        const float leftEdge = p.left + p.lateral;
        const float rightEdge = p.right - p.lateral + opening * 2.0f;
        const float vertex[] = {distance * factor, p.lateral, leftEdge,
                                rightEdge};
        for (float value : vertex) {
          uint32_t bits;
          memcpy(&bits, &value, sizeof(bits));
          word(paint, bits);
        }
      }
    }
  }
  // Move shared verge and wall attachments with the deck. Fade out in
  // surrounding scenery and keep structures on other levels independent.
  std::map<Point, float> shifts;
  for (uint32_t i = 0; i < mesh.vertexCount; ++i) {
    RageRuntimeVertex v;
    require(RuntimeMeshVertex(&mesh, i, &v), "Invalid elevation vertex");
    Point p = {v.position[0], v.position[1], v.position[2]};
    if (shifts.count(p)) continue;
    auto q = chart(p);
    float station = q.distance / lap * samples;
    int index = int(station) % samples;
    float fraction = station - std::floor(station);
    float shift = corrections[index] + fraction *
        (corrections[(index + 1) % samples] - corrections[index]);
    float over = std::max(-q.left - q.lateral, q.lateral - q.right);
    float weight = i < roadVertices ? 1.f : std::clamp(1.f - over / 12.f, 0.f, 1.f) *
        std::clamp(1.f - std::max(0.f, std::abs(p[1] - heights[index]) / unitsPerMetre - 3.f) / 8.f, 0.f, 1.f);
    // Fit the driving lanes to the surveyed crown, tapering back to the
    // shared rim. Fine lateral irregularities otherwise survive an axis-only fit.
    float u = std::abs(q.lateral) / rail;
    if (u < 1.75f) {
      int side = q.lateral < 0 ? 0 : 2;
      auto sideCorrection = [&](int j) { return filtered[j][side] - rails[j][side]; };
      float sideShift = sideCorrection(index) + fraction *
          (sideCorrection((index + 1) % samples) - sideCorrection(index));
      float blend = std::min(1.f, u) * std::clamp((1.75f - u) / 0.75f, 0.f, 1.f);
      shift += blend * (sideShift - shift);
    }
    // Fit all driving lanes, including the spaces between the three rails.
    // Keep attachments at their original offset from the same road plane.
    RageRoadContact deck;
    if (weight > 0.f && RuntimeMeshRoadContact(&mesh, p[0], p[2], p[1], &deck) &&
        std::abs(p[1] - deck.height) < unitsPerMetre) {
      Point foot = {p[0], float(deck.height), p[2]};
      float fitted = fittedRoadHeight(mesh, foot) - foot[1];
      float interior = std::clamp(-over / 0.75f, 0.f, 1.f);
      shift += interior * (fitted - 0.72f * shift);
    }
    shifts.emplace(p, shift * weight);
  }
  // A cropped paint triangle can be metres long but millimetres wide.
  // Constrain its third displacement to the long edge's plane so the
  // elevation change does not twist a narrow sliver into a ramp.
  for (unsigned pass = 0; pass < 12; ++pass) {
    bool adjusted = false;
    for (uint32_t i = 0; i < roadVertices; i += 3) {
      Point p[3];
      for (unsigned k = 0; k < 3; ++k) {
        RageRuntimeVertex v;
        require(RuntimeMeshVertex(&mesh, i + k, &v), "Invalid grade triangle");
        p[k] = {v.position[0], v.position[1], v.position[2]};
      }
      unsigned longest = 0;
      for (unsigned k = 1; k < 3; ++k)
        if (positionDistance(p[k], p[(k+1)%3]) >
            positionDistance(p[longest], p[(longest+1)%3])) longest = k;
      auto a = p[longest], b = p[(longest+1)%3], c = p[(longest+2)%3];
      double dx = b[0]-a[0], dz = b[2]-a[2], x = c[0]-a[0], z = c[2]-a[2];
      double len = std::hypot(dx, dz);
      if (len < 0.001) continue;
      double t = (x*dx + z*dz)/(len*len);
      float plane = shifts[a] + t*(shifts[b]-shifts[a]);
      float tolerance = 0.12 * std::abs(dx*z - dz*x)/len;
      auto &value = shifts[c];
      float limited = std::clamp(value, plane-tolerance, plane+tolerance);
      if (std::abs(limited-value) > 0.0001f) { value = limited; adjusted = true; }
    }
    if (!adjusted) break;
  }
  // Cap the final crossfall of needle-shaped UV triangles. Even a small
  // correction added to an already steep sliver can exceed a 1:1 slope.
  for (unsigned pass = 0; pass < 12; ++pass) {
    bool changed = false;
    for (uint32_t i = 0; i < roadVertices; i += 3) {
      Point p[3];
      for (unsigned j = 0; j < 3; ++j) {
        RageRuntimeVertex v;
        require(RuntimeMeshVertex(&mesh, i+j, &v), "Invalid road grade face");
        std::copy_n(v.position, 3, p[j].begin());
      }
      unsigned edge = 0;
      for (unsigned j = 1; j < 3; ++j)
        if (positionDistance(p[j],p[(j+1)%3]) > positionDistance(p[edge],p[(edge+1)%3])) edge=j;
      const auto &a=p[edge], &b=p[(edge+1)%3], &c=p[(edge+2)%3];
      double length=positionDistance(a,b);
      if (length < .001) continue;
      double dx=(b[0]-a[0])/length, dz=(b[2]-a[2])/length;
      double along=(c[0]-a[0])*dx+(c[2]-a[2])*dz;
      double width=std::abs((c[0]-a[0])*dz-(c[2]-a[2])*dx);
      double ay=float(a[1]+shifts[a]), by=float(b[1]+shifts[b]), cy=float(c[1]+shifts[c]);
      double grade=(by-ay)/length, base=ay+along*grade, rise=cy-base;
      if (std::abs(grade)>=1 || std::hypot(grade*width,rise)<=width) continue;
      double limit=.8*width*std::sqrt(1-grade*grade);
      shifts[c]+=float(std::copysign(limit,rise)-rise);
      changed=true;
    }
    if (!changed) break;
  }
  for (uint32_t i = 0; i < mesh.vertexCount; ++i) {
    RageRuntimeVertex v;
    require(RuntimeMeshVertex(&mesh, i, &v), "Invalid grade vertex");
    v.position[1] += shifts.at({v.position[0], v.position[1], v.position[2]});
    require(RuntimeVertexEncode(bytes.data() + mesh.verticesOffset + size_t(i) * 40, 40, &v),
            "Cannot bake road elevation");
  }
  const uint32_t chunks = RuntimeMeshRoadChunks(&mesh);
  bytes.insert(bytes.end() - 12, paint.begin(), paint.end());
  RageRuntimeMesh check{};
  require(RuntimeMeshOpen(&check, bytes.data(), bytes.size()) &&
              RuntimeMeshRoadChunks(&check) == chunks,
          "Invalid cooked road paint");
}
