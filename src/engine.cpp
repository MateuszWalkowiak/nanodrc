#include "nanodrc/engine.hpp"
#include "nanodrc/runs.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace nanodrc {
namespace {
using Clock = std::chrono::steady_clock;
double seconds_since(Clock::time_point t0) { return std::chrono::duration<double>(Clock::now() - t0).count(); }

//stoper na wątek
struct Lap {
    Clock::time_point t = Clock::now();
    double take() {
        const auto now = Clock::now();
        const double d = std::chrono::duration<double>(now - t).count();
        t = now;
        return d;
    }
};



struct UnionFind {
    std::vector<std::uint32_t> parent;
    explicit UnionFind(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0u); }
    std::uint32_t find(std::uint32_t x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;


    }
    void unite(std::uint32_t a, std::uint32_t b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[std::max(a, b)] = std::min(a, b);
    }
};

//siatka kafelków na całą warstwę
struct TileGrid {
    Box extent{};
    Coord size = 1;
    int nx = 1, ny = 1;


    size_t count() const { return static_cast<size_t>(nx) * ny; }
    Box core(size_t t) const {
        const int ix = static_cast<int>(t % nx), iy = static_cast<int>(t / nx);
        const Coord x1 = extent.x1 + ix * size, y1 = extent.y1 + iy * size;
        return {x1, y1, ix == nx - 1 ? extent.x2 : x1 + size, iy == ny - 1 ? extent.y2 : y1 + size};
    }

    int col(Coord x) const { return static_cast<int>(std::clamp<Coord>(floordiv(x - extent.x1), 0, nx - 1)); }
    int row(Coord y) const { return static_cast<int>(std::clamp<Coord>(floordiv(y - extent.y1), 0, ny - 1)); }

private:
    Coord floordiv(Coord v) const { return v >= 0 ? v / size : -((-v + size - 1) / size); }
};

constexpr double kTargetBoxesPerTile = 4000.0;
TileGrid make_grid(const Box& bb, size_t nboxes, Coord halo, const EngineOptions& opt, double dbu_per_um) {
    TileGrid g;
    g.extent = bb;
    const Coord W = std::max<Coord>(1, bb.width());
    const Coord H = std::max<Coord>(1, bb.height());
    if (opt.flat) {
        g.size = std::max(W, H) + 1;
        g.nx = g.ny = 1;
        return g;
    }
    double size;
    if (opt.tile_um > 0) {
        size = opt.tile_um * dbu_per_um;
    } else {
        const double area = static_cast<double>(W) * static_cast<double>(H);
        size = std::sqrt(area * kTargetBoxesPerTile / std::max<double>(1, static_cast<double>(nboxes)));
    }
    size = std::max({size, 4.0 * static_cast<double>(halo), 64.0});
    //ograniczenie liczby kafelków
    while ((static_cast<double>(W) / size + 1) * (static_cast<double>(H) / size + 1) > 4e6) size *= 2;
    g.size = static_cast<Coord>(size);
    g.nx = static_cast<int>((W + g.size - 1) / g.size);
    g.ny = static_cast<int>((H + g.size - 1) / g.size);
    g.nx = std::max(g.nx, 1);
    g.ny = std::max(g.ny, 1);
    return g;
}


std::vector<std::vector<std::uint32_t>> bin_boxes(const TileGrid& g, const std::vector<Box>& boxes, Coord halo) {
    std::vector<std::vector<std::uint32_t>> bins(g.count());
    if (g.count() == 1) {
        bins[0].resize(boxes.size());
        std::iota(bins[0].begin(), bins[0].end(), 0u);
        return bins;
    }
    for (std::uint32_t i = 0; i < boxes.size(); ++i) {
        const Box& b = boxes[i];
        const int ix1 = g.col(b.x1 - halo), ix2 = g.col(b.x2 + halo);
        const int iy1 = g.row(b.y1 - halo), iy2 = g.row(b.y2 + halo);
        for (int iy = iy1; iy <= iy2; ++iy)
            for (int ix = ix1; ix <= ix2; ++ix) bins[static_cast<size_t>(iy) * g.nx + ix].push_back(i);
    }
    return bins;
}

Coord to_dbu(double um, double dbu_per_um) { return static_cast<Coord>(std::llround(um * dbu_per_um)); }
// ======================== width / space

void spacing_pass(const std::vector<Box>& boxes, const std::vector<size_t>& ids, std::vector<RuleResult>& res, const EngineOptions& opt,
                  double dbu_per_um) {
    if (boxes.empty()) return;
    Coord halo = 1;
    for (size_t id : ids) halo = std::max(halo, res[id].threshold_dbu + 1);
    Lap lap;
    const TileGrid grid = make_grid(bounding_box(boxes), boxes.size(), halo, opt, dbu_per_um);
    const auto bins = bin_boxes(grid, boxes, halo);
    PhaseTimes acc;
    acc.bin = lap.take();
    const long ntiles = static_cast<long>(grid.count());
    std::vector<std::vector<Marker>> markers(ids.size());
    bool need_gaps = false;
    for (size_t id : ids) need_gaps = need_gaps || res[id].rule.kind == RuleKind::Space;

#pragma omp parallel
    {
        std::vector<std::vector<Marker>> local(ids.size());
        std::vector<Box> clipped;
        std::vector<Marker> tmp;
        PhaseTimes th;
        Lap tl;
#pragma omp for schedule(dynamic, 1) nowait
        for (long t = 0; t < ntiles; ++t) {
            if (bins[t].empty()) continue;
            tl.take();
            const Box core = grid.core(static_cast<size_t>(t));
            const Box window = core.bloated(halo);
            clipped.clear();
            for (std::uint32_t id : bins[t]) {
                const Box c = boxes[id].intersect(window);
                if (!c.empty()) clipped.push_back(c);
            }
            th.clip += tl.take();
            if (clipped.empty()) continue;
            const RunSet ry = sweep_runs(clipped, SweepAxis::Y, {need_gaps, false});
            const RunSet rx = sweep_runs(clipped, SweepAxis::X, {need_gaps, false});
            th.sweep += tl.take();
            std::optional<GridIndex> merged;
            for (size_t k = 0; k < ids.size(); ++k) {
                const RuleResult& r = res[ids[k]];
                tmp.clear();
                if (r.rule.kind == RuleKind::Width) {
                    check_width(ry, rx, window, r.threshold_dbu, tmp);
                } else {
                    check_space(ry, rx, r.threshold_dbu, tmp);
                    if (r.rule.metric == Metric::Euclidean) {

                        if (!merged) {
                            std::vector<Box> rb;
                            rb.reserve(ry.runs.size());
                            for (const auto& run : ry.runs) rb.push_back(run.box(SweepAxis::Y));
                            merged.emplace(rb);
                        }
                        check_space_corners(*merged, r.threshold_dbu, tmp);
                    }
                }
                for (const auto& m : tmp)
                    if (m.box.touches(core)) local[k].push_back(m);
            }
            th.kernel += tl.take();
        }
#pragma omp critical
        {
            for (size_t k = 0; k < ids.size(); ++k) markers[k].insert(markers[k].end(), local[k].begin(), local[k].end());
            acc.clip += th.clip;
            acc.sweep += th.sweep;
            acc.kernel += th.kernel;
        }
        
    }
    lap.take();
    for (size_t k = 0; k < ids.size(); ++k) {
        res[ids[k]].violations = group_markers(std::move(markers[k]));
        res[ids[k]].tiles = grid.count();
    }
    acc.group = lap.take();
    if (opt.phases) {
        opt.phases->bin += acc.bin;
        opt.phases->clip += acc.clip;
        opt.phases->sweep += acc.sweep;
        opt.phases->kernel += acc.kernel;
        opt.phases->group += acc.group;
    }
}

// ====================== min area

struct Seg {
    Coord lo, hi;
    std::uint32_t comp;
};

struct TileComponents {
    std::vector<Area> area;
    std::vector<std::vector<Box>> boxes;  //tylko dla komponentów poniżej progu
    std::vector<Seg> left, right, bottom, top;
};

void match_segments(std::vector<Seg> a, std::vector<Seg> b, std::uint32_t off_a, std::uint32_t off_b, UnionFind& uf) {
    auto by_lo = [](const Seg& x, const Seg& y) { return x.lo < y.lo; };
    std::sort(a.begin(), a.end(), by_lo);
    std::sort(b.begin(), b.end(), by_lo);
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].lo < b[j].hi && b[j].lo < a[i].hi) uf.unite(off_a + a[i].comp, off_b + b[j].comp);
        if (a[i].hi < b[j].hi)
            ++i;
        else
            ++j;
    }
}

void area_pass(const std::vector<Box>& boxes, RuleResult& rr, const EngineOptions& opt, double dbu_per_um) {
    if (boxes.empty()) return;
    const Area threshold = rr.threshold_dbu;
    Lap lap;
    const TileGrid grid = make_grid(bounding_box(boxes), boxes.size(), 0, opt, dbu_per_um);
    const auto bins = bin_boxes(grid, boxes, 0);
    const long ntiles = static_cast<long>(grid.count());
    std::vector<TileComponents> tiles(grid.count());
    PhaseTimes acc;
    acc.bin = lap.take();

#pragma omp parallel
    {
        std::vector<Box> clipped;
        PhaseTimes th;
        Lap tl;
#pragma omp for schedule(dynamic, 1) nowait
        for (long t = 0; t < ntiles; ++t) {
            if (bins[t].empty()) continue;
            tl.take();
            const Box core = grid.core(static_cast<size_t>(t));
            clipped.clear();
            for (std::uint32_t id : bins[t]) {
                const Box c = boxes[id].intersect(core);
                if (!c.empty()) clipped.push_back(c);
            }
            th.clip += tl.take();
            if (clipped.empty()) continue;
            const RunSet rs = sweep_runs(clipped, SweepAxis::Y, {false, true});
            th.sweep += tl.take();
            const auto nr = static_cast<std::uint32_t>(rs.runs.size());
            UnionFind uf(nr);
            for (const auto& [a, b] : rs.links) uf.unite(a, b);

            //przenumerowanie komponentów
            TileComponents& tc = tiles[t];
            std::vector<std::int64_t> cid(nr, -1);
            std::vector<std::uint32_t> comp_of(nr);
            for (std::uint32_t n = 0; n < nr; ++n) {
                const std::uint32_t r = uf.find(n);
                if (cid[r] < 0) {
                    cid[r] = static_cast<std::int64_t>(tc.area.size());
                    tc.area.push_back(0);
                }
                comp_of[n] = static_cast<std::uint32_t>(cid[r]);
            }
            for (std::uint32_t n = 0; n < nr; ++n) tc.area[comp_of[n]] += rs.runs[n].box(SweepAxis::Y).area();
            tc.boxes.resize(tc.area.size());
            for (std::uint32_t n = 0; n < nr; ++n) {
                const Run& r = rs.runs[n];
                const std::uint32_t c = comp_of[n];
                if (tc.area[c] < threshold) tc.boxes[c].push_back(r.box(SweepAxis::Y));
                if (r.lo == core.x1) tc.left.push_back({r.s0, r.s1, c});
                if (r.hi == core.x2) tc.right.push_back({r.s0, r.s1, c});
                if (r.s0 == core.y1) tc.bottom.push_back({r.lo, r.hi, c});
                if (r.s1 == core.y2) tc.top.push_back({r.lo, r.hi, c});
            }
            th.kernel += tl.take();
        }
#pragma omp critical
        {
            acc.clip += th.clip;
            acc.sweep += th.sweep;
            acc.kernel += th.kernel;
        }
    }
    lap.take();

    //sklejenie komponentów na granicach kafelków
    std::vector<std::uint32_t> off(tiles.size() + 1, 0);
    for (size_t t = 0; t < tiles.size(); ++t) off[t + 1] = off[t] + static_cast<std::uint32_t>(tiles[t].area.size());
    UnionFind uf(off.back());
    for (int iy = 0; iy < grid.ny; ++iy) {
        for (int ix = 0; ix < grid.nx; ++ix) {
            const size_t t = static_cast<size_t>(iy) * grid.nx + ix;
            if (ix + 1 < grid.nx) match_segments(tiles[t].right, tiles[t + 1].left, off[t], off[t + 1], uf);
            if (iy + 1 < grid.ny) match_segments(tiles[t].top, tiles[t + grid.nx].bottom, off[t], off[t + grid.nx], uf);
        }
    }
    std::vector<Area> total(off.back(), 0);
    for (size_t t = 0; t < tiles.size(); ++t)
        for (std::uint32_t c = 0; c < tiles[t].area.size(); ++c) total[uf.find(off[t] + c)] += tiles[t].area[c];

    std::map<std::uint32_t, std::vector<Box>> small;
    for (size_t t = 0; t < tiles.size(); ++t) {
        for (std::uint32_t c = 0; c < tiles[t].area.size(); ++c) {
            const std::uint32_t r = uf.find(off[t] + c);
            if (total[r] < threshold) {
                auto& v = small[r];
                v.insert(v.end(), tiles[t].boxes[c].begin(), tiles[t].boxes[c].end());
            }
        }
    }
    for (auto& [root, bx] : small) {
        Violation v;
        v.region = merge_boxes(bx);
        v.bbox = bounding_box(v.region);
        v.value = static_cast<double>(total[root]);
        rr.violations.push_back(std::move(v));
    }
    std::sort(rr.violations.begin(), rr.violations.end(), [](const Violation& a, const Violation& b) { return a.bbox < b.bbox; });
    rr.tiles = grid.count();
    acc.stitch = lap.take();
    if (opt.phases) {
        opt.phases->bin += acc.bin;
        opt.phases->clip += acc.clip;
        opt.phases->sweep += acc.sweep;
        opt.phases->kernel += acc.kernel;
        opt.phases->stitch += acc.stitch;
    }
}

// =========== enclosure

void enclosure_pass(const std::vector<Box>& inner, const std::vector<Box>& outer, RuleResult& rr, const EngineOptions& opt) {
    if (inner.empty()) return;
    Lap lap;
    std::vector<Box> vias = inner;
    std::sort(vias.begin(), vias.end());
    vias.erase(std::unique(vias.begin(), vias.end()), vias.end());
    const GridIndex idx(outer);
    PhaseTimes acc;
    acc.bin = lap.take();
    std::vector<Marker> markers;
    const long n = static_cast<long>(vias.size());
    const Coord e = rr.threshold_dbu;
#pragma omp parallel
    {
        std::vector<Marker> local;
        Lap tl;
#pragma omp for schedule(dynamic, 1024) nowait
        for (long i = 0; i < n; ++i) {
            //jeden kształt zawiera via razem z marginesem
            const Box need = vias[i].bloated(e);
            bool inside = false;
            idx.query(vias[i], [&](std::uint32_t, const Box& b) { inside = inside || b.contains(need); });
            if (!inside) check_enclosure(vias[i], idx, e, local);
        }
        const double t = tl.take();
#pragma omp critical
        {
            markers.insert(markers.end(), local.begin(), local.end());
            acc.kernel += t;
        }
    }
    lap.take();
    rr.violations = group_markers(std::move(markers));
    rr.tiles = 1;
    acc.group = lap.take();
    if (opt.phases) {
        opt.phases->bin += acc.bin;
        opt.phases->kernel += acc.kernel;
        opt.phases->group += acc.group;
    }
}
} 

std::vector<Violation> group_markers(std::vector<Marker> markers, bool min_value) {
    std::vector<Violation> out;
    if (markers.empty()) return out;
    std::sort(markers.begin(), markers.end(), [&](const Marker& a, const Marker& b) {
        return a.box < b.box || (a.box == b.box && (min_value ? a.value < b.value : a.value > b.value));
    });
    markers.erase(std::unique(markers.begin(), markers.end(), [](const Marker& a, const Marker& b) { return a.box == b.box; }), markers.end());

    std::vector<Box> boxes(markers.size());
    for (size_t i = 0; i < markers.size(); ++i) boxes[i] = markers[i].box;
    const GridIndex idx(boxes);

    UnionFind uf(boxes.size());
    for (std::uint32_t i = 0; i < boxes.size(); ++i)
        idx.query(boxes[i], [&](std::uint32_t j, const Box& b) {
            if (j > i && boxes[i].edge_connected(b)) uf.unite(i, j);
        });

    std::map<std::uint32_t, std::vector<std::uint32_t>> groups;

    for (std::uint32_t i = 0; i < boxes.size(); ++i) groups[uf.find(i)].push_back(i);
    out.reserve(groups.size());
    for (const auto& [root, members] : groups) {
        std::vector<Box> bx;
        bx.reserve(members.size());
        double v = markers[members[0]].value;
        for (auto m : members) {
            bx.push_back(boxes[m]);
            v = min_value ? std::min(v, markers[m].value) : std::max(v, markers[m].value);
        }
        Violation vi;
        vi.region = merge_boxes(bx);
        vi.bbox = bounding_box(vi.region);
        vi.value = v;
        out.push_back(std::move(vi));
    }

    std::sort(out.begin(), out.end(), [](const Violation& a, const Violation& b) { return a.bbox < b.bbox; });
    return out;
}

std::vector<RuleResult> run_rules(const FlatLayout& fl, const RuleDeck& deck, double dbu_per_um, const EngineOptions& opt) {
#ifdef _OPENMP
    if (opt.threads > 0) omp_set_num_threads(opt.threads);
#endif
    std::vector<RuleResult> res(deck.rules.size());
    for (size_t i = 0; i < deck.rules.size(); ++i) {
        res[i].rule = deck.rules[i];
        const double v = deck.rules[i].value_um;
        res[i].threshold_dbu = deck.rules[i].kind == RuleKind::MinArea ? to_dbu(v * dbu_per_um, dbu_per_um) : to_dbu(v, dbu_per_um);
    }
    std::map<std::string, std::vector<size_t>> spacing_jobs;
    for (size_t i = 0; i < res.size(); ++i)
        if (res[i].rule.kind == RuleKind::Width || res[i].rule.kind == RuleKind::Space) spacing_jobs[res[i].rule.layer].push_back(i);

    for (const auto& [layer, ids] : spacing_jobs) {
        const auto t0 = Clock::now();
        spacing_pass(fl.layer(deck.key(layer)), ids, res, opt, dbu_per_um);
        const double dt = seconds_since(t0);
        for (size_t id : ids) res[id].seconds = dt / static_cast<double>(ids.size());
    }
    for (auto& r : res) {
        const auto t0 = Clock::now();
        if (r.rule.kind == RuleKind::MinArea)
            area_pass(fl.layer(deck.key(r.rule.layer)), r, opt, dbu_per_um);
        else if (r.rule.kind == RuleKind::Enclosure)
            enclosure_pass(fl.layer(deck.key(r.rule.layer)), fl.layer(deck.key(r.rule.outer)), r, opt);
        else
            continue;
        r.seconds = seconds_since(t0);
    }
    return res;
}

}
