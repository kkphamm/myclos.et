#pragma once
#include "avatar.hpp"

namespace closet {
inline constexpr float hipTapeLevel=.515f,waistTapeLevel=.605f,shoulderTapeLevel=.82f;
constexpr float chestTapeLevel(bool masculine) { return masculine?.71f:.72f; }
struct Tape {
    float y, cm;
};

struct BodyMeasurements {
    Tape chest, waist, hips;
    float sole, crown, chin, crotch, shoulderWidthCm;
};

float tapeCircumference(const Mesh& mesh,const AvatarRest& rest,float y);
BodyMeasurements measureBody(const Mesh& mesh,bool masculine);
}
