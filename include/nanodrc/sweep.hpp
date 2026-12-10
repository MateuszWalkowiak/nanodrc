#pragma once

#include <span>
#include <vector>
#include "nanodrc/geometry.hpp"

namespace nanodrc {
struct Interval {
    Coord lo = 0;
    Coord hi = 0;
    friend constexpr bool operator==(const Interval&, const Interval&) = default;
};

struct Strip { //pas [lo, hi)
    Coord lo = 0;
    Coord hi = 0;
    std::vector<Interval> iv;
};

enum class SweepAxis {
    Y,  //pasy poziome
    X,  //pasy pionowe
};

//suma boxów jako lista pasów
std::vector<Strip> sweep_union(std::span<const Box> boxes, SweepAxis axis);

//pasy spowrotem na rozłączne boxy
std::vector<Box> strips_to_boxes(const std::vector<Strip>& strips, SweepAxis axis);

//suma boxów jako rozłączne boxy
std::vector<Box> merge_boxes(std::span<const Box> boxes);

// części, których nie przykrywa cover
std::vector<Box> subtract(const Box& region, std::span<const Box> cover);

// pole sumy
Area union_area(std::span<const Box> boxes);

}  
