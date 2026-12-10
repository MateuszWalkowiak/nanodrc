#include <gtest/gtest.h>
#include <functional>
#include <numeric>
#include <random>
#include "nanodrc/runs.hpp"
#include "nanodrc/sweep.hpp"

using namespace nanodrc;

namespace {
constexpr int N = 64;


struct Raster {
    bool c[N][N] = {};  //c[x][y]
    explicit Raster(const std::vector<Box>& b) {
        for (const auto& r : b)
            for (Coord x = r.x1; x < r.x2; ++x)
                for (Coord y = r.y1; y < r.y2; ++y) c[x][y] = true;
    }

    bool at(Coord x, Coord y) const { return x >= 0 && y >= 0 && x < N && y < N && c[x][y]; }
};


std::vector<Box> random_boxes(std::mt19937& rng, int count) {
    std::uniform_int_distribution<int> p(1, 50), l(1, 12);
    std::vector<Box> b;
    for (int i = 0; i < count; ++i) {
        const int x = p(rng), y = p(rng);
        b.push_back({x, y, x + l(rng), y + l(rng)});
    }
    return b;
}



int raster_components(const Raster& r) {
    int lab[N][N];
    for (auto& row : lab)
        for (int& v : row) v = -1;
    int n = 0;
    for (int x = 0; x < N; ++x)
        for (int y = 0; y < N; ++y) {
            if (!r.c[x][y] || lab[x][y] >= 0) continue;
            std::vector<std::pair<int, int>> st{{x, y}};
            lab[x][y] = n;
            while (!st.empty()) {
                auto [a, b] = st.back();
                st.pop_back();
                const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (auto& dd : d) {
                    const int u = a + dd[0], v = b + dd[1];
                    if (u < 0 || v < 0 || u >= N || v >= N || !r.c[u][v] || lab[u][v] >= 0) continue;
                    lab[u][v] = n;
                    st.push_back({u, v});
                }
            }
            ++n;
        }

    return n;
}
} 

class RunsProperty : public ::testing::TestWithParam<SweepAxis> {};


TEST_P(RunsProperty, MatchRaster) {
    const SweepAxis axis = GetParam();
    std::mt19937 rng(7);
    for (int iter = 0; iter < 200; ++iter) {
        const auto boxes = random_boxes(rng, 1 + iter % 25);
        const Raster ras(boxes);
        const RunSet rs = sweep_runs(boxes, axis, {true, true});

        int covered[N][N] = {};
        for (const auto& r : rs.runs) {
            ASSERT_LT(r.lo, r.hi);
            ASSERT_LT(r.s0, r.s1);
            const Box b = r.box(axis);
            for (Coord x = b.x1; x < b.x2; ++x)
                for (Coord y = b.y1; y < b.y2; ++y) {
                    ASSERT_TRUE(ras.at(x, y));
                    ++covered[x][y];
                }
            for (Coord s = r.s0; s < r.s1; ++s) {
                if (axis == SweepAxis::Y) {
                    EXPECT_FALSE(ras.at(r.lo - 1, s));
                    EXPECT_FALSE(ras.at(r.hi, s));
                } else {
                    EXPECT_FALSE(ras.at(s, r.lo - 1));
                    EXPECT_FALSE(ras.at(s, r.hi));

                }
            }
        }

        for (int x = 0; x < N; ++x)
            for (int y = 0; y < N; ++y) ASSERT_EQ(covered[x][y], ras.c[x][y] ? 1 : 0);

    
        int gap_cov[N][N] = {};
        for (const auto& g : rs.gaps) {
            const Box b = g.box(axis);
            for (Coord x = b.x1; x < b.x2; ++x)
                for (Coord y = b.y1; y < b.y2; ++y) ++gap_cov[x][y];

        }
        for (int x = 0; x < N; ++x)
            for (int y = 0; y < N; ++y) {
                bool lo = false, hi = false;
                for (int k = 0; k < N; ++k) {
                    const bool m = axis == SweepAxis::Y ? ras.c[k][y] : ras.c[x][k];
                    const int pos = axis == SweepAxis::Y ? x : y;
                    if (m && k < pos) lo = true;
                    if (m && k > pos) hi = true;
                }
                const bool expect = !ras.c[x][y] && lo && hi;
                ASSERT_EQ(gap_cov[x][y], expect ? 1 : 0) << x << "," << y;
            }

        std::vector<std::uint32_t> par(rs.runs.size());
        std::iota(par.begin(), par.end(), 0u);
        std::function<std::uint32_t(std::uint32_t)> f = [&](std::uint32_t a) { return par[a] == a ? a : par[a] = f(par[a]); };
        for (auto [a, b] : rs.links) par[f(a)] = f(b);
        int comps = 0;
        for (std::uint32_t i = 0; i < par.size(); ++i) comps += f(i) == i;
        EXPECT_EQ(comps, raster_components(ras));
    }
}
INSTANTIATE_TEST_SUITE_P(BothAxes, RunsProperty, ::testing::Values(SweepAxis::Y, SweepAxis::X));


TEST(Runs, DecompositionIsLinearForGrids) {
    std::vector<Box> b;
    for (int i = 0; i < 100; ++i)
        for (int j = 0; j < 100; ++j) b.push_back({i * 20, j * 20 + (i % 3), i * 20 + 10, j * 20 + 10 + (i % 3)});
    const auto rs = sweep_runs(b, SweepAxis::Y);
    EXPECT_EQ(rs.runs.size(), b.size());
    size_t band_boxes = strips_to_boxes(sweep_union(b, SweepAxis::Y), SweepAxis::Y).size();
    EXPECT_GT(band_boxes, 2 * b.size());
}