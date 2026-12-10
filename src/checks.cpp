#include "nanodrc/checks.hpp"

#include <cmath>

namespace nanodrc {

void check_width(const RunSet& ry, const RunSet& rx, const Box& window, Coord min_width, std::vector<Marker>& out) {
    //runy poziome - szerokość po x, wysokość po y
    for (const auto& r : ry.runs) {
        const Coord len = r.hi - r.lo;
        if (len >= min_width || r.lo <= window.x1 || r.hi >= window.x2) continue;
        out.push_back({r.box(SweepAxis::Y), static_cast<double>(len)});
    }
    for (const auto& r : rx.runs) {
        const Coord len = r.hi - r.lo;
        if (len >= min_width || r.lo <= window.y1 || r.hi >= window.y2) continue;
        out.push_back({r.box(SweepAxis::X), static_cast<double>(len)});
    }
}


void check_space(const RunSet& ry, const RunSet& rx, Coord min_space, std::vector<Marker>& out) {
    //gap ma materiał po obu stronach
    for (const auto& g : ry.gaps)
        if (g.hi - g.lo < min_space) out.push_back({g.box(SweepAxis::Y), static_cast<double>(g.hi - g.lo)});
    for (const auto& g : rx.gaps)
        if (g.hi - g.lo < min_space) out.push_back({g.box(SweepAxis::X), static_cast<double>(g.hi - g.lo)});
}

void check_space_corners(const GridIndex& merged, Coord min_space, std::vector<Marker>& out) {
    const auto& boxes = merged.boxes();
    const Area s2 = Area(min_space) * min_space;
    for (const Box& r : boxes) {
        //sprawdzamy tylko do góry
        const Box q{r.x1 - min_space, r.y2, r.x2 + min_space, r.y2 + min_space};
        merged.query(q, [&](std::uint32_t, const Box& b) {
            if (b.y1 < r.y2) return; 
            Coord dx;
            Coord gx1, gx2;
            Box probe_r, probe_b;  
            if (b.x1 >= r.x2) {    //w górę w prawo
                dx = b.x1 - r.x2;
                gx1 = r.x2;
                gx2 = b.x1;
                probe_r = {r.x2 - 1, r.y2, r.x2, r.y2 + 1};
                probe_b = {b.x1, b.y1 - 1, b.x1 + 1, b.y1};
            } else if (b.x2 <= r.x1) {  // w górę w lewo
                dx = r.x1 - b.x2;
                gx1 = b.x2;
                gx2 = r.x1;
                probe_r = {r.x1, r.y2, r.x1 + 1, r.y2 + 1};
                probe_b = {b.x2 - 1, b.y1 - 1, b.x2, b.y1};
            } else {
                return;  
            }
            const Coord dy = b.y1 - r.y2;
            if (dx == 0 && dy == 0) return;// stykające się rogi =/= odstęp
            if (Area(dx) * dx + Area(dy) * dy >= s2) return;
            if (!merged.interior_empty(probe_r) || !merged.interior_empty(probe_b)) return;
            Box gap{gx1, r.y2, gx2, b.y1};
            //gap zerowej szerokości
            if (gap.x1 == gap.x2) {
                gap.x1 -= 1;
                gap.x2 += 1;
            }
            if (gap.y1 == gap.y2) {
                gap.y1 -= 1;
                gap.y2 += 1;
            }
            if (!merged.interior_empty(gap)) return;  // coś jest pomiędzy -> to nie para rogów
            out.push_back({gap, std::sqrt(static_cast<double>(Area(dx) * dx + Area(dy) * dy))});
        });
    }
}

void check_enclosure(const Box& v, const GridIndex& outer, Coord e, std::vector<Marker>& out) {
    struct Part {
        Box box;
        int side;  //     -1 środek, 0 lewo, 1 prawo, 2 dół, 3 góra
    };
    const Part parts[5] = {
        {v, -1},
        {{v.x1 - e, v.y1, v.x1, v.y2}, 0},
        {{v.x2, v.y1, v.x2 + e, v.y2}, 1},
        {{v.x1, v.y1 - e, v.x2, v.y1}, 2},
        {{v.x1, v.y2, v.x2, v.y2 + e}, 3},
    };
    std::vector<Box> cand;
    for (const auto& p : parts) {
        if (p.box.empty()) continue;
        cand.clear();
        outer.query(p.box, [&](std::uint32_t, const Box& b) {
            if (b.overlaps(p.box)) cand.push_back(b);
        });
        const auto uncovered = subtract(p.box, cand);
        if (uncovered.empty()) continue;
        Coord depth = 0;
        switch (p.side) {
            case 0: {
                Coord m = p.box.x1;
                for (const auto& u : uncovered) m = std::max(m, u.x2);
                depth = v.x1 - m;
                break;
            }

            case 1: {
                Coord m = p.box.x2;
                for (const auto& u : uncovered) m = std::min(m, u.x1);
                depth = m - v.x2;
                break;
            }

            case 2: {
                Coord m = p.box.y1;
                for (const auto& u : uncovered) m = std::max(m, u.y2);
                depth = v.y1 - m;
                break;
            }
            case 3: {
                Coord m = p.box.y2;
                for (const auto& u : uncovered) m = std::min(m, u.y1);
                depth = m - v.y2;
                break;
            }
            default: depth = 0; break;
        }
        for (const auto& u : uncovered) out.push_back({u, static_cast<double>(depth)});
    }
}

}  
