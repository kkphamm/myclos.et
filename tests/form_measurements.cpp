#include "simulation/measurements.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace closet;
namespace {
bool check(Body body,bool male,const char* name) {
    const auto mesh=bodyMesh(body,male);
    const auto measured=measureBody(mesh,male);
    const float stature=100*(measured.crown-measured.sole),crotch=100*measured.crotch;
    const auto& source=avatarRest(male);
    const auto scale=body.height/170.f;
    int armEdges=0;
    for(auto face:mesh.triangles) for(int edge=0;edge<3;++edge) {
        const int a=face[edge],b=face[(edge+1)%3];
        const auto sourceA=source.mesh.positions[a],sourceB=source.mesh.positions[b];
        if(sourceA.y>1.21f || sourceB.y>1.21f || source.limbWeights[a][0]<1 || source.limbWeights[b][0]<1) continue;
        if(!male && !((sourceA.y<=.90f && sourceB.y<=.90f) || (sourceA.y>=1.14f && sourceB.y>=1.14f)))
            continue;
        const auto distance=[](Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
        const Vec3 scaledA{sourceA.x,sourceA.y*scale,sourceA.z},scaledB{sourceB.x,sourceB.y*scale,sourceB.z};
        if(std::abs(distance(mesh.positions[a],mesh.positions[b])-distance(scaledA,scaledB))>.00008f)
            throw std::runtime_error("body measurements changed the authored arm or hand shape");
        ++armEdges;
    }
    std::cout<<(male?"masculine":"feminine")<<','<<name<<','<<stature<<','<<measured.chest.cm<<','
             <<measured.waist.cm<<','<<measured.hips.cm<<','<<measured.shoulderWidthCm<<','<<crotch<<'\n';
    return std::abs(measured.chest.cm-body.chest)<=.5f && std::abs(measured.waist.cm-body.waist)<=.5f &&
           std::abs(measured.hips.cm-body.hips)<=.5f && std::abs(measured.shoulderWidthCm-body.shoulder)<=.5f &&
           std::abs(stature-body.height)<.05f && std::abs(100*measured.sole)<.05f &&
           armEdges>0;
}
}
int main() try {
    std::cout<<std::fixed<<std::setprecision(2)<<"form,configuration,height_cm,chest_cm,waist_cm,hip_cm,shoulder_cm,crotch_to_floor_cm\n";
    bool passed=true;
    for(bool male:{false,true}) {
        const auto& bodies=male?masculinePresets:presets;
        const char* names[]={"Classic","Compact","Tall"};
        for(int i=0;i<3;++i) passed=check(bodies[i],male,names[i]) && passed;
        struct Slider { const char* name; float Body::* member; };
        constexpr Slider fields[]={{"height",&Body::height},{"chest",&Body::chest},{"waist",&Body::waist},
                                   {"hips",&Body::hips},{"shoulders",&Body::shoulder}};
        for(const auto& field:fields) for(const auto& limit:{minimumBody,maximumBody}) {
            Body edit=bodies[0];
            edit.*field.member=limit.*field.member;
            passed=check(edit,male,field.name) && passed;
        }
        Body shortBody=bodies[0],tallBody=bodies[0];
        shortBody.height=minimumBody.height;
        tallBody.height=maximumBody.height;
        // A lifted or lowered arm reaches further on a taller body, so compare the authored pose.
        shortBody.armAngle=tallBody.armAngle=0;
        const auto shortMesh=bodyMesh(shortBody,male),tallMesh=bodyMesh(tallBody,male);
        for(size_t i=0;i<shortMesh.positions.size();++i) {
            const auto a=shortMesh.positions[i],b=tallMesh.positions[i];
            if(std::hypot(a.x-b.x,a.z-b.z)>.0001f)
                throw std::runtime_error("height changed the horizontal silhouette");
        }
        passed=check({150,112,62,118,36},male,"broad chest") && passed;
        passed=check({188,82,95,84,48},male,"broad shoulders") && passed;
    }
    return passed?0:1;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
