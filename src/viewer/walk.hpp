#pragma once
#include "simulation/avatar.hpp"
#include <array>
#include <optional>
#include <vector>

namespace closet {
// Display-only walk cycle for the landing page. The cloth is still simulated on the
// neutral body (so contact stays exact); the walk then bends the body and the draped
// cloth together with the same skinning, the way a rigged character carries its clothes.
class Walker {
public:
    // Call once per frame before posing. Rebinds weights when the body or outfit changed.
    // The display mesh starts with the skin vertices, in avatar order.
    void update(double seconds,const Mesh& display,bool masculine,
                const std::array<std::optional<Simulation>,2>& outfit);
    const Mesh& body() const { return posedBody; }
    const Simulation* layer(int slot) const { return shown[slot] ? &*shown[slot] : nullptr; }
    const Hair* hair(const Hair& rest);
private:
    struct Weight { float leg, arm; };
    struct Pose { float hip[2], knee[2], arm[2], bob; };
    // knee=false keeps skirts from folding at the knee: only trouser legs bend there.
    Vec3 apply(Vec3 p,Weight w,const Pose& pose,bool knee=true) const;
    void bindBody(const Mesh& skin,bool masculine);
    void bindCloth(int slot,const Simulation& sim);

    bool boundMasculine=false;
    size_t skinVertices=0;
    std::vector<Vec3> skinRest;
    std::vector<Weight> skinWeights;
    float hipY=0, hipZ=0, kneeY=0, kneeZ=0, shoulderY=0, shoulderZ=0, legLength=1;
    std::array<std::vector<Weight>,2> clothWeights;
    std::array<std::optional<Simulation>,2> shown;
    std::array<const Simulation*,2> boundSim{nullptr,nullptr};
    std::array<int,2> boundItem{-1,-1}, boundSize{-1,-1};
    Mesh posedBody;
    Pose current{};
    std::optional<Hair> posedHair;
};
}
