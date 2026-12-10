#include "nanodrc/gds.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <unordered_set>

namespace nanodrc {

namespace rec {
enum : std::uint8_t {
    HEADER = 0x00,
    BGNLIB = 0x01,
    LIBNAME = 0x02,
    UNITS = 0x03,
    ENDLIB = 0x04,
    BGNSTR = 0x05,
    STRNAME = 0x06,
    ENDSTR = 0x07,
    BOUNDARY = 0x08,
    PATH = 0x09,
    SREF = 0x0A,
    AREF = 0x0B,
    TEXT = 0x0C,
    LAYER = 0x0D,
    DATATYPE = 0x0E,
    WIDTH = 0x0F,
    XY = 0x10,
    ENDEL = 0x11,
    SNAME = 0x12,
    COLROW = 0x13,
    NODE = 0x15,
    TEXTTYPE = 0x16,
    STRING = 0x19,
    STRANS = 0x1A,
    MAG = 0x1B,
    ANGLE = 0x1C,
    PATHTYPE = 0x21,
    BOX = 0x2D,
    BOXTYPE = 0x2E,
    BGNEXTN = 0x30,
    ENDEXTN = 0x31,
};
} 

namespace dt {
enum : std::uint8_t { NONE = 0, BITARRAY = 1, INT16 = 2, INT32 = 3, REAL4 = 4, REAL8 = 5, STRING = 6 };
}

// ========================= transformacje

Point Transform::apply(Point p) const {
    if (mirror_x) p.y = -p.y;
    Point r;
    switch (rot90 & 3) {
        case 0: r = p; break;
        case 1: r = {-p.y, p.x}; break;
        case 2: r = {-p.x, -p.y}; break;
        default: r = {p.y, -p.x}; break;
    }
    if (mag != 1.0) {

        r.x = static_cast<Coord>(std::llround(static_cast<double>(r.x) * mag));
        r.y = static_cast<Coord>(std::llround(static_cast<double>(r.y) * mag));
    }
    return {r.x + disp.x, r.y + disp.y};
}

Box Transform::apply(const Box& b) const { return Box::from_points(apply(Point{b.x1, b.y1}), apply(Point{b.x2, b.y2})); }
std::vector<std::string> Library::top_cells() const {
    std::unordered_set<std::string> referenced;
    for (const auto& c : cells)
        for (const auto& r : c.refs) referenced.insert(r.cell);
    std::vector<std::string> tops;
    for (const auto& c : cells)
        if (!referenced.count(c.name)) tops.push_back(c.name);
    return tops;
}

// ============== dekodowanie

namespace {

inline std::int16_t be16(const std::uint8_t* p) { return static_cast<std::int16_t>((p[0] << 8) | p[1]); }
inline std::int32_t be32(const std::uint8_t* p) {
    return static_cast<std::int32_t>((std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]));
}
double decode_real8(const std::uint8_t* p) {
    const bool neg = p[0] & 0x80;
    const int exp = (p[0] & 0x7f) - 64;
    std::uint64_t mant = 0;
    for (int i = 1; i < 8; ++i) mant = (mant << 8) | p[i];
    const double v = std::ldexp(static_cast<double>(mant), -56) * std::pow(16.0, exp);


    return neg ? -v : v;
}

void encode_real8(double v, std::uint8_t out[8]) {
    std::memset(out, 0, 8);
    if (v == 0.0) return;
    const bool neg = v < 0;
    v = std::fabs(v);
    int exp = 64;
    while (v >= 1.0) {
        v /= 16.0;
        ++exp;

    }
    while (v < 1.0 / 16.0) {
        v *= 16.0;
        --exp;
    }
    auto mant = static_cast<std::uint64_t>(std::llround(std::ldexp(v, 56)));
    if (mant >= (std::uint64_t(1) << 56)) {
        mant >>= 4;
        ++exp;

    }
    out[0] = static_cast<std::uint8_t>((neg ? 0x80 : 0) | (exp & 0x7f));
    for (int i = 7; i >= 1; --i) {
        out[i] = static_cast<std::uint8_t>(mant & 0xff);
        mant >>= 8;
    }
}

std::string decode_string(const std::uint8_t* p, size_t n) {
    std::string s(reinterpret_cast<const char*>(p), n);
    while (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}


std::vector<Point> decode_xy(const std::uint8_t* p, size_t n) {
    std::vector<Point> pts(n / 8);
    for (size_t i = 0; i < pts.size(); ++i) pts[i] = {be32(p + 8 * i), be32(p + 8 * i + 4)};
    return pts;
}

}  

Library read_gds(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("nie mogę otworzyć pliku GDS: " + path);
    const auto size = static_cast<size_t>(f.tellg());
    f.seekg(0);
    std::vector<std::uint8_t> buf(size);
    if (size && !f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(size)))
        throw std::runtime_error("nie mogę odczytać pliku GDS: " + path);

    Library lib;
    GdsCell* cell = nullptr;

    enum class El { None, Boundary, Path, Box, SRef, ARef, Text, Node } el = El::None;
    LayerKey key;
    int pathtype = 0;
    Coord width = 0, bgn_ext = 0, end_ext = 0;
    std::vector<Point> xy;
    std::string sname;
    bool reflect = false;
    double angle = 0.0, mag = 1.0;
    int cols = 1, rows = 1;
    bool seen_endlib = false;

    auto reset_el = [&] {
        el = El::None;
        key = {};
        pathtype = 0;
        width = bgn_ext = end_ext = 0;
        xy.clear();
        sname.clear();
        reflect = false;
        angle = 0.0;
        mag = 1.0;
        cols = rows = 1;

    };

    auto make_transform = [&](Point disp) {
        Transform t;
        t.mirror_x = reflect;
        t.disp = disp;
        const double q = angle / 90.0;
        const double qr = std::round(q);
        if (std::fabs(q - qr) > 1e-9) ++lib.stats.unsupported_angle;

        t.rot90 = static_cast<int>(((static_cast<long long>(qr) % 4) + 4) % 4);
        if (mag != 1.0) ++lib.stats.non_unit_mag;
        t.mag = mag;
        return t;
    };

    size_t pos = 0;
    while (pos + 4 <= size && !seen_endlib) {
        const std::uint16_t len = static_cast<std::uint16_t>((buf[pos] << 8) | buf[pos + 1]);
        if (len < 4) {
            if (len == 0) break;
            throw std::runtime_error("uszkodzona długość rekordu GDS na pozycji " + std::to_string(pos));
        }
        if (pos + len > size) throw std::runtime_error("ucięty rekord GDS na pozycji " + std::to_string(pos));
        const std::uint8_t type = buf[pos + 2];
        const std::uint8_t* d = buf.data() + pos + 4;
        const size_t n = len - 4;
        pos += len;

        switch (type) {
            case rec::LIBNAME: lib.name = decode_string(d, n); break;
            case rec::UNITS:
                if (n >= 16) {
                    lib.user_unit = decode_real8(d);
                    lib.dbu_meters = decode_real8(d + 8);
                }
                break;
            case rec::ENDLIB: seen_endlib = true; break;
            case rec::BGNSTR:
                lib.cells.emplace_back();
                cell = &lib.cells.back();
                break;
            case rec::STRNAME:
                if (!cell) throw std::runtime_error("STRNAME poza strukturą");
                cell->name = decode_string(d, n);
                break;
            case rec::ENDSTR: cell = nullptr; break;
            case rec::BOUNDARY:
                reset_el();
                el = El::Boundary;
                break;
            case rec::PATH:
                reset_el();
                el = El::Path;
                break;
            case rec::BOX:
                reset_el();
                el = El::Box;
                break;
            case rec::SREF:
                reset_el();
                el = El::SRef;
                break;
            case rec::AREF:
                reset_el();
                el = El::ARef;
                break;
            case rec::TEXT:
                reset_el();
                el = El::Text;
                break;
            case rec::NODE:
                reset_el();
                el = El::Node;
                break;
            case rec::LAYER:
                if (n >= 2) key.layer = be16(d);
                break;
            case rec::DATATYPE:
            case rec::BOXTYPE:
                if (n >= 2) key.datatype = be16(d);
                break;
            case rec::PATHTYPE:
                if (n >= 2) pathtype = be16(d);
                break;
            case rec::WIDTH:
                if (n >= 4) width = std::abs(static_cast<Coord>(be32(d)));
                break;
            case rec::BGNEXTN:
                if (n >= 4) bgn_ext = be32(d);
                break;
            case rec::ENDEXTN:
                if (n >= 4) end_ext = be32(d);
                break;
            case rec::XY: xy = decode_xy(d, n); break;
            case rec::SNAME: sname = decode_string(d, n); break;
            case rec::COLROW:
                if (n >= 4) {
                    cols = be16(d);
                    rows = be16(d + 2);
                }
                break;
            case rec::STRANS:
                if (n >= 2) reflect = (be16(d) & 0x8000) != 0;
                break;
            case rec::MAG:
                if (n >= 8) mag = decode_real8(d);
                break;
            case rec::ANGLE:
                if (n >= 8) angle = decode_real8(d);
                break;
            case rec::ENDEL: {
                if (!cell) throw std::runtime_error("element poza strukturą");
                switch (el) {
                    case El::Boundary:
                        cell->polygons.push_back({key, std::move(xy)});
                        ++lib.stats.polygons;
                        break;
                    case El::Box:
                        cell->polygons.push_back({key, std::move(xy)});
                        ++lib.stats.boxes;
                        break;
                    case El::Path:
                        cell->paths.push_back({key, pathtype, width, bgn_ext, end_ext, std::move(xy)});
                        ++lib.stats.paths;
                        break;
                    case El::SRef:
                        if (!xy.empty()) {
                            cell->refs.push_back({sname, make_transform(xy[0]), 1, 1, {}, {}});
                            ++lib.stats.srefs;
                        }
                        break;
                    case El::ARef:
                        if (xy.size() >= 3 && cols > 0 && rows > 0) {
                            GdsRef r{sname, make_transform(xy[0]), cols, rows, {}, {}};
                            r.col_step = {(xy[1].x - xy[0].x) / cols, (xy[1].y - xy[0].y) / cols};
                            r.row_step = {(xy[2].x - xy[0].x) / rows, (xy[2].y - xy[0].y) / rows};
                            cell->refs.push_back(std::move(r));
                            ++lib.stats.arefs;
                        }
                        break;
                    case El::Text: ++lib.stats.texts; break;
                    default: break;
                }
                reset_el();
                break;
            }
            default: break;  
        }
    }

    for (size_t i = 0; i < lib.cells.size(); ++i) lib.cell_index[lib.cells[i].name] = i;
    for (const auto& c : lib.cells)
        for (const auto& r : c.refs)
            if (!lib.cell_index.count(r.cell))
                throw std::runtime_error("komórka '" + c.name + "' odwołuje się do nieistniejącej komórki '" + r.cell + "'");
    return lib;
}

// ================== zapis

GdsWriter::GdsWriter(const std::string& path, const std::string& libname, double user_unit, double dbu_meters) : out_(path, std::ios::binary) {
    if (!out_) throw std::runtime_error("nie mogę zapisać pliku GDS: " + path);
    rec_i16(rec::HEADER, {600});
    rec_i16(rec::BGNLIB, {126, 1, 1, 0, 0, 0, 126, 1, 1, 0, 0, 0});
    rec_str(rec::LIBNAME, libname);
    rec_real8(rec::UNITS, {user_unit, dbu_meters});
}

GdsWriter::~GdsWriter() {
    if (!closed_) {
        try {
            close();
        } catch (...) {
        }
    }
}


void GdsWriter::record(std::uint8_t type, std::uint8_t dtype, const std::uint8_t* data, size_t n) {
    if (n + 4 > 0xFFFF) throw std::runtime_error("za długi rekord GDS");
    const auto len = static_cast<std::uint16_t>(n + 4);
    const std::uint8_t hdr[4] = {static_cast<std::uint8_t>(len >> 8), static_cast<std::uint8_t>(len & 0xff), type, dtype};
    out_.write(reinterpret_cast<const char*>(hdr), 4);

    if (n) out_.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
}

void GdsWriter::rec_none(std::uint8_t type) { record(type, dt::NONE, nullptr, 0); }


void GdsWriter::rec_i16(std::uint8_t type, std::initializer_list<std::int16_t> v) {
    std::vector<std::uint8_t> b;
    for (auto x : v) {
        b.push_back(static_cast<std::uint8_t>((x >> 8) & 0xff));
        b.push_back(static_cast<std::uint8_t>(x & 0xff));
    }
    record(type, dt::INT16, b.data(), b.size());
}



void GdsWriter::rec_i32(std::uint8_t type, const std::vector<std::int32_t>& v) {
    std::vector<std::uint8_t> b;
    b.reserve(v.size() * 4);
    for (auto x : v) {
        const auto u = static_cast<std::uint32_t>(x);
        b.push_back(static_cast<std::uint8_t>(u >> 24));
        b.push_back(static_cast<std::uint8_t>(u >> 16));
        b.push_back(static_cast<std::uint8_t>(u >> 8));
        b.push_back(static_cast<std::uint8_t>(u));
    }
    record(type, dt::INT32, b.data(), b.size());
}
void GdsWriter::rec_str(std::uint8_t type, const std::string& s) {
    std::vector<std::uint8_t> b(s.begin(), s.end());
    if (b.size() % 2) b.push_back(0);
    record(type, dt::STRING, b.data(), b.size());
}



void GdsWriter::rec_real8(std::uint8_t type, std::initializer_list<double> v) {
    std::vector<std::uint8_t> b(v.size() * 8);
    size_t i = 0;
    for (double x : v) encode_real8(x, b.data() + 8 * i++);
    record(type, dt::REAL8, b.data(), b.size());
}


void GdsWriter::begin_cell(const std::string& name) {
    rec_i16(rec::BGNSTR, {126, 1, 1, 0, 0, 0, 126, 1, 1, 0, 0, 0});
    rec_str(rec::STRNAME, name);
}

void GdsWriter::end_cell() { rec_none(rec::ENDSTR); }
void GdsWriter::box(LayerKey key, const Box& b) { polygon(key, {{b.x1, b.y1}, {b.x2, b.y1}, {b.x2, b.y2}, {b.x1, b.y2}}); }


static std::int32_t to_i32(Coord c) {
    if (c < INT32_MIN || c > INT32_MAX) throw std::runtime_error("współrzędna poza zakresem GDS");
    return static_cast<std::int32_t>(c);
}


void GdsWriter::polygon(LayerKey key, const std::vector<Point>& pts) {
    if (pts.size() < 3) return;
    rec_none(rec::BOUNDARY);
    rec_i16(rec::LAYER, {static_cast<std::int16_t>(key.layer)});
    rec_i16(rec::DATATYPE, {static_cast<std::int16_t>(key.datatype)});
    std::vector<std::int32_t> v;
    v.reserve(pts.size() * 2 + 2);
    for (const auto& p : pts) {
        v.push_back(to_i32(p.x));
        v.push_back(to_i32(p.y));
    }
    v.push_back(to_i32(pts[0].x));
    v.push_back(to_i32(pts[0].y));
    rec_i32(rec::XY, v);
    rec_none(rec::ENDEL);
}

void GdsWriter::path(LayerKey key, const std::vector<Point>& pts, Coord width, int pathtype) {
    if (pts.size() < 2) return;
    rec_none(rec::PATH);
    rec_i16(rec::LAYER, {static_cast<std::int16_t>(key.layer)});
    rec_i16(rec::DATATYPE, {static_cast<std::int16_t>(key.datatype)});
    rec_i16(rec::PATHTYPE, {static_cast<std::int16_t>(pathtype)});
    rec_i32(rec::WIDTH, {to_i32(width)});
    std::vector<std::int32_t> v;
    for (const auto& p : pts) {
        v.push_back(to_i32(p.x));
        v.push_back(to_i32(p.y));
    }
    rec_i32(rec::XY, v);
    rec_none(rec::ENDEL);
}

void GdsWriter::write_strans(int rot90, bool mirror_x) {
    rot90 = ((rot90 % 4) + 4) % 4;
    if (!rot90 && !mirror_x) return;
    // STRANS to bit array (typ 1), nie int16
    const std::uint8_t bits[2] = {static_cast<std::uint8_t>(mirror_x ? 0x80 : 0), 0};
    record(rec::STRANS, dt::BITARRAY, bits, 2);
    if (rot90) rec_real8(rec::ANGLE, {90.0 * rot90});
}

void GdsWriter::sref(const std::string& cell, Point at, int rot90, bool mirror_x) {
    rec_none(rec::SREF);
    rec_str(rec::SNAME, cell);
    write_strans(rot90, mirror_x);
    rec_i32(rec::XY, {to_i32(at.x), to_i32(at.y)});
    rec_none(rec::ENDEL);
}

void GdsWriter::aref(const std::string& cell, Point origin, int cols, int rows, Point col_step, Point row_step, int rot90, bool mirror_x) {
    rec_none(rec::AREF);
    rec_str(rec::SNAME, cell);
    write_strans(rot90, mirror_x);
    rec_i16(rec::COLROW, {static_cast<std::int16_t>(cols), static_cast<std::int16_t>(rows)});
    rec_i32(rec::XY, {to_i32(origin.x), to_i32(origin.y), to_i32(origin.x + col_step.x * cols), to_i32(origin.y + col_step.y * cols),
                      to_i32(origin.x + row_step.x * rows), to_i32(origin.y + row_step.y * rows)});
    rec_none(rec::ENDEL);
}

void GdsWriter::close() {
    if (closed_) return;
    rec_none(rec::ENDLIB);
    out_.flush();
    closed_ = true;
    if (!out_) throw std::runtime_error("błąd zapisu pliku GDS");
}
}  
