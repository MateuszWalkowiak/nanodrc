#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "nanodrc/engine.hpp"
#include "nanodrc/flatten.hpp"
#include "nanodrc/gds.hpp"
#include "nanodrc/report.hpp"
#include "nanodrc/rules.hpp"

#ifndef NANODRC_VERSION
#define NANODRC_VERSION "dev"
#endif

using namespace nanodrc;
namespace {
void usage(std::ostream& os) {
    os << "użycie: nanodrc <layout.gds> <reguły.drc> [opcje]\n"
          "\n"
          "opcje:\n"
          "  -t, --top CELL       komórka top (domyślnie jedyna, do której nikt się nie odwołuje)\n"
          "  -j, --threads N      liczba wątków (domyślnie wszystkie rdzenie)\n"
          "      --tile UM        bok kafelka w um (domyślnie auto, +-4k boxów na kafelek)\n"
          "      --flat           bez kafelków, cały layout jako jedno okno\n"
          "  -o, --report PLIK    raport tekstowy do PLIKU zamiast na wyjściu\n"
          "      --json PLIK      wszystkie naruszenia w JSON\n"
          "      --lyrdb PLIK     baza markerów KLayouta\n"
          "      --markers PLIK   naruszenia jako GDS\n"
          "      --max-print N    ile naruszeń na regułę wypisać w raporcie(domyślnie 10)\n"
          "      --profile        czasy poszczególnych etapów na stderr\n"
          "      --dump-flat PLIK spłaszczone warstwy do pliku GDS\n"
          "  -q, --quiet          bez raportu tekstowego\n"
          "  -h, --help           pomoc\n" //wypisze to co tutaj
          "      --version        wersja programu\n"
          "\n"
          "kod wyjścia: 0 czysto, 1 są naruszenia, 2 błąd\n";
}
double since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
}


int main(int argc, char** argv) {
    std::vector<std::string> pos;
    std::string top, report_path, json_path, lyrdb_path, markers_path, dump_path;
    EngineOptions opt;
    size_t max_print = 10;
    bool quiet = false;
    bool profile = false;
    PhaseTimes phases;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            auto next = [&]() -> std::string {
                if (i + 1 >= argc) throw std::runtime_error("brak wartości dla " + a);
                return argv[++i];
            };
            if (a == "-h" || a == "--help") {
                usage(std::cout);
                return 0;
            } else if (a == "--version") {
                std::cout << "nanodrc " << NANODRC_VERSION << "\n";
                return 0;
            } else if (a == "-t" || a == "--top") {
                top = next();
            } else if (a == "-j" || a == "--threads") {
                opt.threads = std::stoi(next());
            } else if (a == "--tile") {
                opt.tile_um = std::stod(next());
            } else if (a == "--flat") {
                opt.flat = true;
            } else if (a == "-o" || a == "--report") {
                report_path = next();
            } else if (a == "--json") {
                json_path = next();
            } else if (a == "--lyrdb") {
                lyrdb_path = next();
            } else if (a == "--markers") {
                markers_path = next();
            } else if (a == "--max-print") {
                max_print = std::stoul(next());
            } else if (a == "--dump-flat") {
                dump_path = next();
            } else if (a == "--profile") {
                profile = true;
            } else if (a == "-q" || a == "--quiet") {
                quiet = true;
            } else if (!a.empty() && a[0] == '-') {
                throw std::runtime_error("nieznana opcja " + a);
            } else {
                pos.push_back(a);
            }
        }
        if (pos.size() != 2) {
            usage(std::cerr);
            return 2;
        }


#ifdef _OPENMP
        if (opt.threads > 0) omp_set_num_threads(opt.threads);
#endif
        Report rep;
        rep.layout = pos[0];
        rep.deck = pos[1];

        const RuleDeck deck = load_rule_deck(pos[1]);


        auto t0 = std::chrono::steady_clock::now();
        const Library lib = read_gds(pos[0]);
        rep.t_read = since(t0);
        rep.dbu_per_um = lib.dbu_per_um();

        if (top.empty()) {
            const auto tops = lib.top_cells();
            if (tops.size() != 1) {
                std::string msg = "layout ma " + std::to_string(tops.size()) + " komórek top, wybierz jedną przez --top:";
                for (size_t k = 0; k < tops.size() && k < 10; ++k) msg += " " + tops[k];
                if (tops.size() > 10) msg += " ...";
                throw std::runtime_error(msg);
            }

            top = tops[0];
        }


        rep.top = top;
        if (lib.stats.unsupported_angle)
            std::cerr << "uwaga: instancje z obrotem nie o 90 stopni (zaokrąglone): " << lib.stats.unsupported_angle << "\n";

        t0 = std::chrono::steady_clock::now();
        const FlatLayout fl = flatten(lib, top, deck.used_keys());
        rep.t_flatten = since(t0);
        for (const auto& [k, v] : fl.layers) rep.boxes += v.size();
        rep.instances = fl.instances;
        rep.non_manhattan = fl.non_manhattan;
        if (!dump_path.empty()) {
            GdsWriter w(dump_path, "NANODRC_FLAT", lib.user_unit, lib.dbu_meters);
            w.begin_cell(top + "_FLAT");
            for (const auto& [k, v] : fl.layers)
                for (const auto& b : v) w.box(k, b);
            w.end_cell();
            w.close();
        }

        if (profile) opt.phases = &phases;
        t0 = std::chrono::steady_clock::now();
        rep.results = run_rules(fl, deck, rep.dbu_per_um, opt);
        rep.t_check = since(t0);
        if (profile) {
            std::cerr << "czasy etapów - etapy równoległe w sekundach na wątek:\n"
                      << "  read      " << rep.t_read << " s\n"
                      << "  flatten   " << rep.t_flatten << " s\n"
                      << "  bin       " << phases.bin << " s\n"
                      << "  clip      " << phases.clip << " s (thread)\n"
                      << "  sweep     " << phases.sweep << " s (thread)\n"
                      << "  kernels   " << phases.kernel << " s (thread)\n"
                      << "  stitch    " << phases.stitch << " s\n"
                      << "  group     " << phases.group << " s\n"
                      << "  check     " << rep.t_check << " s wall\n";
        }


#ifdef _OPENMP
        rep.threads = omp_get_max_threads();
#endif


        if (!quiet) {
            if (report_path.empty()) {
                write_text_report(std::cout, rep, max_print);
            } else {
                std::ofstream f(report_path);
                if (!f) throw std::runtime_error("nie mogę zapisać " + report_path);
                write_text_report(f, rep, max_print);
            }
        }
        if (!json_path.empty()) {
            std::ofstream f(json_path);
            if (!f) throw std::runtime_error("nie mogę zapisać " + json_path);
            write_json_report(f, rep);
        }
        if (!lyrdb_path.empty()) {
            std::ofstream f(lyrdb_path);
            if (!f) throw std::runtime_error("nie mogę zapisać " + lyrdb_path);
            write_lyrdb(f, rep);
        }
        if (!markers_path.empty()) write_marker_gds(markers_path, rep);

        return rep.violation_count() ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "nanodrc: błąd: " << e.what() << "\n";
        return 2;
    }
}
