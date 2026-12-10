#include "nanodrc/flatten.hpp"

#include <algorithm>
#include <atomic>
#include <optional>
#include <set>
#include <stdexcept>

namespace nanodrc {
namespace {
class LayerFlattener {
public:
    LayerFlattener(const Library& lib, LayerKey key) : lib_(lib), key_(key), memo_(lib.cells.size()), state_(lib.cells.size(), 0) {}

    const std::vector<Box>& flat(size_t ci) {
        if (memo_[ci]) return *memo_[ci];
        if (state_[ci] == 1) throw std::runtime_error("rekurencyjne odwołanie komórek, w tym '" + lib_.cells[ci].name + "'");
        state_[ci] = 1;
        const GdsCell& cell = lib_.cells[ci];
        std::vector<Box> out;

        for (const auto& p : cell.polygons)
            if (p.key == key_ && !decompose_manhattan(p.pts, out)) ++non_manhattan;
        for (const auto& p : cell.paths)
            if (p.key == key_ && !path_to_boxes(p.pts, p.width, p.pathtype, p.bgn_ext, p.end_ext, out)) ++non_manhattan;

        for (const auto& r : cell.refs) {
            const size_t child = lib_.cell_index.at(r.cell);
            const std::vector<Box>& sub = flat(child);
            if (sub.empty()) continue;
            Transform base = r.trans;
            base.disp = {};
            std::vector<Box> local;
            local.reserve(sub.size());
            for (const auto& b : sub) local.push_back(base.apply(b));
           
            const size_t need = out.size() + local.size() * static_cast<size_t>(r.cols) * r.rows;
            if (out.capacity() < need) out.reserve(std::max(need, 2 * out.capacity()));

            for (int row = 0; row < r.rows; ++row) {
                for (int col = 0; col < r.cols; ++col) {
                    const Coord dx = r.trans.disp.x + col * r.col_step.x + row * r.row_step.x;
                    const Coord dy = r.trans.disp.y + col * r.col_step.y + row * r.row_step.y;
                    for (const auto& b : local) out.push_back({b.x1 + dx, b.y1 + dy, b.x2 + dx, b.y2 + dy});
                }
            }
        }
        state_[ci] = 2;
        memo_[ci] = std::move(out);
        return *memo_[ci];
    }

    size_t non_manhattan = 0;
    std::vector<Box> take(size_t ci) { return memo_[ci] ? std::move(*memo_[ci]) : std::vector<Box>{}; }


private:
    const Library& lib_;
    LayerKey key_;
    std::vector<std::optional<std::vector<Box>>> memo_;
    std::vector<int> state_;
};


size_t count_instances(const Library& lib, size_t ci, std::vector<std::optional<size_t>>& memo) {
    if (memo[ci]) return *memo[ci];
    size_t n = 0;
    for (const auto& r : lib.cells[ci].refs) {
        const size_t k = static_cast<size_t>(r.cols) * r.rows;
        n += k * (1 + count_instances(lib, lib.cell_index.at(r.cell), memo));
    }
    memo[ci] = n;
    return n;
}

}  

std::vector<LayerKey> used_layers(const Library& lib) {
    std::set<LayerKey> s;
    for (const auto& c : lib.cells) {
        for (const auto& p : c.polygons) s.insert(p.key);
        for (const auto& p : c.paths) s.insert(p.key);
    }


    return {s.begin(), s.end()};
}

FlatLayout flatten(const Library& lib, const std::string& top, std::vector<LayerKey> keys) {
    auto it = lib.cell_index.find(top);
    if (it == lib.cell_index.end()) throw std::runtime_error("nie znaleziono komórki top: " + top);
    const size_t top_ci = it->second;
    if (keys.empty()) keys = used_layers(lib);
    FlatLayout fl;
    std::vector<std::vector<Box>> results(keys.size());
    std::atomic<size_t> nm{0};
    std::string error;

#pragma omp parallel for schedule(dynamic, 1)
    for (long i = 0; i < static_cast<long>(keys.size()); ++i) {
        try {
            LayerFlattener f(lib, keys[i]);
            f.flat(top_ci);
            results[i] = f.take(top_ci);
            nm += f.non_manhattan;
        } catch (const std::exception& e) {
#pragma omp critical
            error = e.what();
        }
    }
    if (!error.empty()) throw std::runtime_error(error);
    for (size_t i = 0; i < keys.size(); ++i) fl.layers[keys[i]] = std::move(results[i]);
    fl.non_manhattan = nm;
    std::vector<std::optional<size_t>> memo(lib.cells.size());
    fl.instances = count_instances(lib, top_ci, memo);
    return fl;
}

}  
