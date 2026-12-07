#pragma once
#include "simulation/catalog.hpp"
#include <array>

namespace closet {
struct Hair;
struct Camera {
    float yaw=0.30f, pitch=0.025f, zoom=1.0f;
    bool productView=false, wireframe=false, walking=false;
};
struct Target {
    unsigned texture=0, framebuffer=0, depth=0;
    int width=0, height=0;
};

class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    void draw(Target&, int width, int height, const Mesh& body, float heightCm,
              const Simulation* selected, const Simulation* other, Camera, bool heatmap,
              const Hair* hair=nullptr, bool grayBackdrop=false,float bob=0);
    void release(Target&);
private:
    struct Vertex { Vec3 p,n; float elongation, trim; Vec3 grain; };
    std::vector<std::vector<float>> boundaries;
    std::vector<Vertex> vertices;
    unsigned program=0, vao=0, backgroundVao=0, vbo=0, ebo=0;
    unsigned studio=0, studioColor=0, studioDepth=0;
    unsigned lightFramebuffer=0, lightDepth=0, depthVao=0, depthProgram=0;
    unsigned shirtPrint=0, berkeleyPrint=0;
    int studioWidth=0, studioHeight=0;
    int modeLoc, cameraLoc, basisLoc, scaleLoc, focusLoc, colorLoc, footLoc, tailoringLoc, textileLoc, printPlacementLoc;
    int grayBackdropLoc;
    std::vector<Vec3> smoothSum; std::vector<float> smoothCount; // scratch for cloth smoothing
    std::vector<Vec3> smoothedPositions;
    Mesh walkingCloth;
    const std::vector<float>& trimFor(const Simulation&);
    void smoothCloth(std::vector<Vec3>&, const std::vector<std::array<int,3>>&, const std::vector<float>&);
    void upload(const Mesh&, const Simulation*, const std::vector<float>*, const std::vector<Vec3>* grain=nullptr,
                bool smoothed=false);
    void drawGarment(const Simulation&, const Mesh* corrected);
};
}
