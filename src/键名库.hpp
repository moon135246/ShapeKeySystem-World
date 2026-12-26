#pragma once
#include "角色方案.hpp"
#include "界面语言.hpp"
#include <atomic>
#include <memory>

namespace sks::labels {
using W=std::wstring;
using S=std::string;
inline W wide(std::string_view s){
    if(s.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    W out(n,0);if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),out.data(),n);
    return out;
}
inline S utf(std::wstring_view s){
    if(s.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    S out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);
    return out;
}
// Extra width equivalences from SKS Util.fold_width are for display only.
inline W fold(std::string_view name){
    auto a=catalog::fold(name);
    for(auto& c:a)if(c==0x301c)c=L'~';
    return a;
}
inline W header(std::string_view s){
    if(!s.starts_with("=")&&!(s.size()>=8&&((s.starts_with("----")&&s.ends_with("----"))||
       (s.starts_with("****")&&s.ends_with("****"))||(s.starts_with("────")&&s.ends_with("────")))))return {};
    auto trim=s.starts_with("=")?"= \t\r\n":"*- \t\r\n";
    auto lo=s.find_first_not_of(trim),hi=s.find_last_not_of(trim);
    if(lo==s.npos)return L"──";
    auto text=wide(s.substr(lo,hi+1-lo));
    if(text.starts_with(L"────"))std::erase(text,L'─');
    return text.empty()?L"──":text;
}
inline S canonicalAR(const catalog::Candidates& keys){
    static const int index=catalog::templateIndex("arkit");
    if(index>=0)for(auto& k:keys){
        const auto& ix=catalog::indices()[index];auto item=ix.find(k);
        if(item!=ix.end())return catalog::rules[item->second.slot].name;
    }
    return {};
}
inline W sectionName(const W& raw){
    static const std::map<W,W> names={
        {L"eye",L"眼部"},{L"eyes",L"眼部"},{L"eyelid",L"眼睑"},{L"eyelash",L"睫毛"},
        {L"eyeparts",L"眼部细节"},{L"eyeoption",L"眼部调整"},{L"eyeopton",L"眼部调整"},
        {L"mouth",L"口部"},{L"mouthoption",L"口部调整"},{L"mouthparts",L"口腔细节"},
        {L"brow",L"眉部"},{L"eyebrow",L"眉部"},{L"eyeblow",L"眉部"},
        {L"faceoption",L"脸型调整"},{L"other",L"其他"},{L"hair",L"头发"},
        {L"body",L"身体"},{L"cloth",L"服装"},{L"accessory",L"饰品"}};
    auto i=names.find(fold(utf(raw)));return i==names.end()?W{}:i->second;
}
inline W searchText(W value){
    CharLowerBuffW(value.data(),DWORD(value.size()));
    std::erase_if(value,[](wchar_t c){return c==L'：'||c==L':'||c==L'_'||c==L'-'||iswspace(c);});
    return value;
}
struct Translation{W text,category;};
struct Title {
    W raw,zh,category,section,divider,alias,note;
    bool duplicate=false;
    W display(int mode,const W& custom={})const{
        // In English prefer user aliases, then the model key. Raw and
        // bilingual modes remain explicit choices.
        if(mode==0&&lang::english()){
            if(!divider.empty())return divider;
            return custom.empty()?(alias.empty()?raw:alias):custom;
        }
        auto& text=custom.empty()?(alias.empty()?zh:alias):custom;
        if(!divider.empty()){
            if(mode==1||zh.empty())return divider;
            return mode==2?zh+L"  ·  "+divider:zh;
        }
        if(mode==1||text.empty()||text==raw)return raw;
        return mode==2||(duplicate&&alias.empty()&&custom.empty())?text+L"  ·  "+raw:text;
    }
    W search(const W& custom={})const{
        return raw+L" "+zh+L" "+category+L" "+section+L" "+divider+L" "+custom+L" "+alias+L" "+note;
    }
    W hint(const W& custom={})const{
        W result=raw;
        if(!alias.empty()&&alias!=raw)result+=L"\n"+alias;
        if(!custom.empty()&&custom!=raw)result+=L"\n"+custom;
        if(!zh.empty()&&zh!=custom&&zh!=raw)result+=L"\n"+zh;
        if(!category.empty()){result+=L"  ·  ";result+=lang::tr(category.c_str());}
        if(!section.empty())result+=L"  /  "+section;
        if(!note.empty())result+=L"\n"+note;
        return result;
    }
};
// Two different source controls can share a translation. Name both explicitly.
inline void distinguish(std::vector<Title>& rows){
    std::map<W,size_t> first;
    for(size_t i=0;i<rows.size();++i){
        auto& t=rows[i];if(t.zh.empty()||!t.alias.empty())continue;
        auto [it,newName]=first.emplace(t.zh,i);auto& prev=rows[it->second];
        if(!newName&&(prev.raw!=t.raw||prev.duplicate))prev.duplicate=t.duplicate=true;
    }
}
struct Bank{
    std::map<W,Translation> builtin,extra;
    std::map<W,W> sections;
    Title describe(std::string_view name)const{
        Title out;out.raw=wide(name);out.divider=header(name);
        if(!out.divider.empty()){out.zh=sectionName(out.divider);return out;}
        auto keys=catalog::lookupNames(name);
        for(auto& k:keys)for(auto& c:k)if(c==0x301c)c=L'~';
        for(auto& k:keys)if(auto s=sections.find(k);s!=sections.end()){out.section=s->second;break;}
        for(auto table:{&extra,&builtin})for(auto& k:keys){
            auto p=table->find(k);if(p==table->end())continue;
            if(out.zh.empty())out.zh=p->second.text;
            if(out.category.empty())out.category=p->second.category;
        }
        if(out.zh.empty()||out.category.empty()){
            auto ar=canonicalAR(keys);
            if(ar=="CheekPuffLeft"||ar=="CheekPuffRight")ar="cheekPuff";
            if(!ar.empty())for(auto table:{&extra,&builtin}){
                auto it=table->find(fold(ar));if(it==table->end())continue;
                if(out.zh.empty())out.zh=it->second.text;
                if(out.category.empty())out.category=it->second.category;
            }
        }
        return out;
    }
};
inline std::atomic<std::shared_ptr<const Bank>> shared{std::make_shared<Bank>()};
inline std::atomic<bool> reload{},failed{};
inline constexpr const wchar_t* modes[]={L"中文",L"原名",L"双语"};
inline W formatMode(int mode){return W(mode==0&&lang::english()?L"Auto":lang::tr(modes[mode]))+L"  ⇄";}
}
