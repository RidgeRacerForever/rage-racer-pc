// Barycentric coordinates on one road triangle. Share every edge subdivision
// with the adjacent chart, even across materials or the end of the lap.
constexpr int roadGrid = 128;
using RoadUV = std::array<int, 2>;
using RoadEdge = std::pair<Point, Point>;
using EdgeCuts = std::map<RoadEdge, std::set<int>>;
struct RoadChart {
    Face deck{};
    std::vector<size_t> donors;
    std::map<RoadUV, unsigned> ids;
    std::set<CDT::Edge> constraints;
    unsigned insert(RoadUV uv) {
        return ids.emplace(uv, static_cast<unsigned>(ids.size())).first->second;
    }
    RoadUV local(RoadXZ p) const {
        auto v = footprint(deck);
        double d = side(v[0], v[1], v[2]);
        int u = std::clamp(int(std::lround(roadGrid * side(v[2], v[0], p) / d)), 0, roadGrid);
        int w = std::clamp(int(std::lround(roadGrid * side(v[0], v[1], p) / d)), 0, roadGrid - u);
        return {u, w};
    }
    void polygon(const RoadPolygon &p) {
        for (size_t j = 0; j < p.size(); j++) {
            unsigned a = insert(local(p[j])), b = insert(local(p[(j + 1) % p.size()]));
            if (a != b)
                constraints.emplace(a, b);
        }
    }
    RoadEdge edge(int i) const { return std::minmax(deck.v[i].p, deck.v[(i + 1) % 3].p); }
    bool reversed(int i) const { return deck.v[(i + 1) % 3].p < deck.v[i].p; }
    static RoadUV edgePoint(int e, int t) {
        if (e == 0)
            return {t, 0};
        if (e == 1)
            return {roadGrid - t, t};
        return {0, roadGrid - t};
    }
    void collectCuts(EdgeCuts &cuts) const {
        for (auto &[uv, index] : ids) {
            int u = uv[0], v = uv[1];
            auto add = [&](int e, int t) { cuts[edge(e)].insert(reversed(e) ? roadGrid - t : t); };
            if (v == 0)
                add(0, u);
            if (u + v == roadGrid)
                add(1, v);
            if (u == 0)
                add(2, roadGrid - v);
        }
    }
    Point world(double u, double v) const {
        double weights[] = {roadGrid - u - v, u, v};
        for (int e = 0; e < 3; e++)
            if (std::abs(weights[(e + 2) % 3]) < 1e-8) {
                auto [a, b] = edge(e);
                double t = weights[(e + 1) % 3];
                if (reversed(e))
                    t = roadGrid - t;
                Point p;
                for (int j = 0; j < 3; j++)
                    p[j] = float(((roadGrid - t) * a[j] + t * b[j]) / roadGrid);
                return p;
            }
        Point p;
        for (int j = 0; j < 3; j++)
            p[j] = float((weights[0] * deck.v[0].p[j] + weights[1] * deck.v[1].p[j] +
                          weights[2] * deck.v[2].p[j]) /
                         roadGrid);
        return p;
    }
    void emit(const EdgeCuts &cuts, const std::vector<Face> &pavement, std::vector<Face> &scene, bool layered) {
        for (int e = 0; e < 3; e++)
            for (auto t : cuts.at(edge(e)))
                insert(edgePoint(e, reversed(e) ? roadGrid - t : t));
        std::vector<CDT::V2d<double>> points(ids.size());
        for (auto &[uv, id] : ids)
            points[id] = {double(uv[0]), double(uv[1])};
        CDT::Triangulation<double> triangulation(CDT::VertexInsertionOrder::Auto,
                                                 CDT::IntersectingConstraintEdges::NotAllowed, 0.);
        triangulation.insertVertices(points);
        // Source polygons overlap at material seams. Keep the first seam through
        // a crossing and split collinear constraints at existing lattice points.
        auto orient = [&](unsigned a, unsigned b, unsigned c) {
            const auto &p = points[a], &q = points[b], &r = points[c];
            return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x);
        };
        std::set<CDT::Edge> seams;
        for (auto edge : constraints) {
            unsigned a = edge.v1(), b = edge.v2();
            std::vector<std::pair<double, unsigned>> path;
            for (unsigned i = 0; i < points.size(); i++) {
                if (orient(a, b, i) != 0)
                    continue;
                const auto &p = points[i], &start = points[a], &end = points[b];
                double t = (p.x - start.x) * (end.x - start.x) + (p.y - start.y) * (end.y - start.y);
                double len =
                    (end.x - start.x) * (end.x - start.x) + (end.y - start.y) * (end.y - start.y);
                if (t >= 0 && t <= len)
                    path.emplace_back(t, i);
            }
            std::sort(path.begin(), path.end());
            for (size_t i = 1; i < path.size(); i++) {
                unsigned u = path[i - 1].second, v = path[i].second;
                bool crosses = std::any_of(seams.begin(), seams.end(), [&](auto other) {
                    unsigned x = other.v1(), y = other.v2();
                    return orient(u, v, x) * orient(u, v, y) < 0 &&
                           orient(x, y, u) * orient(x, y, v) < 0;
                });
                if (!crosses)
                    seams.emplace(u, v);
            }
        }
        triangulation.insertEdges(std::vector<CDT::Edge>(seams.begin(), seams.end()));
        triangulation.eraseSuperTriangle();
        for (const auto &tri : triangulation.triangles) {
            Point corners[3];
            RoadXZ mid{};
            for (int j = 0; j < 3; j++) {
                auto p = triangulation.vertices[tri.vertices[j]];
                corners[j] = world(p.x, p.y);
                mid.x += corners[j][0] / 3.;
                mid.z += corners[j][2] / 3.;
            }
            size_t donor = donors.front();
            bool covered = false;
            double best = std::numeric_limits<double>::infinity();
            for (size_t id : donors) {
                const auto &f = pavement[id];
                auto p = footprint(f);
                double sign = side(p[0], p[1], p[2]) > 0 ? 1 : -1;
                if (sign * side(p[0], p[1], mid) >= 0 && sign * side(p[1], p[2], mid) >= 0 &&
                    sign * side(p[2], p[0], mid) >= 0) {
                    if (!covered || f.depthBias > pavement[donor].depthBias)
                        donor = id;
                    covered = true;
                    if (!layered)
                        break;
                    continue;
                }
                double d = nearestEdge(f, mid);
                if (!covered && d < best) {
                    best = d;
                    donor = id;
                }
            }
            Face face = pavement[donor];
            for (int j = 0; j < 3; j++) {
                RoadXZ sample = horizontal(corners[j]);
                if (layered) {
                    const auto &f = pavement[donor];
                    auto p = footprint(f);
                    double sign = side(p[0], p[1], p[2]) > 0 ? 1 : -1;
                    for (int k = 0; k < 3; k++)
                        if (sign * side(p[k], p[(k + 1) % 3], sample) < 0) {
                            Point edge;
                            nearestEdge(f, sample, &edge);
                            sample = horizontal(edge);
                            break;
                        }
                }
                face.v[j] = roadVertex(pavement[donor], sample);
                face.v[j].p = corners[j];
            }
            if (side(horizontal(corners[0]), horizontal(corners[1]), horizontal(corners[2])) > 0)
                std::swap(face.v[1], face.v[2]);
            scene.push_back(face);
        }
        if (!layered)
            return;
        // The whole chart lies on one plane. Clip paint to it once, even
        // where the contact triangulation subdivides a single lane marking.
        for (size_t id : donors) {
            const Face &paint = pavement[id];
            auto patch = intersectRoad(footprint(deck), paint);
            if (area(patch) < 1e-8)
                continue;
            bool overlay = std::any_of(donors.begin(), donors.end(), [&](size_t other) {
                return pavement[other].depthBias > paint.depthBias &&
                       area(intersectRoad(patch, pavement[other])) > 1e-8;
            });
            if (!overlay)
                continue;
            for (size_t k = 2; k < patch.size(); ++k) {
                RoadXZ corners[] = {patch[0], patch[k - 1], patch[k]};
                if (std::abs(side(corners[0], corners[1], corners[2])) < 1e-9)
                    continue;
                Face decal = paint;
                decal.road = false;
                for (int j = 0; j < 3; ++j) {
                    decal.v[j] = roadVertex(paint, corners[j]);
                    decal.v[j].p = roadVertex(deck, corners[j]).p;
                    decal.v[j].p[1] += .0002f * (128 - paint.depthBias);
                }
                if (side(corners[0], corners[1], corners[2]) > 0)
                    std::swap(decal.v[1], decal.v[2]);
                scene.push_back(decal);
            }
        }
    }
};
