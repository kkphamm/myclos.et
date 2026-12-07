#include "walk.hpp"
#include "simulation/catalog.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace closet {
namespace {
constexpr float pi=3.14159265f, degrees=pi/180.f;
float smooth(float a,float b,float x) {
    const float t=std::clamp((x-a)/(b-a),0.f,1.f);
    return t*t*(3-2*t);
}
// Rotates p about an axis parallel to x through (y,z). Positive swings a hanging limb forward (+z).
Vec3 swing(Vec3 p,float y,float z,float angle) {
    const float dy=p.y-y,dz=p.z-z,c=std::cos(angle),s=std::sin(angle);
    return {p.x,y+dy*c+dz*s,z+dz*c-dy*s};
}
Vec3 mix(Vec3 a,Vec3 b,float t) { return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t}; }
} // namespace

void Walker::bindBody(const Mesh& skin,bool masculine) {
    const auto& rest=avatarRest(masculine);
    skinVertices=std::min(skin.positions.size(),rest.limbWeights.size());
    skinRest.assign(skin.positions.begin(),skin.positions.begin()+skinVertices);
    skinWeights.resize(skinVertices);
    float sole=std::numeric_limits<float>::max(),crown=-sole;
    for(size_t i=0;i<skinVertices;++i) {
        skinWeights[i]={rest.limbWeights[i][1],rest.limbWeights[i][0]};
        sole=std::min(sole,skinRest[i].y); crown=std::max(crown,skinRest[i].y);
    }
    const float stature=crown-sole;
    hipY=sole+.505f*stature; kneeY=sole+.285f*stature; shoulderY=sole+.825f*stature;
    legLength=hipY-sole;
    // Joint depth: the centre of the limb just below each joint.
    auto centre=[&](float y,bool arm){
        float sum=0; int n=0;
        for(size_t i=0;i<skinVertices;++i) {
            const float w=arm?skinWeights[i].arm:skinWeights[i].leg;
            if(w>.9f && std::abs(skinRest[i].y-y)<.025f) { sum+=skinRest[i].z; ++n; }
        }
        return n?sum/n:0.f;
    };
    hipZ=centre(hipY-.08f,false); kneeZ=centre(kneeY,false); shoulderZ=centre(shoulderY-.06f,true);
}

void Walker::bindCloth(int slot,const Simulation& sim) {
    // Each cloth vertex borrows the limb weights of the nearest skin vertex.
    const auto& p=sim.cloth.positions;
    auto& out=clothWeights[slot];
    out.resize(p.size());
    for(size_t i=0;i<p.size();++i) {
        float best=std::numeric_limits<float>::max(); size_t index=0;
        for(size_t j=0;j<skinVertices;j+=2) {
            const float dx=p[i].x-skinRest[j].x,dy=p[i].y-skinRest[j].y,dz=p[i].z-skinRest[j].z;
            const float d=dx*dx+dy*dy+dz*dz;
            if(d<best) { best=d; index=j; }
        }
        out[i]=skinWeights[index];
    }
    shown[slot]=sim;
    boundSim[slot]=&sim; boundItem[slot]=sim.item; boundSize[slot]=sim.size;
}

Vec3 Walker::apply(Vec3 p,Weight w,const Pose& pose,bool knee) const {
    if(w.leg>0) {
        // Blend left and right across the centre line so skirts stretch instead of tearing.
        const float left=smooth(-.035f,.035f,p.x);
        const float hip=pose.hip[1]*left+pose.hip[0]*(1-left);
        const float bend=pose.knee[1]*left+pose.knee[0]*(1-left);
        const float shin=knee ? w.leg*smooth(kneeY+.045f,kneeY-.045f,p.y) : 0.f;
        if(shin>0) p=mix(p,swing(p,kneeY,kneeZ,-bend),shin);
        p=mix(p,swing(p,hipY,hipZ,hip),w.leg);
    }
    if(w.arm>0) p=mix(p,swing(p,shoulderY,shoulderZ,pose.arm[p.x>0?1:0]),w.arm);
    p.y+=pose.bob;
    return p;
}

void Walker::update(double seconds,const Mesh& display,bool masculine,
                    const std::array<std::optional<Simulation>,2>& outfit) {
    // Rebind when the fitted body changes: a new model, or new measurements.
    bool stale=skinRest.empty() || masculine!=boundMasculine || display.positions.size()<skinVertices;
    for(size_t k=0;!stale && k<skinVertices;k+=997) {
        const Vec3 a=display.positions[k],b=skinRest[k];
        stale=a.x!=b.x || a.y!=b.y || a.z!=b.z;
    }
    if(stale) {
        bindBody(display,masculine);
        boundMasculine=masculine;
        boundSim={nullptr,nullptr};
    }
    // One stride (two steps) every 1.15 s.
    const float phase=float(std::fmod(seconds,1.15)/1.15)*2*pi;
    // A skirt holds the knees together, so the stride shortens (and the calves stay under it).
    bool skirt=false;
    for(const auto& sim:outfit) if(sim && items.at(sim->item).cut==Cut::Skirt) skirt=true;
    const float stride=skirt?13.f:18.f, kick=skirt?14.f:30.f, armSwing=skirt?11.f:15.f;
    Pose pose{};
    for(int side=0;side<2;++side) {
        const float leg=side?phase:phase+pi;               // the legs are half a cycle apart
        pose.hip[side]=stride*degrees*std::sin(leg);
        const float flex=std::max(0.f,std::cos(leg+.6f));     // the knee folds as the leg swings through
        pose.knee[side]=(5+kick*flex*flex)*degrees;
        pose.arm[side]=-armSwing*degrees*std::sin(leg);           // arms counter-swing
    }
    // Drop the hips so the straighter (stance) leg keeps its foot on the floor.
    const float stance=std::min(std::abs(pose.hip[0])+.4f*pose.knee[0],std::abs(pose.hip[1])+.4f*pose.knee[1]);
    pose.bob=-legLength*(1-std::cos(stance))+.004f;
    current=pose;

    posedBody.triangles=display.triangles;
    posedBody.positions.resize(display.positions.size());
    for(size_t i=0;i<display.positions.size();++i) {
        Vec3 p=display.positions[i];
        if(i<skinVertices) p=apply(p,skinWeights[i],pose);
        else p.y+=pose.bob;                                // eyes ride with the head
        posedBody.positions[i]=p;
    }
    for(int slot=0;slot<2;++slot) {
        if(!outfit[slot]) { shown[slot].reset(); boundSim[slot]=nullptr; continue; }
        const Simulation& sim=*outfit[slot];
        if(boundSim[slot]!=&sim || boundItem[slot]!=sim.item || boundSize[slot]!=sim.size ||
           clothWeights[slot].size()!=sim.cloth.positions.size()) bindCloth(slot,sim);
        auto& out=shown[slot]->cloth.positions;
        out.resize(sim.cloth.positions.size());
        const bool knee=items.at(sim.item).pants();
        for(size_t i=0;i<out.size();++i) out[i]=apply(sim.cloth.positions[i],clothWeights[slot][i],pose,knee);
        shown[slot]->stretch=sim.stretch;
    }
}

const Hair* Walker::hair(const Hair& rest) {
    if(!posedHair) posedHair=rest;
    posedHair->mesh.triangles=rest.mesh.triangles;
    posedHair->strand=rest.strand;
    posedHair->mesh.positions=rest.mesh.positions;
    for(auto& p:posedHair->mesh.positions) p.y+=current.bob;
    return &*posedHair;
}
} // namespace closet
