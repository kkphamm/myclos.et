#include "capture.hpp"
#include "renderer.hpp"
#include "simulation/cloth_math.hpp"
#include "simulation/measurements.hpp"
#include "simulation/run.hpp"
#include "ui/ui.hpp"
#include "opengl.hpp"
#ifdef _WIN32
#define STBIW_WINDOWS_UTF8
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#else
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#endif
#include <algorithm>
#include <cmath>
#include <iostream>
#include <iomanip>
#include <limits>
#include <map>
#include <optional>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace closet {
namespace {
constexpr int firstWalkStage=15;

void saveFrame(const std::filesystem::path& file,int w,int h,GLuint framebuffer=0) {
    std::vector<unsigned char> pixels(size_t(w)*h*4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,framebuffer);
    glReadBuffer(framebuffer ? GL_COLOR_ATTACHMENT0 : GL_BACK);
    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    if(framebuffer && glGetError()!=GL_NO_ERROR) throw std::runtime_error("Could not read the fit render target");
    const size_t stride=size_t(w)*4;
    for(int y=0;y<h/2;++y)
        std::swap_ranges(pixels.data()+stride*y,pixels.data()+stride*(y+1),pixels.data()+stride*(h-1-y));
#ifdef _WIN32
    const auto path=file.u8string();
    for(size_t alpha=3;alpha<pixels.size();alpha+=4) pixels[alpha]=255;
    const bool ok=stbi_write_png(path.c_str(),w,h,4,pixels.data(),static_cast<int>(stride))!=0;
#else
    CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef provider=CGDataProviderCreateWithData(nullptr,pixels.data(),pixels.size(),nullptr);
    CGImageRef image=CGImageCreate(w,h,8,32,stride,space,kCGImageAlphaNoneSkipLast,
                                   provider,nullptr,false,kCGRenderingIntentDefault);
    auto path=file.string();
    CFURLRef url=CFURLCreateFromFileSystemRepresentation(nullptr,
                    reinterpret_cast<const UInt8*>(path.data()),path.size(),false);
    CGImageDestinationRef dest=url?CGImageDestinationCreateWithURL(url,CFSTR("public.png"),1,nullptr):nullptr;
    bool ok=false;
    if(dest && image){CGImageDestinationAddImage(dest,image,nullptr);ok=CGImageDestinationFinalize(dest);}
    if(dest) CFRelease(dest);
    if(url) CFRelease(url);
    if(image) CGImageRelease(image);
    CGDataProviderRelease(provider); CGColorSpaceRelease(space);
#endif
    if(!ok) throw std::runtime_error("Could not write "+path);
}

void reportCloth(const Simulation& sim,const Mesh& mesh,const BodyMeasurements& form,
                 const BodyContact& surface,const char* preset,const char* outfit,int steps,bool settled) {
    using namespace cloth_math;
    const auto& points=sim.cloth.positions;
    const auto& item=items.at(sim.item);
    constexpr int ring=Simulation::ringSize;
    auto circumference=[&](int row) {
        float cm=0;
        for(int i=0;i<ring;++i) cm+=100*length(points[row*ring+i]-points[row*ring+(i+1)%ring]);
        return cm;
    };
    const auto& rest=sim.restPositions;
    const auto& faces=sim.cloth.triangles;
    std::map<std::pair<int,int>,std::array<int,2>> edgeFaces;
    for(int i=0;i<int(faces.size());++i) for(int k=0;k<3;++k) {
        const auto& face=faces[i];
        auto [entry,inserted]=edgeFaces.try_emplace(std::minmax(face[k],face[(k+1)%3]),std::array<int,2>{i,-1});
        if(!inserted) entry->second[1]=i;
    }
    auto normal=[&](const auto& vertices,int index) {
        const auto& f=faces[index];
        return cross(vertices[f[1]]-vertices[f[0]],vertices[f[2]]-vertices[f[0]]);
    };
    const bool pants=item.pants();
    const auto& chart=item.sizes[sim.size];
    constexpr int panelEnd=(Simulation::panelRows+1)*ring;
    const float hemCenterZ=pants?0.f:(rest[0].z+rest[ring/2].z)*.5f;
    float lowest=std::numeric_limits<float>::infinity(),hemCm=0;
    float bendSquares=0,bendWeight=0;
    std::array<float,2> hemHeight{},hemWeight{};
    for(const auto& entry:edgeFaces) {
        const int a=entry.first.first,b=entry.first.second;
        const auto& adjacent=entry.second;
        const float weight=length(rest[b]-rest[a]);
        if(adjacent[1]>=0) {
            // Changes in the angle between faces measure draped bends separately from drafted ones.
            auto bend=[&](const auto& vertices) {
                Vec3 axis=vertices[b]-vertices[a];
                const float span=length(axis);
                Vec3 n=normal(vertices,adjacent[0]),m=normal(vertices,adjacent[1]);
                return span>1e-7f && length(n)>1e-9f && length(m)>1e-9f
                    ? std::atan2(dot(cross(n,m),axis)/span,dot(n,m))
                    : std::numeric_limits<float>::quiet_NaN();
            };
            const float angle=std::remainder(bend(points)-bend(rest),2*pi);
            if(std::isfinite(angle)) {
                bendSquares+=weight*angle*angle;
                bendWeight+=weight;
            }
            continue;
        }
        // The first pants ring is the waistband. The other boundaries are the two leg openings.
        const bool slitLip=chart.slitLengthCm>0 && b==panelEnd;
        if(pants ? a<ring : a>=ring || (b>=ring && !slitLip)) continue;
        const int side=(rest[a].z+rest[b].z)*.5f<hemCenterZ;
        hemHeight[side]+=weight*(points[a].y+points[b].y)*.5f;
        hemWeight[side]+=weight;
        lowest=std::min({lowest,points[a].y,points[b].y});
        hemCm+=100*length(points[a]-points[b]);
    }
    if(hemWeight[0]<=0 || hemWeight[1]<=0 || bendWeight<=0)
        throw std::runtime_error("Incomplete cloth surface in fit report");
    const float hem=(hemHeight[0]+hemHeight[1])/(hemWeight[0]+hemWeight[1]);
    const float hemTilt=100*(hemHeight[0]/hemWeight[0]-hemHeight[1]/hemWeight[1]);
    const float foldRms=180/pi*std::sqrt(bendSquares/bendWeight);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const float height=form.crown-form.sole,highHip=(form.hips.y+form.waist.y)*.5f;
    const float hemTape=pants?nan:tapeCircumference(mesh,avatarRest(sim.masculine),hem);
    const float bustOrHip=circumference(pants?Simulation::trouserHipRow:Simulation::measureRow);
    const int waistRow=pants?0:Simulation::panelRows;
    const float waistCm=item.bottom()?circumference(waistRow):nan;
    float waistbandY=nan;
    if(item.bottom()) {
        waistbandY=0;
        for(int i=0;i<ring;++i) waistbandY+=points[waistRow*ring+i].y/ring;
    }
    float shoulderGap=nan;
    int missingShoulders=0;
    if(!item.bottom()) for(int i:sim.supports()) {
        Vec3 p=points[i];
        float skin=surface.shoulderHeight(p.x,p.z,form.sole+.90f*height,nan);
        if(std::isfinite(skin)) shoulderGap=std::fmax(shoulderGap,100*(p.y-skin));
        else ++missingShoulders;
    }
    const Body b=sim.body;
    std::cout<<(sim.masculine?"masculine":"feminine")<<','<<preset<<','<<outfit<<','<<item.productId<<','<<"SML"[sim.size]<<','
             <<100*height<<','<<(form.crown-form.chin)/height<<','<<height/(form.crown-form.chin)<<','
             <<b.chest<<','<<form.chest.cm<<','<<100*form.chest.y<<','<<b.waist<<','<<form.waist.cm<<','<<100*form.waist.y<<','
             <<b.hips<<','<<form.hips.cm<<','<<100*form.hips.y<<','<<b.shoulder<<','<<form.shoulderWidthCm<<','
             <<100*form.crotch<<','<<100*highHip<<','<<(hem-form.sole)/height<<','<<100*(lowest-form.sole)<<','
             <<100*(hem-form.crotch)<<','<<100*(hem-highHip)<<','<<100*(hem-form.waist.y)<<','
             <<(item.bottom()?nan:bustOrHip)<<','<<(item.bottom()?nan:bustOrHip-form.chest.cm)<<','
             <<(item.bottom()?bustOrHip:nan)<<','<<(item.bottom()?bustOrHip-form.hips.cm:nan)<<','
             <<waistCm<<','<<waistCm-form.waist.cm<<','<<hemCm<<','<<hemCm-hemTape<<','<<shoulderGap<<','
             <<missingShoulders<<','<<1000*surface.minVertexDistance(sim.cloth)<<','<<steps*stepDt<<','<<settled<<','
             <<(item.bottom()?nan:item.sizes[sim.size].lengthCm)<<','
             <<(item.bottom()?nan:sim.backLengthCm(sim.restPositions))<<','
             <<(item.bottom()?nan:sim.backLengthCm(points))<<','<<100*waistbandY<<','
             <<100*(waistbandY-form.waist.y)<<','<<(item.bottom()?item.sizes[sim.size].waistCircCm:nan)<<','
             <<(item.bottom()?nan:sim.centerBackLengthCm(sim.restPositions))<<','
             <<(item.bottom()?nan:sim.centerBackLengthCm(points))<<','<<hemTilt<<','<<foldRms<<'\n';
}
} // namespace

CaptureReplay::CaptureReplay(const std::filesystem::path& directory) : directory(directory) {
    if(!directory.empty()) std::filesystem::create_directories(directory);
}

void CaptureReplay::applyControls(Ui& ui) const {
    // Capture uses the same state transitions, renderer and cache as the controls.
    if(!directory.empty() && stage==16) ui.heatmap=true; // second walk frame shows the demo Stretch switch on
    if(directory.empty() || renderedFrames!=2) return;
    if(stage==1){ui.body.waist=88; ui.yaw=.49f;}
    if(stage==2){ui.garmentSizes[0]=2; ui.heatmap=true; ui.wind=true;}
    if(stage==3){ui.store=true;}
    if(stage==4){ui.wear(3); ui.store=false; ui.heatmap=false;}
    if(stage==5){ui.store=true;}
    if(stage==6){ui.mensCollection=true; ui.setModel(true); ui.body=ui.modelPresets()[0]; ui.garmentSizes[0]=1;}
    if(stage==7){ui.wear(8); ui.wear(6); ui.store=false; ui.wind=false;}
    if(stage==8){ui.remove(0);}
    if(stage==9){ui.remove(1);}
    if(stage==10){ui.wear(9); ui.wear(7); ui.yaw=-.47f;}
    if(stage==11){ui.wear(10); ui.yaw=2.75f;}
    if(stage==12){ui.wear(3); ui.remove(0); ui.yaw=.30f;}
    if(stage==13){ui.wear(8); ui.wear(6); ui.body.armAngle=maximumBody.armAngle;}
    if(stage==14){ui.demo=true; ui.store=false;}
}

double CaptureReplay::clampWalkTime(double walkTime) const {
    return stage>=firstWalkStage ? std::min(walkTime,nextWalkFrame) : walkTime;
}

bool CaptureReplay::saveIfReady(bool previewsReady,int width,int height,double walkTime) {
    if(directory.empty()) return false;
    const bool frameReady=stage<firstWalkStage ? ++renderedFrames>=14 : walkTime>=nextWalkFrame;
    if(!frameReady || !previewsReady) return false;
    const char* names[]={"try-on","waist-edit","stretch","store","skirt","store-warm","mens-closet","mens-try-on",
                         "pants-only","empty-outfit","oversized-outfit","jogger-outfit","skirt-only","arm-lift","demo",
                         "demo-walk-a","demo-walk-b"};
    const auto path=directory/(std::string(names[stage])+".png");
    saveFrame(path,width,height);
    std::cout<<"Captured "<<path.string()<<" ("<<width<<"x"<<height<<")\n";
    renderedFrames=0;
    // Take the next full extension after demo.png, then the opposite extension.
    if(stage==firstWalkStage-1) nextWalkFrame=std::floor(walkTime-.25)+1.25;
    if(stage==firstWalkStage) nextWalkFrame+=.5;
    return ++stage==int(std::size(names));
}

void captureFitReport(const std::filesystem::path& directory,bool heroes) {
    constexpr const char* presetsNames[]={"classic","compact","tall"};
    constexpr const char* views[]={"front","side","back"};
    struct Scenario { const char* name; bool male; int preset,top,bottom=-1,topSize=1; float heightCm=0; };
    std::vector<Scenario> scenarios;
    if(heroes) scenarios={{"dry-ex-tank-and-narrow",true,0,5,2},
                         {"dry-ex-tee",true,0,6},
                         {"one-piece-ut-and-ankle",true,0,11,8},
                         {"one-piece-ut-small-170",false,0,11,-1,0,170},
                         {"one-piece-ut-medium-170",false,0,11,-1,1,170},
                         {"one-piece-ut-large-170",false,0,11,-1,2,170},
                         {"one-piece-ut-small-170",true,0,11,-1,0,170},
                         {"ribbed-tank-and-mermaid",false,0,0,3},
                         {"crew-neck-and-denim-shorts",false,0,14,17},
                         {"supima-tee-and-jorts",true,0,18,21},
                         {"airism-tank",false,2,1}};
    else for(bool male:{false,true}) for(int preset=0;preset<3;++preset) {
        scenarios.push_back({"dry-ex-tank",male,preset,5});
        scenarios.push_back({"dry-ex-tee",male,preset,6});
        scenarios.push_back({"airism-and-mermaid",male,preset,1,3});
        scenarios.push_back({"oversized-and-wide-trousers",male,preset,7,9});
    }
    constexpr int medium=1;
    constexpr int width=600,height=800;
    std::filesystem::create_directories(directory);
    Renderer renderer;
    Target target;
    std::cout<<std::fixed<<std::setprecision(4)
             <<"model,preset,outfit,product,size,height_cm,head_fraction,heads_tall,requested_chest_cm,chest_cm,chest_y_cm,"
               "requested_waist_cm,waist_cm,waist_y_cm,requested_hips_cm,hips_cm,hips_y_cm,requested_shoulder_cm,shoulder_cm,"
               "crotch_y_cm,high_hip_y_cm,hem_fraction,lowest_hem_cm,hem_above_crotch_cm,hem_above_high_hip_cm,hem_above_waist_cm,"
               "cloth_chest_cm,chest_ease_cm,cloth_hip_cm,hip_ease_cm,cloth_waist_cm,waist_ease_cm,cloth_hem_cm,hem_ease_cm,"
               "max_shoulder_gap_cm,shoulder_points_off_body,min_cloth_vertex_to_body_mm,simulated_seconds,settled,"
               "chart_back_length_cm,rest_hps_to_hem_cm,draped_hps_to_hem_cm,waistband_y_cm,"
               "waistband_above_waist_cm,chart_waist_cm,rest_center_back_cm,draped_center_back_cm,"
               "hem_tilt_cm,fold_rms_degrees\n";
    for(const auto& [outfit,male,preset,topItem,bottomItem,topSize,heightCm]:scenarios) {
        Body body=(male?masculinePresets:presets)[preset];
        if(heightCm>0) body.height=heightCm;
        const auto avatar=bodyMesh(body,male);
        const auto display=displayBodyMesh(avatar,male,body.height);
        const auto hair=displayHair(avatar,male);
        const auto form=measureBody(avatar,male);
        const auto contact=fittingContact(avatar,male);
        Simulation top(body,topItem,topSize,male,contact);
        std::optional<Simulation> bottom;
        if(bottomItem>=0) bottom.emplace(body,bottomItem,medium,male,contact);
        bool settled=false;
        int steps=0;
        if(!bottom) steps=settle(top,settled);
        else {
            layerOutfit(top,*bottom);
            auto topBefore=top.cloth.positions,bottomBefore=bottom->cloth.positions;
            auto speed=[](const Simulation& sim,std::vector<Vec3>& before) {
                using namespace cloth_math;
                float sum=0;
                for(size_t i=0;i<before.size();++i) {
                    const Vec3 p=sim.cloth.positions[i],v=p-before[i];
                    sum+=dot(v,v);
                    before[i]=p;
                }
                return std::sqrt(sum/before.size())/stepDt;
            };
            for(int quiet=0;steps<maxSettleSteps && !settled;++steps) {
                top.step(stepDt);
                bottom->step(stepDt);
                layerOutfit(top,*bottom);
                quiet=std::max(speed(top,topBefore),speed(*bottom,bottomBefore))<quietSpeed ? quiet+1 : 0;
                settled=quiet>=quietSteps;
            }
        }
        if(!finiteState(top) || (bottom && !finiteState(*bottom)))
            throw std::runtime_error("Invalid fit report simulation");
        const auto stem=std::string(male?"masculine-":"feminine-")+presetsNames[preset]+'-'+outfit;
        reportCloth(top,avatar,form,contact,presetsNames[preset],outfit,steps,settled);
        if(bottom) reportCloth(*bottom,avatar,form,contact,presetsNames[preset],outfit,steps,settled);
        for(int view=0;view<3;++view) {
            renderer.draw(target,width,height,display,body.height,&top,bottom?&*bottom:nullptr,
                          {view*cloth_math::pi*.5f,0,1},false,&hair);
            saveFrame(directory/(stem+'-'+views[view]+".png"),width,height,target.framebuffer);
        }
        std::cout.flush();
    }
    renderer.release(target);
}
void captureFabricReport(const std::filesystem::path& directory,std::string_view onlyProduct) {
    using cloth_math::operator-;
    struct Sample { const char* product; bool male; };
    constexpr Sample samples[]={{"422992",true},{"433399",true},{"441601",true},{"427391",false},
                                {"434431",false},{"445974",false},{"452112",true},{"435870",false},
                                {"484209",true},{"436604",false}};
    if(!onlyProduct.empty() && std::none_of(std::begin(samples),std::end(samples),
       [&](const Sample& sample) { return onlyProduct==sample.product; }))
        throw std::invalid_argument("Product is outside the fabric report sample");
    constexpr int width=900,height=1200,windSteps=120;
    std::filesystem::create_directories(directory);
    Renderer renderer;
    Target target;
    std::cout<<"product,rest_steps,settled,wind_rms_displacement_mm,wind_peak_displacement_mm\n"
             <<std::fixed<<std::setprecision(3);
    for(const auto& sample:samples) {
        const auto product=std::string_view(sample.product);
        if(!onlyProduct.empty() && product!=onlyProduct) continue;
        const bool male=sample.male;
        const auto item=std::find_if(builtInItems.begin(),builtInItems.end(),
                                     [&](const Item& candidate) { return product==candidate.productId; });
        if(item==builtInItems.end()) throw std::runtime_error("Fabric sample is missing from the catalog");
        const Body body=(male?masculinePresets:presets)[0];
        const auto avatar=bodyMesh(body,male);
        const auto display=displayBodyMesh(avatar,male,body.height);
        const auto hair=displayHair(avatar,male);
        Simulation sim(body,int(item-builtInItems.begin()),1,male,fittingContact(avatar,male));
        bool settled=false;
        const int steps=settle(sim,settled);
        auto save=[&](const char* view,Camera camera) {
            renderer.draw(target,width,height,display,body.height,&sim,nullptr,camera,false,&hair);
            saveFrame(directory/(std::string(product)+'-'+view+".png"),width,height,target.framebuffer);
        };
        save("front",{0,0,1});
        save("side",{cloth_math::pi*.5f,0,1});
        save("detail",{0,.025f,2.5f,item->bottom()});

        auto calm=sim;
        double squared=0;
        float peak=0;
        for(int step=1;step<=windSteps;++step) {
            sim.step(stepDt,1.2f,.8f);
            calm.step(stepDt);
            for(std::size_t i=0;i<sim.cloth.positions.size();++i) {
                const auto delta=sim.cloth.positions[i]-calm.cloth.positions[i];
                const float displacement=cloth_math::dot(delta,delta);
                squared+=displacement;
                peak=std::max(peak,displacement);
            }
            if(step==20) save("wind-20",{0,0,1});
        }
        save("wind-120",{0,0,1});
        if(!finiteState(sim) || !finiteState(calm)) throw std::runtime_error("Invalid fabric simulation");
        std::cout<<product<<','<<steps<<','<<settled<<','
                 <<1000.*std::sqrt(squared/(windSteps*sim.cloth.positions.size()))<<','
                 <<1000.f*std::sqrt(peak)<<std::endl;
    }
    renderer.release(target);
}

void captureSliderReport(const std::filesystem::path& directory) {
    struct Slider { const char* name; float Body::* member; };
    constexpr Slider fields[]={{"height",&Body::height},{"chest",&Body::chest},{"waist",&Body::waist},
                               {"hips",&Body::hips},{"shoulders",&Body::shoulder},{"arm-lift",&Body::armAngle}};
    constexpr int height=720;
    std::filesystem::create_directories(directory);
    Renderer renderer;
    Target target;
    for(bool male:{false,true}) for(const auto& field:fields) for(bool maximum:{false,true}) {
        Body body=(male?masculinePresets:presets)[0];
        body.*field.member=(maximum?maximumBody:minimumBody).*field.member;
        const auto skin=bodyMesh(body,male);
        const auto display=displayBodyMesh(skin,male,body.height);
        const auto hair=displayHair(skin,male);
        const auto contact=fittingContact(skin,male);
        const bool pose=field.member==&Body::armAngle;
        const int width=pose?720:480;
        Simulation top(body,male?6:pose?14:0,1,male,contact), bottom(body,male?8:2,1,male,contact);
        layerOutfit(top,bottom);
        for(int i=0;i<240;++i) {
            top.step(stepDt);
            bottom.step(stepDt);
            layerOutfit(top,bottom);
        }
        if(!finiteState(top) || !finiteState(bottom)) throw std::runtime_error("Invalid slider report drape");
        const auto stem=std::string(male?"masculine-":"feminine-")+field.name+(maximum?"-max":"-min");
        renderer.draw(target,width,height,display,body.height,&top,&bottom,{.16f,0,1},false,&hair);
        saveFrame(directory/(stem+"-front.png"),width,height,target.framebuffer);
        renderer.draw(target,width,height,display,body.height,&top,&bottom,{1.29f,0,1},false,&hair);
        saveFrame(directory/(stem+"-side.png"),width,height,target.framebuffer);
    }
    renderer.release(target);
}
} // namespace closet
