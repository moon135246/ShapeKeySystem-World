#pragma once
#include "../sdk/WorldShapeKeys.h"
#include "装备名称.hpp"
#include "键名库.hpp"
#include <tuple>

namespace sks::picker {
using W=std::wstring;
using S=std::string;
struct Name {std::string_view id;std::wstring_view title;};
inline constexpr Name names[]={
#include "NPC中文名.inc"
};
inline W npcName(uint32_t number){
    if(number>0&&number<=999){
        auto id="npc"+std::to_string(1000+number).substr(1);
        auto it=std::lower_bound(std::begin(names),std::end(names),id,
            [](auto& item,const S& key){return item.id<key;});
        if(it!=std::end(names)&&it->id==id)return lang::tr(it->title.data());
    }
    return number?L"未命名角色 "_ui+std::to_wstring(number):L"未命名角色"_ui;
}
inline W identity(const WSK_Actor& a){
    switch(a.kind){
    case WSK_LOCAL:return L"我的猎人"_ui;
    case WSK_PREVIEW:return L"选档猎人"_ui;
    case WSK_PEER:return a.slot<16?L"队友 "_ui+std::to_wstring(a.slot+1):L"队友"_ui;
    case WSK_CINEMATIC:return L"过场 · "_ui+npcName(a.npc);
    case WSK_NPC:return npcName(a.npc);
    default:return L"未知角色"_ui;
    }
}
struct Choice {
    WSK_Actor actor{};
    std::vector<S> models;
    uint32_t separators{},times{},duplicates{};
    W name,outfit,details,count;
    W hint()const{
        W result=name;
        if(actor.npc)result+=L"  ·  NPC "+std::to_wstring(actor.npc);
        result+=L"  ·  实例 "_ui+std::to_wstring(actor.target.id);
        if(!details.empty())result+=L"\n带键装备  "_ui+details;
        result+=L"\n共 "_ui+std::to_wstring(actor.keyCount)+L" 项  ·  "_ui+count;
        if(separators)result+=L"  ·  "+std::to_wstring(separators)+L" 个分隔行"_ui;
        if(times&&times+separators<actor.keyCount)result+=L"  ·  "+std::to_wstring(times)+L" 条时间轴"_ui;
        return result;
    }
    void describe(){
        name=identity(actor);
        auto keys=actor.keyCount>=separators+times?actor.keyCount-separators-times:0;
        if(duplicates<=keys)keys-=duplicates;
        count=keys||!times?std::to_wstring(keys)+L" 个键"_ui:std::to_wstring(times)+L" 条时间轴"_ui;
        // Only mounted parts with keys are known. Never infer an entire outfit
        // from the selected hunter, an NPC's base body, or a replacement rule.
        std::map<S,W> sets;
        bool unknown=false;
        for(const auto& path:models){
            auto set=armorLabel(path);
            if(set.id.empty()){unknown=true;continue;}
            sets.emplace(set.id,lang::tr(labels::wide(set.name).c_str()));
        }
        if(sets.empty())outfit=L"未知装备"_ui;
        else if(sets.size()>1||unknown)outfit=L"混搭"_ui;
        else{
            outfit=sets.begin()->second;
            if(outfit==L"未收录套装"_ui)outfit=labels::wide(sets.begin()->first);
            if(outfit.starts_with(L"【")&&outfit.ends_with(L"】服装"))
                outfit=outfit.substr(1,outfit.size()-4);
        }
        details.clear();
        for(auto& [id,label]:sets){
            if(!details.empty())details+=lang::english()?L", ":L"、";
            details+=label+L" ("+labels::wide(id)+L")";
        }
        if(unknown)details+=details.empty()?L"未知装备"_ui:L"、未知装备"_ui;
    }
};
inline void arrange(std::vector<Choice>& list){
    auto rank=[](uint32_t kind){
        switch(kind){
        case WSK_LOCAL:return 0;
        case WSK_PREVIEW:return 1;
        case WSK_PEER:return 2;
        case WSK_NPC:return 3;
        case WSK_CINEMATIC:return 4;
        default:return 5;
        }
    };
    std::sort(list.begin(),list.end(),[&](const Choice& a,const Choice& b){
        auto order=[&](const WSK_Actor& x){return std::tuple{rank(x.kind),x.slot,x.npc,x.target.id};};
        return order(a.actor)<order(b.actor);
    });
    std::map<W,unsigned> occurrences;
    std::map<std::pair<W,uint32_t>,unsigned> same;
    for(auto& c:list){
        c.describe();++occurrences[c.name];++same[{c.name,c.actor.npc}];
    }
    for(auto& c:list)if(occurrences[c.name]>1){
        // Only expose a numeric discriminator where a name would be ambiguous.
        auto& a=c.actor;
        if(same.at({c.name,a.npc})>1)c.name+=L" #"+std::to_wstring(a.target.id);
        else c.name+=(lang::english()?L" (":L"（")+std::to_wstring(a.npc)+(lang::english()?L")":L"）");
    }
}
}
