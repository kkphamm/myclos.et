#include "fitting_room.hpp"
#include "capture.hpp"
#include "renderer.hpp"
#include "walk.hpp"
#include "simulation/avatar.hpp"
#include "simulation/cloth_math.hpp"
#include "simulation/run.hpp"
#include "ui/ui.hpp"
#include <GLFW/glfw3.h>
#include <cstdlib>
#include "opengl.hpp"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <future>
#include <memory>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <utility>

namespace closet {
namespace {
using Clock=std::chrono::steady_clock;

Simulation drape(Body body,int item,int size,bool masculine,const BodyContact& contact) {
    Simulation sim(body,item,size,masculine,contact);
    bool settled;
    settle(sim,settled);
    if(!finiteState(sim)) throw std::runtime_error("Invalid preview simulation");
    if(!settled) std::cerr<<items[item].name<<" reached its preview settling time limit\n";
    return sim;
}

// The fitted body, its collision field and its display mesh are rebuilt together.
struct Form {
    DrapeKey key;
    BodyContact contact;
    Mesh display;
    Hair hair;
    std::shared_ptr<const WalkRig> rig;
};

Form fitForm(DrapeKey key) {
    Mesh avatar=bodyMesh(key.body,key.masculine);
    BodyContact contact=fittingContact(avatar,key.masculine);
    Mesh display=displayBodyMesh(avatar,key.masculine,key.body.height);
    Hair hair=displayHair(avatar,key.masculine);
    auto rig=std::make_shared<const WalkRig>(walkRig(avatar,key.masculine));
    return {key,std::move(contact),std::move(display),std::move(hair),std::move(rig)};
}

struct Entry {
    Target target;
    std::optional<Simulation> sim;
};
} // namespace

void runFittingRoom(GLFWwindow* window,const std::filesystem::path& captures) {
    Renderer renderer;
    Ui ui;
    Form form=fitForm({ui.body,0,ui.masculine});
    // Body edits rebuild the form off the UI thread; the scene keeps the last finished form.
    std::future<Form> formJob;
    std::array<std::optional<Simulation>,2> outfit;
    ui.reset=true;
    if(!captures.empty()) ui.home=false; // captures and reports skip the landing page
    if(captures.empty() && std::getenv("MYCLOSET_DEMO")) { ui.home=false; ui.demo=true; } // open straight into the demo
    Target scene;
    Walker walker; // the landing page's walk cycle
    std::vector<Entry> cards(items.size());
    auto previewKey=[&](int item){
        return DrapeKey{form.key.body,ui.garmentSizes[items[item].bottom()],form.key.masculine};
    };
    std::future<Simulation> job;
    double previousTime=glfwGetTime(), accumulator=0, windClock=0, walkTime=0, walkPhase=0;
    float walkAmount=0;
    auto storeStart=Clock::now();
    bool timingStore=false, previousStore=false, wasDemo=false;
    CaptureReplay capture(captures);

    while(!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        if(glfwGetWindowAttrib(window,GLFW_ICONIFIED)){
            glfwWaitEventsTimeout(.10); previousTime=glfwGetTime(); continue;
        }
        capture.applyControls(ui);
        if(cards.size()!=items.size()) cards.resize(items.size());

        const bool reset=ui.reset;
        ui.reset=false;
        // Demo mode walks with the arms lowered to the sides, whatever the arm-lift slider says.
        Body wantedBody=ui.body;
        if(ui.demo) wantedBody.armAngle=-5.f;
        const DrapeKey wantedForm{wantedBody,0,ui.masculine};
        bool formChanged=false, modelChanged=false;
        if(formJob.valid() && formJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            Form next=formJob.get();
            modelChanged=next.key.masculine!=form.key.masculine;
            formChanged=true;
            form=std::move(next);
        }
        if(!formJob.valid() && !(wantedForm==form.key))
            formJob=std::async(std::launch::async,fitForm,wantedForm);
        const bool formCurrent=!formJob.valid() && wantedForm==form.key;
        const BodyContact& contact=form.contact;
        const Body& body=form.key.body;
        const bool masculine=form.key.masculine;
        auto matchesPreview=[&](const Simulation& sim){
            return DrapeKey{sim.body,sim.size,sim.masculine}==previewKey(sim.item);
        };
        for(auto& card:cards) if(card.sim && !matchesPreview(*card.sim)){
            card.sim.reset();
            renderer.release(card.target);
            timingStore=false;
        }
        if(job.valid() && job.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            auto result=job.get();
            if(matchesPreview(result)) cards[result.item].sim.emplace(std::move(result));
        }

        // Cold reset drapes both garments independently before resolving their shared layer.
        std::future<Simulation> topDrape;
        if(reset && ui.worn[0]>=0 && ui.worn[1]>=0 && !cards[ui.worn[0]].sim && !cards[ui.worn[1]].sim)
            topDrape=std::async(std::launch::async,drape,body,ui.worn[0],ui.garmentSizes[0],masculine,contact);
        bool changed=formChanged || reset;
        for(int slot=0;slot<2;++slot) {
            if(slot==0 && topDrape.valid()) continue;
            auto& sim=outfit[slot];
            const int item=ui.worn[slot],size=ui.garmentSizes[slot];
            if(item<0) {
                sim.reset();
            } else if(reset || !sim || sim->item!=item || sim->size!=size || modelChanged) {
                if(cards[item].sim) sim=cards[item].sim;
                else if(reset) sim=drape(body,item,size,masculine,contact);
                else sim.emplace(body,item,size,masculine,contact);
                changed=true;
                if(slot==1) walkAmount=0; // A fresh bottom starts draped around standing legs.
            } else if(formChanged){
                sim->updateBody(body,contact);
            }
        }
        if(topDrape.valid()) outfit[0]=topDrape.get();
        if(changed) {
            if(reset || formChanged) walkAmount=0;
            // Match a new garment to the current stride before layering it with the retained drape.
            const Walk walk=Walk::at(form.rig,float(walkPhase),walkAmount);
            for(auto& sim:outfit) if(sim) sim->walkTo(walk);
            if(outfit[0] && outfit[1]) layerOutfit(*outfit[0],*outfit[1]);
        }

        std::vector<unsigned> thumbs(cards.size());
        int ready=0, missing=-1;
        int visible=0;
        for(size_t i=0;i<cards.size();++i) {
            if(items[i].mens!=ui.mensCollection || items[i].hidden) continue;
            ++visible;
            auto& card=cards[i];
            if(card.sim){
                if(ui.store && !card.target.texture){
                    Camera camera{};
                    camera.productView=true;
                    renderer.draw(card.target,880,500,form.display,body.height,&*card.sim,nullptr,camera,false,
                                  ui.hair ? &form.hair : nullptr);
                }
                thumbs[i]=card.target.texture;
                ++ready;
            } else if(missing<0) missing=int(i);
        }
        if(ui.store && !previousStore && ready==visible) std::cout<<"Reused collection previews"<<std::endl;
        previousStore=ui.store;
        if(ui.store && missing>=0 && !job.valid() && !ImGui::GetIO().MouseDown[0]){
            if(!timingStore){storeStart=Clock::now(); timingStore=true;}
            job=std::async(std::launch::async,drape,body,missing,previewKey(missing).size,masculine,contact);
        }
        if(timingStore && ready==visible){
            std::cout<<"Store ready in "<<std::chrono::duration<double>(Clock::now()-storeStart).count()<<" s"<<std::endl;
            timingStore=false;
        }

        const double now=glfwGetTime(),frameTime=std::max(0.,now-previousTime);
        accumulator=std::min(.065,accumulator+frameTime);
        previousTime=now;
        if(ui.store || reset) accumulator=0;
        else if(formChanged) accumulator=std::max<double>(stepDt,accumulator); // Fit the new form before drawing it.
        if(ui.demo) {
            walkTime=capture.clampWalkTime(wasDemo ? walkTime+std::min(.065,frameTime) : 0.);
            windClock+=std::min(.065,frameTime);
            // shortcut: cap demo solver work at one fixed step per frame, revisit for real-time cloth at low FPS.
            accumulator=std::min<double>(stepDt,accumulator);
        }
        wasDemo=ui.demo;
        while(accumulator>=stepDt){
            // One gust clock drives both layers so the top and bottom move together.
            // The landing page walks into a steady headwind; demo mode sweeps the wind around the body.
            const float strength=ui.home ? .6f : ui.demo ? 1.3f*ui.strength : ui.strength;
            const float direction=ui.home ? -1.5708f : ui.demo ? ui.direction+float(.5*windClock) : ui.direction;
            const Gust gust=windGust(windClock,strength,direction);
            const float wind=(ui.home || ui.demo || ui.wind)?gust.strength:0;
            // Jeslyn's walk: eases in and out over half a second; one stride takes 1.1 s. Demo mode always walks.
            walkAmount=std::clamp(walkAmount+((ui.walk || ui.demo)?2.f:-2.f)*stepDt,0.f,1.f);
            if(walkAmount>0) walkPhase=std::fmod(walkPhase+stepDt*2*cloth_math::pi/1.1,2*cloth_math::pi);
            const Walk walk=Walk::at(form.rig,float(walkPhase),walkAmount);
            for(auto& sim:outfit) if(sim) sim->walkTo(walk);
            if(outfit[0] && outfit[1]) {
                // The garment solvers only share the immutable fitted field. Join before layering.
                auto topStep=std::async(std::launch::async,[&]{outfit[0]->step(stepDt,wind,gust.direction);});
                outfit[1]->step(stepDt,wind,gust.direction);
                topStep.get();
            } else {
                for(auto& sim:outfit) if(sim) sim->step(stepDt,wind,gust.direction);
            }
            if(!ui.demo) windClock+=stepDt;
            if(outfit[0] && outfit[1]) layerOutfit(*outfit[0],*outfit[1]);
            accumulator-=stepDt;
            // Give rendering a turn when catching up costs more than one fixed step's time.
            if(accumulator>=stepDt && glfwGetTime()-now>=stepDt) break;
        }

        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        const auto& io=ImGui::GetIO();
        if((ui.home || !ui.store) && io.DisplaySize.x>0 && io.DisplaySize.y>0){
            auto size=ui.home ? homeSceneSize(io.DisplaySize.x,io.DisplaySize.y)
                              : sceneSize(io.DisplaySize.x,io.DisplaySize.y,ui.demo);
            auto layer=[&](int slot) -> const Simulation* { return outfit[slot] ? &*outfit[slot] : nullptr; };
            if(ui.home) {
                walker.update(glfwGetTime(),form.display,masculine,outfit);
                Camera view{};
                view.yaw=.95f; view.pitch=.03f;
                view.walking=true;
                renderer.draw(scene,std::max(1,int(size[0]*io.DisplayFramebufferScale.x)),
                              std::max(1,int(size[1]*io.DisplayFramebufferScale.y)),
                              walker.body(),body.height,walker.layer(ui.slot),walker.layer(1-ui.slot),view,false,
                              ui.hair ? walker.hair(form.hair) : nullptr);
            } else {
                const Walk shown=Walk::at(form.rig,float(walkPhase),walkAmount);
                Mesh posed;
                if(shown.active()) {
                    posed=form.display;
                    for(auto& q:posed.positions) q=shown.pose(q,shown.weight(q));
                }
                const Mesh& figure=shown.active()?posed:form.display;
                // Keep the planted foot on the floor: a straight swinging leg lifts the figure otherwise.
                float bob=0;
                if(shown.active()) {
                    float rest=form.display.positions.front().y,now=posed.positions.front().y;
                    for(size_t i=0;i<form.display.positions.size();++i) {
                        rest=std::min(rest,form.display.positions[i].y);
                        now=std::min(now,posed.positions[i].y);
                    }
                    bob=rest-now;
                }
                renderer.draw(scene,std::max(1,int(size[0]*io.DisplayFramebufferScale.x)),
                              std::max(1,int(size[1]*io.DisplayFramebufferScale.y)),
                              figure,body.height,layer(ui.slot),layer(1-ui.slot),
                              {ui.yaw,ui.pitch,ui.zoom,false,ui.wireframe,shown.active()},ui.heatmap,
                              ui.hair ? &form.hair : nullptr,ui.demo,bob);
            }
        }
        drawUi(ui,scene.texture,thumbs);
        ImGui::Render();
        int w,h;glfwGetFramebufferSize(window,&w,&h);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glViewport(0,0,w,h); glClearColor(.95f,.94f,.92f,1);glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if(capture.saveIfReady(formCurrent && (!ui.store || ready==visible),w,h,walkTime))
            glfwSetWindowShouldClose(window,GLFW_TRUE);
        glfwSwapBuffers(window);
    }
    for(auto& c:cards) renderer.release(c.target);
    renderer.release(scene);
}
} // namespace closet
