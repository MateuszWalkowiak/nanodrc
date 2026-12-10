#include <gtest/gtest.h>
#include <filesystem>
#include "nanodrc/flatten.hpp"
#include "nanodrc/gds.hpp"
#include "nanodrc/sweep.hpp"

using namespace nanodrc;

namespace fs = std::filesystem;
namespace {

std::string tmp_path(const std::string& name) { return (fs::temp_directory_path() / ("nanodrc_test_" + name)).string(); }

constexpr LayerKey L1{1, 0};
constexpr LayerKey L2{2, 5};
}  


TEST(Transform, QuarterTurnsAndMirror) {
    Transform t;
    t.rot90 = 1;
    EXPECT_EQ(t.apply(Point{10, 0}), (Point{0, 10}));
    t.rot90 = 2;
    EXPECT_EQ(t.apply(Point{10, 3}), (Point{-10, -3}));
    t.rot90 = 3;
    EXPECT_EQ(t.apply(Point{10, 3}), (Point{3, -10}));
    // kolejność: odbicie względem x - obrót - przesunięcie
    t = {};
    t.mirror_x = true;
    t.rot90 = 1;
    t.disp = {100, 0};
    EXPECT_EQ(t.apply(Point{10, 3}), (Point{103, 10}));
    EXPECT_EQ(t.apply(Box{0, 0, 10, 5}), (Box{100, 0, 105, 10}));
}


TEST(Gds, RoundTrip) {
    const auto path = tmp_path("roundtrip.gds");
    {
        GdsWriter w(path, "LIB", 1e-3, 1e-9);
        w.begin_cell("CHILD");
        w.box(L1, {0, 0, 100, 50});
        w.polygon(L2, {{0, 0}, {30, 0}, {30, 10}, {10, 10}, {10, 30}, {0, 30}});
        w.path(L1, {{0, 200}, {500, 200}}, 40, 2);
        w.end_cell();
        w.begin_cell("TOP");
        w.sref("CHILD", {1000, 0}, 1, true);
        w.aref("CHILD", {0, 5000}, 3, 2, {1000, 0}, {0, 2000});
        w.end_cell();
        w.close();
    }

    const Library lib = read_gds(path);
    EXPECT_EQ(lib.name, "LIB");
    EXPECT_DOUBLE_EQ(lib.user_unit, 1e-3);
    EXPECT_NEAR(lib.dbu_meters, 1e-9, 1e-21);
    EXPECT_NEAR(lib.dbu_per_um(), 1000.0, 1e-9);
    ASSERT_EQ(lib.cells.size(), 2u);
    const GdsCell* child = lib.find("CHILD");
    ASSERT_NE(child, nullptr);
    ASSERT_EQ(child->polygons.size(), 2u);
    EXPECT_EQ(child->polygons[1].key, L2);
    EXPECT_EQ(child->polygons[1].pts.size(), 7u);  
    ASSERT_EQ(child->paths.size(), 1u);
    EXPECT_EQ(child->paths[0].width, 40);
    EXPECT_EQ(child->paths[0].pathtype, 2);

    const GdsCell* top = lib.find("TOP");
    ASSERT_NE(top, nullptr);
    ASSERT_EQ(top->refs.size(), 2u);
    EXPECT_EQ(top->refs[0].trans.rot90, 1);
    EXPECT_TRUE(top->refs[0].trans.mirror_x);
    EXPECT_EQ(top->refs[1].cols, 3);
    EXPECT_EQ(top->refs[1].rows, 2);
    EXPECT_EQ(top->refs[1].col_step, (Point{1000, 0}));
    EXPECT_EQ(top->refs[1].row_step, (Point{0, 2000}));
    EXPECT_EQ(lib.top_cells(), std::vector<std::string>{"TOP"});
    fs::remove(path);
}

TEST(Flatten, HierarchyAndArrays) {
    const auto path = tmp_path("flatten.gds");
    {
        GdsWriter w(path, "LIB");
        w.begin_cell("LEAF");
        w.box(L1, {0, 0, 10, 20});
        w.end_cell();
        w.begin_cell("MID");
        w.aref("LEAF", {0, 0}, 4, 1, {100, 0}, {0, 0});
        w.box(L2, {0, 0, 5, 5});
        w.end_cell();
        w.begin_cell("TOP");
        w.sref("MID", {0, 0});
        w.sref("MID", {0, 1000}, 1, false);  // obrót o 90
        w.end_cell();
        w.close();
    }
    const Library lib = read_gds(path);
    const FlatLayout fl = flatten(lib, "TOP");
    const auto& l1 = fl.layer(L1);
    ASSERT_EQ(l1.size(), 8u);
    EXPECT_EQ(union_area(l1), 8 * 200);
    const Box expect{-20, 1100, 0, 1110};
    EXPECT_NE(std::find(l1.begin(), l1.end(), expect), l1.end());
    EXPECT_EQ(fl.layer(L2).size(), 2u);
    EXPECT_EQ(fl.instances, 2u + 2u * 4u);
    fs::remove(path);
}


TEST(Gds, RejectsUndefinedReference) {
    const auto path = tmp_path("bad.gds");
    {
        GdsWriter w(path, "LIB");
        w.begin_cell("TOP");
        w.sref("MISSING", {0, 0});
        w.end_cell();
        w.close();
    }
    EXPECT_THROW(read_gds(path), std::runtime_error);
    fs::remove(path);
}


TEST(Gds, MissingFileThrows) { EXPECT_THROW(read_gds("/nonexistent/x.gds"), std::runtime_error); }
