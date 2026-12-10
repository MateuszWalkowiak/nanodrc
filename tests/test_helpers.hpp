#pragma once

#include <map>
#include <string>
#include <vector>

#include "nanodrc/engine.hpp"

namespace nanodrc::test {

//1dbu = 1nm, 1um = 1000dbu, 1um =1000nm
constexpr double kDbuPerUm = 1000.0;

inline const RuleResult& find(const std::vector<RuleResult>& r, const std::string& name) {
    for (const auto& x : r)
        if (x.rule.name == name) return x;
    throw std::runtime_error("no rule " + name);
}

inline std::vector<RuleResult> run(const std::map<std::string, std::vector<Box>>& layers, const std::string& rules, EngineOptions opt = {}) {
    std::string text;
    FlatLayout fl;
    int n = 1;
    for (const auto& [name, boxes] : layers) {
        text += "layer " + name + " " + std::to_string(n) + "/0\n";
        fl.layers[{n, 0}] = boxes;
        ++n;
    }
    text += rules;
    const RuleDeck deck = parse_rule_deck(text);

    return run_rules(fl, deck, kDbuPerUm, opt);
}
} 