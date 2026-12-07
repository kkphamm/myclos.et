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
class LegSwing {
public:
    LegSwing(Body body,float degrees);
    static float influence(float x,float legWeight);
    Vec3 apply(Vec3 point,float influence) const;
    Vec3 inverse(Vec3 point,float influence) const;
private:
    float pivotY,cosineDelta,sine;
};
// Display-only hair shell. It is never part of the collision field.
struct Hair {
    Mesh mesh;
    std::vector<Vec3> strand; // Azimuth around the head, distance down the strand, unused.
};
const AvatarRest& avatarRest(bool masculine);
float fittedHeightAt(float y,float sourceHeight,float targetHeight);
Mesh displayBodyMesh(const Mesh& skin,bool masculine,float heightCm);
Hair displayHair(const Mesh& skin,bool masculine);
WalkRig walkRig(const Mesh& skin,bool masculine);
BodyContact fittingContact(const Mesh& skin,bool masculine);
}
