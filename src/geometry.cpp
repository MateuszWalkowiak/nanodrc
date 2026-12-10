#include "nanodrc/geometry.hpp"
#include <algorithm>

namespace nanodrc {
namespace {

//dodaje albo usuwa punkt z posortowanego zbioru
void toggle(std::vector<Coord>& bp, Coord c) {
    auto it = std::lower_bound(bp.begin(), bp.end(), c);
    if (it != bp.end() && *it == c)
        bp.erase(it);
    else
        bp.insert(it, c);
}


struct VEdge {
    Coord x, ylo, yhi;
};

}  

bool decompose_manhattan(const std::vector<Point>& in, std::vector<Box>& out) {
    std::vector<Point> pts = in;
    if (pts.size() >= 2 && pts.front() == pts.back()) pts.pop_back();
    if (pts.size() < 4) return pts.empty();

    std::vector<VEdge> edges;
    edges.reserve(pts.size() / 2 + 1);
    for (size_t i = 0; i < pts.size(); ++i) {
        const Point a = pts[i];
        const Point b = pts[(i + 1) % pts.size()];
        if (a.x == b.x) {
            if (a.y != b.y) edges.push_back({a.x, std::min(a.y, b.y), std::max(a.y, b.y)});
        } else if (a.y != b.y) {
            return false;  // ukośna krawędź
        }
    }
    if (edges.empty()) return true;
    std::sort(edges.begin(), edges.end(), [](const VEdge& a, const VEdge& b) { return a.x < b.x; });

    
    std::vector<Coord> bp; //bp = punkty na osi y
    struct Open {
        Coord x0;
        std::vector<Coord> bp;
    };
    Open open{0, {}};
    bool have_open = false;

    auto flush = [&](Coord x) {
        if (!have_open) return;
        if (x > open.x0)
            for (size_t k = 0; k + 1 < open.bp.size(); k += 2) out.push_back({open.x0, open.bp[k], x, open.bp[k + 1]});
        have_open = false;
    };

    size_t i = 0;
    while (i < edges.size()) {
        const Coord x = edges[i].x;
        while (i < edges.size() && edges[i].x == x) {
            toggle(bp, edges[i].ylo);
            toggle(bp, edges[i].yhi);
            ++i;
        }

        
        if (have_open && open.bp == bp) continue;  //scalamy identyczne pasy
        flush(x);
        if (!bp.empty()) {
            open = {x, bp};
            have_open = true;
        }
    }
    if (have_open) have_open = false;
    return true;
}

bool path_to_boxes(const std::vector<Point>& in, Coord width, int pathtype, Coord bgn_ext, Coord end_ext, std::vector<Box>& out) {
    if (width <= 0 || in.empty()) return true;
    std::vector<Point> pts;
    pts.reserve(in.size());
    for (const auto& p : in)
        if (pts.empty() || !(pts.back() == p)) pts.push_back(p);


    const Coord hw = width / 2;
    Coord e_start = 0, e_end = 0;
    switch (pathtype) {
        case 1: 
        case 2: e_start = e_end = hw; break;
        case 4:
            e_start = bgn_ext;
            e_end = end_ext;
            break;
        default: break;
    }


    if (pts.size() == 1) {
        const Point p = pts[0];
        const Box b{p.x - e_start, p.y - hw, p.x + e_end, p.y - hw + width};
        if (!b.empty()) out.push_back(b);
        return true;
    }



    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const Point a = pts[i];
        const Point b = pts[i + 1];
        const Coord ea = (i == 0) ? e_start : hw;             //przedłużenie przed a
        const Coord eb = (i + 2 == pts.size()) ? e_end : hw;  //przedłużenie za b
        if (a.y == b.y) {
            const bool fwd = a.x < b.x;
            const Coord lo = fwd ? a.x - ea : b.x - eb;
            const Coord hi = fwd ? b.x + eb : a.x + ea;
            out.push_back({lo, a.y - hw, hi, a.y - hw + width});
        } else if (a.x == b.x) {
            const bool fwd = a.y < b.y;
            const Coord lo = fwd ? a.y - ea : b.y - eb;
            const Coord hi = fwd ? b.y + eb : a.y + ea;
            out.push_back({a.x - hw, lo, a.x - hw + width, hi});
        } else {
            return false;
        }
    }

    return true;
}
} 
