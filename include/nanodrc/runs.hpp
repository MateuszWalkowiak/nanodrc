#pragma once

#include <cstdint>
#include <span>
#include <utility>
#include <vector>
#include "nanodrc/geometry.hpp"
#include "nanodrc/sweep.hpp"
namespace nanodrc {
struct Run { //O(n)
    Coord lo = 0, hi = 0;  //przedział wzdłuż osi poprzecznej
    Coord s0 = 0, s1 = 0;  //od kiedy do kiedy istnieje 

    Box box(SweepAxis axis) const { return axis == SweepAxis::Y ? Box{lo, s0, hi, s1} : Box{s0, lo, s1, hi}; }
};

struct RunSet {
    SweepAxis axis = SweepAxis::Y;
    std::vector<Run> runs;
    std::vector<Run> gaps;
    //pary runów, które stykają się wzdłuż osi 
    std::vector<std::pair<std::uint32_t, std::uint32_t>> links;
};


struct RunOptions {
    bool gaps = false;
    bool links = false;
};

RunSet sweep_runs(std::span<const Box> boxes, SweepAxis axis, RunOptions opt = {});
}  
