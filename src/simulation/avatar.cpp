#include "avatar.hpp"
#include "cloth_math.hpp"
#include "measurements.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace closet {
namespace {
struct Position { std::int16_t x,y,z; };
struct Sample {
    std::int16_t x,y,z;
    std::uint8_t arm,leg;
};
constexpr Sample female[]={
#include "../../assets/studio-female-vertices.inc"
};
constexpr Sample male[]={
#include "../../assets/studio-male-vertices.inc"
};
constexpr std::array<int,3> femaleFaces[]={
#include "../../assets/studio-female-triangles.inc"
};
constexpr std::array<int,3> maleFaces[]={
#include "../../assets/studio-male-triangles.inc"
};
constexpr Position femaleEyes[]={
#include "../../assets/studio-female-eyes.inc"
};
constexpr Position maleEyes[]={
#include "../../assets/studio-male-eyes.inc"
};
constexpr std::array<int,3> femaleEyeFaces[]={
#include "../../assets/studio-female-eye-triangles.inc"
};
constexpr std::array<int,3> maleEyeFaces[]={
#include "../../assets/studio-male-eye-triangles.inc"
};
constexpr float packedUnit=.0001f;
constexpr float authoredHeight=1.70f;

// Monotone Hermite interpolation gives adjacent tape sections a shared slope.
struct GirthProfile {
    std::array<float,5> level, scale, slope{};

    GirthProfile(float chestLevel,float hip,float waist,float chest)
        : level{.27f,hipTapeLevel,waistTapeLevel,chestLevel,shoulderTapeLevel},
          scale{1.f,hip,waist,chest,1.f} {
        for(size_t i=1;i+1<level.size();++i) {
            const float lower=level[i]-level[i-1],upper=level[i+1]-level[i];
            const float a=(scale[i]-scale[i-1])/lower,b=(scale[i+1]-scale[i])/upper;
            if(a*b>0) {
                const float wa=2*upper+lower,wb=upper+2*lower;
                slope[i]=(wa+wb)/(wa/a+wb/b);
            }
        }
    }

    float at(float h) const {
        if(h<=level.front() || h>=level.back()) return 1.f;
        const size_t i=std::upper_bound(level.begin(),level.end(),h)-level.begin()-1;
        const float range=level[i+1]-level[i],t=(h-level[i])/range;
        const float s=1-t;
        return s*s*((1+2*t)*scale[i]+t*range*slope[i])
               +t*t*((3-2*t)*scale[i+1]-s*range*slope[i+1]);
    }
};

template <size_t vertices, size_t faces>
AvatarRest unpack(const Sample (&samples)[vertices], const std::array<int,3> (&triangles)[faces]) {
    AvatarRest rest;
    rest.mesh.positions.reserve(vertices);
    rest.limbWeights.reserve(vertices);
    for(auto v:samples) {
        rest.mesh.positions.push_back({v.x*packedUnit,v.y*packedUnit,v.z*packedUnit});
        rest.limbWeights.push_back({v.arm/255.f,v.leg/255.f});
    }
    rest.mesh.triangles.assign(std::begin(triangles),std::end(triangles));
    return rest;
}
}

ArmRotation::ArmRotation(Body body,float degrees)
    : pivotX(body.shoulder*.004f),pivotY(body.height*.00825f),
      sine(std::sin(degrees*cloth_math::pi/180.f)),cosine(std::cos(degrees*cloth_math::pi/180.f)) {}

Vec3 ArmRotation::apply(Vec3 p,int side) const {
    const float x=side*p.x-pivotX,y=p.y-pivotY;
    return {side*(pivotX+cosine*x-sine*y),pivotY+sine*x+cosine*y,p.z};
}

Vec3 ArmRotation::blend(Vec3 p,float weight) const {
    using namespace cloth_math;
    return weight==0?p:p+(apply(p,p.x<0?-1:1)-p)*weight;
}

float fittedHeightAt(float y,float sourceHeight,float targetHeight) {
    const float h=y/sourceHeight;
    const float head=cloth_math::smoothBetween(.835f,.90f,h);
    return y+(targetHeight-sourceHeight)*cloth_math::blend(h,1.f,head);
}

const AvatarRest& avatarRest(bool masculine) {
    if(masculine){static const auto model=unpack(male,maleFaces); return model;}
    static const auto model=unpack(female,femaleFaces);
    return model;
}

Mesh bodyMesh(Body body,bool masculine) {
    using namespace cloth_math;
    const auto& rest=avatarRest(masculine);
    static const auto femaleMeasurements=measureBody(avatarRest(false).mesh,false);
    static const auto maleMeasurements=measureBody(avatarRest(true).mesh,true);
    const auto& source=masculine?maleMeasurements:femaleMeasurements;
    const float stature=body.height/(100*(source.crown-source.sole));
    float hips=body.hips/source.hips.cm;
    float waist=body.waist/source.waist.cm;
    float chest=body.chest/source.chest.cm;
    float shoulder=(body.shoulder-source.shoulderWidthCm)*.005f;
    Mesh mesh=rest.mesh;
    for(int iteration=0;iteration<8;++iteration) {
        const GirthProfile width(chestTapeLevel(masculine),hips,std::pow(waist,.87f),std::pow(chest,1.08f));
        const GirthProfile depth(chestTapeLevel(masculine),hips,std::pow(waist,1.13f),std::pow(chest,.92f));
        for(size_t i=0;i<mesh.positions.size();++i) {
            Vec3 p=rest.mesh.positions[i];
            const float restHeight=p.y;
            p.y=fittedHeightAt(restHeight,source.crown-source.sole,body.height*.01f);
            const float h=restHeight/(source.crown-source.sole);
            const float arm=rest.limbWeights[i][0];
            const float collar=smoothBetween(.716f,shoulderTapeLevel,h)*(1-smoothBetween(.833f,.898f,h));
            const float upper=collar*smoothBetween(.027f,.197f,std::abs(p.x));
            p.x=p.x*blend(width.at(h),1.f,arm)+std::copysign(1.f,p.x)*shoulder*blend(upper,1.f,arm);
            p.z*=blend(depth.at(h),1.f,arm);
            if(!masculine) {
                // Move the whole hand, blending the shortening into the forearm above the wrist.
                const float forearm=arm*(1-smoothBetween(.90f,1.14f,restHeight));
                p.x-=std::copysign(.010f*forearm,p.x);
                p.y+=.022f*stature*forearm;
                p.z-=.004f*forearm;
            }
            mesh.positions[i]=p;
        }
        const auto fitted=measureBody(mesh,masculine);
        if(std::abs(fitted.chest.cm-body.chest)<.15f && std::abs(fitted.waist.cm-body.waist)<.15f &&
           std::abs(fitted.hips.cm-body.hips)<.15f && std::abs(fitted.shoulderWidthCm-body.shoulder)<.15f) break;
        hips*=body.hips/fitted.hips.cm;
        waist*=body.waist/fitted.waist.cm;
        chest*=body.chest/fitted.chest.cm;
        shoulder+=(body.shoulder-fitted.shoulderWidthCm)*.005f;
    }
    if(body.armAngle!=0) {
        const ArmRotation pose(body,body.armAngle);
        for(size_t i=0;i<mesh.positions.size();++i)
            mesh.positions[i]=pose.blend(mesh.positions[i],rest.limbWeights[i][0]);
    }
    return mesh;
}

Mesh displayBodyMesh(const Mesh& skin,bool masculine,float heightCm) {
    const auto* eyes=masculine?maleEyes:femaleEyes;
    const size_t eyeCount=masculine?std::size(maleEyes):std::size(femaleEyes);
    const auto* faces=masculine?maleEyeFaces:femaleEyeFaces;
    const size_t faceCount=masculine?std::size(maleEyeFaces):std::size(femaleEyeFaces);
    Mesh display=skin;
    const int offset=int(display.positions.size());
    display.positions.reserve(display.positions.size()+eyeCount);
    display.triangles.reserve(display.triangles.size()+faceCount);
    for(size_t i=0;i<eyeCount;++i)
        display.positions.push_back({eyes[i].x*packedUnit,
                                     fittedHeightAt(eyes[i].y*packedUnit,authoredHeight,heightCm*.01f),
                                     eyes[i].z*packedUnit});
    for(size_t i=0;i<faceCount;++i) display.triangles.push_back({faces[i][0]+offset,faces[i][1]+offset,faces[i][2]+offset});
    return display;
}

BodyContact fittingContact(const Mesh& skin,bool masculine) {
    const auto measured=measureBody(skin,masculine);
    return BodyContact(skin,&avatarRest(masculine).limbWeights,&skin,measured.waist.y);
}
} // namespace closet
