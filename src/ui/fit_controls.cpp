#include "ui_internal.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace closet::ui_detail {
namespace {
const char* presetNames[]={"Classic","Compact","Tall"};

void gap(float h) { ImGui::Dummy({1,h}); }

void section(const char* name) {
    const ImVec2 p=ImGui::GetCursorScreenPos();
    const float w=tracked(ImGui::GetWindowDrawList(),{p.x,p.y+2},mono,11,wine,name);
    ImGui::Dummy({w,17});
}
void rule() { gap(5); ImGui::Separator(); gap(6); }

// Reads like a menu line: optional number, name, a rule leading to the value.
void slider(const char* name,float& value,float low,float high,const char* format,bool integral=true,
            float displayScale=1,int number=0) {
    ImGui::PushID(name);
    auto* dl=ImGui::GetWindowDrawList();
    const ImVec2 p=ImGui::GetCursorScreenPos();
    const float width=ImGui::GetContentRegionAvail().x;
    char numeric[32]; std::snprintf(numeric,sizeof(numeric),format,value/displayScale);
    float x=p.x;
    if(number) {
        char index[8]; std::snprintf(index,sizeof(index),"%02d",number);
        tracked(dl,{x,p.y+6},mono,10,muted,index,1);
        x+=21;
    }
    label(dl,{x,p.y-3},serif,20,wine,name);
    const float valueWidth=tracked(nullptr,{},mono,12,0,numeric,.6f);
    tracked(dl,{p.x+width-valueWidth,p.y+4},mono,12,wine,numeric,.6f);
    const float leaderStart=x+measure(serif,20,name)+8,leaderEnd=p.x+width-valueWidth-8;
    if(leaderEnd>leaderStart) dl->AddLine({leaderStart,p.y+14},{leaderEnd,p.y+14},line);
    ImGui::Dummy({1,18});
    ImGui::SetNextItemWidth(width);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{0,0});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
    for(auto c:{ImGuiCol_FrameBg,ImGuiCol_FrameBgHovered,ImGuiCol_FrameBgActive,
                ImGuiCol_SliderGrab,ImGuiCol_SliderGrabActive,ImGuiCol_Text})
        ImGui::PushStyleColor(c,{0,0,0,0});
    ImGui::SliderFloat("##value",&value,low,high,integral?"%.0f":"%.2f",
                       ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_NoInput);
    ImGui::PopStyleColor(6); ImGui::PopStyleVar(2);
    const ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
    const float y=std::round((a.y+b.y)*.5f),pad=2+ImGui::GetStyle().GrabMinSize*.5f;
    const float knob=a.x+pad+(width-2*pad)*std::clamp((value-low)/(high-low),0.f,1.f);
    dl->AddLine({a.x+pad,y},{b.x-pad,y},tint,2);
    dl->AddLine({a.x+pad,y},{knob,y},wine,2);
    dl->AddCircleFilled({knob,y},ImGui::IsItemActive()?7:6,wine,24);
    dl->AddCircleFilled({knob,y},2.2f,white,12);
    focusOutline(dl,a,b,4);
    ImGui::PopID();
}

void toggle(const char* name,bool& state) {
    ImVec2 p=ImGui::GetCursorScreenPos();
    float w=ImGui::GetContentRegionAvail().x;
    if(ImGui::InvisibleButton(name,{w,25},ImGuiButtonFlags_EnableNav)) state=!state;
    if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    auto* dl=ImGui::GetWindowDrawList();
    label(dl,{p.x,p.y},serif,20,wine,name);
    const float r=p.x+w,y=p.y+12;
    dl->AddRectFilled({r-32,y-9},{r,y+9},state?wine:IM_COL32(132,123,128,255),9);
    dl->AddCircleFilled({state?r-9:r-23,y},6,white,20);
    focusOutline(dl,p,{r,p.y+25},4);
}

void outfitRow(Ui& ui,int slot) {
    bool bottom=slot==1;
    const char* part=bottom?"Bottom":"Top";
    ImGui::PushID(part);
    float left=ImGui::GetCursorPosX(),width=ImGui::GetContentRegionAvail().x;
    if(choice(part,ui.slot==slot,70,26)) ui.slot=slot;
    ImGui::SetItemTooltip("Show %s measurements",bottom?"bottom":"top");
    ImGui::SameLine();
    ImGui::SetCursorPosX(left+width-132);
    const ImVec2 sizeLabel=ImGui::GetCursorScreenPos();
    tracked(ImGui::GetWindowDrawList(),{sizeLabel.x,sizeLabel.y+8},mono,10,muted,"SIZE",1.4f);
    ImGui::Dummy({34,26});
    for(int i=0;i<3;++i) {
        ImGui::SameLine(0,4);
        if(choice(sizes[i],ui.garmentSizes[slot]==i,26,26)) {
            ui.slot=slot; ui.garmentSizes[slot]=i;
        }
    }
    ImGui::SetNextItemWidth(-1);
    const int worn=ui.worn[slot];
    const char* preview=worn<0?(bottom?"Choose a bottom":"Choose a top"):items[worn].name;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{12,7});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,corner);
    if(ImGui::BeginCombo("##garment",preview)) {
        if(ImGui::Selectable("None",worn<0)) ui.remove(slot);
        if(worn<0) ImGui::SetItemDefaultFocus();
        for(size_t i=0;i<items.size();++i) {
            if(items[i].bottom()!=bottom) continue;
            std::string option=std::string(items[i].name)+(items[i].mens?"  ·  Men":"  ·  Women");
            if(ImGui::Selectable(option.c_str(),worn==int(i))) {
                ui.wear(int(i)); ui.store=false;
            }
            if(worn==int(i)) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    } else if(ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetItemTooltip("%s",preview);
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

void unitToggle(Ui& ui,const char* id,float right,float y) {
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos({right-65,y});
    if(choice("cm",!ui.inches,32,26)) ui.inches=false;
    ImGui::SameLine(0,2);
    if(choice("in",ui.inches,31,26)) ui.inches=true;
    ImGui::PopID();
}

void sizeChart(Ui& ui) {
    const auto& item=items[ui.item()];
    gap(2);
    ImVec2 p=ImGui::GetCursorScreenPos();
    auto* dl=ImGui::GetWindowDrawList();
    const float width=ImGui::GetContentRegionAvail().x;
    tracked(dl,{p.x,p.y+7},mono,10,muted,ui.slot==0?"FINISHED TOP":"FINISHED BOTTOM",1.4f);
    unitToggle(ui,"Garment units",p.x+width,p.y);
    ImGui::SetCursorScreenPos({p.x,p.y+29});
    float unit=ui.inches?2.54f:1.f;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,{6,3});
    if(ImGui::BeginTable("Garment dimensions",4,ImGuiTableFlags_BordersInnerH)){
        ImGui::TableSetupColumn("Measure",ImGuiTableColumnFlags_WidthFixed,91);
        for(auto size:sizes) ImGui::TableSetupColumn(size,ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextDisabled("%s",ui.inches?"Inches":"Centimeters");
        for(int i=0;i<3;++i) {
            ImGui::TableNextColumn();
            if(i==ui.size()) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg,pale);
            ImGui::TextUnformatted(sizes[i]);
        }
        auto row=[&](const char* name,float GarmentSize::*field){
            if(item.sizes[ui.size()].*field<=0) return;
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(name);
            for(int i=0;i<3;++i){
                ImGui::TableNextColumn();
                if(i==ui.size()) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg,pale);
                ImGui::Text(ui.inches?"%.2f":"%.1f",item.sizes[i].*field/unit);
            }
        };
        row(item.bottom()?"Length":"Back length",&GarmentSize::lengthCm);
        row("Chest, flat",&GarmentSize::chestFlatCm); row("Waist, around",&GarmentSize::waistCircCm);
        row("Hip, around",&GarmentSize::hipCircCm); row("Back slit",&GarmentSize::slitLengthCm);
        row("Shoulder span",&GarmentSize::shoulderCm); row("Sleeve¹",&GarmentSize::sleeveFromBackCm);
        row("Thigh, flat",&GarmentSize::thighFlatCm); row("Cuff, flat",&GarmentSize::hemFlatCm);
        row("Inseam",&GarmentSize::inseamCm);
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    if(item.tee()) ImGui::TextDisabled("¹ From center back to cuff");
    ImGui::TextLinkOpenURL("Size chart source",item.url);
}
} // namespace

void inspector(Ui& ui,float x,float width,float height) {
    ImGui::SetCursorScreenPos({x,header});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{22,16});
    ImGui::BeginChild("Fit controls",{width,height},ImGuiChildFlags_AlwaysUseWindowPadding);
    auto* dl=ImGui::GetWindowDrawList();
    ImVec2 p=ImGui::GetCursorScreenPos();
    label(dl,{p.x,p.y-6},serif,36,wine,"fit settings");
    icon(dl,{p.x+ImGui::GetContentRegionAvail().x-21,p.y+4},Icon::Sliders,wine);
    ImGui::Dummy({1,33});
    rule();
    section("YOUR OUTFIT");
    outfitRow(ui,0);
    gap(2);
    outfitRow(ui,1);
    if(!ui.store && ui.item()>=0) sizeChart(ui);
    rule();
    section("FITTING MODEL");
    const float half=(ImGui::GetContentRegionAvail().x-5)/2;
    if(choice("Feminine",!ui.masculine,half)) ui.setModel(false);
    ImGui::SameLine(0,5);
    if(choice("Masculine",ui.masculine,half)) ui.setModel(true);
    gap(5);
    slider("arm lift",ui.body.armAngle,minimumBody.armAngle,maximumBody.armAngle,"%.0f°");
    ImGui::SetItemTooltip("Raise both arms from the default pose");
    gap(5);
    const ImVec2 measurements=ImGui::GetCursorScreenPos();
    const float measurementsWidth=ImGui::GetContentRegionAvail().x;
    section("BODY MEASUREMENTS");
    const ImVec2 below=ImGui::GetCursorScreenPos();
    unitToggle(ui,"Body units",measurements.x+measurementsWidth,measurements.y-4);
    ImGui::SetCursorScreenPos({below.x,below.y+6});
    const float segmentWidth=(ImGui::GetContentRegionAvail().x-10)/3;
    for(int i=0;i<3;++i) {
        if(i) ImGui::SameLine(0,5);
        const Body preset=ui.posedPreset(ui.modelPresets()[i]);
        if(choice(presetNames[i],ui.body==preset,segmentWidth)) ui.body=preset;
    }
    gap(4);
    // The body stays in whole centimetres; inches only change the readout.
    const float unit=ui.inches?2.54f:1.f;
    const char* length=ui.inches?"%.1f in":"%.0f cm";
    slider("height",ui.body.height,minimumBody.height,maximumBody.height,length,true,unit,1);
    slider("chest",ui.body.chest,minimumBody.chest,maximumBody.chest,length,true,unit,2);
    slider("waist",ui.body.waist,minimumBody.waist,maximumBody.waist,length,true,unit,3);
    slider("hips",ui.body.hips,minimumBody.hips,maximumBody.hips,length,true,unit,4);
    slider("shoulder width",ui.body.shoulder,minimumBody.shoulder,maximumBody.shoulder,length,true,unit,5);
    if(!ui.store) {
        rule();
        section("SIMULATION");
        toggle("relative stretch",ui.heatmap);
        toggle("wind",ui.wind);
        if(ui.wind) {
            slider("strength",ui.strength,.1f,3,"%.1f",false);
            float degrees=ui.direction*57.2957795f;
            slider("direction",degrees,-180,180,"%.0f deg");
            ui.direction=degrees/57.2957795f;
        }
        rule();
        section("View");
        toggle("Wireframe",ui.wireframe);
        toggle("Turntable",ui.turntable);
        toggle("Hair",ui.hair);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}
} // namespace closet::ui_detail
