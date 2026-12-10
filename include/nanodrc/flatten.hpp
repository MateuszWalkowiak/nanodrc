#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include "nanodrc/gds.hpp"
#include "nanodrc/geometry.hpp"

namespace nanodrc {

struct FlatLayout {
    std::unordered_map<LayerKey, std::vector<Box>, LayerKeyHash> layers;
    size_t non_manhattan = 0;  //kształty z ukośnymi krawędziami
    size_t instances = 0;      

    const std::vector<Box>& layer(const LayerKey& k) const {
        static const std::vector<Box> empty;
        auto it = layers.find(k);
        return it == layers.end() ? empty : it->second;
    }
};

FlatLayout flatten(const Library& lib, const std::string& top, std::vector<LayerKey> keys = {});
std::vector<LayerKey> used_layers(const Library& lib);
} 
