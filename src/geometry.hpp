#pragma once
// Pure geometry, no game headers, so it can be tested on a computer.
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace autodeco {

struct Rect {
    double x0, y0, x1, y1;
};

enum Side : unsigned { Top = 1, Bottom = 2, Left = 4, Right = 8, AllSides = 15 };

// A block occupies area. A slope only offers walls (its two straight legs).
struct Solid {
    Rect rect;
    unsigned sides;
    bool hasArea;
};

// An exposed stretch of wall. Horizontal edge: pos is y, [a, b] is the x range.
// Vertical edge: pos is x, [a, b] is the y range. `out` points away from the solid.
struct Edge {
    double pos, a, b;
    int out;
};

using Intervals = std::vector<std::pair<double, double>>;
constexpr double kEps = 0.01;

inline double snap(double v) {
    return std::round(v * 4.0) / 4.0;
}

inline Intervals unite(Intervals v) {
    std::sort(v.begin(), v.end());
    Intervals out;
    for (auto const& i : v) {
        if (i.second - i.first <= kEps) continue;
        if (!out.empty() && i.first <= out.back().second + kEps) {
            out.back().second = std::max(out.back().second, i.second);
        }
        else out.push_back(i);
    }
    return out;
}

// Both arguments must already be united.
inline Intervals subtract(Intervals const& from, Intervals const& cut) {
    Intervals out;
    size_t j = 0;
    for (auto const& [lo, hi] : from) {
        while (j < cut.size() && cut[j].second <= lo + kEps) ++j;
        double start = lo;
        for (size_t k = j; k < cut.size() && cut[k].first < hi - kEps; ++k) {
            if (cut[k].first > start + kEps) out.push_back({start, cut[k].first});
            start = std::max(start, cut[k].second);
        }
        if (start < hi - kEps) out.push_back({start, hi});
    }
    return out;
}

// Keeps the rectangles that cover a slowly rising line, without rescanning all of them.
class Sweep {
public:
    explicit Sweep(std::vector<Rect> rects) : m_rects(std::move(rects)) {
        std::sort(m_rects.begin(), m_rects.end(), [](Rect const& a, Rect const& b) {
            return a.y0 < b.y0;
        });
    }

    // x ranges of everything covering height y. Calls must use increasing y.
    Intervals at(double y) {
        while (m_next < m_rects.size() && m_rects[m_next].y0 <= y + kEps) {
            m_active.push_back(m_rects[m_next++]);
        }
        std::erase_if(m_active, [y](Rect const& r) { return r.y1 <= y + kEps; });
        Intervals xs;
        xs.reserve(m_active.size());
        for (auto const& r : m_active) xs.push_back({r.x0, r.x1});
        return unite(std::move(xs));
    }

private:
    std::vector<Rect> m_rects;
    std::vector<Rect> m_active;
    size_t m_next = 0;
};

// Exposed top walls: every top side minus whatever sits directly above it.
inline std::vector<Edge> topEdges(std::vector<Solid> const& solids) {
    std::map<double, Intervals> own;
    std::map<double, Intervals> wallsAbove;
    std::vector<Rect> areas;
    for (auto const& s : solids) {
        if (s.sides & Top) own[s.rect.y1].push_back({s.rect.x0, s.rect.x1});
        if (s.hasArea) areas.push_back(s.rect);
        else if (s.sides & Bottom) wallsAbove[s.rect.y0].push_back({s.rect.x0, s.rect.x1});
    }

    Sweep sweep(std::move(areas));
    std::vector<Edge> out;
    for (auto& [y, xs] : own) {
        Intervals cover = sweep.at(y);
        if (auto it = wallsAbove.find(y); it != wallsAbove.end()) {
            cover.insert(cover.end(), it->second.begin(), it->second.end());
            cover = unite(std::move(cover));
        }
        for (auto const& [a, b] : subtract(unite(std::move(xs)), cover)) {
            out.push_back({y, a, b, 1});
        }
    }
    return out;
}

inline std::vector<Solid> mirrored(std::vector<Solid> solids) {
    for (auto& s : solids) {
        s.rect = {s.rect.x0, -s.rect.y1, s.rect.x1, -s.rect.y0};
        unsigned sides = s.sides & (Left | Right);
        if (s.sides & Top) sides |= Bottom;
        if (s.sides & Bottom) sides |= Top;
        s.sides = sides;
    }
    return solids;
}

inline std::vector<Solid> transposed(std::vector<Solid> solids) {
    for (auto& s : solids) {
        s.rect = {s.rect.y0, s.rect.x0, s.rect.y1, s.rect.x1};
        unsigned sides = 0;
        if (s.sides & Top) sides |= Right;
        if (s.sides & Right) sides |= Top;
        if (s.sides & Bottom) sides |= Left;
        if (s.sides & Left) sides |= Bottom;
        s.sides = sides;
    }
    return solids;
}

inline std::vector<Edge> horizontalEdges(std::vector<Solid> const& solids) {
    auto out = topEdges(solids);
    for (auto e : topEdges(mirrored(solids))) out.push_back({-e.pos, e.a, e.b, -1});
    return out;
}

inline std::vector<Edge> verticalEdges(std::vector<Solid> const& solids) {
    return horizontalEdges(transposed(solids));
}

// The union of `blocks` without `holes`, as non-overlapping rectangles.
inline std::vector<Rect> fillRects(std::vector<Rect> const& blocks, std::vector<Rect> const& holes) {
    std::vector<double> ys;
    for (auto const* list : {&blocks, &holes}) {
        for (auto const& r : *list) {
            ys.push_back(r.y0);
            ys.push_back(r.y1);
        }
    }
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());

    Sweep blockSweep(blocks);
    Sweep holeSweep(holes);
    std::map<std::pair<double, double>, double> open;
    std::vector<Rect> out;
    for (size_t i = 0; i + 1 < ys.size(); ++i) {
        double y = ys[i];
        std::map<std::pair<double, double>, double> next;
        for (auto const& range : subtract(blockSweep.at(y), holeSweep.at(y))) {
            auto it = open.find(range);
            if (it == open.end()) next[range] = y;
            else {
                next[range] = it->second;
                open.erase(it);
            }
        }
        for (auto const& [range, start] : open) out.push_back({range.first, start, range.second, y});
        open = std::move(next);
    }
    if (!ys.empty()) {
        for (auto const& [range, start] : open) out.push_back({range.first, start, range.second, ys.back()});
    }
    return out;
}

} // namespace autodeco
