#pragma once
#include "ui.hpp"
#include "imgui.h"
#include <cctype>
#include <string>

namespace closet::ui_detail {
constexpr float header=92, inset=18;
constexpr ImU32 ink=IM_COL32(42,32,40,255), muted=IM_COL32(101,87,95,255);
constexpr ImU32 wine=IM_COL32(83,43,64,255);
constexpr ImU32 pale=IM_COL32(244,235,239,255), tint=IM_COL32(232,215,224,255);
constexpr ImU32 line=IM_COL32(218,208,209,255);
constexpr ImU32 paper=IM_COL32(255,253,250,255), white=IM_COL32_WHITE;
constexpr ImU32 stripe=IM_COL32(83,43,64,18), shadow=IM_COL32(53,30,44,30);
extern ImFont *sans, *bold, *serif, *titleSerif, *italic, *mono, *buttonFont;
constexpr float corner=5, buttonText=13;
inline constexpr const char* sizes[]={"S","M","L"};

enum class Icon { Hanger, Grid, Reset, Orbit, Arrow, Minus, Plus, Sliders };
void icon(ImDrawList* dl,ImVec2 p,Icon glyph,ImU32 color,float scale=1);
void label(ImDrawList* dl,ImVec2 p,ImFont* f,float size,ImU32 color,const char* text);
float measure(ImFont* f,float size,const char* text);
void colorDot(ImDrawList* dl,ImVec2 p,float r,int item);
void focusOutline(ImDrawList* dl,ImVec2 a,ImVec2 b,float rounding);
bool choice(const char* text,bool selected,float width,float height=31);
inline std::string upper(std::string text) {
    for(char& c:text) c=char(std::toupper(static_cast<unsigned char>(c)));
    return text;
}
// Letter-spaced text for small captions. With a null draw list it only measures.
float tracked(ImDrawList* dl,ImVec2 p,ImFont* f,float size,ImU32 color,const char* text,float spacing=1.5f);
void stripes(ImDrawList* dl,ImVec2 a,ImVec2 b);

void inspector(Ui& ui,float x,float width,float height);
void tryOn(Ui& ui,unsigned texture,float width,float height);
// The Fit panel's menu-line slider and switch, shared with the demo overlay.
void slider(const char* name,float& value,float low,float high,const char* format,bool integral=true,
            float displayScale=1,int number=0);
void toggle(const char* name,bool& state);
void store(Ui& ui,const std::vector<unsigned>& thumbs,float width,float height);
void home(Ui& ui,unsigned texture);
std::array<int,2> heroSize(float width,float height);
}
