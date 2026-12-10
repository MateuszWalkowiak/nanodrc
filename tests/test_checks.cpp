#include <gtest/gtest.h>
#include <cmath>
#include "test_helpers.hpp"

using namespace nanodrc;
using namespace nanodrc::test;

// ================================================ width

TEST(Width, NarrowWireFlagged) {
    const auto r = run({{"m1", {{0, 0, 100, 1000}}}}, "rule W width m1 0.14\n");
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_DOUBLE_EQ(r[0].violations[0].value, 100);
    EXPECT_EQ(r[0].violations[0].bbox, (Box{0, 0, 100, 1000}));
}

TEST(Width, ExactlyAtLimitIsClean) {
    const auto r = run({{"m1", {{0, 0, 140, 1000}}}}, "rule W width m1 0.14\n");
    EXPECT_TRUE(r[0].violations.empty());
}

TEST(Width, TouchingShapesAreMergedFirst) {
    const auto r = run({{"m1", {{0, 0, 100, 1000}, {100, 0, 200, 1000}}}}, "rule W width m1 0.14\n");
    EXPECT_TRUE(r[0].violations.empty());
}


TEST(Width, NeckInsideWideShape) {
    std::vector<Box> b{{0, 0, 500, 500}, {500, 200, 900, 300}, {900, 0, 1400, 500}};
    const auto r = run({{"m1", b}}, "rule W width m1 0.14\n");
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_EQ(r[0].violations[0].bbox, (Box{500, 200, 900, 300}));
}

// =========================== space

TEST(Space, GapBetweenShapes) {
    const auto r = run({{"m1", {{0, 0, 300, 300}, {400, 100, 700, 500}}}}, "rule S space m1 0.14\n");
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_DOUBLE_EQ(r[0].violations[0].value, 100);
    // marker tylko na wspólnym rzucie
    EXPECT_EQ(r[0].violations[0].bbox, (Box{300, 100, 400, 300}));
}



TEST(Space, ExactlyAtLimitIsClean) {
    const auto r = run({{"m1", {{0, 0, 300, 300}, {440, 0, 700, 300}}}}, "rule S space m1 0.14\n");
    EXPECT_TRUE(r[0].violations.empty());
}

TEST(Space, NotchInsideOnePolygon) {
    std::vector<Box> u{{0, 0, 700, 300}, {0, 300, 300, 900}, {400, 300, 700, 900}};
    const auto r = run({{"m1", u}}, "rule S space m1 0.14\n");
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_EQ(r[0].violations[0].bbox, (Box{300, 300, 400, 900}));
}


TEST(Space, VerticalGap) {
    const auto r = run({{"m1", {{0, 0, 1000, 140}, {0, 220, 1000, 360}}}}, "rule S space m1 0.14\n");
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_DOUBLE_EQ(r[0].violations[0].value, 80);

}

TEST(Space, DiagonalCornersOnlyWithEuclidean) {
    std::map<std::string, std::vector<Box>> l{{"m1", {{0, 0, 300, 300}, {380, 380, 680, 680}}}};
    const auto r = run(l, "rule P space m1 0.14\nrule E space m1 0.14 euclidean\n");
    EXPECT_TRUE(find(r, "P").violations.empty());
    ASSERT_EQ(find(r, "E").violations.size(), 1u);
    EXPECT_NEAR(find(r, "E").violations[0].value, std::hypot(80.0, 80.0), 1e-9);
}



TEST(Space, DiagonalCornersFarEnough) {
    const auto r = run({{"m1", {{0, 0, 300, 300}, {400, 400, 700, 700}}}}, "rule E space m1 0.14 euclidean\n");
    EXPECT_TRUE(r[0].violations.empty()); 
}

TEST(Space, CornerPairBlockedByMaterialIsNotAViolation) {
    std::vector<Box> b{{0, 0, 100, 100}, {200, 200, 300, 300}, {0, 100, 300, 200}};
    const auto r = run({{"m1", b}}, "rule E space m1 0.2 euclidean\n");
    EXPECT_TRUE(r[0].violations.empty());
}

TEST(Space, AlignedCornerLineOfSight) {
    std::vector<Box> b{{0, 0, 100, 100}, {100, 150, 200, 250}};
    const auto r = run({{"m1", b}}, "rule P space m1 0.14\nrule E space m1 0.14 euclidean\n");
    EXPECT_TRUE(find(r, "P").violations.empty());
    ASSERT_EQ(find(r, "E").violations.size(), 1u);
    EXPECT_DOUBLE_EQ(find(r, "E").violations[0].value, 50);
}


TEST(Space, KissingCornersIgnored) {
    const auto r = run({{"m1", {{0, 0, 100, 100}, {100, 100, 200, 200}}}}, "rule E space m1 0.14 euclidean\n");
    EXPECT_TRUE(r[0].violations.empty());
}



// ================================================= enclosure



namespace {
const std::string kEnc = "rule E enclosure via m1 0.055\n";
}

TEST(Enclosure, Clean) {
    const auto r = run({{"m1", {{-55, -55, 205, 205}}}, {"via", {{0, 0, 150, 150}}}}, kEnc);
    EXPECT_TRUE(r[0].violations.empty());
}

TEST(Enclosure, ShortOnOneSide) {
    const auto r = run({{"m1", {{-30, -55, 205, 205}}}, {"via", {{0, 0, 150, 150}}}}, kEnc);
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_DOUBLE_EQ(r[0].violations[0].value, 30);
    EXPECT_EQ(r[0].violations[0].bbox, (Box{-55, 0, -30, 150}));
}

TEST(Enclosure, ViaWithoutMetal) {
    const auto r = run({{"m1", {{1000, 1000, 2000, 2000}}}, {"via", {{0, 0, 150, 150}}}}, kEnc);
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_DOUBLE_EQ(r[0].violations[0].value, 0);
}



TEST(Enclosure, OverlappingMetalPiecesCover) {
    std::vector<Box> m{{-55, -55, 100, 205}, {50, -55, 205, 205}};
    const auto r = run({{"m1", m}, {"via", {{0, 0, 150, 150}}}}, kEnc);
    EXPECT_TRUE(r[0].violations.empty());
}


// ==================================== area


TEST(Area, SmallIsland) {
    const auto r = run({{"m1", {{0, 0, 200, 200}}}}, "rule A area m1 0.083\n");
    ASSERT_EQ(r[0].violations.size(), 1u);
    EXPECT_DOUBLE_EQ(r[0].violations[0].value, 40000);
}


TEST(Area, ConnectedPiecesSumUp) {
    std::vector<Box> b{{0, 0, 200, 200}, {200, 0, 400, 200}, {0, 200, 200, 400}};
    const auto r = run({{"m1", b}}, "rule A area m1 0.083\n");
    EXPECT_TRUE(r[0].violations.empty());  // 120000 nm^2
}

TEST(Area, CornerTouchDoesNotConnect) {
    std::vector<Box> b{{0, 0, 200, 200}, {200, 200, 400, 400}};
    const auto r = run({{"m1", b}}, "rule A area m1 0.083\n");
    EXPECT_EQ(r[0].violations.size(), 2u);
}

// ==================== deck


TEST(Deck, ParseErrorsCarryLineNumbers) {
    try {
        parse_rule_deck("layer m1 68/20\nrule X widht m1 0.1\n", "deck.drc");
        FAIL() << "expected exception";
    } catch (const std::runtime_error& e) {
        EXPECT_NE(std::string(e.what()).find("deck.drc:2"), std::string::npos) << e.what();
    }
    EXPECT_THROW(parse_rule_deck("rule X width m9 0.1\n"), std::runtime_error);
    EXPECT_THROW(parse_rule_deck("layer m1 68/20\n"), std::runtime_error);
}


TEST(Deck, Description) {
    const auto d = parse_rule_deck("layer m1 68/20 # metal\nrule M1.1 width m1 0.14 // min width\n");
    ASSERT_EQ(d.rules.size(), 1u);
    EXPECT_EQ(d.rules[0].description, "min width");
    EXPECT_EQ(d.key("m1"), (LayerKey{68, 20}));
}
