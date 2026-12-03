#include "measurements.hpp"
#include "cloth_math.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace closet {
namespace {
// Tape edges binned by height, so each horizontal section only visits nearby edges.
class TapeSections {
public:
    TapeSections(const Mesh& mesh,const AvatarRest& rest) : positions(mesh.positions), weights(rest.limbWeights) {
        if(positions.empty()) return;
        auto [low,high]=std::minmax_element(positions.begin(),positions.end(),
                                            [](Vec3 a,Vec3 b){return a.y<b.y;});
        base=low->y;
        scale=high->y>low->y ? bins/(high->y-low->y) : 0.f;
        for(auto f:mesh.triangles) for(int k=0;k<3;++k) {
            int i=f[k],j=f[(k+1)%3];
            if(i>j) continue;
            float a=positions[i].y,b=positions[j].y;
            for(int bin=bucket(std::min(a,b));bin<=bucket(std::max(a,b));++bin) edges[bin].push_back({i,j});
        }
    }

    // Cauchy's formula measures a taut tape by averaging projected section widths.
    float circumference(float y) {
        section(y,false);
        if(slice.size()<3) return std::numeric_limits<float>::quiet_NaN();
        constexpr int directions=90;
        float sum=0;
        for(int k=0;k<directions;++k) {
            float dx=std::cos(cloth_math::pi*k/directions),dz=std::sin(cloth_math::pi*k/directions);
            float lo=1e3f,hi=-lo;
            for(Vec3 p:slice) {
                float projection=dx*p.x+dz*p.z;
                lo=std::min(lo,projection); hi=std::max(hi,projection);
            }
            sum+=hi-lo;
        }
        return 100*cloth_math::pi*sum/directions;
    }

    float shoulderWidth(float y) {
        section(y,true);
        if(slice.empty()) throw std::runtime_error("Missing shoulder section");
        auto [left,right]=std::minmax_element(slice.begin(),slice.end(),[](Vec3 a,Vec3 b){return a.x<b.x;});
        return 100*(right->x-left->x);
    }

private:
    void section(float y,bool includeArms) {
        slice.clear();
        if(positions.empty()) return;
        for(auto [i,j]:edges[bucket(y)]) {
            if(!includeArms && weights[i][0]+weights[j][0]>=1.1f) continue;
            Vec3 a=positions[i],b=positions[j];
            if((a.y>y)==(b.y>y)) continue;
            float t=(y-a.y)/(b.y-a.y);
            slice.push_back({a.x+t*(b.x-a.x),y,a.z+t*(b.z-a.z)});
        }
    }

    static constexpr int bins=256;
    int bucket(float y) const {return std::clamp(int((y-base)*scale),0,bins-1);}
    const std::vector<Vec3>& positions;
    const std::vector<std::array<float,2>>& weights;
    float base=0,scale=0;
    std::array<std::vector<std::array<int,2>>,bins> edges;
    std::vector<Vec3> slice;
};
}

float tapeCircumference(const Mesh& mesh,const AvatarRest& rest,float y) {
    return TapeSections(mesh,rest).circumference(y);
}

BodyMeasurements measureBody(const Mesh& mesh,bool masculine) {
    TapeSections tapes(mesh,avatarRest(masculine));
    auto extremes=std::minmax_element(mesh.positions.begin(),mesh.positions.end(),
                                      [](Vec3 a,Vec3 b){return a.y<b.y;});
    const float sole=extremes.first->y,crown=extremes.second->y,height=crown-sole;
    auto tape=[&](float fraction) {
        const float y=sole+height*fraction;
        const float cm=tapes.circumference(y);
        if(!std::isfinite(cm)) throw std::runtime_error("Missing body tape section");
        return Tape{y,cm};
    };
    float crotch=crown;
    for(Vec3 p:mesh.positions) {
        if(std::abs(p.x)<.006f && p.y>sole+.33f*height) crotch=std::min(crotch,p.y);
    }
    const float chin=sole+fittedHeightAt(.864f*1.70f,1.70f,height);
    return {tape(chestTapeLevel(masculine)),tape(waistTapeLevel),tape(hipTapeLevel),sole,crown,chin,crotch,
            tapes.shoulderWidth(sole+shoulderTapeLevel*height)};
}
}
