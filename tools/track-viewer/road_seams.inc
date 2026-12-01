// Rebuild the drivable strip and preserve the surrounding scenery. Each station
// shares its cross-section with both neighbours, including the lap closure.
// Subtraction works in XZ; a height check keeps bridges on separate decks.
struct RoadXZ {
    double x, z;
};
using RoadPolygon = std::vector<RoadXZ>;
static double side(RoadXZ a, RoadXZ b, RoadXZ p) {
    return (b.x - a.x) * (p.z - a.z) - (b.z - a.z) * (p.x - a.x);
}
static RoadXZ horizontal(const Point &p) { return {p[0], p[2]}; }
static double area(const RoadPolygon &p) {
    double twice = 0;
    for (size_t i = 2; i < p.size(); i++)
        twice += side(p[0], p[i - 1], p[i]);
    return std::abs(twice) * .5;
}
static RoadPolygon halfPlane(const RoadPolygon &p, RoadXZ a, RoadXZ b, double sign) {
    RoadPolygon out;
    for (size_t i = 0; i < p.size(); i++) {
        auto u = p[i], v = p[(i + 1) % p.size()];
        double x = sign * side(a, b, u), y = sign * side(a, b, v);
        if (x >= 0)
            out.push_back(u);
        if ((x > 0 && y < 0) || (x < 0 && y > 0)) {
            double t = x / (x - y);
            out.push_back({u.x + (v.x - u.x) * t, u.z + (v.z - u.z) * t});
        }
    }
    return out;
}
static void subtractRoad(const Face &f, std::vector<RoadPolygon> &parts) {
    RoadXZ corners[3];
    for (int j = 0; j < 3; j++)
        corners[j] = horizontal(f.v[j].p);
    double det = side(corners[0], corners[1], corners[2]);
    if (std::abs(det) < 1e-10)
        return;
    double sign = det > 0 ? 1 : -1;
    std::vector<RoadPolygon> next;
    for (auto &part : parts) {
        // Avoid splitting a piece along extensions of distant triangle edges.
        auto inside = part;
        for (int j = 0; j < 3 && inside.size() >= 3; j++)
            inside = halfPlane(inside, corners[j], corners[(j + 1) % 3], sign);
        if (area(inside) < 1e-11) {
            next.push_back(std::move(part));
            continue;
        }
        inside = std::move(part);
        for (int j = 0; j < 3 && inside.size() >= 3; j++) {
            auto a = corners[j], b = corners[(j + 1) % 3];
            auto outside = halfPlane(inside, a, b, -sign);
            if (area(outside) > 1e-11)
                next.push_back(std::move(outside));
            inside = halfPlane(inside, a, b, sign);
        }
    }
    parts.swap(next);
}
static double nearestEdge(const Face &f, RoadXZ p, Point *onEdge = nullptr) {
    double best = std::numeric_limits<double>::infinity();
    for (int i = 0; i < 3; i++) {
        const auto &a = f.v[i].p, &b = f.v[(i + 1) % 3].p;
        double dx = b[0] - a[0], dz = b[2] - a[2], length = dx * dx + dz * dz;
        double t = length ? std::clamp(((p.x - a[0]) * dx + (p.z - a[2]) * dz) / length, 0., 1.) : 0;
        double x = a[0] + t * dx, z = a[2] + t * dz,
               dist = (p.x - x) * (p.x - x) + (p.z - z) * (p.z - z);
        if (dist < best) {
            best = dist;
            if (onEdge)
                *onEdge = {float(x), float(a[1] + t * (b[1] - a[1])), float(z)};
        }
    }
    return best;
}
// Reconstruct the road once at import. Shared cross-sections are sampled from
// visible pavement, preserving its crown and camber. Clip the source texture
// triangles to each deck plane, so seams in UVs cannot change the elevation.
static Vertex roadVertex(const Face &f, RoadXZ p) {
    auto a = horizontal(f.v[0].p), b = horizontal(f.v[1].p), c = horizontal(f.v[2].p);
    double det = side(a, b, c), u = side(c, a, p) / det, v = side(a, b, p) / det;
    Vertex out = f.v[0];
    out.p = {float(p.x),
             float(f.v[0].p[1] + u * (f.v[1].p[1] - f.v[0].p[1]) + v * (f.v[2].p[1] - f.v[0].p[1])),
             float(p.z)};
    for (int j = 0; j < 2; j++)
        out.uv[j] += u * (f.v[1].uv[j] - f.v[0].uv[j]) + v * (f.v[2].uv[j] - f.v[0].uv[j]);
    for (int j = 0; j < 4; j++)
        out.color[j] =
            uint8_t(std::clamp(std::lround(f.v[0].color[j] + u * (f.v[1].color[j] - f.v[0].color[j]) +
                                           v * (f.v[2].color[j] - f.v[0].color[j])),
                               0L, 255L));
    return out;
}
static RoadPolygon footprint(const Face &f) {
    return {horizontal(f.v[0].p), horizontal(f.v[1].p), horizontal(f.v[2].p)};
}
static RoadPolygon intersectRoad(RoadPolygon polygon, const Face &face) {
    auto c = footprint(face);
    double sign = side(c[0], c[1], c[2]) > 0 ? 1 : -1;
    for (int j = 0; j < 3 && polygon.size() >= 3; j++)
        polygon = halfPlane(polygon, c[j], c[(j + 1) % 3], sign);
    return polygon;
}
#include "../../external/cdt/include/CDT.h"
#include "road_chart.inc"

static void closeRoadSeams(Source &s) {
    std::vector<Face> pavement, scene;
    for (const auto &f : s.faces) {
        if (f.road) {
            if (area(footprint(f)) > 1e-8)
                pavement.push_back(f);
        } else
            scene.push_back(f);
    }
    struct CrossSection {
        Point rail[3];
    };
    std::vector<CrossSection> sections;
    std::vector<std::vector<RoadPolygon>> shoulders;
    for (const auto &f : pavement)
        shoulders.push_back({footprint(f)});
    for (auto &st : s.stations) {
        CrossSection section;
        for (int lane = -1; lane <= 1; lane++) {
            double angle = st.angle * 6.283185307179586 / 4096;
            double offset = lane * ((lane < 0 ? st.leftWidth : st.rightWidth) + 2.);
            Point p = {float((st.x - sin(angle) * offset) / unitsPerMetre),
                       float(-(st.y + st.crossSlope * offset / 128.) / unitsPerMetre),
                       float(-(st.z + cos(angle) * offset) / unitsPerMetre)};
            double best = std::numeric_limits<double>::infinity(), height = p[1];
            for (const auto &f : pavement) {
                const auto q = horizontal(p);
                Point edge;
                if (std::min({f.v[0].p[0], f.v[1].p[0], f.v[2].p[0]}) > q.x + 4 ||
                    std::max({f.v[0].p[0], f.v[1].p[0], f.v[2].p[0]}) < q.x - 4 ||
                    std::min({f.v[0].p[2], f.v[1].p[2], f.v[2].p[2]}) > q.z + 4 ||
                    std::max({f.v[0].p[2], f.v[1].p[2], f.v[2].p[2]}) < q.z - 4)
                    continue;
                double dist = nearestEdge(f, q, &edge);
                auto c = footprint(f);
                double sign = side(c[0], c[1], c[2]) > 0 ? 1 : -1;
                if (sign * side(c[0], c[1], q) >= 0 && sign * side(c[1], c[2], q) >= 0 &&
                    sign * side(c[2], c[0], q) >= 0) {
                    dist = 0;
                    edge = roadVertex(f, q).p;
                }
                double dy = edge[1] - p[1];
                double score = dist + dy * dy * .2;
                if (std::abs(dy) < 2 && score < best) {
                    best = score;
                    height = edge[1];
                }
            }
            require(std::isfinite(best), "Missing road cross-section");
            p[1] = float(height);
            section.rail[lane + 1] = p;
        }
        sections.push_back(section);
    }
    auto emit = [&](const RoadPolygon &polygon, const Face &texture, const Face &plane, bool road) {
        for (size_t k = 2; k < polygon.size(); k++) {
            Face face = texture;
            face.road = road;
            RoadXZ corners[] = {polygon[0], polygon[k - 1], polygon[k]};
            for (int j = 0; j < 3; j++) {
                face.v[j] = roadVertex(texture, corners[j]);
                face.v[j].p[1] = roadVertex(plane, corners[j]).p[1];
            }
            const double winding =
                side(horizontal(face.v[0].p), horizontal(face.v[1].p), horizontal(face.v[2].p));
            if (std::abs(winding) < 1e-10)
                continue;
            if (winding > 0)
                std::swap(face.v[1], face.v[2]);
            scene.push_back(face);
        }
    };
    EdgeCuts cuts;
    std::vector<RoadChart> charts;
    for (size_t i = 0; i < sections.size(); i++)
        for (int lane = 0; lane < 2; lane++) {
            auto &a = sections[i], &b = sections[(i + 1) % sections.size()];
            Point quad[] = {a.rail[lane], a.rail[lane + 1], b.rail[lane + 1], b.rail[lane]};
            for (int diagonal = 0; diagonal < 2; diagonal++) {
                Face deck{};
                deck.v[0].p = quad[0];
                deck.v[1].p = quad[diagonal + 1];
                deck.v[2].p = quad[diagonal + 2];
                require(area(footprint(deck)) > 1e-7, "Collapsed road section");
                Point lo = deck.v[0].p, hi = lo;
                for (auto &v : deck.v)
                    for (int j = 0; j < 3; j++) {
                        lo[j] = std::min(lo[j], v.p[j]);
                        hi[j] = std::max(hi[j], v.p[j]);
                    }
                charts.emplace_back();
                RoadChart &chart = charts.back();
                chart.deck = deck;
                chart.polygon(footprint(deck));
                for (size_t id = 0; id < pavement.size(); id++) {
                    const Face &f = pavement[id];
                    bool near = true;
                    for (int j = 0; j < 3; j++) {
                        double pad = j == 1 ? 2. : 3.;
                        if (std::min({f.v[0].p[j], f.v[1].p[j], f.v[2].p[j]}) > hi[j] + pad ||
                            std::max({f.v[0].p[j], f.v[1].p[j], f.v[2].p[j]}) < lo[j] - pad)
                            near = false;
                    }
                    if (!near)
                        continue;
                    chart.donors.push_back(id);
                    subtractRoad(deck, shoulders[id]);
                    if (s.layeredPavement) continue;
                    auto intersection = intersectRoad(footprint(deck), f);
                    if (area(intersection) <= 1e-11)
                        continue;
                    chart.polygon(intersection);
                }
                require(!chart.donors.empty(), "No adjacent road material");
                if (s.layeredPavement) {
                    // Lane paint is drawn as a clipped decal. Only boundaries of
                    // the backing surfaces need to subdivide the driving mesh.
                    for (size_t id : chart.donors) {
                        const Face &f = pavement[id];
                        auto patch = intersectRoad(footprint(deck), f);
                        if (area(patch) < 1e-9) continue;
                        std::vector<RoadPolygon> exposed{std::move(patch)};
                        for (size_t other : chart.donors) {
                            if (pavement[other].depthBias > f.depthBias)
                                subtractRoad(pavement[other], exposed);
                            if (exposed.empty()) break;
                        }
                        for (const auto &part : exposed) chart.polygon(part);
                    }
                }
                chart.collectCuts(cuts);
            }
        }
    for (auto &chart : charts)
        chart.emit(cuts, pavement, scene, s.layeredPavement);
    for (size_t id = 0; id < shoulders.size(); id++)
        for (auto &p : shoulders[id])
            emit(p, pavement[id], pavement[id], false);
    s.faces.swap(scene);
}
