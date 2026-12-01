// Probe across lane width between every pair of route stations. The legacy
// elevations select a level at crossings; all measured hits come from RMESH.
static int auditRoad(const fs::path &raw, const fs::path &meshFile) {
    auto bank = load(raw), bytes = load(meshFile);
    TrackBlock blocks[TRACK_PACK_BLOCK_COUNT];
    Road road;
    RageRuntimeMesh mesh;
    require(TrackPackOpen(bank.data(), bank.size(), blocks) &&
                RoadOpen(blocks[4].data, blocks[4].size, &road),
            "Invalid track");
    require(RuntimeMeshOpen(&mesh, bytes.data(), bytes.size()) && RuntimeMeshRoadChunks(&mesh),
            "Missing drivable chunks");
    std::vector<RageRuntimeMeshBounds> bounds(mesh.meshCount);
    require(RuntimeMeshPrepareBounds(&mesh, bounds.data(), bounds.size()), "Invalid bounds");
    std::vector<RageRuntimeVertex> vertices(mesh.vertexCount);
    std::vector<uint32_t> indices(mesh.indexCount);
    for (uint32_t i = 0; i < mesh.vertexCount; i++)
        require(RuntimeMeshVertex(&mesh, i, &vertices[i]), "Invalid vertex");
    for (uint32_t i = 0; i < mesh.indexCount; i++)
        require(RuntimeMeshIndex(&mesh, i, &indices[i]), "Invalid index");
    mesh.vertices = vertices.data();
    mesh.indices = indices.data();
    size_t samples = 0, missed = 0, steep = 0;
    double steepest = 0;
    size_t seamSamples = 0, steps = 0;
    double maxStep = 0;
    uint32_t roadIndexCount = 0;
    uint32_t lastFirst = 0, lastCount = 0;
    RuntimeMeshRange(&mesh, RuntimeMeshRoadChunks(&mesh) - 1, &lastFirst, &lastCount);
    roadIndexCount = lastFirst + lastCount;
    std::map<Point, unsigned> ids;
    std::map<std::pair<unsigned, unsigned>, std::pair<int, int>> edges;
    unsigned collapsed = 0, steepFaces = 0;
    double maxFaceSlope = 0;
    for (uint32_t f = 0; f < roadIndexCount; f += 3) {
        unsigned id[3];
        Point p[3];
        for (int k = 0; k < 3; k++) {
            auto &v = vertices[indices[f + k]];
            std::copy_n(v.position, 3, p[k].begin());
            id[k] = ids.emplace(p[k], unsigned(ids.size())).first->second;
        }
        double area = side(horizontal(p[0]), horizontal(p[1]), horizontal(p[2]));
        if (area >= 0)
            collapsed++;
        else {
            // A lane probe can miss a banked texture fragment only millimetres wide.
            double dx1 = p[1][0] - p[0][0], dx2 = p[2][0] - p[0][0];
            double dy1 = p[1][1] - p[0][1], dy2 = p[2][1] - p[0][1];
            double dz1 = p[1][2] - p[0][2], dz2 = p[2][2] - p[0][2];
            double slope = std::hypot(dy1 * dz2 - dy2 * dz1, dx1 * dy2 - dx2 * dy1) / -area;
            maxFaceSlope = std::max(maxFaceSlope, slope);
            if (slope > 1) ++steepFaces;
        }
        for (int k = 0; k < 3; k++) {
            auto a = id[k], b = id[(k + 1) % 3];
            auto &edge = edges[std::minmax(a, b)];
            edge.first++;
            edge.second += a < b ? 1 : -1;
        }
    }
    std::vector<std::vector<unsigned>> rim(ids.size()), neighbors(ids.size());
    size_t badEdges = 0, badRim = 0;
    for (auto &[edge, uses] : edges) {
        auto [a, b] = edge;
        neighbors[a].push_back(b);
        neighbors[b].push_back(a);
        if (uses.first == 1) {
            rim[a].push_back(b);
            rim[b].push_back(a);
        } else if (uses.first != 2 || uses.second != 0)
            badEdges++;
    }
    for (auto &v : rim)
        if (!v.empty() && v.size() != 2)
            badRim++;
    auto components = [](const std::vector<std::vector<unsigned>> &adj) {
        std::vector<bool> seen(adj.size());
        unsigned count = 0;
        for (unsigned i = 0; i < adj.size(); i++) {
            if (seen[i] || adj[i].empty())
                continue;
            count++;
            std::vector<unsigned> pending = {i};
            seen[i] = true;
            while (!pending.empty()) {
                auto id = pending.back();
                pending.pop_back();
                for (auto j : adj[id])
                    if (!seen[j]) {
                        pending.push_back(j);
                        seen[j] = true;
                    }
            }
        }
        return count;
    };
    const unsigned rims = components(rim), pieces = components(neighbors);
    const auto euler = int64_t(ids.size()) - int64_t(edges.size()) + roadIndexCount / 3;
    std::cout << "Road topology: " << pieces << " components, " << rims << " boundary loops, Euler "
              << euler << ", nonmanifold edges " << badEdges << ", junctions on rim " << badRim
              << ", collapsed faces " << collapsed << "\n";
    std::cout << "Driving faces " << roadIndexCount / 3 << ", steep faces " << steepFaces
              << ", max face slope " << maxFaceSlope << "\n";
    for (uint32_t f = 0; f < roadIndexCount; f += 3) {

        for (int j = 0; j < 3; j++) {
            const float *a = vertices[indices[f + j]].position,
                        *b = vertices[indices[f + (j + 1) % 3]].position;
            double dx = b[0] - a[0], dz = b[2] - a[2], len = std::hypot(dx, dz);
            if (len < .01)
                continue;
            for (double t : {.25, .5, .75}) {
                double x = a[0] + t * dx, z = a[2] + t * dz, y = a[1] + t * (b[1] - a[1]);
                double ox = dz / len * .02, oz = -dx / len * .02;
                RageRoadContact l, r;
                if (RuntimeMeshRoadContact(&mesh, x + ox, z + oz, y, &l) &&
                    RuntimeMeshRoadContact(&mesh, x - ox, z - oz, y, &r) &&
                    std::abs(l.height - y) < 64 && std::abs(r.height - y) < 64) {
                    double jump = std::abs(l.height - r.height);
                    seamSamples++;
                    if (jump > .5)
                        steps++;
                    maxStep = std::max(maxStep, jump);
                }
            }
        }
    }
    double maxDelta = 0, maxWidthError = 0;
    size_t missingSpans = 0;
    for (uint32_t i = 0; i < road.count; i++) {
        RoadPoint a, b;
        RoadRead(&road, i, &a);
        RoadRead(&road, (i + 1) % road.count, &b);
        auto point = [](const RoadPoint &s, double lane) {
            double angle = s.angle * 6.283185307179586 / 4096;
            double lateral = lane * (lane < 0 ? s.leftWidth : s.rightWidth);
            return std::array<double, 3>{s.x - sin(angle) * lateral,
                                         -(s.y + s.crossSlope * lateral / 128.),
                                         -(s.z + cos(angle) * lateral)};
        };
        const double heading = a.angle * 6.283185307179586 / 4096;
        double left = 0, right = 0;
        if (!RuntimeMeshRoadSpan(&mesh, a.x, -a.z, -a.y, -sin(heading), -cos(heading), &left, &right))
            missingSpans++;
        else
            maxWidthError = std::max(
                {maxWidthError, std::abs(left - a.leftWidth - 2), std::abs(right - a.rightWidth - 2)});
        for (int lane = -10; lane <= 10; lane++) {
            auto start = point(a, lane / 10.), end = point(b, lane / 10.);
            for (int step = 0; step < 8; step++) {
                auto p = start;
                for (int j = 0; j < 3; j++)
                    p[j] += (end[j] - start[j]) * step / 8.;
                RageRoadContact hit;
                samples++;
                if (!RuntimeMeshRoadContact(&mesh, p[0], p[2], p[1], &hit)) {
                    if (missed < 12)
                        std::cerr << "Uncovered station " << i << "+" << step << "/8 lane " << lane
                                  << "/10\n";
                    missed++;
                } else {
                    maxDelta = std::max(maxDelta, std::abs(hit.height - p[1]));
                    double slope = std::hypot(hit.dyDx, hit.dyDz);
                    if (slope > 1) {
                        if (steep < 12)
                            std::cerr << "Steep station " << i << "+" << step << "/8 lane " << lane << "/10 at " << p[0] << ", " << p[2] << " slope " << slope << "\n";
                        steep++;
                    }
                    steepest = std::max(steepest, slope);
                }
            }
        }
    }
    std::cout << "Road probes " << samples << " uncovered " << missed << " max height difference "
              << maxDelta / unitsPerMetre << " m\n";
    std::cout << "Paired edge probes " << seamSamples << " steps > 0.5 world units " << steps
              << " largest " << maxStep << ", steep samples " << steep << " max slope " << steepest
              << "\n";
    std::cout << "Missing lateral spans " << missingSpans << " largest rim distance error "
              << maxWidthError << " world units\n";
    return maxDelta > 2 * unitsPerMetre || missingSpans || maxWidthError > .1 || missed || steps || steep || badEdges || badRim ||
                   rims != 2 || pieces != 1 || euler != 0 || collapsed || steepFaces
               ? 1
               : 0;
}
