#pragma once

#include <vector>
#include "nanodrc/geometry.hpp"
#include "nanodrc/index.hpp"
#include "nanodrc/runs.hpp"

namespace nanodrc {

struct Marker {
    Box box;
    double value = 0;  //zmierzona odległość[dbu] lub pole[dbu2] 
};

// minimalna szerokosć
void check_width(const RunSet& ry, const RunSet& rx, const Box& window, Coord min_width, std::vector<Marker>& out);
// minimalny odstęp
void check_space(const RunSet& ry, const RunSet& rx, Coord min_space, std::vector<Marker>& out);

// odległość między narożnikami
void check_space_corners(const GridIndex& merged, Coord min_space, std::vector<Marker>& out);

// zwraca nieprzykrety kawałki
void check_enclosure(const Box& inner, const GridIndex& outer, Coord min_enc, std::vector<Marker>& out);

}  
