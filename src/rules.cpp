#include "nanodrc/rules.hpp"
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace nanodrc {


const char* to_string(RuleKind k) {
    switch (k) {
        case RuleKind::Width: return "width";
        case RuleKind::Space: return "space";
        case RuleKind::MinArea: return "area";
        case RuleKind::Enclosure: return "enclosure";
    }
    return "?";
}


LayerKey RuleDeck::key(const std::string& layer) const {
    auto it = layers.find(layer);
    if (it == layers.end()) throw std::runtime_error("nieznana warstwa '" + layer + "'");
    return it->second;
}

std::vector<LayerKey> RuleDeck::used_keys() const {
    std::set<LayerKey> s;
    for (const auto& r : rules) {
        s.insert(key(r.layer));
        if (!r.outer.empty()) s.insert(key(r.outer));
    }
    return {s.begin(), s.end()};
}

namespace {
[[noreturn]] void fail(const std::string& src, int line, const std::string& msg) {
    throw std::runtime_error(src + ":" + std::to_string(line) + ": " + msg);
}

double parse_number(const std::string& s, const std::string& src, int line) {
    try {
        size_t used = 0;
        const double v = std::stod(s, &used);
        if (used != s.size()) throw std::invalid_argument(s);
        return v;
    } catch (const std::exception&) {
        fail(src, line, "oczekiwano liczby, jest '" + s + "'");
    }
}
}  



RuleDeck parse_rule_deck(const std::string& text, const std::string& source) {
    RuleDeck deck;
    deck.source = source;
    std::istringstream in(text);
    std::string raw;
    int line = 0;
    std::set<std::string> rule_names;


    while (std::getline(in, raw)) {
        ++line;
        std::string description;

        if (auto c = raw.find("//"); c != std::string::npos) {
            description = raw.substr(c + 2);
            raw.resize(c);
            const auto b = description.find_first_not_of(" \t");
            description = b == std::string::npos ? "" : description.substr(b);
            while (!description.empty() && std::isspace(static_cast<unsigned char>(description.back()))) description.pop_back();
        }
        if (auto c = raw.find('#'); c != std::string::npos) raw.resize(c);

        std::istringstream ls(raw);
        std::vector<std::string> tok;
        for (std::string t; ls >> t;) tok.push_back(t);
        
        if (tok.empty()) continue;

        if (tok[0] == "layer") {
            if (tok.size() != 3) fail(source, line, "składnia: layer <nazwa> <layer>/<datatype>");
            const auto slash = tok[2].find('/');
            LayerKey k;
            try {
                if (slash == std::string::npos) {
                    k.layer = std::stoi(tok[2]);
                } else {
                    k.layer = std::stoi(tok[2].substr(0, slash));
                    k.datatype = std::stoi(tok[2].substr(slash + 1));
                }
            } catch (const std::exception&) {
                fail(source, line, "zły zapis warstwy '" + tok[2] + "'");
            }
            if (deck.layers.count(tok[1])) fail(source, line, "warstwa '" + tok[1] + "' zdefiniowana dwa razy");
            deck.layers[tok[1]] = k;
        } else if (tok[0] == "rule") {
            if (tok.size() < 5) fail(source, line, "składnia: rule <id> <typ> <warstwa> ...");
            Rule r;
            r.name = tok[1];
            r.line = line;
            r.description = description;
            const std::string& kind = tok[2];
            if (!rule_names.insert(r.name).second) fail(source, line, "reguła '" + r.name + "' zdefiniowana dwa razy");
            auto need_layer = [&](const std::string& l) {
                if (!deck.layers.count(l)) fail(source, line, "nieznana warstwa '" + l + "'");
            };
            if (kind == "width" || kind == "space" || kind == "area") {
                r.kind = kind == "width" ? RuleKind::Width : kind == "space" ? RuleKind::Space : RuleKind::MinArea;
                r.layer = tok[3];
                need_layer(r.layer);
                r.value_um = parse_number(tok[4], source, line);
                size_t max_tok = 5;
                if (r.kind == RuleKind::Space && tok.size() == 6) {
                    if (tok[5] == "euclidean")
                        r.metric = Metric::Euclidean;
                    else if (tok[5] == "projection")
                        r.metric = Metric::Projection;
                    else
                        fail(source, line, "nieznana metryka '" + tok[5] + "'");
                    max_tok = 6;
                }
                if (tok.size() > max_tok) fail(source, line, "niespodziewany element '" + tok[max_tok] + "'");
            } else if (kind == "enclosure") {
                if (tok.size() != 6) fail(source, line, "składnia: rule <id> enclosure <wewn> <zewn> <min_um>");
                r.kind = RuleKind::Enclosure;
                r.layer = tok[3];
                r.outer = tok[4];
                need_layer(r.layer);
                need_layer(r.outer);
                r.value_um = parse_number(tok[5], source, line);
            } else {
                fail(source, line, "nieznany typ reguły '" + kind + "'");
            }
            if (r.value_um < 0 || (r.value_um == 0 && r.kind != RuleKind::Enclosure))
                fail(source, line, "wartość reguły musi być dodatnia");
            deck.rules.push_back(std::move(r));
        } else {
            fail(source, line, "nieznana instrukcja '" + tok[0] + "'");
        }
    }
    if (deck.rules.empty()) throw std::runtime_error(source + ": deck nie zawiera żadnej reguły");
    return deck;
}


RuleDeck load_rule_deck(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("nie mogę otworzyć decku: " + path);
    std::stringstream ss;
    ss << f.rdbuf();
    return parse_rule_deck(ss.str(), path);
}
}  
