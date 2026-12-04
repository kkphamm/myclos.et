#pragma once
#include "closet.hpp"

namespace closet {
struct AvatarRest {
    Mesh mesh;
    std::vector<std::array<float,2>> limbWeights; // Arm and leg influences at limb junctions.
};
class ArmRotation {
public:
    ArmRotation(Body body,float degrees);
    Vec3 apply(Vec3 point,int side) const;
    // Skinned pose: weight 0 stays with the torso and weight 1 follows the arm rigidly.
    Vec3 blend(Vec3 point,float weight) const;
private:
    float pivotX,pivotY,sine,cosine;
};
const AvatarRest& avatarRest(bool masculine);
float fittedHeightAt(float y,float sourceHeight,float targetHeight);
Mesh displayBodyMesh(const Mesh& skin,bool masculine,float heightCm);
BodyContact fittingContact(const Mesh& skin,bool masculine);
}
