#pragma once
// The Neon template: turns level geometry into a list of decoration objects.
#include "geometry.hpp"

#include <array>
#include <numbers>

namespace autodeco {

// Game objects used by the template. None of them has a hitbox.
constexpr int kSquare = 211;       // 30x30 plain colour square
constexpr int kGlowStraight = 503; // 30x20 gradient, bright at the bottom
constexpr int kGlowOuter = 504;    // 20x20 corner, bright at the bottom right
constexpr int kGlowInner = 505;    // 30x30 inner corner, bright at bottom and right
constexpr int kGlowRound = 1886;   // 40x40 soft circle
constexpr int kTriangle = 693;     // 30x30 plain triangle, right angle at the bottom right
constexpr int kTriangleWide = 694; // the same, 60x30

enum Channel : int {
    TopCore = 981,
    TopGlow = 982,
    SideCore = 983,
    SideGlow = 984,
    HazardGlow = 985,
    Fill = 986,
};

// Values of the game's "Z layer" property.
constexpr int kLayerB2 = 1;
constexpr int kLayerT1 = 5; // where ordinary blocks and spikes are drawn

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
    std::vector<Rect> keepClear; // areas the dark fill must not cover
    double groundY = 90.0;
};

struct Options {
    bool darkFill = true;
    bool hazardGlow = true;
};

constexpr double kLine = 1.5;          // neon tube thickness
constexpr double kGlowScale = 0.75;
constexpr double kDepth = 20 * kGlowScale;   // how far the glow reaches
constexpr double kInner = 30 * kGlowScale;   // size of the inner corner piece
constexpr double kChunk = 90.0;        // long pieces get culled badly, so split them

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

// The slanted side of a slope, from (ax, ay) to (bx, by), facing (nx, ny).
struct Face {
    double ax, ay, bx, by, nx, ny;
};

inline void addSlope(Slope const& s, bool darkFill, std::vector<Solid>& solids,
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
    faces.push_back({a.first, a.second, b.first, b.second, nx, ny});

    if (darkFill) {
        // Width and height of the slope before it was rotated.
        double w = 2 * (s.quarterTurns % 2 ? hh : hw), h = 2 * (s.quarterTurns % 2 ? hw : hh);
        bool wide = w > h * 1.5;
        out.push_back({wide ? kTriangleWide : kTriangle, cx, cy, w / (wide ? 60 : 30), h / 30,
            90.0 * s.quarterTurns, Fill, kLayerT1, 3, s.flipX, s.flipY});
    }
}

inline void emitFace(Face const& f, std::vector<Piece>& out) {
    double dx = f.bx - f.ax, dy = f.by - f.ay;
    double length = std::hypot(dx, dy);
    double rotation = std::atan2(f.nx, f.ny) * 180 / std::numbers::pi;
    if (rotation < 0) rotation += 360;
    bool top = f.ny > 0;

    chunked(0, length, [&](double at, double len) {
        double x = f.ax + dx * at / length, y = f.ay + dy * at / length;
        out.push_back({kGlowStraight, x + f.nx * kDepth / 2, y + f.ny * kDepth / 2,
            len / 30, kGlowScale, rotation, top ? TopGlow : SideGlow, kLayerB2, 5});
    });
    chunked(0, length, [&](double at, double len) {
        double x = f.ax + dx * at / length, y = f.ay + dy * at / length;
        out.push_back({kSquare, x - f.nx * kLine / 2, y - f.ny * kLine / 2,
            len / 30, kLine / 30, rotation, top ? TopCore : SideCore, kLayerT1, 4});
    });
}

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
    // The ground hides whatever rests on it, but is never outlined itself.
    solids.push_back({{-1e7, -1e7, 1e7, in.groundY}, 0, true});
    std::vector<Face> faces;
    for (auto slope : in.slopes) {
        auto const& r = slope.rect;
        slope.rect = {snap(r.x0), snap(r.y0), snap(r.x1), snap(r.y1)};
        addSlope(slope, options.darkFill, solids, faces, out);
    }

    for (auto const& f : faces) emitFace(f, out);

    auto h = horizontalEdges(solids);
    auto v = verticalEdges(solids);

    struct Ends {
        double trimA = 0, trimB = 0; // glow shortened to make room for inner corners
        bool innerA = false, innerB = false;
        bool floorA = false, floorB = false; // a floor meets this end of a wall
    };
    std::vector<Ends> hEnds(h.size()), vEnds(v.size());

    std::multimap<double, size_t> verticalAt;
    for (size_t i = 0; i < v.size(); ++i) verticalAt.insert({v[i].pos, i});

    for (size_t i = 0; i < h.size(); ++i) {
        for (int end : {-1, 1}) {
            double x = end < 0 ? h[i].a : h[i].b;
            auto [lo, hi] = verticalAt.equal_range(x);
            for (auto it = lo; it != hi; ++it) {
                Edge const& side = v[it->second];
                double near = h[i].out > 0 ? side.b : side.a; // convex corner
                double far = h[i].out > 0 ? side.a : side.b;  // inner corner
                bool top = h[i].out > 0;
                int channel = top ? TopGlow : SideGlow;
                double rotation = cornerRotation(side.out, h[i].out);

                if (side.out == end && std::abs(near - h[i].pos) < kEps) {
                    if (top) vEnds[it->second].floorB = true;
                    out.push_back({kGlowOuter, x + side.out * kDepth / 2, h[i].pos + h[i].out * kDepth / 2,
                        kGlowScale, kGlowScale, rotation, channel, kLayerB2, 5});
                }
                else if (side.out == -end && std::abs(far - h[i].pos) < kEps) {
                    (end < 0 ? hEnds[i].innerA : hEnds[i].innerB) = true;
                    if (top) vEnds[it->second].floorA = true;
                    double hLeft = h[i].b - h[i].a - hEnds[i].trimA - hEnds[i].trimB;
                    auto& ve = vEnds[it->second];
                    double vLeft = side.b - side.a - ve.trimA - ve.trimB;
                    if (hLeft + kEps < kInner || vLeft + kEps < kInner) continue;
                    (end < 0 ? hEnds[i].trimA : hEnds[i].trimB) = kInner;
                    (h[i].out > 0 ? ve.trimA : ve.trimB) = kInner;
                    out.push_back({kGlowInner, x + side.out * kInner / 2, h[i].pos + h[i].out * kInner / 2,
                        kGlowScale, kGlowScale, rotation, channel, kLayerB2, 5});
                }
            }
        }
    }

    for (size_t i = 0; i < h.size(); ++i) {
        Edge const& e = h[i];
        bool top = e.out > 0;
        chunked(e.a + hEnds[i].trimA, e.b - hEnds[i].trimB, [&](double x, double len) {
            out.push_back({kGlowStraight, x, e.pos + e.out * kDepth / 2, len / 30, kGlowScale,
                top ? 0.0 : 180.0, top ? TopGlow : SideGlow, kLayerB2, 5});
        });
        // The tube sits just inside the block; at inner corners it reaches into the neighbour.
        double a = e.a - (hEnds[i].innerA ? kLine : 0), b = e.b + (hEnds[i].innerB ? kLine : 0);
        chunked(a, b, [&](double x, double len) {
            out.push_back({kSquare, x, e.pos - e.out * kLine / 2, len / 30, kLine / 30, 0,
                top ? TopCore : SideCore, kLayerT1, 4});
        });
    }

    for (size_t i = 0; i < v.size(); ++i) {
        Edge const& e = v[i];
        // A step between two floors takes the floor colour, so stairs look like one piece.
        bool riser = vEnds[i].floorA && vEnds[i].floorB;
        chunked(e.a + vEnds[i].trimA, e.b - vEnds[i].trimB, [&](double y, double len) {
            out.push_back({kGlowStraight, e.pos + e.out * kDepth / 2, y, len / 30, kGlowScale,
                e.out > 0 ? 90.0 : 270.0, riser ? TopGlow : SideGlow, kLayerB2, 5});
        });
        chunked(e.a, e.b, [&](double y, double len) {
            out.push_back({kSquare, e.pos - e.out * kLine / 2, y, kLine / 30, len / 30, 0,
                riser ? TopCore : SideCore, kLayerT1, 4});
        });
    }

    if (options.darkFill) {
        std::vector<Rect> holes;
        for (auto const& r : in.keepClear) {
            holes.push_back({snap(r.x0), snap(r.y0), snap(r.x1), snap(r.y1)});
        }
        for (auto const& r : fillRects(blocks, holes)) {
            chunked(r.x0, r.x1, [&](double x, double w) {
                chunked(r.y0, r.y1, [&](double y, double hgt) {
                    out.push_back({kSquare, x, y, w / 30, hgt / 30, 0, Fill, kLayerT1, 3});
                });
            });
        }
    }

    if (options.hazardGlow) {
        for (auto const& z : in.hazards) {
            double scale = std::clamp(std::max(z.width, z.height) / 30, 0.5, 3.0);
            out.push_back({kGlowRound, z.x, z.y, scale, scale, 0, HazardGlow, kLayerB2, 3});
        }
    }

    return out;
}

} // namespace autodeco
