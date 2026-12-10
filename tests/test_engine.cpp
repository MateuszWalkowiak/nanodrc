#include <gtest/gtest.h>
#include <random>
#include "test_helpers.hpp"

using namespace nanodrc;
using namespace nanodrc::test;

namespace {

const std::string kDeck =
    "rule W  width m1 0.14\n"
    "rule SP space m1 0.14\n"
    "rule SE space m1 0.14 euclidean\n"
    "rule A  area  m1 0.083\n"
    "rule E  enclosure via m1 0.04\n";


std::map<std::string, std::vector<Box>> random_layout(std::uint32_t seed, int n_boxes, Coord extent) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<Coord> pos(0, extent / 10), len(5, 80), via_pos(0, extent / 10);
    std::vector<Box> m1, via;
    for (int i = 0; i < n_boxes; ++i) {
        const Coord x = pos(rng) * 10, y = pos(rng) * 10;
        if (i % 2)
            m1.push_back({x, y, x + len(rng) * 10, y + len(rng) * 2});
        else
            m1.push_back({x, y, x + len(rng) * 2, y + len(rng) * 10});

    }
    for (int i = 0; i < n_boxes / 4; ++i) {
        const Coord x = via_pos(rng) * 10, y = via_pos(rng) * 10;
        via.push_back({x, y, x + 150, y + 150});
    }

    return {{"m1", m1}, {"via", via}};

}


void expect_same(const std::vector<RuleResult>& a, const std::vector<RuleResult>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (size_t r = 0; r < a.size(); ++r) {
        SCOPED_TRACE(a[r].rule.name);
        ASSERT_EQ(a[r].violations.size(), b[r].violations.size());
        for (size_t k = 0; k < a[r].violations.size(); ++k) {
            EXPECT_EQ(a[r].violations[k].region, b[r].violations[k].region) << "violation " << k;
            EXPECT_DOUBLE_EQ(a[r].violations[k].value, b[r].violations[k].value) << "violation " << k;
        }
    }
}

}  

TEST(Engine, TiledMatchesFlatOnRandomLayouts) {
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        SCOPED_TRACE(seed);
        const auto layout = random_layout(seed, 600, 20000);
        EngineOptions flat;
        flat.flat = true;
        EngineOptions tiled;
        tiled.tile_um = 0.6;  //dużo małych kafelków = dużo przypadków na granicach
        const auto a = run(layout, kDeck, flat);
        const auto b = run(layout, kDeck, tiled);
        EXPECT_GT(find(b, "W").tiles, 100u);
        size_t total = 0;
        for (const auto& r : a) total += r.violations.size();
        EXPECT_GT(total, 0u); 
        expect_same(a, b);
    }
}



TEST(Engine, ResultsIndependentOfThreadCount) {
    const auto layout = random_layout(99, 2000, 40000);
    EngineOptions one;
    one.threads = 1;
    one.tile_um = 2;
    EngineOptions many = one;
    many.threads = 4;
    expect_same(run(layout, kDeck, one), run(layout, kDeck, many));
}

TEST(Engine, LongWireAcrossTilesHasNoAreaOrWidthError) {
    std::map<std::string, std::vector<Box>> l{{"m1", {{0, 0, 100000, 140}, {0, 50000, 140, 150000}}}};
    EngineOptions opt;
    opt.tile_um = 1;
    const auto r = run(l, "rule W width m1 0.14\nrule A area m1 0.083\n", opt);
    EXPECT_TRUE(find(r, "W").violations.empty());
    EXPECT_TRUE(find(r, "A").violations.empty());
}

TEST(Engine, IslandOnTileCornerReportedOnce) {
    std::vector<Box> m1{{0, 0, 1000, 1000}, {9000, 9000, 10000, 10000}, {4900, 4900, 5100, 5100}};
    EngineOptions opt;
    opt.tile_um = 5;  // linie siatki w x / y = 5000
    const auto r = run({{"m1", m1}}, "rule A area m1 0.083\nrule W width m1 0.25\n", opt);
    ASSERT_EQ(find(r, "A").violations.size(), 1u);
    EXPECT_DOUBLE_EQ(find(r, "A").violations[0].value, 40000);
    ASSERT_EQ(find(r, "W").violations.size(), 1u);
    EXPECT_EQ(find(r, "W").violations[0].bbox, (Box{4900, 4900, 5100, 5100}));
}


TEST(Engine, GroupMarkersMergesEdgeConnected) {
    std::vector<Marker> m{{{0, 0, 10, 10}, 5}, {{10, 0, 20, 10}, 3}, {{30, 30, 40, 40}, 7}, {{40, 40, 50, 50}, 1}};
    const auto v = group_markers(m);
    ASSERT_EQ(v.size(), 3u);  
    EXPECT_DOUBLE_EQ(v[0].value, 3);
    EXPECT_EQ(v[0].bbox, (Box{0, 0, 20, 10}));
}


