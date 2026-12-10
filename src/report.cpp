#include "nanodrc/report.hpp"
#include <cmath>
#include <format>
#include <string>
#include "nanodrc/gds.hpp"

namespace nanodrc {
namespace {


int decimals_for(double dbu_per_um) { return std::clamp(static_cast<int>(std::ceil(std::log10(std::max(1.0, dbu_per_um)) - 1e-9)), 0, 6); }


struct Fmt {
    double dbu;
    int dec;
    std::string um(double v_dbu) const { return std::format("{:.{}f}", v_dbu / dbu, dec); }
    std::string um2(double v_dbu2) const {
        //pełna dokładność to 2*dec miejsc
        std::string s = std::format("{:.{}f}", v_dbu2 / (dbu * dbu), 2 * dec);
        const auto dot = s.find('.');
        if (dot != std::string::npos)
            while (s.size() > dot + 1 + static_cast<size_t>(dec) && s.back() == '0') s.pop_back();
        return s;
    }
    std::string value(const RuleResult& r, double v) const { return r.rule.kind == RuleKind::MinArea ? um2(v) : um(v); }
    std::string limit(const RuleResult& r) const {return r.rule.kind == RuleKind::MinArea ? std::format("{} um2", um2(static_cast<double>(r.threshold_dbu))): std::format("{} um", um(static_cast<double>(r.threshold_dbu))); }
    std::string box(const Box& b, char sep = ';') const { return std::format("({},{}{}{},{})", um(double(b.x1)), um(double(b.y1)), sep, um(double(b.x2)), um(double(b.y2)));}
};

std::string json_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\t': o += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20)
                    o += std::format("\\u{:04x}", static_cast<int>(c));
                else
                    o += c;
        }
    }


    return o;
}


std::string xml_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            default: o += c;
        }
    }
    return o;
}
std::string rule_text(const RuleResult& r, const Fmt& f) {
    std::string what;
    switch (r.rule.kind) {
        case RuleKind::Width: what = std::format("{} width < {}", r.rule.layer, f.limit(r)); break;
        case RuleKind::Space:
            what = std::format("{} space < {}{}", r.rule.layer, f.limit(r), r.rule.metric == Metric::Euclidean ? " (euklidesowa)" : "");
            break;
        case RuleKind::MinArea: what = std::format("{} area < {}", r.rule.layer, f.limit(r)); break;
        case RuleKind::Enclosure: what = std::format("{} enclosure dla {} < {}", r.rule.outer, r.rule.layer, f.limit(r)); break;
    }
    if (!r.rule.description.empty()) what += " - " + r.rule.description;
    return what;
}
}  


void write_text_report(std::ostream& os, const Report& rep, size_t max_items) {
    const Fmt f{rep.dbu_per_um, decimals_for(rep.dbu_per_um)};
    os << std::format("raport nanodrc\n  layout : {}\n  top    : {}\n  deck   : {}\n", rep.layout, rep.top, rep.deck);
    os << std::format("  dane   : boxy: {}, instancje: {}, wątki: {}\n", rep.boxes, rep.instances, rep.threads);
    os << std::format("  czas   : odczyt {:.3f}s  flatten {:.3f}s  sprawdzanie {:.3f}s\n", rep.t_read, rep.t_flatten, rep.t_check);
    if (rep.non_manhattan) os << std::format("  uwaga: pominięte kształty z ukośnymi krawędziami: {}\n", rep.non_manhattan);
    os << "\n";
    os << std::format("  {:<13} {:<10} {:<14} {:>16} {:>10} {:>9}\n", "REGUŁA", "TYP", "WARSTWA", "LIMIT", "NARUSZENIA", "CZAS");
    for (const auto& r : rep.results) {
        const std::string layer = r.rule.outer.empty() ? r.rule.layer : r.rule.layer + "/" + r.rule.outer;
        os << std::format("  {:<12} {:<10} {:<14} {:>16} {:>10} {:>8.3f}s\n", r.rule.name, to_string(r.rule.kind), layer, f.limit(r), r.violations.size(), r.seconds);
    }

    os << std::format("  {:<12} {:<10} {:<14} {:>16} {:>10}\n\n", "RAZEM", "", "", "", rep.violation_count());


    for (const auto& r : rep.results) {
        if (r.violations.empty()) continue;
        os << std::format("{}: {}\n", r.rule.name, rule_text(r, f));
        const size_t n = std::min(max_items, r.violations.size());
        for (size_t i = 0; i < n; ++i) {
            const auto& v = r.violations[i];
            os << std::format("  #{:<4} {} - {}  zmierzono {}\n", i + 1, std::format("({}, {})", f.um(double(v.bbox.x1)), f.um(double(v.bbox.y1))),
                              std::format("({}, {})", f.um(double(v.bbox.x2)), f.um(double(v.bbox.y2))),
                              f.value(r, v.value) + (r.rule.kind == RuleKind::MinArea ? " um2" : " um"));

        }
        if (r.violations.size() > n) os << std::format("  ... i {} więcej\n", r.violations.size() - n);
        os << "\n";
    }
}


void write_json_report(std::ostream& os, const Report& rep) {
    const Fmt f{rep.dbu_per_um, decimals_for(rep.dbu_per_um)};
    os << "{\n";
    os << std::format("  \"layout\": \"{}\",\n  \"top\": \"{}\",\n  \"deck\": \"{}\",\n", json_escape(rep.layout), json_escape(rep.top),
                      json_escape(rep.deck));
    os << std::format("  \"dbu_per_um\": {},\n  \"threads\": {},\n", rep.dbu_per_um, rep.threads);
    os << std::format(
        "  \"stats\": {{\"boxes\": {}, \"instances\": {}, \"non_manhattan\": {}, \"t_read\": {:.4f}, "
        "\"t_flatten\": {:.4f}, \"t_check\": {:.4f}}},\n",
        rep.boxes, rep.instances, rep.non_manhattan, rep.t_read, rep.t_flatten, rep.t_check);
    os << std::format("  \"total_violations\": {},\n  \"rules\": [\n", rep.violation_count());
    for (size_t i = 0; i < rep.results.size(); ++i) {
        const auto& r = rep.results[i];
        os << "    {\n";
        os << std::format(
            "      \"name\": \"{}\", \"kind\": \"{}\", \"layer\": \"{}\", \"outer\": \"{}\", \"limit\": {}, "
            "\"metric\": \"{}\",\n",
            json_escape(r.rule.name), to_string(r.rule.kind), json_escape(r.rule.layer), json_escape(r.rule.outer),
            r.rule.kind == RuleKind::MinArea ? f.um2(double(r.threshold_dbu)) : f.um(double(r.threshold_dbu)),
            r.rule.metric == Metric::Euclidean ? "euclidean" : "projection");
        os << std::format("      \"description\": \"{}\", \"seconds\": {:.4f}, \"tiles\": {}, \"count\": {},\n", json_escape(r.rule.description),
                          r.seconds, r.tiles, r.violations.size());
        os << "      \"violations\": [";
        for (size_t k = 0; k < r.violations.size(); ++k) {
            const auto& v = r.violations[k];
            os << (k ? ",\n        " : "\n        ");
            os << std::format("{{\"bbox\": [{}, {}, {}, {}], \"value\": {}, \"region\": [", f.um(double(v.bbox.x1)), f.um(double(v.bbox.y1)),
                              f.um(double(v.bbox.x2)), f.um(double(v.bbox.y2)), f.value(r, v.value));
            for (size_t j = 0; j < v.region.size(); ++j) {
                const auto& b = v.region[j];
                os << (j ? ", " : "")
                   << std::format("[{}, {}, {}, {}]", f.um(double(b.x1)), f.um(double(b.y1)), f.um(double(b.x2)), f.um(double(b.y2)));
            }
            os << "]}";
        }
        os << (r.violations.empty() ? "]\n" : "\n      ]\n");
        os << (i + 1 < rep.results.size() ? "    },\n" : "    }\n");
    }
    os << "  ]\n}\n";
}

void write_lyrdb(std::ostream& os, const Report& rep) {
    const Fmt f{rep.dbu_per_um, decimals_for(rep.dbu_per_um)};
    os << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<report-database>\n";
    os << " <description>" << xml_escape("nanodrc: " + rep.deck) << "</description>\n";
    os << " <original-file>" << xml_escape(rep.layout) << "</original-file>\n";
    os << " <generator>nanodrc</generator>\n";
    os << " <top-cell>" << xml_escape(rep.top) << "</top-cell>\n <tags>\n </tags>\n <categories>\n";
    for (const auto& r : rep.results) {
        os << "  <category>\n   <name>" << xml_escape(r.rule.name) << "</name>\n   <description>" << xml_escape(rule_text(r, f))
           << "</description>\n   <categories>\n   </categories>\n  </category>\n";
    }
    os << " </categories>\n <cells>\n  <cell>\n   <name>" << xml_escape(rep.top)
       << "</name>\n   <variant/>\n   <layout-name/>\n   <references>\n   </references>\n  </cell>\n </cells>\n";
    os << " <items>\n";
    for (const auto& r : rep.results) {
        for (const auto& v : r.violations) {
            os << "  <item>\n   <tags/>\n   <category>'" << xml_escape(r.rule.name) << "'</category>\n   <cell>" << xml_escape(rep.top)
               << "</cell>\n   <visited>false</visited>\n   <multiplicity>1</multiplicity>\n   <comment/>\n"
                  "   <image/>\n   <values>\n";
            for (const auto& b : v.region) os << "    <value>box: " << f.box(b) << "</value>\n";
            os << "    <value>text: 'measured " << f.value(r, v.value) << (r.rule.kind == RuleKind::MinArea ? " um2" : " um") << "'</value>\n";
            os << "   </values>\n  </item>\n";
        }
    }
    os << " </items>\n</report-database>\n";
}

void write_marker_gds(const std::string& path, const Report& rep, int base_layer) {
    GdsWriter w(path, "NANODRC_MARKERS", 1.0 / rep.dbu_per_um, 1e-6 / rep.dbu_per_um);
    w.begin_cell("DRC_MARKERS");
    for (size_t i = 0; i < rep.results.size(); ++i)
        for (const auto& v : rep.results[i].violations)
            for (const auto& b : v.region) w.box({base_layer + static_cast<int>(i), 0}, b);
    w.end_cell();
    w.close();
}

} 
