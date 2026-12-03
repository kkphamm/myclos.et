#include "ui_internal.hpp"
#include "simulation/uniqlo_import.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>

namespace closet::ui_detail {
namespace {
void linkImport(Ui& ui) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
    if(!ImGui::BeginPopupModal("Import a UNIQLO link",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
    auto& form=ui.linkImport;
    const float width=std::min(440.f,ImGui::GetIO().DisplaySize.x-56.f);
    const bool pending=form.job.valid();
    ImGui::BeginDisabled(pending);
    ImGui::SetNextItemWidth(width);
    if(ImGui::InputTextWithHint("##link","https://www.uniqlo.com/us/en/products/...",form.url,sizeof(form.url)))
        form.error.clear();
    ImGui::EndDisabled();
    auto link=parseUniqloLink(form.url);
    auto index=link?link->catalogIndex():std::nullopt;
    auto tryOn=[&](int item) {
        ui.wear(item);
        ui.garmentSizes[ui.slot]=link->size;
        ui.mensCollection=items[item].mens;
        ui.store=false;
        form={};
        ImGui::CloseCurrentPopup();
    };
    if(pending) {
        ImGui::TextUnformatted("Reading UNIQLO's finished size chart…");
        if(form.job.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            auto result=form.job.get();
            if(auto* listing=std::get_if<UniqloTeeListing>(&result)) {
                link->colorCode=listing->colorCode;
                tryOn(importUniqloTee(*link,std::move(listing->name),listing->mens,listing->oversized,
                                     listing->color,listing->chart,std::move(listing->colorName)));
            } else form.error=std::get<std::string>(std::move(result));
        }
        ImGui::EndPopup();
        return;
    }

    std::optional<std::array<GarmentSize,3>> chart;
    if(index) {
        ImGui::Text("%s  /  %s",items[*index].name,sizes[link->size]);
    } else if(link && form.manual) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
        ImGui::TextUnformatted("Import a crew-neck, short-sleeve tee. In UNIQLO's Size Guide, select Product Size and CM.");
        ImGui::TextUnformatted("Enter one line per size (S, M, L): size, back length, shoulder width, flat chest, sleeve from center back.");
        ImGui::PopTextWrapPos();
        ImGui::TextLinkOpenURL("Open UNIQLO product",link->url.c_str());
        ImGui::SetNextItemWidth(width);
        ImGui::InputTextWithHint("##name","Product name",form.name,sizeof(form.name));
        ImGui::InputTextMultiline("##measurements",form.chart,sizeof(form.chart),{width,100});
        if(!form.chart[0]) ImGui::TextDisabled("Example row   S  68  45  52  44");
        chart=parseUniqloTeeChart(form.chart);
        if(form.chart[0] && !chart) ImGui::TextDisabled("Enter three valid measurement rows in centimeters.");
        ImGui::Checkbox("Men's collection",&form.mens);
        ImGui::SameLine();
        ImGui::Checkbox("Oversized cut",&form.oversized);
        ImGui::ColorEdit3("Cloth color",form.color.data(),ImGuiColorEditFlags_NoInputs);
        ImGui::TextDisabled("Imported tees are available for this session.");
    } else if(link) {
        ImGui::TextDisabled("Automatic import supports short-sleeve crew-neck tees.");
        if(!form.error.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
            ImGui::TextUnformatted(form.error.c_str());
            ImGui::PopTextWrapPos();
        }
    } else {
        ImGui::TextDisabled("Paste a product link from the UNIQLO US store.");
    }
    if(link && link->unmodeledSize) ImGui::TextDisabled("The linked size is outside S–L. Try-on will start in M.");
    const bool hasName=std::string_view(form.name).find_first_not_of(" \t\r\n")!=std::string_view::npos;
    ImGui::BeginDisabled(!link || (!index && form.manual && !(chart && hasName)));
    const bool apply=ImGui::Button(index?"Try on":form.manual?"Import and try on":"Fetch and try on");
    ImGui::EndDisabled();
    if(link && !index) {
        ImGui::SameLine();
        if(ImGui::Button(form.manual?"Automatic import":"Enter measurements")) form.manual=!form.manual;
    }
    ImGui::SameLine();
    if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if(apply) {
        if(index) tryOn(*index);
        else if(chart) tryOn(importUniqloTee(*link,form.name,form.mens,form.oversized,
                                          {form.color[0],form.color[1],form.color[2]},*chart));
        else {
            form.error.clear();
            form.job=std::async(std::launch::async,fetchUniqloListing,*link);
        }
    }
    ImGui::EndPopup();
}
}

void store(Ui& ui,const std::vector<unsigned>& thumbs,float width,float height) {
    auto* dl=ImGui::GetWindowDrawList();
    const float margin=std::clamp(width*.031f,20.f,40.f),gutter=16,caption=55;
    const int columns=ui.mensCollection && width>=780 ? 3 : 2;
    const float maxImageH=(height-91-margin-gutter)*.5f-caption;
    const float cardW=std::min((width-2*margin-(columns-1)*gutter)/columns,maxImageH*880.f/500.f);
    const float imageH=std::min(cardW*.72f,maxImageH);
    const float left=(width-columns*cardW-(columns-1)*gutter)*.5f,right=width-left;
    label(dl,{left,header+13},serif,38,ink,"The closet");
    ImGui::SetCursorScreenPos({right-148,header+25});
    ImGui::PushID("collection");
    if(choice("Women",!ui.mensCollection,77)) ui.mensCollection=false;
    ImGui::SameLine(0,4);
    if(choice("Men",ui.mensCollection,67)) ui.mensCollection=true;
    ImGui::PopID();
    int count=0,ready=0;
    for(size_t i=0;i<items.size();++i) if(items[i].mens==ui.mensCollection) {
        ++count; if(thumbs[i]) ++ready;
    }
    char status[80];
    if(ready<count) std::snprintf(status,sizeof(status),"Draping previews  ·  %d of %d ready",ready,count);
    else std::snprintf(status,sizeof(status),"%s  ·  %d styles  ·  Tops %s / Bottoms %s",ui.mensCollection?"Menswear":"Womenswear",count,
                       sizes[ui.garmentSizes[0]],sizes[ui.garmentSizes[1]]);
    label(dl,{left+1,header+60},sans,14,muted,status);
    ImGui::SetCursorScreenPos({right-108,header+54});
    if(ImGui::Button("Import link",{108,0})) ImGui::OpenPopup("Import a UNIQLO link");
    ImGui::SetCursorScreenPos({0,header+91});
    ImGui::BeginChild(ui.mensCollection?"Menswear gallery":"Womenswear gallery",{width,height-91});
    dl=ImGui::GetWindowDrawList();
    const float top=ImGui::GetCursorScreenPos().y;
    int slot=0;
    for(size_t i=0;i<items.size();++i) {
        if(items[i].mens!=ui.mensCollection) continue;
        const float x=left+(slot%columns)*(cardW+gutter),y=top+(slot/columns)*(imageH+caption+gutter);
        ++slot;
        const ImVec2 p(x,y), imageEnd(x+cardW,y+imageH),end(x+cardW,imageEnd.y+caption);
        const bool available=thumbs[i]!=0;
        if(available) {
            // Crop the wider virtual contact sheet to the card without changing the garment's proportions.
            float visibleX=std::min(1.f,(cardW/imageH)/(880.f/500.f));
            dl->AddImageRounded(thumbs[i],p,imageEnd,{(1-visibleX)*.5f,1},{(1+visibleX)*.5f,0},white,7);
        } else {
            dl->AddRectFilled(p,imageEnd,pale,7);
            label(dl,{x+(cardW-measure(sans,15,"Draping garment..."))*.5f,y+imageH*.5f-8},sans,15,muted,"Draping garment...");
        }
        ImGui::PushID(int(i));
        ImGui::SetCursorScreenPos(p);
        if(ImGui::InvisibleButton(items[i].name,{cardW,imageH+caption},ImGuiButtonFlags_EnableNav)) {
            ui.wear(int(i)); ui.store=false;
        }
        bool hovered=ImGui::IsItemHovered();
        if(hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if(hovered) dl->AddRect(p,imageEnd,wine,7,0,2);
        focusOutline(dl,p,end,6);
        ImGui::PopID();
        if(ui.worn[items[i].bottom()]==int(i)) {
            dl->AddRectFilled({x+10,y+10},{x+77,y+33},wine,4);
            label(dl,{x+17,y+13},bold,12,white,"Trying on");
        }
        const float nameSize=std::min(25.f,(cardW-40)/measure(serif,1,items[i].name));
        label(dl,{x,imageEnd.y+3},serif,nameSize,ink,items[i].name);
        colorDot(dl,{x+5,imageEnd.y+40},4.8f,int(i));
        label(dl,{x+16,imageEnd.y+31},sans,13,muted,items[i].colorName);
        icon(dl,{end.x-18,imageEnd.y+6},Icon::Arrow,hovered?wine:muted,.85f);
        dl->AddLine({x,end.y},{end.x,end.y},line);
    }
    ImGui::Dummy({1,1});
    ImGui::EndChild();
    linkImport(ui);
}
} // namespace closet::ui_detail
