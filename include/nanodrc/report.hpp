#pragma once

#include <ostream>
#include <string>
#include "nanodrc/engine.hpp"

//zapis wyników
namespace nanodrc {
//tabelka + max_items naruszeń każdej reguły
void write_text_report(std::ostream& os, const Report& rep, size_t max_items = 10);

//JSON ze wszystkimi naruszeniami
void write_json_report(std::ostream& os, const Report& rep);

//baza markerów KLayouta 
void write_lyrdb(std::ostream& os, const Report& rep);

// naruszenia jako boxy w GDS
void write_marker_gds(const std::string& path, const Report& rep, int base_layer = 1000);
}
