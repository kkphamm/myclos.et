#pragma once
#include "simulation/uniqlo_import.hpp"
#include <variant>

namespace closet {
struct UniqloTeeListing {
    std::string name, colorName, colorCode;
    Vec3 color;
    bool mens, oversized;
    std::array<GarmentSize,3> chart;
};

using UniqloListingResult=std::variant<UniqloTeeListing,std::string>;
UniqloListingResult fetchUniqloListing(const UniqloLink& link);
}
