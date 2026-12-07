#pragma once
#include "contact.hpp"
#include <array>
#include <memory>
#include <vector>

namespace closet {
struct Vec3 { float x{}, y{}, z{}; };
struct Mesh { std::vector<Vec3> positions; std::vector<std::array<int,3>> triangles; };
// Dimensions are cm, arm lift is degrees from the authored pose, and mesh positions are metres.
struct Body { float height=170, chest=92, waist=74, hips=98, shoulder=40, armAngle=-5; };
inline constexpr Body minimumBody{150,78,62,82,34,-25};
inline constexpr Body maximumBody{190,112,100,120,50,35};
inline constexpr std::array<Body,3> presets = {{{170,92,74,98,40},{160,84,68,90,37},{180,106,90,112,46}}};
inline constexpr std::array<Body,3> masculinePresets = {{{178,99,82,98,44},{167,90,76,92,41},{185,108,90,105,47}}};
inline bool operator==(Body a,Body b) {
    return a.height==b.height && a.chest==b.chest && a.waist==b.waist && a.hips==b.hips &&
           a.shoulder==b.shoulder && a.armAngle==b.armAngle;
}
Mesh bodyMesh(Body body, bool masculine=false);
struct Spring { int a,b; float rest, stiffness; bool surface; float strainLimit=.015f; };
struct Item;
struct FabricPreset;
// Walking in place: arms and legs swing front to back about joints estimated from the skin weights.
struct WalkRig {
    struct ArmSplit { float at=1e9f, width=.006f; };
    std::array<Vec3,2> shoulder{}, hip{}, knee{}; // index 0 is the -x side
    float crotch=0, binLow=0, binSize=.02f;
    std::vector<std::array<ArmSplit,2>> armSplit; // |x| past which a point follows the arm, per height bin
};
struct Walk {
    std::shared_ptr<const WalkRig> rig;
    float amount=0;
    static Walk at(std::shared_ptr<const WalkRig> rig,float phase,float amount);
    bool active() const { return rig && amount>0; }
    // Arm and leg influence from where a point sits on the figure, used for skin and cloth alike.
    std::array<float,2> weight(Vec3 p) const;
    // side: 0 left, 1 right, -1 from the sign of p.x. Cloth on a trouser leg keeps its leg when it crosses the midline.
    Vec3 pose(Vec3 p,std::array<float,2> weight,int side=-1) const;
    Vec3 unpose(Vec3 p,std::array<float,2> weight,int side=-1) const; // approximate inverse of pose
private:
    struct Rotation {
        float cosine=1, sine=0;
        Vec3 apply(Vec3 p,Vec3 pivot,bool inverse=false) const;
    };
    std::array<Rotation,2> arm{}, leg{}, knee{};
};
struct Simulation {
#ifndef MYCLOSET_MESH_DETAIL
#define MYCLOSET_MESH_DETAIL 1
#endif
    // Detail 2 halves the particle spacing: four times as many cloth vertices.
    static constexpr int detail=MYCLOSET_MESH_DETAIL;
    static constexpr int ringSize=56*detail, panelRows=26*detail, measureRow=17*detail, trouserHipRow=5*detail;
    Body body; int item, size; bool masculine; Mesh cloth;
    std::vector<Vec3> restPositions, previous; std::vector<Spring> springs; std::vector<float> stretch;
    double elapsed=0; float rmsSpeed=0, maxPenetration=0; int insideCount=0;
    Simulation(Body b, int itemIndex, int sizeIndex, bool masculine=false);
    Simulation(Body b, int itemIndex, int sizeIndex, bool masculine, const BodyContact& contact);
    void step(float dt, float wind=0, float direction=0);
    void updateBody(Body b);
    void updateBody(Body b, const BodyContact& contact);
    void swingLegs(float degrees,const Mesh& neutralSkin);
    void stopLegSwing();
    // Carries sleeves and trouser legs with the walking limbs; contact follows the pose until the next call.
    void walkTo(const Walk& next);
    const FabricPreset& material() const { return *fabric; }
    const std::vector<int>& supports() const { return anchorIndices; }
    struct LimbBand { int first,count,side; Vec3 center; };
    const std::vector<LimbBand>& limbs() const { return limbBands; }
    float backLengthCm(const std::vector<Vec3>& positions) const;
    float centerBackLengthCm(const std::vector<Vec3>& positions) const;
private:
    friend void layerOutfit(Simulation& top, Simulation& bottom);
    const Item* garment;
    const FabricPreset* fabric;
    BodyContact contact;
    Walk walk, walkBefore; // the pose this step and the step before, for the body surface velocity
    struct Tether { int particle,anchor; float length; };
    std::vector<Tether> tethers;
    std::vector<int> anchorIndices, gridHeads, gridNext;
    std::array<std::vector<int>,2> backTapes;
    std::vector<int> armholePanels;
    std::vector<unsigned char> anchored;
    std::vector<float> inverseEdgeCount;
    std::vector<float> armWeight; // Skin arm weight under each cloth vertex, for tops on a posed body.
    std::vector<float> legInfluence; // Signed skin influence sampled in the neutral leg pose.
    float legAngle=0;
    std::vector<Vec3> forces;
    std::vector<float> restTriangleArea; // cached for wind pressure
    std::vector<LimbBand> limbBands;
    std::vector<signed char> legSide; // trouser-leg particles: 0 left, 1 right, -1 elsewhere
    int sideOf(size_t i) const { return i<legSide.size()?legSide[i]:-1; }
    void draftPanels();
    void draftTrousers();
    void addQuad(int a,int b,int c,int d);
    void extendBand(std::vector<int>& edge,const std::vector<Vec3>& points,int side,Vec3 center);
    void addSleeve(std::vector<int> armhole,int side);
    float supportOffset(Body form,const BodyContact& fitted) const;
    Vec3 projectCloth(Vec3 p,float clearance,int side=-1) const;
    Vec3 projectRest(Vec3 p,float clearance) const;
    Vec3 bodyMotion(Vec3 p,int side=-1) const;
    float shoulderSeat(Vec3 p) const;
    Vec3 teeShoulderAnchor(Vec3 p) const;
    void updateAnchors();
    void computeArmWeights(const Mesh& neutralSkin);
    void moveLegs(float degrees);
    void selfContact();
    void updateStretch();
};
void layerOutfit(Simulation& top, Simulation& bottom);
// Light random gusting around a base wind: smooth noise in t (seconds), the same on every run.
struct Gust { float strength, direction; };
Gust windGust(double t, float strength, float direction);
}
