#pragma once
#include <filesystem>
#include <string_view>

namespace closet {
struct Ui;
void captureFitReport(const std::filesystem::path& directory,bool heroes);
void captureFabricReport(const std::filesystem::path& directory,std::string_view product);
void captureSliderReport(const std::filesystem::path& directory);

class CaptureReplay {
public:
    explicit CaptureReplay(const std::filesystem::path& directory);
    void applyControls(Ui& ui) const;
    double clampWalkTime(double walkTime) const;
    bool saveIfReady(bool previewsReady,int width,int height,double walkTime);
private:
    std::filesystem::path directory;
    int stage=0, renderedFrames=0;
    double nextWalkFrame=0;
};
}
