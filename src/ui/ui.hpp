#pragma once
#include "simulation/catalog.hpp"
#include "viewer/uniqlo_listing.hpp"
#include <future>

namespace closet {
constexpr float scrollScale=.4f; // wheel/trackpad scroll speed relative to ImGui default
struct Ui {
    Body body{};
    // Slot 0 holds a top, slot 1 a bottom. A negative item leaves the slot empty.
    std::array<int,2> worn{0,2}, garmentSizes{1,1};
    int slot=0;
    int item() const { return worn[slot]; }
    int size() const { return garmentSizes[slot]; }
    void wear(int index) {
        slot=items.at(index).bottom() ? 1 : 0;
        worn[slot]=index;
    }
    void remove(int which) {
        worn.at(which)=-1;
        slot=worn[1-which]>=0 ? 1-which : which;
    }
<<<<<<< HEAD
    bool store=false, heatmap=false, wind=false, wireframe=false, turntable=false, hair=false;
=======
    bool store=false, heatmap=false, wind=false, wireframe=false, turntable=false, hair=true;
    bool demo=false;
>>>>>>> 6030896f7f4aa66a61708f8439c1841ef1753ffe
    bool mensCollection=false, masculine=false, inches=false;
    struct LinkImport {
        char url[1024]{}, name[128]{}, chart[1024]{};
        bool mens=true, oversized=false, manual=false;
        std::array<float,3> color{.95f,.95f,.95f};
        std::future<UniqloListingResult> job;
        std::string error;
    } linkImport;
    float strength=1, direction=0, yaw=.30f, pitch=.025f, zoom=1;
    const std::array<Body,3>& modelPresets() const { return masculine?masculinePresets:presets; }
    Body posedPreset(Body preset) const {
        preset.armAngle=body.armAngle;
        return preset;
    }
    void setModel(bool male) {
        const auto& current=modelPresets();
        for(size_t i=0;i<current.size();++i) if(body==posedPreset(current[i])) {
            body=posedPreset((male?masculinePresets:presets)[i]);
            break;
        }
        masculine=male;
    }
    bool reset=false;
    bool home=true; // the landing page shown at launch
};
void initStyle();
std::array<int,2> sceneSize(float displayWidth, float displayHeight, bool demo);
std::array<int,2> homeSceneSize(float displayWidth, float displayHeight);
void drawUi(Ui&, unsigned sceneTexture, const std::vector<unsigned>& thumbs);
}
