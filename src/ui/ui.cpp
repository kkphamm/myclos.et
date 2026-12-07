#include "ui_internal.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#endif

namespace closet::ui_detail {
ImFont *sans, *bold, *serif, *titleSerif, *italic, *mono, *buttonFont;

namespace {
const unsigned char instrumentSans[]={
#include "instrument-sans.inc"
};
}

namespace {
constexpr ImU32 shell=IM_COL32(249,246,242,255);
ImVec4 rgba(ImU32 color) { return ImGui::ColorConvertU32ToFloat4(color); }
ImU32 swatch(int index) {
    const auto c=items[index].color;
    return ImGui::GetColorU32(ImVec4(c.x,c.y,c.z,1));
}
} // namespace

void label(ImDrawList* dl,ImVec2 p,ImFont* f,float size,ImU32 color,const char* text) {
    dl->AddText(f,size,p,color,text);
}
float measure(ImFont* f,float size,const char* text) {
    return f->CalcTextSizeA(size,10000,0,text).x;
}
void colorDot(ImDrawList* dl,ImVec2 p,float r,int item) {
    dl->AddCircleFilled(p,r,swatch(item),24);
    dl->AddCircle(p,r,IM_COL32(54,40,47,85),24);
}
void focusOutline(ImDrawList* dl,ImVec2 a,ImVec2 b,float rounding) {
    if(ImGui::GetIO().NavVisible && ImGui::IsItemFocused())
        dl->AddRect({a.x+2,a.y+2},{b.x-2,b.y-2},IM_COL32(172,105,141,255),rounding,0,2);
}
bool choice(const char* text,bool selected,float width,float height) {
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,corner);
    ImGui::PushFont(buttonFont);
    ImGui::PushStyleColor(ImGuiCol_Button,rgba(selected?wine:paper));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,rgba(selected?wine:pale));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,rgba(wine));
    ImGui::PushStyleColor(ImGuiCol_Text,rgba(selected?white:wine));
    ImGui::PushStyleColor(ImGuiCol_Border,rgba(selected?wine:tint));
    bool clicked=ImGui::Button(text,{width,height});
    if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopStyleColor(5);
    ImGui::PopFont();
    ImGui::PopStyleVar();
    return clicked;
}

float tracked(ImDrawList* dl,ImVec2 p,ImFont* f,float size,ImU32 color,const char* text,float spacing) {
    float x=p.x;
    for(const char* c=text;*c;) {
        const char* next=c+1;
        while((static_cast<unsigned char>(*next)&0xC0)==0x80) ++next;
        if(dl) dl->AddText(f,size,{x,p.y},color,c,next);
        x+=f->CalcTextSizeA(size,10000,0,c,next).x+spacing;
        c=next;
    }
    return std::max(0.f,x-p.x-spacing);
}
// Paper pinstripes behind the masthead and the fitting room.
void stripes(ImDrawList* dl,ImVec2 a,ImVec2 b) {
    for(float x=a.x+11;x<b.x;x+=22) dl->AddLine({x,a.y},{x,b.y},stripe);
}

// Icons share a 20-point grid and inherit the control's text color.
void icon(ImDrawList* dl,ImVec2 p,Icon glyph,ImU32 color,float scale) {
    auto pt=[&](float x,float y){return ImVec2(p.x+x*scale,p.y+y*scale);};
    auto stroke=[&](float x,float y,float xx,float yy){dl->AddLine(pt(x,y),pt(xx,yy),color,1.55f*scale);};
    switch(glyph) {
    case Icon::Hanger:
        dl->AddBezierCubic(pt(7.7,5.5),pt(7.6,1.3),pt(14.4,1.1),pt(12.2,5.5),color,1.55f*scale);
        dl->PathLineTo(pt(12.2,5.5)); dl->PathLineTo(pt(10,7.6)); dl->PathLineTo(pt(10,9));
        dl->PathLineTo(pt(18,14.2)); dl->PathLineTo(pt(18,16)); dl->PathLineTo(pt(2,16));
        dl->PathLineTo(pt(2,14.2)); dl->PathLineTo(pt(10,9)); dl->PathStroke(color,0,1.55f*scale); break;
    case Icon::Grid:
        for(int i=0;i<4;++i) {
            float x=3+(i%2)*8,y=3+(i/2)*8;
            dl->AddRect(pt(x,y),pt(x+5.5f,y+5.5f),color,1.2f*scale,0,1.4f*scale);
        }
        break;
    case Icon::Reset:
        dl->PathArcTo(pt(10.5,10),6.3f*scale,-2.55f,2.52f,20); dl->PathStroke(color,0,1.55f*scale);
        stroke(4,2.8f,4,7.9f); stroke(4,7.9f,9,7.9f); break;
    case Icon::Orbit:
        dl->AddEllipse(pt(10,10),{8*scale,3.7f*scale},color,-.38f,24,1.45f*scale);
        dl->AddCircleFilled(pt(10,10),1.8f*scale,color,16); break;
    case Icon::Arrow:
        stroke(3,10,16,10); stroke(11,5,16,10); stroke(11,15,16,10); break;
    case Icon::Plus: stroke(10,4,10,16); [[fallthrough]];
    case Icon::Minus: stroke(4,10,16,10); break;
    case Icon::Sliders:
        for(int i=0;i<2;++i) {
            const float y=6+8*i,x=7+6*i;
            stroke(2,y,x-2,y); stroke(x+2,y,18,y);
            dl->AddCircle(pt(x,y),2.4f*scale,color,16,1.4f*scale);
        }
        break;
    }
}
} // namespace closet::ui_detail

namespace closet {
using namespace ui_detail;
namespace {
constexpr float toolbar=46, pillHeight=26;

// Places capital letters at the vertical middle of a box of the given height.
float capTop(ImFont* f,float size,float y,float height) {
    const float ascent=f->Ascent*size/f->FontSize,cap=.7f*size;
    return y+.5f*(height+cap)-ascent;
}
float pillWidth(const char* text) { return tracked(nullptr,{},buttonFont,buttonText,0,text,.9f)+28; }
bool navPill(const char* text,float x,float y,bool filled) {
    const float w=pillWidth(text),r=corner;
    const ImVec2 p(x,y),end(x+w,y+pillHeight);
    ImGui::SetCursorScreenPos(p);
    bool clicked=ImGui::InvisibleButton(text,{w,pillHeight},ImGuiButtonFlags_EnableNav);
    bool hovered=ImGui::IsItemHovered();
    if(hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled({x+1,y+2},{end.x+1,end.y+2},shadow,r);
    dl->AddRectFilled(p,end,filled?wine:(hovered?pale:white),r);
    dl->AddRect(p,end,filled?wine:tint,r);
    const float textWidth=tracked(nullptr,{},buttonFont,buttonText,0,text,.9f);
    tracked(dl,{x+(w-textWidth)*.5f,capTop(buttonFont,buttonText,y,pillHeight)},buttonFont,buttonText,filled?white:wine,text,.9f);
    focusOutline(dl,p,end,r);
    return clicked;
}

float panelWidth(float windowWidth) { return std::clamp(windowWidth*.265f,300.f,356.f); }
} // namespace

void initStyle() {
    auto& io=ImGui::GetIO();
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard; io.IniFilename=nullptr;
    io.FontGlobalScale=.5f;
    auto load=[&](const std::filesystem::path& path,int face,float size,const ImWchar* ranges=nullptr) {
        ImFontConfig config; config.FontNo=face; config.GlyphRanges=ranges;
        if(std::filesystem::is_regular_file(path))
            if(ImFont* font=io.Fonts->AddFontFromFileTTF(path.u8string().c_str(),2*size,&config)) return font;
        config.FontNo=0; config.SizePixels=2*size; return io.Fonts->AddFontDefault(&config);
    };
    // Text drawn larger than its baked size is a stretched bitmap and looks blurry, so the serif
    // faces are baked at 64 px (the masthead title is 56) and the home title has its own 104 px copy.
    static ImVector<ImWchar> titleGlyphs;
    {
        ImFontGlyphRangesBuilder builder; builder.AddText("myclos.et"); builder.BuildRanges(&titleGlyphs);
    }
#ifdef _WIN32
    wchar_t windowsDir[MAX_PATH];
    const auto length=GetWindowsDirectoryW(windowsDir,MAX_PATH);
    const auto fonts=length>0 && length<MAX_PATH
        ? std::filesystem::path(windowsDir)/"Fonts" : std::filesystem::path{};
    bold=load(fonts/"segoeuib.ttf",0,17);
    serif=load(fonts/"georgia.ttf",0,64);
    titleSerif=load(fonts/"georgia.ttf",0,104,titleGlyphs.Data);
    italic=load(fonts/"georgiai.ttf",0,64);
    mono=load(fonts/"consola.ttf",0,12);
    buttonFont=load(fonts/"segoeuib.ttf",0,13);
#else
    bold=load("/System/Library/Fonts/Avenir Next.ttc",2,17);
    serif=load("/System/Library/Fonts/Supplemental/Baskerville.ttc",0,64);
    titleSerif=load("/System/Library/Fonts/Supplemental/Baskerville.ttc",0,104,titleGlyphs.Data);
    italic=load("/System/Library/Fonts/Supplemental/Baskerville.ttc",2,64);
    mono=load("/System/Library/Fonts/Menlo.ttc",0,12);
    buttonFont=load("/System/Library/Fonts/Avenir Next.ttc",2,13);
#endif
    {
        ImFontConfig config; config.FontDataOwnedByAtlas=false;
        sans=io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(instrumentSans),sizeof(instrumentSans),2*15.f,&config);
    }
    io.FontDefault=sans;
    auto& s=ImGui::GetStyle();
    s.WindowPadding={0,0}; s.WindowBorderSize=0; s.ChildBorderSize=0; s.WindowRounding=0;
    s.FrameRounding=corner; s.FrameBorderSize=1; s.FramePadding={7,4}; s.ItemSpacing={5,4};
    s.GrabMinSize=11; s.ScrollbarSize=7; s.ScrollbarRounding=4;
    s.PopupRounding=8;
    s.Colors[ImGuiCol_PopupBg]=rgba(paper); s.Colors[ImGuiCol_Border]=rgba(tint);
    s.Colors[ImGuiCol_FrameBg]=rgba(shell); s.Colors[ImGuiCol_FrameBgHovered]=rgba(pale);
    s.Colors[ImGuiCol_Button]=rgba(paper); s.Colors[ImGuiCol_ButtonHovered]=rgba(pale);
    s.Colors[ImGuiCol_Header]=rgba(pale); s.Colors[ImGuiCol_HeaderHovered]=rgba(tint);
    s.Colors[ImGuiCol_HeaderActive]=rgba(tint);
    s.Colors[ImGuiCol_WindowBg]=rgba(shell); s.Colors[ImGuiCol_ChildBg]=rgba(paper);
    s.Colors[ImGuiCol_Text]=rgba(ink); s.Colors[ImGuiCol_TextLink]=rgba(wine);
    s.Colors[ImGuiCol_TableBorderLight]=rgba(line); s.Colors[ImGuiCol_TextDisabled]=rgba(muted);
    s.Colors[ImGuiCol_Separator]=rgba(line); s.Colors[ImGuiCol_NavCursor]=rgba(wine);
    s.Colors[ImGuiCol_ScrollbarBg]=rgba(paper); s.Colors[ImGuiCol_ScrollbarGrab]=rgba(line);
    s.Colors[ImGuiCol_ScrollbarGrabHovered]=rgba(muted); s.Colors[ImGuiCol_ScrollbarGrabActive]=rgba(wine);
}

std::array<int,2> sceneSize(float width,float height,bool demo) {
    if(demo) return {std::max(1,int(width)),std::max(1,int(height-header))};
    return {std::max(1,int(width-panelWidth(width)-2*inset)),std::max(1,int(height-header-inset-toolbar))};
}

void drawUi(Ui& ui,unsigned sceneTexture,const std::vector<unsigned>& thumbs) {
    ImVec2 display=ImGui::GetIO().DisplaySize;
    if(display.x<=0 || display.y<=0) return;
    ImGui::SetNextWindowPos({0,0}); ImGui::SetNextWindowSize(display);
    ImGui::Begin("myclos.et",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
                  ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoSavedSettings|
                  ImGuiWindowFlags_NoBringToFrontOnFocus);
    if(ui.home) { home(ui,sceneTexture); ImGui::End(); return; }
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled({0,0},{display.x,header},shell);
    if(!ui.demo) stripes(dl,{0,0},{display.x,header});
    dl->AddLine({0,header-1},{display.x,header-1},line);
    constexpr float titleSize=56,hangerScale=2;
    const ImVec2 titlePos(inset+16+20*hangerScale,header*.5f-titleSize*.58f);
    // The hanger and title quietly lead back to the landing page; hovering only softens their color.
    ImGui::SetCursorScreenPos({inset,titlePos.y});
    const bool goHome=ImGui::InvisibleButton("Home",{titlePos.x-inset+measure(serif,titleSize,"myclos.et"),titleSize});
    const bool homeHovered=ImGui::IsItemHovered();
    if(homeHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImU32 titleColor=homeHovered?IM_COL32(128,78,106,255):wine;
    icon(dl,{inset+4,header*.5f-10*hangerScale},Icon::Hanger,titleColor,hangerScale);
    label(dl,titlePos,serif,titleSize,titleColor,"myclos.et");
    const float navY=(header-pillHeight)*.5f;
    float x=display.x-18-pillWidth("RESET");
    const bool reset=navPill("RESET",x,navY,false);
    x-=8+pillWidth("CLOSET");
    const bool openCloset=navPill("CLOSET",x,navY,ui.store);
    x-=8+pillWidth("TRY ON");
    const bool openTryOn=navPill("TRY ON",x,navY,!ui.store && !ui.demo);
    x-=8+pillWidth("DEMO");
    const bool toggleDemo=navPill("DEMO",x,navY,ui.demo);
    const float width=display.x-panelWidth(display.x),height=display.y-header;
    if(ui.store) store(ui,thumbs,width,height);
    else {
        auto scene=sceneSize(display.x,display.y,ui.demo);
        tryOn(ui,sceneTexture,scene[0],scene[1]);
    }
    if(!ui.demo) {
        inspector(ui,width,display.x-width,height);
        dl->AddLine({width,header},{width,display.y},line);
    }
    ImGui::End();

    // Apply navigation after drawing so the layout matches this frame's texture.
    if(goHome) { ui.home=true; ui.demo=false; }
    if(reset) { ui=Ui{}; ui.home=false; ui.reset=true; }
    if(openCloset) { ui.store=true; ui.demo=false; }
    if(openTryOn) { ui.store=false; ui.demo=false; }
    if(toggleDemo) { ui.demo=!ui.demo; ui.store=false; }
}
} // namespace closet
