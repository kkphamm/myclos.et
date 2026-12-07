#include "fitting_room.hpp"
#include "capture.hpp"
#include "renderer.hpp"
#include "walk.hpp"
#include "simulation/avatar.hpp"
#include "simulation/cloth_math.hpp"
#include "simulation/run.hpp"
#include "ui/ui.hpp"
#include <GLFW/glfw3.h>
#include "opengl.hpp"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <future>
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
};

Form fitForm(DrapeKey key) {
    Mesh avatar=bodyMesh(key.body,key.masculine);
    BodyContact contact=fittingContact(avatar,key.masculine);
    Mesh display=displayBodyMesh(avatar,key.masculine,key.body.height);
    Hair hair=displayHair(avatar,key.masculine);
    return {key,std::move(contact),std::move(display),std::move(hair)};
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
    Target scene;
    Mesh walkingDisplay;
    Walker walker; // the landing page's walk cycle
    std::vector<Entry> cards(items.size());
    auto previewKey=[&](int item){
        return DrapeKey{form.key.body,ui.garmentSizes[items[item].bottom()],form.key.masculine};
    };
    std::future<Simulation> job;
    double previousTime=glfwGetTime(), accumulator=0, windClock=0, walkTime=0;
    auto storeStart=Clock::now();
    bool timingStore=false, previousStore=false, wasDemo=false;
    CaptureReplay capture(captures);

    while(!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        if(glfwGetWindowAttrib(window,GLFW_ICONIFIED)){
            glfwWaitEventsTimeout(.10); previousTime=glfwGetTime(); continue;
        }
        capture.applyControls(ui);
        if(wasDemo && !ui.demo)
            for(auto& sim:outfit) if(sim) sim->stopLegSwing();
        if(cards.size()!=items.size()) cards.resize(items.size());

        const bool reset=ui.reset;
        ui.reset=false;
        // Demo mode walks with the arms lowered to the sides, whatever the arm-lift slider says.
        Body wantedBody=ui.body;
        if(ui.demo) wantedBody.armAngle=-15.f; // lower than this and the hands cut through a tee hem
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

        bool changed=formChanged || reset;
        for(int slot=0;slot<2;++slot) {
            auto& sim=outfit[slot];
            const int item=ui.worn[slot],size=ui.garmentSizes[slot];
            if(item<0) {
                sim.reset();
            } else if(reset || !sim || sim->item!=item || sim->size!=size || modelChanged) {
                if(cards[item].sim) sim=cards[item].sim;
                else if(reset) sim=drape(body,item,size,masculine,contact);
                else sim.emplace(body,item,size,masculine,contact);
                changed=true;
            } else if(formChanged){
                sim->updateBody(body,contact);
            }
        }
        if(changed && outfit[0] && outfit[1]) layerOutfit(*outfit[0],*outfit[1]);

        std::vector<unsigned> thumbs(cards.size());
        int ready=0, missing=-1;
        int visible=0;
        for(size_t i=0;i<cards.size();++i) {
            if(items[i].mens!=ui.mensCollection) continue;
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
        if(ui.store) accumulator=0;
        float bob=0;
        if(ui.demo) {
            walkTime=capture.clampWalkTime(wasDemo ? walkTime+std::min(.065,frameTime) : 0.);
            const float angle=23.f*float(std::sin(2*cloth_math::pi*walkTime));
            const LegSwing swing(body,angle);
            if(!wasDemo || formChanged) walkingDisplay=form.display;
            const auto& weights=avatarRest(masculine).limbWeights;
            float sole=walkingDisplay.positions.front().y;
            for(size_t i=0;i<weights.size();++i) {
                const Vec3 rest=form.display.positions[i];
                const Vec3 posed=swing.apply(rest,LegSwing::influence(rest.x,weights[i][1]));
                walkingDisplay.positions[i]=posed;
                sole=std::min(sole,posed.y);
            }
            // Drop the pelvis at full extension so the lower straight leg stays planted.
            bob=-sole;
            for(auto& sim:outfit) if(sim) sim->swingLegs(angle,form.display);
            windClock+=std::min(.065,frameTime);
            // shortcut: cap demo solver work at one fixed step per frame, revisit for real-time cloth at low FPS.
            accumulator=std::min<double>(stepDt,accumulator);
        }
        wasDemo=ui.demo;
        while(accumulator>=stepDt){
            // One gust clock drives both layers so the top and bottom move together.
<<<<<<< HEAD
            // The landing page walks into a steady headwind (flow toward -z) whatever the Fit settings say.
            // Demo mode blows harder and slowly turns the wind around the figure.
            float strength=ui.demo ? 1.3f*ui.strength : ui.strength;
            float direction=ui.demo ? ui.direction+float(.5*windClock) : ui.direction;
            if(ui.home) { strength=.6f; direction=-1.5708f; }
            const Gust gust=windGust(windClock,strength,direction);
            for(auto& sim:outfit) if(sim) sim->step(stepDt,(ui.home || ui.demo || ui.wind)?gust.strength:0,gust.direction);
            windClock+=stepDt;
=======
            // The landing page walks into a steady headwind; demo mode sweeps the wind around the body.
            const float strength=ui.home ? .6f : ui.demo ? 1.3f*ui.strength : ui.strength;
            const float direction=ui.home ? -1.5708f : ui.demo ? ui.direction+float(.5*windClock) : ui.direction;
            const Gust gust=windGust(windClock,strength,direction);
            const float wind=(ui.home || ui.demo || ui.wind)?gust.strength:0;
            if(ui.demo && outfit[0] && outfit[1]) {
                // The garment solvers only share the immutable fitted field. Join before layering.
                auto topStep=std::async(std::launch::async,[&]{outfit[0]->step(stepDt,wind,gust.direction);});
                outfit[1]->step(stepDt,wind,gust.direction);
                topStep.get();
            } else {
                for(auto& sim:outfit) if(sim) sim->step(stepDt,wind,gust.direction);
            }
            if(!ui.demo) windClock+=stepDt;
>>>>>>> 02755dbec18cb625d247bd84e7f17a49fae74e82
            if(outfit[0] && outfit[1]) layerOutfit(*outfit[0],*outfit[1]);
            accumulator-=stepDt;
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
                renderer.draw(scene,std::max(1,int(size[0]*io.DisplayFramebufferScale.x)),
                              std::max(1,int(size[1]*io.DisplayFramebufferScale.y)),
                              walker.body(),body.height,walker.layer(ui.slot),walker.layer(1-ui.slot),view,false,
                              ui.hair ? walker.hair(form.hair) : nullptr);
            } else renderer.draw(scene,std::max(1,int(size[0]*io.DisplayFramebufferScale.x)),
                           std::max(1,int(size[1]*io.DisplayFramebufferScale.y)),
                           ui.demo ? walkingDisplay : form.display,body.height,layer(ui.slot),layer(1-ui.slot),
                           {ui.yaw,ui.pitch,ui.zoom,false,ui.wireframe},ui.heatmap,ui.hair ? &form.hair : nullptr,ui.demo,bob);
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
