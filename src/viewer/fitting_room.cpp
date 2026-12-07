#include "fitting_room.hpp"
#include "capture.hpp"
#include "renderer.hpp"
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
    Target scene;
    std::vector<Entry> cards(items.size());
    auto previewKey=[&](int item){
        return DrapeKey{form.key.body,ui.garmentSizes[items[item].bottom()],form.key.masculine};
    };
    std::future<Simulation> job;
    double previousTime=glfwGetTime(), accumulator=0, windClock=0, walkPhase=0;
    float walkAmount=0;
    auto storeStart=Clock::now();
    bool timingStore=false, previousStore=false;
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
        const DrapeKey wantedForm{ui.body,0,ui.masculine};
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

        double now=glfwGetTime();
        accumulator=std::min(.065,accumulator+std::max(0.,now-previousTime));
        previousTime=now;
        if(ui.store) accumulator=0;
        while(accumulator>=stepDt){
            // One gust clock drives both layers so the top and bottom move together.
            const Gust gust=windGust(windClock,ui.strength,ui.direction);
            // Walking eases in and out over half a second; one stride takes 1.1 s.
            walkAmount=std::clamp(walkAmount+(ui.walk?2.f:-2.f)*stepDt,0.f,1.f);
            if(walkAmount>0) walkPhase=std::fmod(walkPhase+stepDt*2*cloth_math::pi/1.1,2*cloth_math::pi);
            const Walk walk=Walk::at(form.rig,float(walkPhase),walkAmount);
            for(auto& sim:outfit) if(sim) {
                sim->walkTo(walk);
                sim->step(stepDt,ui.wind?gust.strength:0,gust.direction);
            }
            windClock+=stepDt;
            if(outfit[0] && outfit[1]) layerOutfit(*outfit[0],*outfit[1]);
            accumulator-=stepDt;
        }

        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        const auto& io=ImGui::GetIO();
        if((ui.home || !ui.store) && io.DisplaySize.x>0 && io.DisplaySize.y>0){
            auto size=ui.home ? homeSceneSize(io.DisplaySize.x,io.DisplaySize.y) : sceneSize(io.DisplaySize.x,io.DisplaySize.y);
            auto layer=[&](int slot) -> const Simulation* { return outfit[slot] ? &*outfit[slot] : nullptr; };
            const Walk shown=Walk::at(form.rig,float(walkPhase),walkAmount);
            Mesh posed;
            if(shown.active()) {
                posed=form.display;
                for(auto& p:posed.positions) p=shown.pose(p,shown.weight(p));
            }
            const Mesh& figure=shown.active()?posed:form.display;
            renderer.draw(scene,std::max(1,int(size[0]*io.DisplayFramebufferScale.x)),
                           std::max(1,int(size[1]*io.DisplayFramebufferScale.y)),
                           figure,body.height,layer(ui.slot),layer(1-ui.slot),{ui.yaw,ui.pitch,ui.zoom,false,ui.wireframe},ui.heatmap,
                           ui.hair && !ui.home ? &form.hair : nullptr);
        }
        drawUi(ui,scene.texture,thumbs);
        ImGui::Render();
        int w,h;glfwGetFramebufferSize(window,&w,&h);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glViewport(0,0,w,h); glClearColor(.95f,.94f,.92f,1);glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if(capture.saveIfReady(formCurrent && (!ui.store || ready==visible),w,h))
            glfwSetWindowShouldClose(window,GLFW_TRUE);
        glfwSwapBuffers(window);
    }
    for(auto& c:cards) renderer.release(c.target);
    renderer.release(scene);
}
} // namespace closet
