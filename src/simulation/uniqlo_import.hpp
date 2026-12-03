#pragma once
#include "catalog.hpp"
#include <optional>
#include <string>
#include <string_view>

namespace closet {
struct UniqloLink {
    std::string productId, url, colorCode;
    int size=1;
    bool unmodeledSize=false;
    std::optional<int> catalogIndex() const;
};

std::optional<UniqloLink> parseUniqloLink(std::string_view url);
std::optional<std::array<GarmentSize,3>> parseUniqloTeeChart(std::string_view chart);
int importUniqloTee(const UniqloLink& link,std::string name,bool mens,bool oversized,Vec3 color,
                   const std::array<GarmentSize,3>& sizes,std::string colorName="Custom color");
}
