#include "nanodrc/runs.hpp"
#include <algorithm>

namespace nanodrc {
namespace {
struct Event {
    Coord at;
    Coord lo, hi;
    bool insert;
};

struct OpenIv {
    Coord lo, hi;
    std::uint32_t id;
};

inline bool iv_less(const Interval& a, const Interval& b) { return a.lo < b.lo || (a.lo == b.lo && a.hi < b.hi); }

//przejście z przedziałów prev do cur
template <class OnClose, class OnOpen>
void advance(const std::vector<OpenIv>& prev, const std::vector<Interval>& cur, std::vector<OpenIv>& next, OnClose&& on_close, OnOpen&& on_open) {
    next.clear();
    size_t i = 0, j = 0;
    while (i < prev.size() || j < cur.size()) {
        if (i < prev.size() && j < cur.size() && prev[i].lo == cur[j].lo && prev[i].hi == cur[j].hi) {
            next.push_back(prev[i]);
            ++i;
            ++j;
        } else if (j >= cur.size() || (i < prev.size() && prev[i].lo <= cur[j].lo)) {
            on_close(prev[i++]);
        } else {
            next.push_back({cur[j].lo, cur[j].hi, on_open(cur[j])});
            ++j;
        }
    }
}
} 


RunSet sweep_runs(std::span<const Box> boxes, SweepAxis axis, RunOptions opt) {
    RunSet rs;
    rs.axis = axis;

    std::vector<Event> ev;
    ev.reserve(boxes.size() * 2);
    for (const auto& b : boxes) {
        if (b.empty()) continue;
        if (axis == SweepAxis::Y) {
            ev.push_back({b.y1, b.x1, b.x2, true});
            ev.push_back({b.y2, b.x1, b.x2, false});
        } else {
            ev.push_back({b.x1, b.y1, b.y2, true});
            ev.push_back({b.x2, b.y1, b.y2, false});
        }

    }
    if (ev.empty()) return rs;
    std::sort(ev.begin(), ev.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
    rs.runs.reserve(ev.size() / 2);

    std::vector<Interval> active;//posortowane lo - hi
    std::vector<Interval> cur, cur_gaps;
    std::vector<OpenIv> open, open_next, gaps, gaps_next;
    std::vector<OpenIv> closed, opened;


    size_t e = 0;
    while (e < ev.size()) {
        const Coord c = ev[e].at;
        for (; e < ev.size() && ev[e].at == c; ++e) {
            const Interval iv{ev[e].lo, ev[e].hi};
            if (ev[e].insert) {
                active.insert(std::upper_bound(active.begin(), active.end(), iv, iv_less), iv);
            } else {
                auto it = std::lower_bound(active.begin(), active.end(), iv, iv_less);
                if (it != active.end() && *it == iv) active.erase(it);
            }
        }

        //przekrój sumy nad c
        cur.clear();
        for (const auto& iv : active) {
            if (!cur.empty() && iv.lo <= cur.back().hi)
                cur.back().hi = std::max(cur.back().hi, iv.hi);
            else
                cur.push_back(iv);
        }

        closed.clear();
        opened.clear();
        advance(
            open, cur, open_next,
            [&](const OpenIv& o) {
                rs.runs[o.id].s1 = c;
                if (opt.links) closed.push_back(o);
            },
            [&](const Interval& iv) {
                const auto id = static_cast<std::uint32_t>(rs.runs.size());
                rs.runs.push_back({iv.lo, iv.hi, c, c});
                if (opt.links) opened.push_back({iv.lo, iv.hi, id});
                return id;
            });
        open.swap(open_next);

        if (opt.links) {
            //run kończący się w c
            size_t i = 0, j = 0;
            while (i < closed.size() && j < opened.size()) {
                if (closed[i].lo < opened[j].hi && opened[j].lo < closed[i].hi) rs.links.emplace_back(closed[i].id, opened[j].id);
                if (closed[i].hi < opened[j].hi)
                    ++i;
                else
                    ++j;
            }
        }



        if (opt.gaps) {
            cur_gaps.clear();
            for (size_t k = 1; k < cur.size(); ++k) cur_gaps.push_back({cur[k - 1].hi, cur[k].lo});
            advance(
                gaps, cur_gaps, gaps_next, [&](const OpenIv& o) { rs.gaps[o.id].s1 = c; },
                [&](const Interval& iv) {
                    const auto id = static_cast<std::uint32_t>(rs.gaps.size());
                    rs.gaps.push_back({iv.lo, iv.hi, c, c});
                    return id;
                });
            gaps.swap(gaps_next);
        }

    }

    return rs;
    
}
} 
