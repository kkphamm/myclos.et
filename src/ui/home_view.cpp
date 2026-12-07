#include "ui_internal.hpp"
#include <algorithm>
#include <cmath>

// The landing page shown at launch: the title, a short pitch, and a live,
// slowly turning preview of the fitting room. Entering drops into Try on.
namespace closet::ui_detail {
namespace {
// The live preview sits on the right half of the window.
struct HeroRect { ImVec2 top, end; };
HeroRect heroRect(float width,float height) {
    const float m=std::clamp(width*.03f,24.f,44.f);
    const float left=std::max(width*.5f,width-height*.78f);
    return {{left,m},{width-m,height-m}};
}

bool enterButton(float x,float y,float w,float h) {
    const char* text="ENTER THE FITTING ROOM";
    ImGui::SetCursorScreenPos({x,y});
    if(ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    const bool clicked=ImGui::InvisibleButton(text,{w,h},ImGuiButtonFlags_EnableNav);
    const bool hovered=ImGui::IsItemHovered();
    if(hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    auto* dl=ImGui::GetWindowDrawList();
    const ImVec2 p(x,y),end(x+w,y+h);
    dl->AddRectFilled({x+1,y+3},{end.x+1,end.y+3},shadow,corner+2);
    dl->AddRectFilled(p,end,hovered?IM_COL32(104,58,83,255):wine,corner+2);
    constexpr float size=14,spacing=1.3f;
    const float textWidth=tracked(nullptr,{},buttonFont,size,0,text,spacing);
    const float ascent=buttonFont->Ascent*size/buttonFont->FontSize;
    const float textY=y+.5f*(h+.7f*size)-ascent;
    const float left=x+(w-textWidth-30)*.5f;
    tracked(dl,{left,textY},buttonFont,size,white,text,spacing);
    icon(dl,{left+textWidth+12+(hovered?3.f:0.f),y+h*.5f-9},Icon::Arrow,white,.9f);
    focusOutline(dl,p,end,corner+2);
    return clicked;
}

void feature(ImDrawList* dl,float x,float y,float w,const char* number,const char* title,const char* body) {
    tracked(dl,{x,y},mono,10,wine,number,1.4f);
    label(dl,{x,y+18},bold,15,ink,title);
    dl->AddText(sans,13,{x,y+40},muted,body,nullptr,w);
}
} // namespace

std::array<int,2> heroSize(float width,float height) {
    const auto r=heroRect(width,height);
    return {std::max(1,int(r.end.x-r.top.x)),std::max(1,int(r.end.y-r.top.y))};
}

void home(Ui& ui,unsigned texture) {
    const auto& io=ImGui::GetIO();
    const ImVec2 display=io.DisplaySize;
    auto* dl=ImGui::GetWindowDrawList();
    stripes(dl,{0,0},display);

    // Live preview card, turning on its own.
    const auto hero=heroRect(display.x,display.y);
    dl->AddRectFilled({hero.top.x+2,hero.top.y+4},{hero.end.x+2,hero.end.y+4},shadow,16);
    dl->AddRectFilled(hero.top,hero.end,paper,16);
    if(texture) dl->AddImageRounded(texture,hero.top,hero.end,{0,1},{1,0},white,16);
    dl->AddRect(hero.top,hero.end,tint,16);
    ui.yaw=std::remainder(ui.yaw+io.DeltaTime*.35f,6.2831853f);
    {
        const char* tag="LIVE CLOTH SIMULATION";
        const float tw=tracked(nullptr,{},mono,10,0,tag,1.4f);
        const ImVec2 a(hero.top.x+18,hero.end.y-42),b(a.x+tw+40,a.y+26);
        dl->AddRectFilled(a,b,IM_COL32(255,253,250,230),13);
        dl->AddRect(a,b,tint,13);
        dl->AddCircleFilled({a.x+15,a.y+13},3.5f,IM_COL32(172,105,141,255),12);
        tracked(dl,{a.x+27,a.y+8},mono,10,wine,tag,1.4f);
    }

    // Left column: masthead, pitch, call to action.
    const float x=std::clamp(display.x*.06f,40.f,96.f);
    const float colW=std::max(260.f,hero.top.x-x-std::clamp(display.x*.05f,32.f,80.f));
    const float titleSize=std::clamp(colW*.2f,64.f,104.f);
    const float blockH=titleSize*1.62f+300;
    float y=std::max(48.f,(display.y-blockH)*.45f);

    tracked(dl,{x+3,y},mono,11,muted,"CS184  ·  FALL 2026  ·  FINAL PROJECT",1.6f);
    y+=26;
    label(dl,{x,y},serif,titleSize,wine,"myclos.et");
    y+=titleSize*.98f;
    label(dl,{x+2,y},italic,titleSize*.42f,wine,"a playable virtual closet");
    y+=titleSize*.42f+22;
    dl->AddLine({x+3,y},{x+63,y},wine,1.5f);
    y+=20;
    dl->AddText(sans,16,{x+3,y},ink,
        "Dress a mannequin fitted to your measurements, pick a size, and "
        "watch the garment drape, stretch and sway in real time.",nullptr,std::min(colW,470.f));
    y+=74;

    if(enterButton(x+3,y,std::min(colW,320.f),50) || ImGui::IsKeyPressed(ImGuiKey_Enter,false) ||
       ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false)) {
        ui.home=false;
        ui.yaw=Ui{}.yaw;
    }
    y+=64;
    tracked(dl,{x+5,y},mono,10,muted,"OR PRESS RETURN",1.4f);
    y+=44;

    const float fw=std::min(150.f,(colW-36)/3);
    feature(dl,x+3,y,fw,"01","Your body","Height, chest, waist and hips shape the form.");
    feature(dl,x+3+fw+18,y,fw,"02","Real sizes","Garments cut from size charts in S, M and L.");
    feature(dl,x+3+2*(fw+18),y,fw,"03","Live cloth","Mass-spring cloth with body collisions.");

    tracked(dl,{x+3,display.y-std::clamp(display.y*.05f,28.f,44.f)},mono,10,muted,
            "KENNY PHAM  ·  AIDEN SOLOMON  ·  JESLYN NGUYEN  ·  JUNEHEE LEE",1.4f);
}
} // namespace closet::ui_detail

namespace closet {
std::array<int,2> homeSceneSize(float width,float height) { return ui_detail::heroSize(width,height); }
}
