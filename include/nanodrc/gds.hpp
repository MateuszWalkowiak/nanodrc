#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "nanodrc/geometry.hpp"

namespace nanodrc {

struct LayerKey {
    int layer = 0;
    int datatype = 0;
    friend constexpr bool operator==(const LayerKey&, const LayerKey&) = default;
    friend constexpr auto operator<=>(const LayerKey&, const LayerKey&) = default;
};

struct LayerKeyHash {
    size_t operator()(const LayerKey& k) const noexcept { return std::hash<std::int64_t>{}((static_cast<std::int64_t>(k.layer) << 32) ^ k.datatype); }
};

//transformacja instancji: odbicie względem x, obrót, skala i przesunięcie
struct Transform {
    bool mirror_x = false;
    int rot90 = 0;  // ilość obrotów o 90 stopni w lewo 
    double mag = 1.0;
    Point disp{};

    Point apply(Point p) const;
    Box apply(const Box& b) const;
    bool is_identity() const { return !mirror_x && rot90 == 0 && mag == 1.0 && disp == Point{}; }
};

struct GdsPolygon {
    LayerKey key;
    std::vector<Point> pts;
};
struct GdsPath {
    LayerKey key;
    int pathtype = 0;
    Coord width = 0;
    Coord bgn_ext = 0;
    Coord end_ext = 0;
    std::vector<Point> pts;
};

struct GdsRef {
    std::string cell;
    Transform trans;
    int cols = 1;
    int rows = 1;
    Point col_step{};
    Point row_step{};
};

struct GdsCell {
    std::string name;
    std::vector<GdsPolygon> polygons;
    std::vector<GdsPath> paths;
    std::vector<GdsRef> refs;
};

struct ReadStats {
    size_t polygons = 0, paths = 0, boxes = 0, srefs = 0, arefs = 0, texts = 0;
    size_t unsupported_angle = 0, non_unit_mag = 0;
};
struct Library {
    std::string name;
    double user_unit = 1e-3;   
    double dbu_meters = 1e-9;  //1 dbu w metrach
    std::vector<GdsCell> cells;
    std::unordered_map<std::string, size_t> cell_index;
    ReadStats stats;

    const GdsCell* find(const std::string& n) const {
        auto it = cell_index.find(n);
        return it == cell_index.end() ? nullptr : &cells[it->second];
    }
    //ilość dbu na 1 mikron
    double dbu_per_um() const { return 1e-6 / dbu_meters; }
    std::vector<std::string> top_cells() const;
};
Library read_gds(const std::string& path);

class GdsWriter {
public:
    GdsWriter(const std::string& path, const std::string& libname, double user_unit = 1e-3, double dbu_meters = 1e-9);
    ~GdsWriter();
    GdsWriter(const GdsWriter&) = delete;
    GdsWriter& operator=(const GdsWriter&) = delete;
    void begin_cell(const std::string& name);
    void end_cell();
    void box(LayerKey key, const Box& b);
    void polygon(LayerKey key, const std::vector<Point>& pts);
    void path(LayerKey key, const std::vector<Point>& pts, Coord width, int pathtype = 0);
    void sref(const std::string& cell, Point at, int rot90 = 0, bool mirror_x = false);
    void aref(const std::string& cell, Point origin, int cols, int rows, Point col_step, Point row_step, int rot90 = 0, bool mirror_x = false);
    void close();

private:
    void record(std::uint8_t type, std::uint8_t dtype, const std::uint8_t* data, size_t n);
    void rec_none(std::uint8_t type);
    void rec_i16(std::uint8_t type, std::initializer_list<std::int16_t> v);
    void rec_i32(std::uint8_t type, const std::vector<std::int32_t>& v);
    void rec_str(std::uint8_t type, const std::string& s);
    void rec_real8(std::uint8_t type, std::initializer_list<double> v);
    void write_strans(int rot90, bool mirror_x);

    std::ofstream out_;
    bool closed_ = false;
};

}  
