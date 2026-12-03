#include "uniqlo_import.hpp"
#include <algorithm>
#include <deque>
#include <locale>
#include <mutex>
#include <sstream>
#include <utility>

namespace closet {
namespace {
struct ImportedTee {
    std::string name, productId, url, colorCode, colorName;
    Item item;

    ImportedTee(const UniqloLink& link,std::string title,bool mens,bool oversized,Vec3 color,
                const std::array<GarmentSize,3>& sizes,std::string dye)
        : name(std::move(title)),productId(link.productId),url(link.url),
          colorCode(link.colorCode),colorName(std::move(dye)),
          item{name.c_str(),colorName.c_str(),oversized?Cut::OversizedTee:Cut::Tee,false,color,
               productId.c_str(),url.c_str(),sizes,mens,true} {}
};

// Appends keep existing definitions valid while a drape runs on the preview thread.
std::deque<ImportedTee> imported;
std::mutex catalogMutex;

std::optional<int> findProduct(const UniqloLink& link) {
    for(std::size_t i=0;i<builtInItems.size();++i) {
        if(link.productId!=builtInItems[i].productId) continue;
        const auto catalogLink=parseUniqloLink(builtInItems[i].url);
        if(link.colorCode.empty() || (catalogLink && link.colorCode==catalogLink->colorCode)) return int(i);
    }
    for(std::size_t i=0;i<imported.size();++i)
        if(link.productId==imported[i].productId && (link.colorCode.empty() || link.colorCode==imported[i].colorCode))
            return int(builtInItems.size()+i);
    return std::nullopt;
}

bool digits(std::string_view value) {
    return std::all_of(value.begin(),value.end(),[](char c){return c>='0' && c<='9';});
}
}

std::size_t Catalog::size() const {
    std::lock_guard<std::mutex> lock(catalogMutex);
    return builtInItems.size()+imported.size();
}

const Item& Catalog::at(std::size_t index) const {
    if(index<builtInItems.size()) return builtInItems[index];
    std::lock_guard<std::mutex> lock(catalogMutex);
    return imported.at(index-builtInItems.size()).item;
}

std::optional<int> UniqloLink::catalogIndex() const {
    std::lock_guard<std::mutex> lock(catalogMutex);
    return findProduct(*this);
}

std::optional<UniqloLink> parseUniqloLink(std::string_view url) {
    const auto first=url.find_first_not_of(" \t\r\n");
    if(first==url.npos) return std::nullopt;
    url=url.substr(first,url.find_last_not_of(" \t\r\n")-first+1);
    constexpr std::string_view host="https://www.uniqlo.com", shortHost="https://uniqlo.com";
    constexpr std::string_view prefix="/us/en/products/E";
    if(url.substr(0,host.size())==host) url.remove_prefix(host.size());
    else if(url.substr(0,shortHost.size())==shortHost) url.remove_prefix(shortHost.size());
    else return std::nullopt;
    if(url.substr(0,prefix.size())!=prefix) return std::nullopt;
    const auto queryStart=url.find('?');
    auto path=url.substr(0,url.find_first_of("?#")).substr(prefix.size());
    if(!path.empty() && path.back()=='/') path.remove_suffix(1);
    if((path.size()!=10 && path.size()!=13) || !digits(path.substr(0,6)) || path[6]!='-' ||
       !digits(path.substr(7,3)) || (path.size()==13 && (path[10]!='/' || !digits(path.substr(11)))))
        return std::nullopt;
    int size=1;
    std::string sizeCode,colorCode;
    if(queryStart!=url.npos && queryStart<url.find('#')) {
        auto query=url.substr(queryStart+1);
        query=query.substr(0,query.find('#'));
        while(!query.empty()) {
            const auto next=query.find('&');
            const auto field=query.substr(0,next);
            constexpr std::string_view sizeKey="sizeDisplayCode=",colorKey="colorDisplayCode=";
            if(field.substr(0,sizeKey.size())==sizeKey && field.size()==sizeKey.size()+3 && digits(field.substr(sizeKey.size())))
                sizeCode=field.substr(sizeKey.size());
            if(field.substr(0,colorKey.size())==colorKey && field.size()==colorKey.size()+2 && digits(field.substr(colorKey.size())))
                colorCode=field.substr(colorKey.size());
            const std::string legacyColor="dwvar_"+std::string(path.substr(0,6))+"_color=COL";
            if(field.substr(0,legacyColor.size())==legacyColor && field.size()==legacyColor.size()+2 && digits(field.substr(legacyColor.size())))
                colorCode=field.substr(legacyColor.size());
            if(next==query.npos) break;
            query.remove_prefix(next+1);
        }
    }
    if(sizeCode=="003") size=0;
    if(sizeCode=="005") size=2;
    std::string clean=std::string(host)+std::string(prefix)+std::string(path);
    if(path.size()==10) clean+="/00";
    if(!colorCode.empty()) clean+="?colorDisplayCode="+colorCode;
    if(!sizeCode.empty()) clean+=(colorCode.empty()?"?sizeDisplayCode=":"&sizeDisplayCode=")+sizeCode;
    const bool unmodeledSize=!sizeCode.empty() && sizeCode!="003" && sizeCode!="004" && sizeCode!="005";
    return UniqloLink{std::string(path.substr(0,6)),std::move(clean),std::move(colorCode),size,unmodeledSize};
}

std::optional<std::array<GarmentSize,3>> parseUniqloTeeChart(std::string_view chart) {
    std::array<GarmentSize,3> sizes{};
    std::array<bool,3> present{};
    std::istringstream lines{std::string(chart)};
    for(std::string line;std::getline(lines,line);) {
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream row{line};
        row.imbue(std::locale::classic());
        std::string label, extra;
        if(!(row>>label) || label=="Size" || label=="XXS" || label=="XS" ||
           label=="XL" || label=="XXL" || label=="3XL" || label=="4XL") continue;
        const int index=label=="S"?0:label=="M"?1:label=="L"?2:-1;
        float length,shoulder,chest,sleeve;
        if(index<0 || present[index] || !(row>>length>>shoulder>>chest>>sleeve) || row>>extra)
            return std::nullopt;
        if(!(length>=40 && length<=110 && shoulder>=28 && shoulder<=90 && chest>=30 && chest<=105 &&
             sleeve>shoulder*.5f && sleeve-shoulder*.5f<=42)) return std::nullopt;
        sizes[index]=teeCm(length,shoulder,chest,sleeve);
        present[index]=true;
    }
    if(!std::all_of(present.begin(),present.end(),[](bool found){return found;})) return std::nullopt;
    return sizes;
}

int importUniqloTee(const UniqloLink& link,std::string name,bool mens,bool oversized,Vec3 color,
                   const std::array<GarmentSize,3>& sizes,std::string colorName) {
    std::lock_guard<std::mutex> lock(catalogMutex);
    if(auto existing=findProduct(link)) return *existing;
    const int index=int(builtInItems.size()+imported.size());
    imported.emplace_back(link,std::move(name),mens,oversized,color,sizes,std::move(colorName));
    return index;
}
}
