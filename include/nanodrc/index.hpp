#pragma once

#include <cmath>
#include <cstdint>
#include <span>
#include <vector>
#include "nanodrc/geometry.hpp"

namespace nanodrc {

class GridIndex {
public:
    GridIndex() = default;
    explicit GridIndex(std::span<const Box> boxes, Coord cell = 0) { build(boxes, cell); }

    void build(std::span<const Box> boxes, Coord cell = 0) {
        boxes_.assign(boxes.begin(), boxes.end());
        bins_.clear();
        start_.clear();
        if (boxes_.empty()) {
            nx_ = ny_ = 0;
            return;
        }
        bbox_ = Box::inverted();
        long double sw = 0, sh = 0;
        for (const auto& b : boxes_) {
            bbox_.extend(b);
            sw += static_cast<long double>(b.width());
            sh += static_cast<long double>(b.height());
        }
        if (cell <= 0) {
            const long double avg = std::max<long double>(1, (sw + sh) / (2.0L * boxes_.size()));
            cell = static_cast<Coord>(std::max<long double>(1, 2 * avg));
        }
        const Coord W = std::max<Coord>(1, bbox_.width());
        const Coord H = std::max<Coord>(1, bbox_.height());
        //max +-4 komórki na box i max 4096 na oś
        const long double max_bins = std::max<long double>(64, 4.0L * boxes_.size());
        while (static_cast<long double>(W / cell + 1) * static_cast<long double>(H / cell + 1) > max_bins || W / cell + 1 > 4096 || H / cell + 1 > 4096)
            cell *= 2;
        cell_ = cell;
        nx_ = static_cast<int>(W / cell_ + 1);
        ny_ = static_cast<int>(H / cell_ + 1);

        //counting sort dla układu CSR
        std::vector<std::uint32_t> count(static_cast<size_t>(nx_) * ny_ + 1, 0);
        for (const auto& b : boxes_) {
            const int ix1 = bx(b.x1), ix2 = bx(b.x2), iy1 = by(b.y1), iy2 = by(b.y2);
            for (int iy = iy1; iy <= iy2; ++iy)
                for (int ix = ix1; ix <= ix2; ++ix) ++count[static_cast<size_t>(iy) * nx_ + ix + 1];
        }
        for (size_t i = 1; i < count.size(); ++i) count[i] += count[i - 1];
        start_ = count;
        bins_.resize(count.back());
        std::vector<std::uint32_t> fill(start_.begin(), start_.end() - 1);
        for (std::uint32_t id = 0; id < boxes_.size(); ++id) {
            const auto& b = boxes_[id];
            const int ix1 = bx(b.x1), ix2 = bx(b.x2), iy1 = by(b.y1), iy2 = by(b.y2);
            for (int iy = iy1; iy <= iy2; ++iy)
                for (int ix = ix1; ix <= ix2; ++ix) bins_[fill[static_cast<size_t>(iy) * nx_ + ix]++] = id;
        }
    }

    template <class F>
    void query(const Box& q, F&& f) const {
        if (nx_ == 0 || !q.touches(bbox_)) return;
        const int ix1 = bx(q.x1), ix2 = bx(q.x2), iy1 = by(q.y1), iy2 = by(q.y2);
        for (int iy = iy1; iy <= iy2; ++iy) {
            for (int ix = ix1; ix <= ix2; ++ix) {
                const size_t bin = static_cast<size_t>(iy) * nx_ + ix;
                for (std::uint32_t k = start_[bin]; k < start_[bin + 1]; ++k) {
                    const std::uint32_t id = bins_[k];
                    const Box& b = boxes_[id];
                    if (!b.touches(q)) continue;
                    if (bx(std::max(b.x1, q.x1)) != ix || by(std::max(b.y1, q.y1)) != iy) continue;
                    f(id, b);
                }
            }
        }
    }
    // pole q przykryte przez boxy
    Area covered_area(const Box& q) const {
        Area a = 0;
        query(q, [&](std::uint32_t, const Box& b) { a += b.intersect(q).area(); });
        return a;
    }
    bool fully_covered(const Box& q) const { return covered_area(q) == q.area(); }
    bool interior_empty(const Box& q) const {

        bool hit = false;
        query(q, [&](std::uint32_t, const Box& b) { hit = hit || b.overlaps(q); });
        return !hit;
    }
    const std::vector<Box>& boxes() const { return boxes_; }
    size_t size() const { return boxes_.size(); }

private:
    int bx(Coord x) const {
        const Coord i = (x - bbox_.x1) / cell_;
        return static_cast<int>(std::clamp<Coord>(x < bbox_.x1 ? -1 : i, 0, nx_ - 1));
    }
    int by(Coord y) const {
        const Coord i = (y - bbox_.y1) / cell_;
        return static_cast<int>(std::clamp<Coord>(y < bbox_.y1 ? -1 : i, 0, ny_ - 1));
    }

    std::vector<Box> boxes_;
    std::vector<std::uint32_t> bins_;
    std::vector<std::uint32_t> start_;
    Box bbox_{};
    Coord cell_ = 1;
    int nx_ = 0, ny_ = 0;
};

}  
