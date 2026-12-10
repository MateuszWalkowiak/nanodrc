#include <gtest/gtest.h>
#include <random>
#include "nanodrc/geometry.hpp"
#include "nanodrc/index.hpp"
#include "nanodrc/sweep.hpp"

using namespace nanodrc;

namespace {
bool pairwise_disjoint(const std::vector<Box>& v) {
    for (size_t i = 0; i < v.size(); ++i)
        for (size_t j = i + 1; j < v.size(); ++j)
            if (v[i].overlaps(v[j])) return false;

    return true;
}
}  

TEST(Geometry, BoxPredicates) {
    const Box a{0, 0, 10, 10};
    EXPECT_TRUE(a.overlaps({5, 5, 15, 15}));
    EXPECT_FALSE(a.overlaps({10, 0, 20, 10}));
    EXPECT_TRUE(a.touches({10, 0, 20, 10}));
    EXPECT_TRUE(a.edge_connected({10, 0, 20, 10}));    //wspólna krawędź
    EXPECT_FALSE(a.edge_connected({10, 10, 20, 20}));  //tylko róg
    EXPECT_EQ(a.area(), 100);
    EXPECT_EQ((Box{0, 0, 0, 10}).area(), 0);
}

TEST(Geometry, DecomposeLShape) {
    std::vector<Point> l{{0, 0}, {30, 0}, {30, 10}, {10, 10}, {10, 30}, {0, 30}};
    std::vector<Box> out;
    ASSERT_TRUE(decompose_manhattan(l, out));
    EXPECT_TRUE(pairwise_disjoint(out));
    EXPECT_EQ(total_area(out), 30 * 10 + 10 * 20);
}


TEST(Geometry, DecomposeClosedAndClockwise) {
    std::vector<Point> sq{{0, 0}, {0, 50}, {50, 50}, {50, 0}, {0, 0}};
    std::vector<Box> out;
    ASSERT_TRUE(decompose_manhattan(sq, out));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0], (Box{0, 0, 50, 50}));
}


TEST(Geometry, DecomposeRejectsDiagonal) {
    std::vector<Point> tri{{0, 0}, {10, 0}, {0, 10}};
    std::vector<Box> out;
    EXPECT_FALSE(decompose_manhattan(tri, out));
    EXPECT_TRUE(out.empty());
}

TEST(Geometry, DecomposeComb) {
    std::vector<Point> u{{0, 0}, {70, 0}, {70, 90}, {40, 90}, {40, 30}, {30, 30}, {30, 90}, {0, 90}};
    std::vector<Box> out;
    ASSERT_TRUE(decompose_manhattan(u, out));
    EXPECT_TRUE(pairwise_disjoint(out));
    EXPECT_EQ(total_area(out), 70 * 90 - 10 * 60);
}


TEST(Geometry, PathFlushWithJoint) {
    std::vector<Box> out;
    ASSERT_TRUE(path_to_boxes({{0, 0}, {1000, 0}, {1000, 1000}}, 100, 0, 0, 0, out));
    EXPECT_EQ(union_area(out), 1050 * 100 + 100 * 950);

}

TEST(Geometry, PathExtended) {
    std::vector<Box> out;
    ASSERT_TRUE(path_to_boxes({{0, 0}, {0, 500}}, 100, 2, 0, 0, out));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0], (Box{-50, -50, 50, 550}));
}

TEST(Sweep, UnionOfOverlaps) {
    std::vector<Box> b{{0, 0, 10, 10}, {5, 5, 15, 15}, {0, 0, 10, 10}};
    EXPECT_EQ(union_area(b), 100 + 100 - 25);
    const auto merged = merge_boxes(b);
    EXPECT_TRUE(pairwise_disjoint(merged));
    EXPECT_EQ(total_area(merged), 175);

}

TEST(Sweep, TouchingIntervalsMerge) {
    std::vector<Box> b{{0, 0, 10, 10}, {10, 0, 20, 10}};
    const auto st = sweep_union(b, SweepAxis::Y);
    ASSERT_EQ(st.size(), 1u);
    ASSERT_EQ(st[0].iv.size(), 1u);
    EXPECT_EQ(st[0].iv[0], (Interval{0, 20}));
}


TEST(Sweep, CoalescesIdenticalBands) {
    std::vector<Box> b{{0, 0, 10, 10}, {0, 10, 10, 20}, {0, 20, 10, 30}};
    const auto st = sweep_union(b, SweepAxis::Y);
    ASSERT_EQ(st.size(), 1u);
    EXPECT_EQ(st[0].lo, 0);
    EXPECT_EQ(st[0].hi, 30);
}

TEST(Sweep, XAxisTransposes) {
    std::vector<Box> b{{0, 0, 10, 100}};
    const auto st = sweep_union(b, SweepAxis::X);
    ASSERT_EQ(st.size(), 1u);
    EXPECT_EQ(st[0].lo, 0);
    EXPECT_EQ(st[0].hi, 10);
    EXPECT_EQ(st[0].iv[0], (Interval{0, 100}));
}

TEST(Sweep, Subtract) {
    const Box r{0, 0, 100, 100};
    std::vector<Box> cover{{-10, -10, 50, 110}, {40, 40, 60, 60}};
    const auto rest = subtract(r, cover);
    EXPECT_TRUE(pairwise_disjoint(rest));
    EXPECT_EQ(total_area(rest), 100 * 100 - 50 * 100 - 10 * 20);
    EXPECT_TRUE(subtract(r, std::vector<Box>{{-1, -1, 101, 101}}).empty());
}



TEST(Sweep, RandomUnionMatchesRaster) {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> c(0, 40);
    for (int iter = 0; iter < 50; ++iter) {
        std::vector<Box> b;
        for (int i = 0; i < 12; ++i) {
            const int x = c(rng), y = c(rng);
            b.push_back({x, y, x + 1 + c(rng) / 4, y + 1 + c(rng) / 4});
        }

        bool grid[64][64] = {};

        for (const auto& r : b)
            for (Coord x = r.x1; x < r.x2; ++x)
                for (Coord y = r.y1; y < r.y2; ++y) grid[x][y] = true;

        Area expect = 0;

        for (auto& row : grid)
            for (bool v : row) expect += v;

        EXPECT_EQ(union_area(b), expect);
        const auto merged = merge_boxes(b);
        EXPECT_TRUE(pairwise_disjoint(merged));
        EXPECT_EQ(total_area(merged), expect);
    }
}


TEST(Index, QueryReportsEachBoxOnce) {
    std::vector<Box> b;
    for (int i = 0; i < 20; ++i)
        for (int j = 0; j < 20; ++j) b.push_back({i * 10, j * 10, i * 10 + 25, j * 10 + 25}); 
    const GridIndex idx(b, 7);
    const Box q{50, 50, 120, 90};
    std::vector<int> seen(b.size(), 0);
    idx.query(q, [&](std::uint32_t id, const Box&) { ++seen[id]; });
    for (size_t i = 0; i < b.size(); ++i) EXPECT_EQ(seen[i], b[i].touches(q) ? 1 : 0) << i;
}

TEST(Index, CoveredArea) {
    std::vector<Box> b{{0, 0, 10, 10}, {10, 0, 20, 10}, {0, 10, 20, 20}};
    const GridIndex idx(b);
    EXPECT_TRUE(idx.fully_covered({2, 2, 18, 18}));
    EXPECT_FALSE(idx.fully_covered({2, 2, 22, 18}));
    EXPECT_EQ(idx.covered_area({15, 15, 25, 25}), 25);
    EXPECT_TRUE(idx.interior_empty({20, 0, 30, 20}));
}
