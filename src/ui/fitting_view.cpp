#include "ui_internal.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace closet::ui_detail {
namespace {
void zoomButton(Ui& ui,float x,float y,bool zoomIn) {
    const bool limit=zoomIn ? ui.zoom>=1.9f : ui.zoom<=.7f;
    ImGui::SetCursorScreenPos({x,y});
    ImGui::BeginDisabled(limit);
    if(ImGui::InvisibleButton(zoomIn?"Zoom in":"Zoom out",{31,30},ImGuiButtonFlags_EnableNav))
        ui.zoom=std::clamp(ui.zoom*(zoomIn?1.12f:1.f/1.12f),.7f,1.9f);
    auto* dl=ImGui::GetWindowDrawList();
    if(ImGui::IsItemHovered()) {
        dl->AddRectFilled({x+1,y+1},{x+30,y+29},pale,corner-1);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    icon(dl,{x+7.5f,y+7},zoomIn?Icon::Plus:Icon::Minus,limit?line:wine,.8f);
    focusOutline(dl,{x,y},{x+31,y+30},5);
    ImGui::EndDisabled();
}

void stretchLegend(ImDrawList* dl,float x,float y) {
    dl->AddRectFilled({x,y},{x+161,y+65},paper,12);
    dl->AddRect({x,y},{x+161,y+65},tint,12);
    tracked(dl,{x+12,y+10},mono,10,wine,"RELATIVE STRETCH",1.3f);
    x+=12; y+=30;
    const ImU32 low=IM_COL32(12,102,99,255),mid=IM_COL32(250,181,66,255),high=IM_COL32(201,41,41,255);
    dl->AddRectFilledMultiColor({x,y},{x+68,y+5},low,mid,mid,low);
    dl->AddRectFilledMultiColor({x+68,y},{x+136,y+5},mid,high,high,mid);
    label(dl,{x,y+8},mono,10,muted,"0%");
    label(dl,{x+58,y+8},mono,10,muted,"15%");
    label(dl,{x+108,y+8},mono,10,muted,"30%+");
}
} // namespace

void tryOn(Ui& ui,unsigned texture,float width,float height) {
    auto* dl=ImGui::GetWindowDrawList();
    ImVec2 top=ui.demo ? ImVec2(0,header) : ImVec2(inset,header+inset);
    ImVec2 end(top.x+width,top.y+height);
    if(ui.demo) {
        if(texture) dl->AddImage(texture,top,end,{0,1},{1,0});
    } else {
        stripes(dl,{0,header},{end.x+inset,ImGui::GetIO().DisplaySize.y});
        if(texture) dl->AddImageRounded(texture,top,end,{0,1},{1,0},white,14);
    }
    if(ui.demo) {
        // Stretch and wind, stacked as on the Fit panel, in a small card over the walk. A child
        // window takes clicks ahead of the orbit area underneath it.
        constexpr float cardW=250,cardH=92;
        ImGui::SetCursorScreenPos({top.x+20,end.y-cardH-20});
        ImGui::PushStyleColor(ImGuiCol_ChildBg,IM_COL32(250,247,242,235));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,10);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{14,12});
        ImGui::BeginChild("Demo controls",{cardW,cardH},ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
        toggle("relative stretch",ui.heatmap);
        slider("wind",ui.strength,0.f,3.f,"%.1f",false);
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
        if(ui.heatmap) stretchLegend(dl,top.x+24,top.y+24);
    }
    ImGui::SetCursorScreenPos(top);
    ImGui::InvisibleButton("Orbit garment",{width,height},ImGuiButtonFlags_EnableNav);
    const auto& io=ImGui::GetIO();
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        ui.yaw+=io.MouseDelta.x*.009f; ui.pitch-=io.MouseDelta.y*.005f;
    }
    // Turntable spins the view slowly and pauses while the user drags.
    if((ui.demo || ui.turntable) && !ImGui::IsItemActive())
        ui.yaw=std::remainder(ui.yaw+io.DeltaTime*(ui.demo ? .35f : .5f),6.2831853f);
    if(ImGui::IsItemHovered()) ui.zoom*=std::exp(io.MouseWheel*.08f/scrollScale);
    if(ImGui::IsItemFocused()) {
        if(ImGui::IsKeyDown(ImGuiKey_A)) ui.yaw-=io.DeltaTime;
        if(ImGui::IsKeyDown(ImGuiKey_D)) ui.yaw+=io.DeltaTime;
        if(ImGui::IsKeyDown(ImGuiKey_W)) ui.zoom*=std::exp(io.DeltaTime);
        if(ImGui::IsKeyDown(ImGuiKey_S)) ui.zoom*=std::exp(-io.DeltaTime);
    }
    ui.zoom=std::clamp(ui.zoom,.7f,1.9f); ui.pitch=std::clamp(ui.pitch,-.50f,.55f);
    focusOutline(dl,top,end,8);
    if(ui.demo) return;

    const float margin=std::clamp(width*.035f,19.f,36.f),x=top.x+margin;
    std::vector<std::pair<const char*,const char*>> pieces;
    for(int slot:{0,1}) if(ui.worn[slot]>=0) pieces.push_back({slot?"BOTTOM":"TOP",items[ui.worn[slot]].name});
    if(!pieces.empty()) {
        float widest=0;
        for(const auto& piece:pieces) widest=std::max(widest,measure(italic,1,piece.second));
        const float size=std::min(26.f,(width*.45f-margin)/widest),caption=16,block=caption+size*1.05f,divider=24;
        float y=end.y-margin-24-block*pieces.size()-divider*(pieces.size()-1);
        for(size_t i=0;i<pieces.size();++i) {
            if(i) {
                dl->AddLine({x,y+divider*.5f-4},{x+widest*size,y+divider*.5f-4},IM_COL32(83,43,64,70));
                y+=divider;
            }
            tracked(dl,{x,y},mono,10,muted,pieces[i].first,1.4f);
            label(dl,{x,y+caption},italic,size,wine,pieces[i].second);
            y+=block;
        }
        if(ui.heatmap) stretchLegend(dl,top.x+margin,top.y+margin);
    } else {
        label(dl,{x,end.y-margin-56},serif,34,wine,"choose a garment");
        label(dl,{x,end.y-margin-16},sans,15,muted,"Select a top or bottom in Fit settings.");
    }

    const float ty=end.y+9;
    icon(dl,{top.x+3,ty+6},Icon::Orbit,muted);
    tracked(dl,{top.x+29,ty+9},mono,10,muted,"DRAG TO ORBIT  ·  SCROLL TO ZOOM",1.4f);
    const float zx=end.x-110;
    dl->AddRectFilled({zx,ty},{end.x,ty+30},white,corner);
    dl->AddRect({zx,ty},{end.x,ty+30},tint,corner);
    zoomButton(ui,zx,ty,false);
    zoomButton(ui,end.x-31,ty,true);
    char percent[12]; std::snprintf(percent,sizeof(percent),"%.0f%%",ui.zoom*100);
    label(dl,{zx+(110-measure(mono,12,percent))*.5f,ty+8},mono,12,wine,percent);
}
} // namespace closet::ui_detail
