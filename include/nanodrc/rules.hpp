#pragma once

#include <map>
#include <string>
#include <vector>
#include "nanodrc/gds.hpp"

namespace nanodrc {
enum class RuleKind { Width, Space, MinArea, Enclosure };
enum class Metric {
    Projection,  
    Euclidean,   
};


struct Rule {
    std::string name;
    RuleKind kind = RuleKind::Width;
    std::string layer;      //sprawdzana warstwa
    std::string outer;      //warstwa zewnętrzna
    double value_um = 0.0;  //wartość [um lub um2]
    Metric metric = Metric::Projection;
    std::string description;  //opis z reguły
    int line = 0;
};


struct RuleDeck {
    std::map<std::string, LayerKey> layers;
    std::vector<Rule> rules;
    std::string source;

    LayerKey key(const std::string& layer) const;
    std::vector<LayerKey> used_keys() const;
};
RuleDeck parse_rule_deck(const std::string& text, const std::string& source = "<string>");
RuleDeck load_rule_deck(const std::string& path);
const char* to_string(RuleKind k);
} 
