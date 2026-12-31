#pragma once
// The Neon template: turns level geometry into a list of decoration objects.
//
// The look, from back to front: a soft glow around every shape and along the ground,
// block bodies that are light in the middle and fade to the main colour at the edges,
// simple patterns in the main colour, and a thin bright outline.
#include "geometry.hpp"

#include <array>
#include <numbers>
#include <set>
#include <unordered_map>

namespace autodeco {

// Game objects used by the template. None of them has a hitbox.
constexpr int kSquare = 211;       // 30x30 plain colour square
constexpr int kGlowStraight = 503; // 30x20 gradient, bright at the bottom
constexpr int kGlowOuter = 504;    // 20x20 quarter circle, bright at the bottom right
constexpr int kGlowInner = 505;    // 30x30 inner corner, bright at bottom and right
constexpr int kGlowRound = 1886;   // 40x40 soft circle
constexpr int kTriangle = 693;     // 30x30 plain triangle, right angle at the bottom right
constexpr int kTriangleWide = 694; // the same, 60x30

enum Channel : int {
    Core = 981,       // outline
    Glow = 982,       // glow around shapes
    Shade = 983,      // edge shading, slope bodies and patterns
    Tint = 984,       // thin line inside slopes
    HazardGlow = 985,
    Fill = 986,       // light middle of block bodies
};

struct Rgb {
    unsigned char r, g, b;
};

struct Preset {
    char const* name;
    Rgb color;
};

constexpr std::array<Preset, 8> kPresets{{
    {"Purple", {180, 0, 215}},
    {"Pink", {235, 20, 150}},
    {"Red", {225, 15, 40}},
    {"Orange", {235, 105, 0}},
    {"Yellow", {215, 170, 0}},
    {"Green", {10, 190, 50}},
    {"Cyan", {0, 165, 215}},
    {"Blue", {25, 70, 235}},
}};

// 0 keeps the colour, 1 turns it white.
inline Rgb whiten(Rgb c, double amount) {
    auto f = [amount](unsigned char v) {
        return static_cast<unsigned char>(std::lround(v + (255 - v) * amount));
    };
    return {f(c.r), f(c.g), f(c.b)};
}

// Values of the game's "Z layer" property, back to front.
constexpr int kLayerB2 = 1;
constexpr int kLayerT1 = 5; // where ordinary blocks and spikes are drawn
constexpr int kLayerT2 = 7;
constexpr int kLayerT3 = 9;

struct Piece {
    int id;
    double x, y, scaleX, scaleY, rotation;
    int channel, zLayer, zOrder;
    bool flipX = false, flipY = false;
};

struct Slope {
    Rect rect;
    int quarterTurns; // clockwise, 0..3
    bool flipX, flipY;
};

struct Hazard {
    double x, y, width, height;
};

struct Input {
    std::vector<Rect> blocks;
    std::vector<Slope> slopes;
    std::vector<Hazard> hazards;
    std::vector<Rect> keepClear; // areas the block bodies and patterns must not cover
    double groundY = 90.0;
};

struct Options {
    bool fill = true;
    bool patterns = true;
    bool hazardGlow = true;
    bool groundGlow = true;
};

constexpr double kLine = 1.5;        // outline thickness
constexpr double kDepth = 20.0;      // how far the outer glow reaches
constexpr double kInner = 30.0;      // size of the inner corner piece
constexpr double kShade = 21.0;      // how far the edge shading reaches into a block
constexpr double kSlopeLine = 7.0;   // how far the line inside a slope is from its face
constexpr double kChunk = 90.0;      // long pieces get culled badly, so split them
constexpr double kGroundMargin = 150.0;

// Calls f(centre, length) for pieces no longer than kChunk.
template <class F>
void chunked(double a, double b, F&& f) {
    if (b - a <= kEps) return;
    int n = static_cast<int>(std::ceil((b - a) / kChunk - 1e-9));
    double len = (b - a) / n;
    for (int i = 0; i < n; ++i) f(a + len * (i + 0.5), len);
}

// Clockwise rotation that turns a corner piece towards the quadrant (sx, sy).
inline double cornerRotation(int sx, int sy) {
    if (sx < 0 && sy > 0) return 0;
    if (sx > 0 && sy > 0) return 90;
    if (sx > 0) return 180;
    return 270;
}

inline double normalized(double degrees) {
    degrees = std::fmod(degrees, 360.0);
    return degrees < 0 ? degrees + 360 : degrees;
}

// A straight bar from (x1, y1) to (x2, y2).
inline Piece bar(double x1, double y1, double x2, double y2, double width, int channel,
    int layer, int order) {
    double dx = x2 - x1, dy = y2 - y1;
    return {kSquare, (x1 + x2) / 2, (y1 + y2) / 2, std::hypot(dx, dy) / 30, width / 30,
        normalized(-std::atan2(dy, dx) * 180 / std::numbers::pi), channel, layer, order};
}

// The slanted side of a slope, from (ax, ay) to (bx, by), facing (nx, ny).
struct Face {
    double ax, ay, bx, by, nx, ny;
};

// Answers "is there a block at this point?" without looking at every block.
class BlockIndex {
public:
    explicit BlockIndex(std::vector<Rect> const& blocks) {
        for (auto const& r : blocks) {
            int i0 = bucket(r.x0), i1 = bucket(r.x1), j0 = bucket(r.y0), j1 = bucket(r.y1);
            if (double(i1 - i0 + 1) * (j1 - j0 + 1) > 64) {
                m_large.push_back(r);
                continue;
            }
            for (int i = i0; i <= i1; ++i) {
                for (int j = j0; j <= j1; ++j) m_buckets[key(i, j)].push_back(r);
            }
        }
    }

    bool contains(double x, double y) const {
        auto inside = [x, y](Rect const& r) {
            return x > r.x0 && x < r.x1 && y > r.y0 && y < r.y1;
        };
        auto it = m_buckets.find(key(bucket(x), bucket(y)));
        if (it != m_buckets.end() && std::any_of(it->second.begin(), it->second.end(), inside)) return true;
        return std::any_of(m_large.begin(), m_large.end(), inside);
    }

private:
    static int bucket(double v) {
        return static_cast<int>(std::floor(v / 90));
    }
    static long long key(int i, int j) {
        return static_cast<long long>(i) * 1000000 + j;
    }
    std::unordered_map<long long, std::vector<Rect>> m_buckets;
    std::vector<Rect> m_large;
};

inline void addSlope(Slope const& s, Options const& options, std::vector<Solid>& solids,
    std::vector<Face>& faces, std::vector<Piece>& out) {
    // Unrotated slope: right angle at the bottom right.
    std::array<std::pair<double, double>, 3> p{{{-1, -1}, {1, -1}, {1, 1}}};
    for (auto& [x, y] : p) {
        if (s.flipX) x = -x;
        if (s.flipY) y = -y;
        for (int i = 0; i < s.quarterTurns; ++i) {
            double old = x;
            x = y;
            y = -old;
        }
    }

    unsigned sides = 0;
    for (auto [i, j] : {std::pair{0, 1}, std::pair{1, 2}}) {
        if (p[i].second == p[j].second) sides |= p[i].second > 0 ? Top : Bottom;
        else sides |= p[i].first > 0 ? Right : Left;
    }
    solids.push_back({s.rect, sides, false});

    double cx = (s.rect.x0 + s.rect.x1) / 2, cy = (s.rect.y0 + s.rect.y1) / 2;
    double hw = (s.rect.x1 - s.rect.x0) / 2, hh = (s.rect.y1 - s.rect.y0) / 2;
    auto world = [&](int i) {
        return std::pair{cx + p[i].first * hw, cy + p[i].second * hh};
    };
    auto a = world(0), corner = world(1), b = world(2);
    double dx = b.first - a.first, dy = b.second - a.second;
    double length = std::hypot(dx, dy);
    if (length <= kEps) return;

    double nx = -dy / length, ny = dx / length;
    if (nx * (corner.first - a.first) + ny * (corner.second - a.second) > 0) {
        nx = -nx;
        ny = -ny;
    }
    double rotation = normalized(std::atan2(nx, ny) * 180 / std::numbers::pi);
    faces.push_back({a.first, a.second, b.first, b.second, nx, ny});

    // Outer glow and outline along the slanted side.
    chunked(0, length, [&](double at, double len) {
        double x = a.first + dx * at / length, y = a.second + dy * at / length;
        out.push_back({kGlowStraight, x + nx * kDepth / 2, y + ny * kDepth / 2,
            len / 30, kDepth / 20, rotation, Glow, kLayerB2, 5});
        out.push_back({kSquare, x - nx * kLine / 2, y - ny * kLine / 2,
            len / 30, kLine / 30, rotation, Core, kLayerT3, 5});
    });

    // The body is in the main colour, like the edges of the blocks around it.
    if (options.fill) {
        // Width and height of the slope before it was rotated.
        double w = 2 * (s.quarterTurns % 2 ? hh : hw), h = 2 * (s.quarterTurns % 2 ? hw : hh);
        bool wide = w > h * 1.5;
        out.push_back({wide ? kTriangleWide : kTriangle, cx, cy, w / (wide ? 60 : 30), h / 30,
            90.0 * s.quarterTurns, Shade, kLayerT1, 4, s.flipX, s.flipY});
    }

    // A thin line parallel to the face, ending before it reaches the other two sides.
    if (options.patterns) {
        double altitude = std::abs(dx * (corner.second - a.second) - dy * (corner.first - a.first)) / length;
        double t = altitude > kEps ? kSlopeLine / altitude : 1;
        double trim = 3 / length;
        if (t + 2 * trim < 0.8) {
            auto towardsCorner = [&](std::pair<double, double> from) {
                return std::pair{from.first + (corner.first - from.first) * t,
                    from.second + (corner.second - from.second) * t};
            };
            auto from = towardsCorner(a), to = towardsCorner(b);
            double ux = to.first - from.first, uy = to.second - from.second;
            double shrink = 3 / std::hypot(ux, uy);
            out.push_back(bar(from.first + ux * shrink, from.second + uy * shrink,
                to.first - ux * shrink, to.second - uy * shrink, 1.5, Tint, kLayerT3, 3));
        }
    }
}

// Closes the gap between the glows of two sides that meet at (px, py). `from` is the outward
// direction of one side and `sweep` the turn to the other one, both in radians.
inline void addBend(double px, double py, double from, double sweep, std::vector<Piece>& out) {
    double const quarter = std::numbers::pi / 2;
    if (std::abs(std::abs(sweep) - quarter) < 0.02) {
        double middle = from + sweep / 2, reach = kDepth * std::numbers::sqrt2 / 2;
        out.push_back({kGlowOuter, px + std::cos(middle) * reach, py + std::sin(middle) * reach,
            kDepth / 20, kDepth / 20, normalized(135 - middle * 180 / std::numbers::pi),
            Glow, kLayerB2, 5});
        return;
    }
    // Any other angle gets a soft circle. It has no straight edges that could show.
    out.push_back({kGlowRound, px, py, kDepth / 20, kDepth / 20, 0, Glow, kLayerB2, 5});
}

// ---- patterns ----------------------------------------------------------------

using Cell = std::pair<int, int>; // column and row of the 30x30 editor grid

// Grid cells that are completely inside a block and not needed by anything else.
inline std::set<Cell> freeCells(std::vector<Rect> const& blocks, std::vector<Rect> const& keepClear,
    double groundY) {
    std::set<Cell> cells;
    for (auto const& r : blocks) {
        int i0 = static_cast<int>(std::ceil(r.x0 / 30 - 0.01));
        int i1 = static_cast<int>(std::floor(r.x1 / 30 + 0.01));
        int j0 = static_cast<int>(std::ceil((r.y0 - groundY) / 30 - 0.01));
        int j1 = static_cast<int>(std::floor((r.y1 - groundY) / 30 + 0.01));
        for (int i = i0; i < i1; ++i) {
            for (int j = j0; j < j1; ++j) cells.insert({i, j});
        }
    }
    for (auto const& r : keepClear) {
        int i0 = static_cast<int>(std::floor(r.x0 / 30 + 0.01));
        int i1 = static_cast<int>(std::ceil(r.x1 / 30 - 0.01));
        int j0 = static_cast<int>(std::floor((r.y0 - groundY) / 30 + 0.01));
        int j1 = static_cast<int>(std::ceil((r.y1 - groundY) / 30 - 0.01));
        for (int i = i0; i < i1; ++i) {
            for (int j = j0; j < j1; ++j) cells.erase({i, j});
        }
    }
    return cells;
}

// Which side of the level a pattern prefers to start from.
enum class From { BottomLeft, BottomRight, TopLeft, OddColumns };

// Places a pattern of size w x h cells wherever it fits, never touching one of its own kind.
template <class F>
void placePattern(std::set<Cell>& cells, int w, int h, From from, F&& draw) {
    std::set<Cell> used;
    std::vector<Cell> order(cells.begin(), cells.end()); // left to right, bottom to top
    std::stable_sort(order.begin(), order.end(), [from](Cell const& a, Cell const& b) {
        if (from == From::BottomRight) return a.first > b.first;
        if (from == From::TopLeft) return a.first == b.first && a.second > b.second;
        if (from == From::OddColumns) return (a.first & 1) > (b.first & 1);
        return false;
    });
    for (auto [i, j] : order) {
        bool fits = true;
        for (int x = -1; x <= w && fits; ++x) {
            for (int y = -1; y <= h && fits; ++y) {
                bool inside = x >= 0 && x < w && y >= 0 && y < h;
                if (inside && !cells.count({i + x, j + y})) fits = false;
                if (used.count({i + x, j + y})) fits = false;
            }
        }
        if (!fits) continue;
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y) {
                cells.erase({i + x, j + y});
                used.insert({i + x, j + y});
            }
        }
        draw(i, j);
    }
}

inline void addPatterns(Input const& in, std::vector<Rect> const& blocks,
    std::vector<Rect> const& keepClear, std::vector<Piece>& out) {
    auto cells = freeCells(blocks, keepClear, in.groundY);
    auto origin = [&](int i, int j) {
        return std::pair{i * 30.0, in.groundY + j * 30.0};
    };
    auto line = [&](double x1, double y1, double x2, double y2, double width) {
        out.push_back(bar(x1, y1, x2, y2, width, Shade, kLayerT3, 3));
    };
    // Two slanted arms with a thin line along each, as a shape of 60 x 30 pointing up.
    // `turned` lays it on its side (30 x 60, pointing right).
    auto chevron = [&](int i, int j, bool turned) {
        auto [x0, y0] = origin(i, j);
        auto segment = [&](double u1, double v1, double u2, double v2, double width) {
            if (turned) line(x0 + v1, y0 + 60 - u1, x0 + v2, y0 + 60 - u2, width);
            else line(x0 + u1, y0 + v1, x0 + u2, y0 + v2, width);
        };
        for (bool right : {false, true}) {
            auto u = [right](double v) { return right ? 60 - v : v; };
            segment(u(11), 6, u(27), 22, 5.5);
            segment(u(4), 6, u(20), 22, 1.5);
        }
    };

    // A stack of bars, narrower towards the top.
    placePattern(cells, 2, 2, From::BottomRight, [&](int i, int j) {
        auto [x0, y0] = origin(i, j);
        double const bars[][3] = {{46, 6, 20}, {36, 23, 35}, {27, 38, 47}, {18, 50, 55}};
        for (auto const& [width, low, high] : bars) {
            line(x0 + 30 - width / 2, y0 + (low + high) / 2, x0 + 30 + width / 2,
                y0 + (low + high) / 2, high - low);
        }
    });
    placePattern(cells, 1, 2, From::TopLeft, [&](int i, int j) { chevron(i, j, true); });
    placePattern(cells, 2, 1, From::OddColumns, [&](int i, int j) { chevron(i, j, false); });
    // A small zigzag line in some of the cells that are left.
    placePattern(cells, 1, 1, From::BottomLeft, [&](int i, int j) {
        auto [x0, y0] = origin(i, j);
        double const points[][2] = {{6, 6}, {11, 6}, {17, 12}, {11, 18}, {17, 24}, {22, 24}};
        for (int k = 0; k + 1 < 6; ++k) {
            line(x0 + points[k][0], y0 + points[k][1], x0 + points[k + 1][0],
                y0 + points[k + 1][1], 1.8);
        }
    });
}

// ---- the template ------------------------------------------------------------

inline std::vector<Piece> buildNeon(Input const& in, Options const& options) {
    std::vector<Piece> out;

    std::vector<Solid> solids;
    std::vector<Rect> blocks;
    for (auto const& r : in.blocks) {
        Rect s{snap(r.x0), snap(r.y0), snap(r.x1), snap(r.y1)};
        if (s.x1 - s.x0 <= kEps || s.y1 - s.y0 <= kEps) continue;
        blocks.push_back(s);
        solids.push_back({s, AllSides, true});
    }
    std::vector<Rect> keepClear;
    for (auto const& r : in.keepClear) {
        keepClear.push_back({snap(r.x0), snap(r.y0), snap(r.x1), snap(r.y1)});
    }
    // The ground hides whatever rests on it, but is never outlined itself.
    solids.push_back({{-1e7, -1e7, 1e7, in.groundY}, 0, true});

    std::vector<Slope> slopes;
    std::vector<Face> faces;
    for (auto slope : in.slopes) {
        auto const& r = slope.rect;
        slope.rect = {snap(r.x0), snap(r.y0), snap(r.x1), snap(r.y1)};
        slopes.push_back(slope);
        addSlope(slope, options, solids, faces, out);
    }

    auto h = horizontalEdges(solids);
    auto v = verticalEdges(solids);

    // Ground that is free gets a glow of its own. It takes part in the corners below, so it
    // joins the walls standing on it. Ground under a shape only gets the inside shading.
    size_t const shapeEdges = h.size();
    Intervals covered;
    {
        Intervals onGround;
        double minX = 1e18, maxX = -1e18;
        auto extend = [&](double a, double b) {
            minX = std::min(minX, a);
            maxX = std::max(maxX, b);
        };
        for (auto const& r : blocks) {
            extend(r.x0, r.x1);
            if (r.y0 <= in.groundY + kEps && r.y1 > in.groundY + kEps) onGround.push_back({r.x0, r.x1});
        }
        covered = unite(onGround);
        for (auto const& s : slopes) {
            extend(s.rect.x0, s.rect.x1);
            if (s.rect.y0 <= in.groundY + kEps) onGround.push_back({s.rect.x0, s.rect.x1});
        }
        for (auto const& z : in.hazards) extend(z.x - z.width / 2, z.x + z.width / 2);

        if (options.groundGlow && minX < maxX) {
            Intervals whole{{snap(minX - kGroundMargin), snap(maxX + kGroundMargin)}};
            for (auto const& [a, b] : subtract(whole, unite(onGround))) h.push_back({in.groundY, a, b, 1});
        }
    }

    // Where a slope bends away from a flat side or another slope, the gap in the glow is closed.
    // Glow is drawn without blending, so overlapping pieces never get brighter than the colour.
    std::multimap<std::pair<double, double>, size_t> faceEnds;
    for (size_t i = 0; i < faces.size(); ++i) {
        faceEnds.insert({{faces[i].ax, faces[i].ay}, i});
        faceEnds.insert({{faces[i].bx, faces[i].by}, i});
    }
    std::set<std::pair<double, double>> joined;
    // (tx, ty) points from the shared point along the neighbour, (nx, ny) is its outward side.
    auto join = [&](double px, double py, double nx, double ny, double tx, double ty, size_t skip) {
        auto [lo, hi] = faceEnds.equal_range({px, py});
        for (auto it = lo; it != hi; ++it) {
            Face const& f = faces[it->second];
            if (it->second == skip || tx * f.nx + ty * f.ny > -1e-6) continue; // not bending outwards
            if (!joined.insert({px, py}).second) continue;
            double from = std::atan2(f.ny, f.nx);
            double sweep = std::remainder(std::atan2(ny, nx) - from, 2 * std::numbers::pi);
            addBend(px, py, from, sweep, out);
        }
    };
    size_t const none = faces.size();
    for (auto const& e : h) {
        join(e.a, e.pos, 0, e.out, 1, 0, none);
        join(e.b, e.pos, 0, e.out, -1, 0, none);
    }
    for (auto const& e : v) {
        join(e.pos, e.a, e.out, 0, 0, 1, none);
        join(e.pos, e.b, e.out, 0, 0, -1, none);
    }
    for (size_t i = 0; i < faces.size(); ++i) {
        Face const& g = faces[i];
        double length = std::hypot(g.bx - g.ax, g.by - g.ay);
        double tx = (g.bx - g.ax) / length, ty = (g.by - g.ay) / length;
        join(g.ax, g.ay, g.nx, g.ny, tx, ty, i);
        join(g.bx, g.by, g.nx, g.ny, -tx, -ty, i);
    }

    // For each side of the blocks: position of the side -> the stretches blocks have there.
    BlockIndex index(blocks);
    std::map<double, Intervals> tops, bottoms, rights, lefts;
    for (auto const& r : blocks) {
        tops[r.y1].push_back({r.x0, r.x1});
        bottoms[r.y0].push_back({r.x0, r.x1});
        rights[r.x1].push_back({r.y0, r.y1});
        lefts[r.x0].push_back({r.y0, r.y1});
    }
    for (auto* sides : {&tops, &bottoms, &rights, &lefts}) {
        for (auto& [pos, list] : *sides) list = unite(std::move(list));
    }
    // The parts of an edge that belong to blocks. Slopes are not shaded.
    auto backed = [](std::map<double, Intervals> const& sides, Edge const& e) {
        auto it = sides.find(e.pos);
        if (it == sides.end()) return Intervals{};
        Intervals whole{{e.a, e.b}};
        return subtract(whole, subtract(whole, it->second));
    };

    // Blocks touching a straight side of a slope have no edge there, but they fade to the
    // main colour all the same, because that is the colour of the slope.
    if (options.fill) {
        for (auto const& slope : solids) {
            if (slope.hasArea) continue;
            Rect const& r = slope.rect;
            auto side = [&](unsigned bit, std::map<double, Intervals> const& blockSides, double pos,
                            double a, double b, bool vertical, double outward) {
                if (!(slope.sides & bit)) return;
                Intervals const touching = backed(blockSides, {pos, a, b, 1});
                for (auto const& [from, to] : touching) {
                    double mid = (from + to) / 2, deep = pos + outward * (kShade - 0.5);
                    bool thick = vertical ? index.contains(deep, mid) : index.contains(mid, deep);
                    double depth = thick ? kShade : kShade / 2;
                    double rotation = vertical ? (outward < 0 ? 270 : 90) : (outward < 0 ? 180 : 0);
                    chunked(from, to, [&](double at, double len) {
                        double across = pos + outward * depth / 2;
                        out.push_back({kGlowStraight, vertical ? across : at, vertical ? at : across,
                            len / 30, depth / 20, rotation, Shade, kLayerT2, 1});
                    });
                }
            };
            side(Left, rights, r.x0, r.y0, r.y1, true, -1);
            side(Right, lefts, r.x1, r.y0, r.y1, true, 1);
            side(Bottom, tops, r.y0, r.x0, r.x1, false, -1);
            side(Top, bottoms, r.y1, r.x0, r.x1, false, 1);
        }
    }

    struct Ends {
        double trimA = 0, trimB = 0; // glow shortened to make room for inner corners
        bool innerA = false, innerB = false;
    };
    std::vector<Ends> hEnds(h.size()), vEnds(v.size());

    std::multimap<double, size_t> verticalAt;
    for (size_t i = 0; i < v.size(); ++i) verticalAt.insert({v[i].pos, i});

    for (size_t i = 0; i < h.size(); ++i) {
        bool ground = i >= shapeEdges;
        for (int end : {-1, 1}) {
            double x = end < 0 ? h[i].a : h[i].b;
            auto [lo, hi] = verticalAt.equal_range(x);
            for (auto it = lo; it != hi; ++it) {
                Edge const& side = v[it->second];
                double near = h[i].out > 0 ? side.b : side.a; // convex corner
                double far = h[i].out > 0 ? side.a : side.b;  // inner corner
                double rotation = cornerRotation(side.out, h[i].out);

                if (!ground && side.out == end && std::abs(near - h[i].pos) < kEps) {
                    out.push_back({kGlowOuter, x + side.out * kDepth / 2, h[i].pos + h[i].out * kDepth / 2,
                        kDepth / 20, kDepth / 20, rotation, Glow, kLayerB2, 5});
                }
                else if (side.out == -end && std::abs(far - h[i].pos) < kEps) {
                    (end < 0 ? hEnds[i].innerA : hEnds[i].innerB) = true;
                    // Shading in the block diagonally behind the corner.
                    if (!ground && options.fill
                        && index.contains(x - side.out, h[i].pos - h[i].out)) {
                        out.push_back({kGlowOuter, x - side.out * kShade / 2,
                            h[i].pos - h[i].out * kShade / 2, kShade / 20, kShade / 20,
                            cornerRotation(-side.out, -h[i].out), Shade, kLayerT2, 1});
                    }
                    double hLeft = h[i].b - h[i].a - hEnds[i].trimA - hEnds[i].trimB;
                    auto& ve = vEnds[it->second];
                    double vLeft = side.b - side.a - ve.trimA - ve.trimB;
                    if (hLeft + kEps < kInner || vLeft + kEps < kInner) continue;
                    (end < 0 ? hEnds[i].trimA : hEnds[i].trimB) = kInner;
                    (h[i].out > 0 ? ve.trimA : ve.trimB) = kInner;
                    out.push_back({kGlowInner, x + side.out * kInner / 2, h[i].pos + h[i].out * kInner / 2,
                        kInner / 30, kInner / 30, rotation, Glow, kLayerB2, 5});
                }
            }
        }
    }

    // How deep the shading may go before it would come out of the other side.
    std::multimap<double, size_t> horizontalAt;
    for (size_t i = 0; i < shapeEdges; ++i) horizontalAt.insert({h[i].pos, i});
    auto depthBehind = [](std::vector<Edge> const& edges, std::multimap<double, size_t> const& at,
        Edge const& e) {
        double depth = kShade;
        auto from = at.lower_bound(e.out > 0 ? e.pos - kShade : e.pos + kEps);
        auto to = at.upper_bound(e.out > 0 ? e.pos - kEps : e.pos + kShade);
        for (auto it = from; it != to; ++it) {
            Edge const& other = edges[it->second];
            if (other.out == e.out || other.a >= e.b - kEps || other.b <= e.a + kEps) continue;
            depth = std::min(depth, std::abs(e.pos - other.pos));
        }
        return depth;
    };

    for (size_t i = 0; i < h.size(); ++i) {
        Edge const& e = h[i];
        chunked(e.a + hEnds[i].trimA, e.b - hEnds[i].trimB, [&](double x, double len) {
            out.push_back({kGlowStraight, x, e.pos + e.out * kDepth / 2, len / 30, kDepth / 20,
                e.out > 0 ? 0.0 : 180.0, Glow, kLayerB2, 5});
        });
        if (i >= shapeEdges) continue; // the ground has its own line

        if (options.fill) {
            double depth = depthBehind(h, horizontalAt, e);
            for (auto const& [from, to] : backed(e.out > 0 ? tops : bottoms, e)) {
                chunked(from, to, [&](double x, double len) {
                    out.push_back({kGlowStraight, x, e.pos - e.out * depth / 2, len / 30, depth / 20,
                        e.out > 0 ? 180.0 : 0.0, Shade, kLayerT2, 1});
                });
            }
        }
        // The outline sits just inside the block; at inner corners it reaches into the neighbour.
        double a = e.a - (hEnds[i].innerA ? kLine : 0), b = e.b + (hEnds[i].innerB ? kLine : 0);
        chunked(a, b, [&](double x, double len) {
            out.push_back({kSquare, x, e.pos - e.out * kLine / 2, len / 30, kLine / 30, 0,
                Core, kLayerT3, 5});
        });
    }

    for (size_t i = 0; i < v.size(); ++i) {
        Edge const& e = v[i];
        chunked(e.a + vEnds[i].trimA, e.b - vEnds[i].trimB, [&](double y, double len) {
            out.push_back({kGlowStraight, e.pos + e.out * kDepth / 2, y, len / 30, kDepth / 20,
                e.out > 0 ? 90.0 : 270.0, Glow, kLayerB2, 5});
        });
        if (options.fill) {
            double depth = depthBehind(v, verticalAt, e);
            for (auto const& [from, to] : backed(e.out > 0 ? rights : lefts, e)) {
                chunked(from, to, [&](double y, double len) {
                    out.push_back({kGlowStraight, e.pos - e.out * depth / 2, y, len / 30, depth / 20,
                        e.out > 0 ? 270.0 : 90.0, Shade, kLayerT2, 1});
                });
            }
        }
        chunked(e.a, e.b, [&](double y, double len) {
            out.push_back({kSquare, e.pos - e.out * kLine / 2, y, kLine / 30, len / 30, 0,
                Core, kLayerT3, 5});
        });
    }

    if (options.fill) {
        // Shading where a block stands on the ground.
        for (auto const& [from, to] : covered) {
            chunked(from, to, [&](double x, double len) {
                out.push_back({kGlowStraight, x, in.groundY + kShade / 2, len / 30, kShade / 20,
                    0, Shade, kLayerT2, 1});
            });
        }
        for (auto const& r : fillRects(blocks, keepClear)) {
            chunked(r.x0, r.x1, [&](double x, double w) {
                chunked(r.y0, r.y1, [&](double y, double hgt) {
                    // A hair larger than needed, so no seam shows between neighbours.
                    out.push_back({kSquare, x, y, (w + 0.5) / 30, (hgt + 0.5) / 30, 0, Fill, kLayerT1, 3});
                });
            });
        }
    }

    if (options.patterns) addPatterns(in, blocks, keepClear, out);

    if (options.hazardGlow) {
        for (auto const& z : in.hazards) {
            double scale = std::clamp(std::max(z.width, z.height) / 30, 0.5, 3.0);
            out.push_back({kGlowRound, z.x, z.y, scale, scale, 0, HazardGlow, kLayerB2, 3});
        }
    }

    return out;
}

} // namespace autodeco
