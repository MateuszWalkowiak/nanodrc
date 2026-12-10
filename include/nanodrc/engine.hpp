#pragma once

#include <string>
#include <vector>
#include "nanodrc/checks.hpp"
#include "nanodrc/flatten.hpp"
#include "nanodrc/rules.hpp"

namespace nanodrc {
// czasy etapów do --profile
struct PhaseTimes {
    double bin = 0;     
    double clip = 0;    
    double sweep = 0;   
    double kernel = 0;  
    double stitch = 0;  
    double group = 0;   
};
struct EngineOptions {
    int threads = 0;               
    double tile_um = 0.0;          //bok kafelka [um]
    bool flat = false;             // bez kafelków 
    PhaseTimes* phases = nullptr;  
};

struct Violation {
    std::vector<Box> region;  
    Box bbox;
    double value = 0;  //najgorsza zmierzona wartość
};

struct RuleResult {
    Rule rule;
    Coord threshold_dbu = 0;  //dbu/dbu2
    std::vector<Violation> violations;
    size_t tiles = 0;
    double seconds = 0;
};
struct Report {
    std::string layout;
    std::string deck;
    std::string top;
    double dbu_per_um = 1000;
    int threads = 1;
    size_t boxes = 0;  //liczba boxów na sprawdzanych warstwach
    size_t instances = 0;
    size_t non_manhattan = 0;
    double t_read = 0, t_flatten = 0, t_check = 0;
    std::vector<RuleResult> results;

    size_t violation_count() const {
        size_t n = 0;
        for (const auto& r : results) n += r.violations.size();
        return n;
    }
};

//włącza wszywstkie reguły  z decka
std::vector<RuleResult> run_rules(const FlatLayout& fl, const RuleDeck& deck, double dbu_per_um, const EngineOptions& opt);

//łączy markery w naruszenia 
std::vector<Violation> group_markers(std::vector<Marker> markers, bool min_value = true);

}  
