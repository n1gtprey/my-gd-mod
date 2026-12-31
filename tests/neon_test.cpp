// Run on a computer: g++ -std=c++23 -O2 tests/neon_test.cpp -o /tmp/neon_test && /tmp/neon_test
#include "../src/levelstring.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>

using namespace autodeco;

#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static Rect cell(int i, int j) {
    return {i * 30.0, 90 + j * 30.0, i * 30.0 + 30, 90 + j * 30.0 + 30};
}

static Options const kBare{.patterns = false, .groundGlow = false};

static int count(std::vector<Piece> const& p, int id, int channel = 0) {
    int n = 0;
    for (auto const& x : p) n += x.id == id && (!channel || x.channel == channel);
    return n;
}

static int outlines(std::vector<Piece> const& p) {
    return count(p, kSquare, Core);
}

static double length(std::vector<Edge> const& edges) {
    double sum = 0;
    for (auto const& e : edges) sum += e.b - e.a;
    return sum;
}

int main() {
    {   // one floating block
        auto p = buildNeon({.blocks = {cell(0, 2)}}, kBare);
        CHECK(outlines(p) == 4);
        CHECK(count(p, kGlowStraight, Glow) == 4);
        CHECK(count(p, kGlowOuter, Glow) == 4);
        CHECK(count(p, kGlowInner) == 0);
        CHECK(count(p, kGlowStraight, Shade) == 4);
        CHECK(count(p, kSquare, Fill) == 1);
    }
    {   // a row merges into one outline
        auto p = buildNeon({.blocks = {cell(0, 2), cell(1, 2), cell(2, 2)}}, kBare);
        CHECK(outlines(p) == 4);
        CHECK(count(p, kSquare, Fill) == 1);
    }
    {   // duplicates change nothing
        auto a = buildNeon({.blocks = {cell(0, 2)}}, {});
        auto b = buildNeon({.blocks = {cell(0, 2), cell(0, 2)}}, {});
        CHECK(a.size() == b.size());
    }
    {   // resting on the ground: no bottom outline, but the shading is there
        auto p = buildNeon({.blocks = {cell(0, 0)}}, kBare);
        CHECK(outlines(p) == 3);
        CHECK(count(p, kGlowOuter, Glow) == 2);
        CHECK(count(p, kGlowStraight, Shade) == 4);
    }
    {   // the ground glows on both sides of a shape and joins its walls
        auto p = buildNeon({.blocks = {cell(0, 0)}}, {.patterns = false});
        CHECK(count(p, kGlowInner, Glow) == 2);
        double ground = 0;
        for (auto const& x : p) {
            if (x.id == kGlowStraight && x.channel == Glow && x.rotation == 0 && x.y == 100) {
                ground += x.scaleX * 30;
                CHECK(x.x < 0 || x.x > 30);
            }
        }
        CHECK(ground == 2 * (kGroundMargin - kInner));
        CHECK(outlines(p) == 3);
    }
    {   // a step makes one inner corner, outside and inside
        auto p = buildNeon({.blocks = {cell(0, 0), cell(1, 0), cell(1, 1)}}, kBare);
        CHECK(count(p, kGlowInner) == 1);
        for (auto const& x : p) {
            if (x.id == kGlowInner) {
                CHECK(x.rotation == 0);
                CHECK(x.x == 30 - kInner / 2 && x.y == 120 + kInner / 2);
            }
            if (x.id == kGlowOuter && x.channel == Shade) {
                CHECK(x.rotation == 180); // down and right of the corner, into the block
                CHECK(x.x == 30 + kShade / 2 && x.y == 120 - kShade / 2);
            }
        }
        CHECK(count(p, kGlowOuter, Shade) == 1);
    }
    {   // shading does not come out of the far side of a thin platform
        auto p = buildNeon({.blocks = {{0, 150, 90, 165}}}, kBare);
        for (auto const& x : p) {
            if (x.id != kGlowStraight || x.channel != Shade) continue;
            if (x.rotation == 0 || x.rotation == 180) CHECK(x.scaleY * 20 == 15);
        }
    }
    {   // the fill leaves a hole for a spike inside a block
        Input in{.blocks = {cell(0, 2)}, .keepClear = {{0, 150, 30, 165}}};
        auto rects = fillRects(in.blocks, in.keepClear);
        CHECK(rects.size() == 1);
        CHECK(rects[0].y1 == 150 || rects[0].y0 == 165);
    }
    {   // a slope against a block hides the shared wall
        Input in{.blocks = {cell(1, 0)}, .slopes = {{cell(0, 0), 0, false, false}}};
        auto p = buildNeon(in, kBare);
        CHECK(outlines(p) == 3); // slope face, block top, block right
    }
    {   // every slope orientation: one triangle and a line inside it
        for (int turns = 0; turns < 4; ++turns) {
            for (bool fx : {false, true}) {
                for (bool fy : {false, true}) {
                    Rect box = cell(0, 3);
                    auto p = buildNeon({.slopes = {{box, turns, fx, fy}}}, kBare);
                    CHECK(outlines(p) == 3);
                    CHECK(count(p, kTriangle, Shade) == 1);
                    auto q = buildNeon({.slopes = {{box, turns, fx, fy}}}, {.groundGlow = false});
                    CHECK(count(q, kSquare, Tint) == 1);
                    for (auto const& x : q) {
                        if (x.id != kSquare || x.channel != Tint) continue;
                        CHECK(x.x > box.x0 && x.x < box.x1 && x.y > box.y0 && x.y < box.y1);
                    }
                }
            }
        }
    }
    {   // a bend gets a soft circle, and the block beside a slope fades towards it
        Input in{.blocks = {cell(1, 0)}, .slopes = {{cell(0, 0), 0, false, false}}};
        auto p = buildNeon(in, kBare);
        CHECK(count(p, kGlowRound, Glow) == 1);
        for (auto const& x : p) if (x.id == kGlowRound) CHECK(x.x == 30 && x.y == 120);
        int beside = 0;
        for (auto const& x : p) {
            if (x.id == kGlowStraight && x.channel == Shade && x.rotation == 90) {
                ++beside;
                CHECK(x.x == 30 + kShade / 2 && x.y == 105);
            }
        }
        CHECK(beside == 1);
    }
    {   // a floating slope: a soft circle at each tip, a quarter at the right angle
        auto p = buildNeon({.slopes = {{cell(0, 3), 0, false, false}}}, kBare);
        CHECK(count(p, kGlowOuter, Glow) == 1);
        CHECK(count(p, kGlowRound, Glow) == 2);
        CHECK(count(p, kGlowStraight, Glow) == 3);
    }
    {   // wide slopes use the wide triangle, also when turned on their side
        auto flat = buildNeon({.slopes = {{{0, 90, 60, 120}, 0, false, false}}}, kBare);
        auto turned = buildNeon({.slopes = {{{0, 90, 30, 150}, 1, false, false}}}, kBare);
        for (auto const& p : {flat, turned}) {
            CHECK(count(p, kTriangleWide) == 1);
            for (auto const& x : p) if (x.id == kTriangleWide) CHECK(x.scaleX == 1 && x.scaleY == 1);
        }
    }
    {   // patterns: a 2x2 area gets the stacked bars, a row of two the two arms
        auto stack = buildNeon({.blocks = {cell(0, 0), cell(1, 0), cell(0, 1), cell(1, 1)}},
            {.groundGlow = false});
        CHECK(count(stack, kSquare, Shade) == 4);
        auto row = buildNeon({.blocks = {cell(0, 0), cell(1, 0)}}, {.groundGlow = false});
        CHECK(count(row, kSquare, Shade) == 4);
        for (auto const& x : row) {
            if (x.id != kSquare || x.channel != Shade) continue;
            CHECK(x.rotation == 45 || x.rotation == 315 || x.rotation == 135 || x.rotation == 225);
        }
    }
    {   // patterns stay inside blocks and away from spikes
        std::mt19937 rng(11);
        std::vector<Rect> blocks;
        for (int k = 0; k < 200; ++k) blocks.push_back(cell(rng() % 30, rng() % 8));
        std::vector<Rect> clear{cell(5, 2), cell(12, 4)};
        std::set<Cell> inside;
        for (auto const& r : blocks) inside.insert({int(r.x0 / 30), int((r.y0 - 90) / 30)});
        std::vector<Piece> p;
        addPatterns({.blocks = blocks}, blocks, clear, p);
        CHECK(!p.empty());
        for (auto const& x : p) {
            Cell c{int(std::floor(x.x / 30)), int(std::floor((x.y - 90) / 30))};
            CHECK(inside.count(c));
            CHECK(c != Cell(5, 2) && c != Cell(12, 4));
        }
    }
    {   // long walls are split, and the split pieces add up
        std::vector<Rect> row;
        for (int i = 0; i < 100; ++i) row.push_back(cell(i, 3));
        auto p = buildNeon({.blocks = row}, kBare);
        for (auto const& x : p) CHECK(x.scaleX * 30 <= kChunk + 0.001 && x.scaleY * 30 <= kChunk + 0.001);
    }
    {   // colours
        Rgb c{100, 0, 200};
        CHECK(whiten(c, 0).r == 100 && whiten(c, 1).g == 255 && whiten(c, 0.5).g == 128);
    }
    {   // level string: one entry per piece, y shifted, glow marked as high detail
        std::vector<Piece> p{{kGlowStraight, 15, 105, 1, 0.75, 90, Glow, kLayerB2, 5},
            {kTriangle, 45, 120, 1, 1, 0, Tint, kLayerT1, 3, true, false}};
        CHECK(serialize(p, 90) ==
            "1,503,2,15.000,3,15.000,6,90.000,20,99,21,982,24,1,25,5,128,1.0000,129,0.7500,103,1;"
            "1,693,2,45.000,3,30.000,6,0.000,20,99,21,984,24,5,25,3,128,1.0000,129,1.0000,4,1;");
    }
    // random levels compared with a brute force count of exposed cell walls
    std::mt19937 rng(7);
    for (int round = 0; round < 300; ++round) {
        std::set<std::pair<int, int>> cells;
        std::vector<Rect> blocks;
        for (int k = 0; k < 60; ++k) {
            int i = rng() % 12, j = rng() % 8;
            cells.insert({i, j});
            blocks.push_back(cell(i, j));
        }
        std::vector<Solid> solids{{{-1e7, -1e7, 1e7, 90}, 0, true}};
        for (auto const& r : blocks) solids.push_back({r, AllSides, true});
        int horizontal = 0, vertical = 0;
        for (auto [i, j] : cells) {
            horizontal += !cells.count({i, j + 1});
            horizontal += j > 0 && !cells.count({i, j - 1});
            vertical += !cells.count({i + 1, j});
            vertical += !cells.count({i - 1, j});
        }
        CHECK(length(horizontalEdges(solids)) == horizontal * 30.0);
        CHECK(length(verticalEdges(solids)) == vertical * 30.0);
        double area = 0;
        for (auto const& r : fillRects(blocks, {})) area += (r.x1 - r.x0) * (r.y1 - r.y0);
        CHECK(area == cells.size() * 900.0);
        buildNeon({.blocks = blocks}, {});
    }
    {   // speed on a big level
        std::vector<Rect> blocks;
        for (int k = 0; k < 20000; ++k) blocks.push_back(cell(rng() % 3000, rng() % 20));
        auto start = std::chrono::steady_clock::now();
        auto p = buildNeon({.blocks = blocks}, {});
        auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::printf("20000 blocks -> %zu pieces in %.0f ms\n", p.size(), ms);
    }
    std::puts("all tests passed");
}
