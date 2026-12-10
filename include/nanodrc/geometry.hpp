#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <limits>
#include <vector>

namespace nanodrc {

using Coord = std::int64_t;
using Area = std::int64_t;

inline constexpr Coord kCoordMin = std::numeric_limits<Coord>::min() / 4;
inline constexpr Coord kCoordMax = std::numeric_limits<Coord>::max() / 4;
struct Point {
    Coord x = 0;
    Coord y = 0;
    friend constexpr bool operator==(const Point&, const Point&) = default;
    friend constexpr auto operator<=>(const Point&, const Point&) = default;
};



//prostokąt równoległy do osi
struct Box {
    Coord x1 = 0, y1 = 0, x2 = 0, y2 = 0;

    static constexpr Box from_points(Point a, Point b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)}; }
    static constexpr Box inverted() { return {kCoordMax, kCoordMax, kCoordMin, kCoordMin}; }
    constexpr Coord width() const { return x2 - x1; }
    constexpr Coord height() const { return y2 - y1; }
    constexpr Area area() const { return empty() ? 0 : Area(x2 - x1) * Area(y2 - y1); }
    constexpr bool empty() const { return x2 <= x1 || y2 <= y1; }
    constexpr bool valid() const { return x2 >= x1 && y2 >= y1; }

    //wnętrza się przecinają 
    constexpr bool overlaps(const Box& o) const { return x1 < o.x2 && o.x1 < x2 && y1 < o.y2 && o.y1 < y2; }
    //przecinają się lub stykają
    constexpr bool touches(const Box& o) const { return x1 <= o.x2 && o.x1 <= x2 && y1 <= o.y2 && o.y1 <= y2; }
    //część wspólna
    constexpr bool edge_connected(const Box& o) const {
        if (!touches(o)) return false;
        const Coord ox = std::min(x2, o.x2) - std::max(x1, o.x1);
        const Coord oy = std::min(y2, o.y2) - std::max(y1, o.y1);
        return (ox > 0 && oy >= 0) || (oy > 0 && ox >= 0);
    }
    constexpr bool contains(const Box& o) const { return o.x1 >= x1 && o.x2 <= x2 && o.y1 >= y1 && o.y2 <= y2; }
    constexpr bool contains(Point p) const { return p.x >= x1 && p.x <= x2 && p.y >= y1 && p.y <= y2; }

    constexpr Box intersect(const Box& o) const { return {std::max(x1, o.x1), std::max(y1, o.y1), std::min(x2, o.x2), std::min(y2, o.y2)}; }
    constexpr Box bloated(Coord d) const { return {x1 - d, y1 - d, x2 + d, y2 + d}; }
    constexpr void extend(const Box& o) {
        x1 = std::min(x1, o.x1);
        y1 = std::min(y1, o.y1);
        x2 = std::max(x2, o.x2);
        y2 = std::max(y2, o.y2);
    }
    constexpr Box transposed() const { return {y1, x1, y2, x2}; }

    friend constexpr bool operator==(const Box&, const Box&) = default;
    friend constexpr auto operator<=>(const Box&, const Box&) = default;
};



inline Box bounding_box(const std::vector<Box>& boxes) {
    Box bb = Box::inverted();
    for (const auto& b : boxes) bb.extend(b);
    return bb;
}
inline Area total_area(const std::vector<Box>& boxes) {
    Area a = 0;
    for (const auto& b : boxes) a += b.area();
    return a;
}

//false = ukośne krawędzie
bool decompose_manhattan(const std::vector<Point>& pts, std::vector<Box>& out);
//false = ukośny odcinek
bool path_to_boxes(const std::vector<Point>& pts, Coord width, int pathtype, Coord bgn_ext, Coord end_ext, std::vector<Box>& out);
} 
