#pragma once
#include "closet.hpp"

namespace closet {
struct AvatarRest {
    Mesh mesh;
    std::vector<std::array<float,2>> limbWeights; // Arm and leg influences at limb junctions.
};
const AvatarRest& avatarRest(bool masculine);
float fittedHeightAt(float y,float sourceHeight,float targetHeight);
Mesh displayBodyMesh(const Mesh& skin,bool masculine,float heightCm);
BodyContact fittingContact(const Mesh& skin,bool masculine);
}
