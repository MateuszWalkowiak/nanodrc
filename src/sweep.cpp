#include "nanodrc/sweep.hpp"

#include <algorithm>

namespace nanodrc {
namespace {


struct Event {
    Coord at;
    bool insert;
    Interval iv;
};


inline bool iv_less(const Interval& a, const Interval& b) { return a.lo < b.lo || (a.lo == b.lo && a.hi < b.hi); }
}  


std::vector<Strip> sweep_union(std::span<const Box> boxes, SweepAxis axis) {
    std::vector<Event> ev;
    ev.reserve(boxes.size() * 2);
    for (const auto& b : boxes) {
        if (b.empty()) continue;
        if (axis == SweepAxis::Y) {
            ev.push_back({b.y1, true, {b.x1, b.x2}});
            ev.push_back({b.y2, false, {b.x1, b.x2}});
        } else {
            ev.push_back({b.x1, true, {b.y1, b.y2}});
            ev.push_back({b.x2, false, {b.y1, b.y2}});
        }
    }
    std::sort(ev.begin(), ev.end(), [](const Event& a, const Event& b) { return a.at < b.at; });

    std::vector<Strip> strips;
    std::vector<Interval> active; //posortowane lo - hi
    std::vector<Interval> merged;

    size_t i = 0;
    while (i < ev.size()) {
        const Coord c = ev[i].at;
        while (i < ev.size() && ev[i].at == c) {
            const Interval iv = ev[i].iv;
            if (ev[i].insert) {
                active.insert(std::upper_bound(active.begin(), active.end(), iv, iv_less), iv);
            } else {
                auto it = std::lower_bound(active.begin(), active.end(), iv, iv_less);
                //musi istnieć identyczny
                if (it != active.end() && *it == iv) active.erase(it);
            }
            ++i;
        }
        if (i >= ev.size()) break;//ostatnia współrzędna
        const Coord next = ev[i].at;

        merged.clear();
        for (const auto& iv : active) {
            if (!merged.empty() && iv.lo <= merged.back().hi)
                merged.back().hi = std::max(merged.back().hi, iv.hi);
            else
                merged.push_back(iv);
        }
        if (merged.empty()) continue;
        if (!strips.empty() && strips.back().hi == c && strips.back().iv == merged) {
            strips.back().hi = next;
        } else {
            strips.push_back({c, next, merged});
        }
    }
    return strips;
}

std::vector<Box> strips_to_boxes(const std::vector<Strip>& strips, SweepAxis axis) {
    std::vector<Box> out;
    size_t n = 0;
    for (const auto& s : strips) n += s.iv.size();
    out.reserve(n);
    for (const auto& s : strips)
        for (const auto& iv : s.iv) out.push_back(axis == SweepAxis::Y ? Box{iv.lo, s.lo, iv.hi, s.hi} : Box{s.lo, iv.lo, s.hi, iv.hi});
    
    return out;
}
std::vector<Box> merge_boxes(std::span<const Box> boxes) { return strips_to_boxes(sweep_union(boxes, SweepAxis::Y), SweepAxis::Y); }


std::vector<Box> subtract(const Box& region, std::span<const Box> cover) {
    std::vector<Box> out;
    if (region.empty()) return out;
    std::vector<Box> clipped;
    clipped.reserve(cover.size());
    for (const auto& c : cover) {
        const Box b = c.intersect(region);
        if (!b.empty()) clipped.push_back(b);
    }


    const auto strips = sweep_union(clipped, SweepAxis::Y);
    Coord y = region.y1;
    for (const auto& s : strips) {
        if (s.lo > y) out.push_back({region.x1, y, region.x2, s.lo});
        Coord x = region.x1;
        for (const auto& iv : s.iv) {
            if (iv.lo > x) out.push_back({x, s.lo, iv.lo, s.hi});
            x = std::max(x, iv.hi);
        }
        if (x < region.x2) out.push_back({x, s.lo, region.x2, s.hi});
        y = s.hi;
    }
    if (y < region.y2) out.push_back({region.x1, y, region.x2, region.y2});
    return out;
}
Area union_area(std::span<const Box> boxes) {
    Area a = 0;
    for (const auto& s : sweep_union(boxes, SweepAxis::Y))
        for (const auto& iv : s.iv) a += Area(iv.hi - iv.lo) * Area(s.hi - s.lo);
    return a;
}
}  
