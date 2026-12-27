#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

// Which side of its cell a ghost quad lies on (BACKLOG L-93). A quad flat on
// a cell side that touches an opaque ghost is never seen from outside, and
// drawing it fought with the neighbor's face; the glue drops such quads.
namespace lamium::schematic::faces {
struct Vertex { float x, y, z; };
// Sides: 0 west (-x), 1 east (+x), 2 down (-y), 3 up (+y), 4 north (-z), 5 south (+z).
inline constexpr int offsets[6][3] = {{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
// L-186: the ghost tint over block textures by its strength in percent,
// and the offsets an outline edge is drawn again at, across the edge, by
// width (thin, normal, thick): game lines are one pixel wide.
inline constexpr std::array<float, 3> ghostTint(int percent) {
    // From white (0%) toward the full tint (100%, the look before 2026-10-15).
    float t = static_cast<float>(std::clamp(percent, 0, 100)) / 100.f;
    return {1.f - .38f * t, 1.f - .15f * t, 1.f};
}
// Half the width of an outline bar `width` 64ths of a block wide; 0 for
// game lines. Copies of a line at small offsets left visible gaps up close
// (2026-10-15), so wider outlines are square bars.
inline constexpr float barHalfWidth(int width) { return width <= 0 ? 0.f : .0078125f * static_cast<float>(width); }
// The placement assist's aim outline (L-265, maintainer 2026-11-29): as wide
// as the ghost outline setting (0 none, 1 game lines, 2-5 bars 1/64-4/64),
// told apart by its color; with none still game lines. 0: game lines.
inline constexpr float aimBarHalfWidth(int ghostLineWidth) { return barHalfWidth(ghostLineWidth - 1); }
// The share of its cell a ghost is drawn and aimed at (L-424), from the
// size setting in percent.
inline constexpr float ghostScale(int percent) { return percent >= 100 ? 1.f : percent <= 50 ? .5f : static_cast<float>(percent) / 100.f; }
// The other half of a bed, which the game draws as one model from its head:
// `direction` 0-3 is south, west, north, east from foot to head (L-424).
inline constexpr std::array<int, 3> bedPartner(int direction, bool head) {
    constexpr int dx[4] = {0, -1, 0, 1}, dz[4] = {1, 0, -1, 0};
    int const d = direction & 3, sign = head ? -1 : 1;
    return {dx[d] * sign, 0, dz[d] * sign};
}
// Where a ghost's cell lands at `scale`: shrunk about its centre, or for a
// model drawn over two cells (`partner` the offset to the other) about the
// middle of both, so the whole model shrinks as one (L-424).
inline std::pair<std::array<double, 3>, std::array<double, 3>> shrunkCell(std::array<int, 3> cell, std::array<int, 3> partner,
                                                                          double scale) {
    std::array<double, 3> low{}, high{};
    for (int i = 0; i < 3; ++i) {
        double const pivot = cell[i] + .5 + partner[i] * .5;
        low[i] = pivot + (cell[i] - pivot) * scale;
        high[i] = pivot + (cell[i] + 1 - pivot) * scale;
    }
    return {low, high};
}
// Where a shrunk ghost is aimed at (L-424, maintainer 2026-11-28): its
// outline's box `low`-`high` within the cell (cell-relative, 0-1), each side
// at least `thinnest` so a carpet or a button can still be hit, moved as
// `shrunkCell` moves the cell.
inline std::pair<std::array<double, 3>, std::array<double, 3>> aimBox(std::array<double, 3> low, std::array<double, 3> high,
                                                                      std::array<int, 3> cell, std::array<int, 3> partner,
                                                                      double scale, double thinnest = .25) {
    for (int i = 0; i < 3; ++i) {
        if (high[i] - low[i] < thinnest) {
            double const mid = std::clamp((low[i] + high[i]) / 2, thinnest / 2, 1 - thinnest / 2);
            low[i] = mid - thinnest / 2;
            high[i] = mid + thinnest / 2;
        }
        double const pivot = .5 + partner[i] * .5;
        low[i] = cell[i] + pivot + (low[i] - pivot) * scale;
        high[i] = cell[i] + pivot + (high[i] - pivot) * scale;
    }
    return {low, high};
}
// Whether `p` lies inside the box [low, high]: the eye inside a ghost hides
// that ghost and takes it out of the aim (maintainer 2026-11-28), as the
// inside of a block shows nothing.
inline bool insideBox(std::array<double, 3> p, std::array<double, 3> low, std::array<double, 3> high) {
    return p[0] > low[0] && p[0] < high[0] && p[1] > low[1] && p[1] < high[1] && p[2] > low[2] && p[2] < high[2];
}
// Whether a ray from `from` along `along` meets the box [low, high] within
// `reach` blocks: a shrunk ghost is aimed at only where it is drawn, so the
// ray may pass between ghosts (L-424).
inline bool rayMeetsBox(std::array<double, 3> from, std::array<double, 3> along, std::array<double, 3> low,
                        std::array<double, 3> high, double reach) {
    double const length = std::sqrt(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]);
    if (!(length > 0) || !(reach >= 0)) return false;
    double enter = 0, leave = reach;
    for (int i = 0; i < 3; ++i) {
        double const step = along[i] / length;
        if (std::abs(step) < 1e-12) {
            if (from[i] < low[i] || from[i] > high[i]) return false;
            continue;
        }
        double a = (low[i] - from[i]) / step, b = (high[i] - from[i]) / step;
        if (a > b) std::swap(a, b);
        enter = std::max(enter, a);
        leave = std::min(leave, b);
        if (enter > leave) return false;
    }
    return true;
}
// Neighbors' bars share an edge. Coplanar bars of two colors flickered, so a
// stronger mistake's bar is a little wider and encloses the weaker one: wrong
// block (red) over unknown block (orange) over wrong state (yellow) over a
// ghost or missing block (light blue).
inline constexpr int outlineRank(float r, float g, float b) {
    if (b > .5f) return 0;
    if (r > .9f && g < .4f) return 3;
    if (r > .9f && g < .7f) return 2;
    return 1;
}
inline constexpr float rankedBarHalfWidth(int width, int rank) {
    return width <= 0 ? 0.f : barHalfWidth(width) + .002f * static_cast<float>(rank);
}
// An edge by its ends to 1/256 block, so two boxes' copies of one edge match.
// Within a section only the strongest result's copy is drawn; the wider bar
// covers the rest across section borders, where 0.0015 lost to depth precision
// a few blocks away (wrong-state stairs over a missing block, 2026-10-15).
inline std::array<int, 6> edgeKey(std::array<float, 3> p, std::array<float, 3> q) {
    auto at = [](float v) { return static_cast<int>(std::lround(v * 256.f)); };
    return {at(p[0]), at(p[1]), at(p[2]), at(q[0]), at(q[1]), at(q[2])};
}
// The four sides of a square bar around the axis-aligned segment p-q, each
// in both windings (the material may cull either): 32 corners, quads.
inline std::vector<std::array<float, 3>> barQuads(std::array<float, 3> p, std::array<float, 3> q, float half) {
    std::vector<std::array<float, 3>> out;
    float dx = std::abs(q[0] - p[0]), dy = std::abs(q[1] - p[1]), dz = std::abs(q[2] - p[2]);
    int axis = dx >= dy && dx >= dz ? 0 : dy >= dz ? 1 : 2;
    int a = (axis + 1) % 3, b = (axis + 2) % 3;
    constexpr float corner[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
    auto at = [&](std::array<float, 3> base, int c) {
        base[static_cast<size_t>(a)] += corner[c][0] * half;
        base[static_cast<size_t>(b)] += corner[c][1] * half;
        return base;
    };
    out.reserve(32);
    for (int side = 0; side < 4; ++side) {
        int c1 = side, c2 = (side + 1) % 4;
        std::array<std::array<float, 3>, 4> quad{at(p, c1), at(q, c1), at(q, c2), at(p, c2)};
        out.insert(out.end(), quad.begin(), quad.end());
        out.insert(out.end(), quad.rbegin(), quad.rend());
    }
    return out;
}
// The game's face (down, up, north, south, west, east) of the neighbor on
// `side` that looks back at this cell.
inline constexpr unsigned char facingToward(int side) {
    constexpr unsigned char back[6] = {5, 4, 1, 0, 3, 2};
    return side >= 0 && side < 6 ? back[side] : 0;
}
// Whether a point (the camera) lies beyond a cell's side, on its neighbor's
// side of the plane. Of two touching faces near the camera, the one whose
// cell has the camera beyond that side is the one facing it.
inline bool beyond(int side, int x, int y, int z, double px, double py, double pz) {
    int axis = side / 2;
    double c = axis == 0 ? px : axis == 1 ? py : pz;
    int low = axis == 0 ? x : axis == 1 ? y : z;
    return side % 2 ? c > low + 1 : c < low;
}
// The side every vertex of the quad lies on, or -1 (inside the cell, slanted).
inline int sideOf(std::span<Vertex const> quad, int x, int y, int z, float epsilon = 1e-3f) {
    if (quad.empty()) return -1;
    float low[3]{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    for (int side = 0; side < 6; ++side) {
        int axis = side / 2;
        float plane = low[axis] + (side % 2 ? 1.f : 0.f);
        bool flat = true;
        for (auto const& v : quad) {
            float c = axis == 0 ? v.x : axis == 1 ? v.y : v.z;
            if (std::abs(c - plane) > epsilon) { flat = false; break; }
        }
        if (flat) return side;
    }
    return -1;
}
// The area of a quad flat on `side`, measured in that side's plane. Quads on
// one side add up to 1 where a block covers the side entirely.
inline float sideArea(std::span<Vertex const> quad, int side) {
    int axis = side / 2;
    auto at = [&](Vertex const& v, int a) { return a == 0 ? v.x : a == 1 ? v.y : v.z; };
    int u = axis == 0 ? 1 : 0, w = axis == 2 ? 1 : 2;
    float twice = 0;
    for (size_t k = 0; k < quad.size(); ++k) {
        auto const& p = quad[k];
        auto const& q = quad[(k + 1) % quad.size()];
        twice += at(p, u) * at(q, w) - at(q, u) * at(p, w);
    }
    return std::abs(twice) * .5f;
}
// Whether a ghost's quad on a side shared with a neighbor is left out. A
// real opaque full block there hides it. Where the neighbor ghost has a face
// in the same plane (`shared`: an opaque full ghost, or one reaching that
// side) and either cell is next to the camera, only the face toward the
// camera stays (`cameraBeyond`: the camera lies past this side), so the
// plane keeps exactly one face; elsewhere an opaque full ghost hides it.
inline bool dropFace(bool realOpaque, bool ghostOpaque, bool shared, bool nearCamera, bool cameraBeyond) {
    if (realOpaque) return true;
    if (shared && nearCamera) return !cameraBeyond;
    return ghostOpaque;
}
// A see-through ghost's face on a side where the neighbor ghost (this
// placement's or another's) also has a face: the material draws both sides,
// so two faces there fought (L-178 follow-up). Against a solid ghost the
// see-through face goes; two of the same kind drop both, as the game draws
// no face between two glass blocks; two different see-through kinds keep
// one, the one on the positive side (`side` odd).
inline bool dropBlendedFace(bool neighborReaches, bool neighborBlended, bool sameType, int side) {
    if (!neighborReaches) return false;
    if (!neighborBlended || sameType) return true;
    return side % 2 == 0;
}
// Whether a quad with normal `n` at `center` is seen from behind from `eye`;
// never for a quad without a usable normal. P: any point with x, y, z.
template <class P>
bool facesAway(P const& n, P const& center, P const& eye) {
    if (n.x * n.x + n.y * n.y + n.z * n.z < 1e-12f) return false;
    return (eye.x - center.x) * n.x + (eye.y - center.y) * n.y + (eye.z - center.z) * n.z < 0;
}
// Whether a mistake mark's face toward a neighbor is left out: against a
// mark of the same color, or against a ghost that fills that side and is
// drawn opaque, whose own face it would lie on (Depth.h rules 1 and 4). A
// ghost seen through, by its render layer or the opacity, shows the face
// behind it (maintainer 2026-11-30); a shrunk ghost does not cover it (L-424).
inline bool markFaceHidden(bool sameMark, bool ghostFills, bool ghostSeenThrough, bool ghostShrunk) {
    return sameMark || (ghostFills && !ghostSeenThrough && !ghostShrunk);
}
// The order to draw a quad list's quads in for blending: farthest from
// `eye` first, by their centers; equally far quads keep their order.
template <class P>
std::vector<std::uint32_t> farToNear(std::span<P const> positions, P const& eye) {
    std::vector<std::pair<float, std::uint32_t>> far;
    for (size_t q = 0; q + 4 <= positions.size(); q += 4) {
        auto const &a = positions[q], &b = positions[q + 1], &c = positions[q + 2], &d = positions[q + 3];
        float dx = (a.x + b.x + c.x + d.x) * .25f - eye.x, dy = (a.y + b.y + c.y + d.y) * .25f - eye.y,
              dz = (a.z + b.z + c.z + d.z) * .25f - eye.z;
        far.push_back({-(dx * dx + dy * dy + dz * dz), static_cast<std::uint32_t>(q / 4)});
    }
    std::stable_sort(far.begin(), far.end());
    std::vector<std::uint32_t> order;
    order.reserve(far.size());
    for (auto const& f : far) order.push_back(f.second);
    return order;
}
// A part of quad `quad`: each corner as shares of the quad's four corners,
// for every vertex stream.
struct Piece {
    std::uint32_t quad;
    std::array<std::array<float, 4>, 4> corners;
};
inline constexpr Piece wholeQuad(std::uint32_t quad) { return {quad, {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}}; }
// One block's quads cut where another of them meets them, so that far to
// near is a right order. The blended material writes depth for empty texels
// too: a torch's sides reach a texel past each other and above its top, and
// whichever was drawn first hid a strip of the others (L-504). A cut across
// a corner (a triangle) is left out, and so are blocks of many quads.
template <class P>
std::vector<Piece> splitCrossing(std::span<P const> positions) {
    constexpr float near = .004f; // blocks: world positions far out are this coarse
    constexpr size_t mostQuads = 64;
    size_t const quads = positions.size() / 4;
    std::vector<Piece> done;
    if (quads > mostQuads) {
        for (std::uint32_t q = 0; q < quads; ++q) done.push_back(wholeQuad(q));
        return done;
    }
    auto less = [](Vertex a, Vertex b) { return Vertex{a.x - b.x, a.y - b.y, a.z - b.z}; };
    auto dot = [](Vertex a, Vertex b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    // From the first corner: small numbers keep their precision.
    Vertex const base = quads ? Vertex{positions[0].x, positions[0].y, positions[0].z} : Vertex{};
    auto corner = [&](size_t q, size_t k) { auto const& p = positions[q * 4 + k]; return less({p.x, p.y, p.z}, base); };
    struct Plane { Vertex normal, at, u, v; bool flat; };
    std::vector<Plane> planes;
    for (size_t q = 0; q < quads; ++q) {
        Vertex const at = corner(q, 0), u = less(corner(q, 1), at), v = less(corner(q, 3), at);
        Vertex n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        float const length = std::sqrt(dot(n, n));
        bool const flat = length > 1e-6f;
        if (flat) n = {n.x / length, n.y / length, n.z / length};
        planes.push_back({n, at, u, v, flat});
    }
    for (std::uint32_t q = 0; q < quads; ++q) {
        std::vector<Piece> pieces{wholeQuad(q)};
        for (size_t other = 0; planes[q].flat && other < quads; ++other) {
            auto const& plane = planes[other];
            if (other == q || !plane.flat || std::abs(dot(plane.normal, planes[q].normal)) > .999f) continue;
            // Where the other's plane cuts a piece: across the edges b-c and
            // a-d, two corners on each side and neighbors of each other.
            struct Cut { size_t a, b, c, d; float bc, ad; Vertex from, to; };
            auto cutOf = [&](Piece const& piece) -> std::optional<Cut> {
                std::array<Vertex, 4> at{};
                std::array<float, 4> side{};
                for (size_t k = 0; k < 4; ++k) {
                    for (size_t c = 0; c < 4; ++c) {
                        Vertex const p = corner(q, c);
                        float const share = piece.corners[k][c];
                        at[k] = {at[k].x + p.x * share, at[k].y + p.y * share, at[k].z + p.z * share};
                    }
                    side[k] = dot(less(at[k], plane.at), plane.normal);
                }
                for (size_t a = 0; a < 4; ++a) {
                    size_t const b = (a + 1) & 3, c = (a + 2) & 3, d = (a + 3) & 3;
                    if (side[a] <= near || side[b] <= near || side[c] >= -near || side[d] >= -near) continue;
                    float const bc = side[b] / (side[b] - side[c]), ad = side[a] / (side[a] - side[d]);
                    auto between = [&](Vertex p, Vertex r, float t) {
                        return less({p.x + (r.x - p.x) * t, p.y + (r.y - p.y) * t, p.z + (r.z - p.z) * t}, plane.at);
                    };
                    return Cut{a, b, c, d, bc, ad, between(at[a], at[d], ad), between(at[b], at[c], bc)};
                }
                return std::nullopt;
            };
            // Only where the other quad itself reaches this one; then right
            // through, as its hidden strip can lie behind any of the pieces.
            auto const met = cutOf(wholeQuad(q));
            if (!met) continue;
            float low = 0, high = 1;
            for (Vertex const& edge : {plane.u, plane.v}) {
                float const size = std::sqrt(dot(edge, edge));
                float const start = dot(met->from, edge) / size, step = dot(met->to, edge) / size - start;
                if (std::abs(step) < 1e-6f) {
                    if (start < -near || start > size + near) high = -1;
                    continue;
                }
                float const enter = (-near - start) / step, leave = (size + near - start) / step;
                low = std::max(low, std::min(enter, leave));
                high = std::min(high, std::max(enter, leave));
            }
            Vertex const along = less(met->to, met->from);
            if ((high - low) * std::sqrt(dot(along, along)) <= 3 * near) continue;
            for (size_t i = 0, count = pieces.size(); i < count; ++i) {
                Piece const piece = pieces[i];
                auto const cut = cutOf(piece);
                if (!cut) continue;
                Piece one = piece, two = piece;
                for (size_t s = 0; s < 4; ++s) {
                    auto const& from = piece.corners;
                    one.corners[cut->c][s] = two.corners[cut->b][s] = from[cut->b][s] + (from[cut->c][s] - from[cut->b][s]) * cut->bc;
                    one.corners[cut->d][s] = two.corners[cut->a][s] = from[cut->a][s] + (from[cut->d][s] - from[cut->a][s]) * cut->ad;
                }
                pieces[i] = one;
                pieces.push_back(two);
            }
        }
        done.insert(done.end(), pieces.begin(), pieces.end());
    }
    return done;
}
// Whether two quads are wound against each other: the front and the back of
// one face. A material that culls back faces needs both (L-504).
inline bool oppositeWinding(std::span<Vertex const> a, std::span<Vertex const> b) {
    auto normal = [](std::span<Vertex const> q) {
        // By the diagonals, which no repeated corner makes empty.
        float const ux = q[2].x - q[0].x, uy = q[2].y - q[0].y, uz = q[2].z - q[0].z;
        float const vx = q[3].x - q[1].x, vy = q[3].y - q[1].y, vz = q[3].z - q[1].z;
        return Vertex{uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
    };
    if (a.size() != 4 || b.size() != 4) return false;
    Vertex const n = normal(a), m = normal(b);
    return n.x * m.x + n.y * m.y + n.z * m.z < 0;
}
inline bool coveredBy(float area) { return area >= 1.f - 1e-3f; }
// Whether two quads have the same corners, in any order or winding: the
// same face emitted twice (front and back), which a material drawing both
// sides shows as two faces fighting in one plane.
inline bool sameQuad(std::span<Vertex const> a, std::span<Vertex const> b, float epsilon = 1e-4f) {
    if (a.size() != b.size()) return false;
    auto near = [&](Vertex const& p, Vertex const& q) {
        return std::abs(p.x - q.x) <= epsilon && std::abs(p.y - q.y) <= epsilon && std::abs(p.z - q.z) <= epsilon;
    };
    for (auto const* from : {&a, &b}) {
        auto const& other = from == &a ? b : a;
        for (auto const& p : *from) {
            bool found = false;
            for (auto const& q : other) found = found || near(p, q);
            if (!found) return false;
        }
    }
    return true;
}
}
