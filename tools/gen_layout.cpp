//nanodrc-gen: generuje syntetyczny layout z routingiem i wstrzykniętymi błędami DRC -do benchmarków i testów end-to-end
//warstwy: met1 68/20, via 68/44, met2 69/20, 1dbu = 1nm
//czysta część jest bez błędów dla rules/synthetic.drc, a każda komórka z defektem ma dokładnie jeden błąd jednej reguły(--truth)
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "nanodrc/gds.hpp"

using namespace nanodrc;

namespace {

constexpr LayerKey M1{68, 20};
constexpr LayerKey VIA{68, 44};
constexpr LayerKey M2{69, 20};


constexpr Coord S = 10000;    //bok bloku
constexpr Coord PITCH = 340;  //odstęp ścieżek
constexpr Coord WIRE = 140;   //szerokość ścieżki
constexpr Coord PAD = 260;    //pad pod via 
constexpr Coord VIA_SZ = 150;
constexpr Coord TRACK0 = 300;      //środek pierwszej ścieżki
constexpr Coord END_MARGIN = 200;  //od końca ścieżki do brzegu bloku
constexpr Coord MIN_SEG = 800;     //każda ścieżka przechodzi min area
constexpr Coord KEEP_MARGIN = 300;

struct Seg {
    Coord a, b; //wzdłuż ścieżki
};


struct Block {
    std::vector<Box> m1, via, m2_pads;
    std::vector<std::vector<Point>> m2_paths;
};
std::vector<Coord> track_centres() {
    std::vector<Coord> c;
    for (Coord t = TRACK0; t + TRACK0 <= S; t += PITCH) c.push_back(t);
    return c;
}


// Losowe odcinki na jednej ścieżce w [END_MARGIN, S - END_MARGIN], z pominięciem hole.
std::vector<Seg> make_track(std::mt19937_64& rng, Coord hole_lo, Coord hole_hi) {
    std::uniform_int_distribution<Coord> len(MIN_SEG, 4000), gap(300, 1500);
    std::vector<Seg> out;
    Coord x = END_MARGIN + gap(rng) / 3;
    while (true) {
        Coord e = x + len(rng);
        if (e > S - END_MARGIN) e = S - END_MARGIN;
        if (e - x >= MIN_SEG) {
            if (e <= hole_lo || x >= hole_hi) {
                out.push_back({x, e});
            } else {
                if (hole_lo - x >= MIN_SEG) out.push_back({x, hole_lo});
                if (e - hole_hi >= MIN_SEG) out.push_back({hole_hi, e});
            }
        }
        x = e + gap(rng);
        if (x + MIN_SEG > S - END_MARGIN) break;
    }

    return out;
}

bool covers(const std::vector<Seg>& segs, Coord p, Coord margin) {
    for (const auto& s : segs)
        if (s.a + margin <= p && p <= s.b - margin) return true;

    return false;

}

Block make_block(std::uint64_t seed, const Box* keepout) {
    std::mt19937_64 rng(seed);
    Block blk;
    const auto tc = track_centres();
    std::vector<std::vector<Seg>> h(tc.size()), v(tc.size());
    for (size_t k = 0; k < tc.size(); ++k) {
        Coord lo = S, hi = S;  // domyślnie bez dziury
        if (keepout) {
            const Box kb = keepout->bloated(KEEP_MARGIN);
            if (tc[k] + PAD / 2 > kb.y1 && tc[k] - PAD / 2 < kb.y2) {
                lo = kb.x1;
                hi = kb.x2;
            }

        }
        h[k] = make_track(rng, lo, hi);
    }
    for (size_t k = 0; k < tc.size(); ++k) {
        Coord lo = S, hi = S;

        if (keepout) {
            const Box kb = keepout->bloated(KEEP_MARGIN);
            if (tc[k] + PAD / 2 > kb.x1 && tc[k] - PAD / 2 < kb.x2) {
                lo = kb.y1;
                hi = kb.y2;
            }

        }
        v[k] = make_track(rng, lo, hi);
    }
    for (size_t k = 0; k < tc.size(); ++k)
        for (const auto& s : h[k]) blk.m1.push_back({s.a, tc[k] - WIRE / 2, s.b, tc[k] + WIRE / 2});
    for (size_t k = 0; k < tc.size(); ++k)
        for (const auto& s : v[k]) blk.m2_paths.push_back({{tc[k], s.a}, {tc[k], s.b}});


    //via na skrzyżowaniach parzysty/parzysty
    std::bernoulli_distribution place(0.6);
    for (size_t i = 0; i < tc.size(); i += 2) {
        for (size_t j = 0; j < tc.size(); j += 2) {
            const Coord x = tc[j], y = tc[i];
            if (!covers(h[i], x, 200) || !covers(v[j], y, 200) || !place(rng)) continue;
            blk.via.push_back({x - VIA_SZ / 2, y - VIA_SZ / 2, x + VIA_SZ / 2, y + VIA_SZ / 2});
            blk.m1.push_back({x - PAD / 2, y - PAD / 2, x + PAD / 2, y + PAD / 2});
            blk.m2_pads.push_back({x - PAD / 2, y - PAD / 2, x + PAD / 2, y + PAD / 2});
        }
    }
    return blk;
}
void write_block(GdsWriter& w, const std::string& name, const Block& b) {
    w.begin_cell(name);
    for (const auto& r : b.m1) w.box(M1, r);
    for (const auto& r : b.via) w.box(VIA, r);
    for (const auto& r : b.m2_pads) w.box(M2, r);
    for (const auto& p : b.m2_paths) w.path(M2, p, WIRE, 0);
    w.end_cell();
}



struct Defect {
    std::string name;
    std::string rule;  
    std::vector<std::pair<LayerKey, Box>> shapes;
};


std::vector<Defect> defects(Coord cx, Coord cy) {
    auto at = [&](Coord x1, Coord y1, Coord x2, Coord y2) { return Box{cx + x1, cy + y1, cx + x2, cy + y2}; };
    std::vector<Defect> d;
    d.push_back({"W", "M1.W", {{M1, at(-50, -500, 50, 500)}}});                                                                   //ścieżka 100nm
    d.push_back({"S", "M1.S", {{M1, at(-350, -150, -50, 150)}, {M1, at(50, -150, 350, 150)}}});                                   //przerwa 100nm
    d.push_back({"N", "M1.S", {{M1, at(-350, -450, 350, -150)}, {M1, at(-350, -150, -50, 450)}, {M1, at(50, -150, 350, 450)}}});  //notch 100nm
    d.push_back({"C", "M1.S", {{M1, at(-340, -340, -40, -40)}, {M1, at(40, 40, 340, 340)}}});                                     //róg 113nm
    d.push_back({"A", "M1.A", {{M1, at(-100, -100, 100, 100)}}});                                                                 //wysepka 0.04um2
    d.push_back({"E",
                 "V.M1",
                 {{VIA, at(-75, -75, 75, 75)},
                  {M1, at(-105, -130, 155, 130)},
                  {M1, at(155, -70, 700, 70)},
                  {M2, at(-130, -130, 130, 130)},
                  {M2, at(-70, 130, 70, 700)}}});                                                                            //enclosure m1 30nm
    d.push_back({"V", "V.M1", {{VIA, at(-75, -75, 75, 75)}, {M2, at(-130, -130, 130, 130)}, {M2, at(-70, 130, 70, 700)}}});  //via bez m1
    d.push_back({"W2", "M2.W", {{M2, at(-500, -50, 500, 50)}}});                                                             //ścieżka met2 100nm
    return d;
}
Point place_disp(int rot, bool mirror, Point at) {
    Transform t;
    t.rot90 = rot;
    t.mirror_x = mirror;
    const Box bb = t.apply(Box{0, 0, S, S});
    return {at.x - bb.x1, at.y - bb.y1};
}
} 

int main(int argc, char** argv) {
    std::string out = "synthetic.gds", truth;

    int nx = 20, ny = 20, per_defect = 3;
    std::uint64_t seed = 1;
    bool unique = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "brak wartości dla " << a << "\n";
                std::exit(2);
            }

            return argv[++i];
        };
        if (a == "--blocks") {
            nx = std::stoi(next());
            ny = std::stoi(next());
        } else if (a == "--defects") {
            per_defect = std::stoi(next());
        } else if (a == "--seed") {
            seed = std::stoull(next());
        } else if (a == "--unique") {
            unique = true;
        } else if (a == "--truth") {
            truth = next();
        } else if (a == "-h" || a == "--help") {
            std::cout << "użycie: nanodrc-gen [out.gds] [--blocks NX NY] [--defects N] [--seed S] [--unique] [--truth plik.json]\n"
                         "  NX x NY bloków 10x10 um z routingiem (NX, NY parzyste) + N kopii każdej komórki z defektem,\n"
                         "  w losowej orientacji, w dodatkowych rzędach na górze.\n"
                         "  --unique: każdy blok jest inny i zapisany płasko w TOP \n";

            return 0;

        } else {
            out = a;
        }
    }
    nx += nx % 2;
    ny += ny % 2;

    GdsWriter w(out, "NANODRC_SYNTH");
    //cztery warianty bloku złożone w kafel 2x2
    if (!unique) {
        for (int k = 0; k < 4; ++k) write_block(w, "BLOCK" + std::to_string(k), make_block(seed * 1000 + k, nullptr));
        w.begin_cell("TILE2X2");
        w.sref("BLOCK0", place_disp(0, false, {0, 0}), 0, false);
        w.sref("BLOCK1", place_disp(1, false, {S, 0}), 1, false);
        w.sref("BLOCK2", place_disp(2, true, {0, S}), 2, true);
        w.sref("BLOCK3", place_disp(3, false, {S, S}), 3, false);
        w.end_cell();
    }


    //komórki z defektem
    const Box keep{S / 2 - 1000, S / 2 - 1000, S / 2 + 1000, S / 2 + 1000};
    const auto defs = defects(S / 2, S / 2);
    for (size_t k = 0; k < defs.size(); ++k) {
        Block b = make_block(seed * 7777 + k, &keep);
        w.begin_cell("DEFECT_" + defs[k].name);
        for (const auto& r : b.m1) w.box(M1, r);
        for (const auto& r : b.via) w.box(VIA, r);
        for (const auto& r : b.m2_pads) w.box(M2, r);
        for (const auto& p : b.m2_paths) w.path(M2, p, WIRE, 0);
        for (const auto& [layer, box] : defs[k].shapes) w.box(layer, box);
        w.end_cell();
    }


    w.begin_cell("TOP");
    if (unique) {
        for (int iy = 0; iy < ny; ++iy)
            for (int ix = 0; ix < nx; ++ix) {
                const Block b = make_block(seed * 1000003 + static_cast<std::uint64_t>(iy) * nx + ix, nullptr);
                const Coord dx = ix * S, dy = iy * S;
                auto sh = [&](const Box& r) { return Box{r.x1 + dx, r.y1 + dy, r.x2 + dx, r.y2 + dy}; };
                for (const auto& r : b.m1) w.box(M1, sh(r));
                for (const auto& r : b.via) w.box(VIA, sh(r));
                for (const auto& r : b.m2_pads) w.box(M2, sh(r));
                for (const auto& p : b.m2_paths) w.path(M2, {{p[0].x + dx, p[0].y + dy}, {p[1].x + dx, p[1].y + dy}}, WIRE, 0);
            }
    } else {
        w.aref("TILE2X2", {0, 0}, nx / 2, ny / 2, {2 * S, 0}, {0, 2 * S});
    }
    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<int> rot(0, 3);
    std::bernoulli_distribution mir(0.5);
    std::map<std::string, int> expected;
    int slot = 0;
    for (int rep = 0; rep < per_defect; ++rep) {
        for (const auto& d : defs) {
            const Coord x = static_cast<Coord>(slot % nx) * S;
            const Coord y = static_cast<Coord>(ny + slot / nx) * S;
            const int r = rot(rng);
            const bool m = mir(rng);
            w.sref("DEFECT_" + d.name, place_disp(r, m, {x, y}), r, m);
            ++expected[d.rule];
            ++slot;
        }
    }
    w.end_cell();
    w.close();


    
    if (!truth.empty()) {
        std::ofstream f(truth);
        f << "{\n";
        const char* rules[] = {"M1.W", "M1.S", "M1.A", "M2.W", "M2.S", "M2.A", "V.M1", "V.M2"};
        for (size_t k = 0; k < std::size(rules); ++k)
            f << "  \"" << rules[k] << "\": " << expected[rules[k]] << (k + 1 < std::size(rules) ? ",\n" : "\n");
        f << "}\n";
    }
    std::cout << "zapisano " << out << ": bloki " << nx << "x" << ny << " (" << nx * S / 1000 << " x " << ny * S / 1000 << " um)\n";
    std::cout << "komórki z defektem: " << slot << "\n";
    return 0;
}
