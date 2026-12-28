#pragma once
#include "运行状态.hpp"
#include "NPC身份.hpp"
#include <charconv>
#include <fstream>
#include <future>
#include <chrono>
#include <string_view>

namespace sks::npc {
namespace fs=std::filesystem;
using View=std::string_view;
inline constexpr View prefix="plugins\\worldmakeover\\cache\\";
inline constexpr View partNames[]={"helm","body","arm","wst","leg"};
inline bool validSet(View s){
    return s.size()==10&&s.starts_with("pl")&&s[5]=='_'&&
        s.substr(2,3).find_first_not_of("0123456789")==View::npos&&s.substr(6).find_first_not_of("0123456789")==View::npos;
}
inline std::string pathOf(char sex,View suit,unsigned i){
    std::string part(partNames[i]);
    return std::string("pl\\")+sex+"_equip\\"+std::string(suit)+"\\"+part+"\\mod\\"+sex+"_"+part+std::string(suit.substr(2));
}
inline int piece(View path){
    if((!path.starts_with("pl\\f_equip\\")&&!path.starts_with("pl\\m_equip\\"))||path.size()<22||
        !validSet(path.substr(11,10))||path[21]!='\\')return -1;
    View tail=path.substr(22);
    for(unsigned i=0;i<5;++i){
        auto p=partNames[i];auto len=p.size();
        if(tail.size()==len*2+15&&tail.starts_with(p)&&tail.substr(len,5)=="\\mod\\"&&
           tail[len+5]==path[3]&&tail[len+6]=='_'&&tail.substr(len+7,len)==p&&
           tail.substr(len*2+7)==path.substr(13,8))return int(i);
    }
    return -1;
}
inline bool privatePath(View path){
    return path.size()==prefix.size()+16&&path.starts_with(prefix)&&
           path.substr(prefix.size()).find_first_not_of("0123456789abcdef")==View::npos;
}
// World Makeover 0.5.0, NpcVariants.cpp. Not the standard FNV offset.
inline uint64_t hash(const void* p,size_t n,uint64_t h=1469598103934665603ull){
    auto b=static_cast<const unsigned char*>(p);
    for(size_t i=0;i<n;i++)h=(h^b[i])*1099511628211ull;
    return h;
}
inline uint64_t hashName(uint64_t content,int64_t material,View name){
    return hash(name.data(),name.size(),hash(&material,sizeof material,content));
}
// Older World Makeover names include the MRL3 timestamp. Newer names use
// the source material bytes, or no material field for a packed resource.
inline bool matchesName(uint64_t expected,uint64_t digest,View name,const fs::path& material,const FileStamp& stamp){
    if(hashName(digest,stamp.modified.time_since_epoch().count(),name)==expected)return true;
    if(!stamp.size){
        if(fs::exists(material))return false; // Empty loose files are not packed resources.
    }else{
        if(stamp.size>64ull*1024*1024)return false;
        std::ifstream in(material,std::ios::binary);
        std::array<char,16384> block;
        for(auto left=stamp.size;left;){
            auto n=std::min<uintmax_t>(left,block.size());
            if(!in.read(block.data(),static_cast<std::streamsize>(n)))return false;
            digest=hash(block.data(),n,digest);
            left-=n;
        }
    }
    return hash(name.data(),name.size(),digest)==expected;
}
inline bool maskedCopy(std::span<const uint8_t> raw,std::span<const uint8_t> copy){
    if(raw.size()!=copy.size()||raw.size()<112||at<uint32_t>(raw,0)!=0x444f4d||at<uint16_t>(raw,4)!=237)return false;
    auto table=at<uint64_t>(raw,72);auto n=at<uint16_t>(raw,8);auto vb=at<uint64_t>(raw,80);
    if(!n||table<112||table>vb||vb>raw.size()||n*80ull>vb-table)return false;
    size_t from=0;bool masked=false;
    for(unsigned i=0;i<n;i++){
        auto pos=size_t(table+80ull*i+32);
        if(std::memcmp(raw.data()+from,copy.data()+from,pos-from))return false;
        auto v=at<uint32_t>(copy,pos);
        if(v!=at<uint32_t>(raw,pos)){
            if(v)return false;
            masked=true;
        }
        from=pos+4;
    }
    return masked&&!std::memcmp(raw.data()+from,copy.data()+from,raw.size()-from);
}
struct PrivateFile {
    std::string alias,path;
    FileStamp cache{},source{},material{};
    uint64_t digest{};
    bool current(const fs::path& native)const{
        return privatePath(alias)&&piece(path)>=0&&cache==stampOf(native/(alias+".mod3"))&&
               source==stampOf(native/(path+".mod3"))&&material==stampOf(native/(path+".mrl3"));
    }
};
// File work only. This job owns no game address, render handle, actor or rule.
// A cache path is an untrusted candidate until both the complete digest and
// the allowed per-row difference have been verified against one source.
inline PrivateFile resolveFile(const fs::path& native,const std::string& alias){
    PrivateFile result;
    if(!privatePath(alias))return result;
    uint64_t expected{};
    auto hex=alias.data()+prefix.size();
    if(std::from_chars(hex,hex+16,expected,16).ec!=std::errc{})return result;
    auto filename=native/(alias+".mod3");auto entry=stampOf(filename);
    if(!entry.size)return result;
    auto copy=readModelFile(filename);
    if(copy.size()!=entry.size)return result;
    auto digest=hash(copy.data(),copy.size());
    for(char sex:{'f','m'}){
        auto folder=native/"pl"/(std::string(1,sex)+"_equip");
        std::error_code ec;
        if(!fs::is_directory(folder,ec))continue;
        for(const auto& item:fs::directory_iterator(folder,fs::directory_options::skip_permission_denied)){
            auto dir=item.path().filename().wstring();
            if(dir.size()!=10||std::any_of(dir.begin(),dir.end(),[](wchar_t c){return c>127;}))continue;
            std::string set;for(wchar_t c:dir)set.push_back(static_cast<char>(c));
            if(!validSet(set)||!item.is_directory())continue;
            for(unsigned slot=0;slot<5;++slot){
                auto name=pathOf(sex,set,slot);
                auto src=native/(name+".mod3");
                auto st=stampOf(src);if(st.size!=entry.size)continue;
                auto material=native/(name+".mrl3");
                auto m=stampOf(material);
                if(!matchesName(expected,digest,name,material,m))continue;
                if(!result.path.empty()||!maskedCopy(readModelFile(src),copy))return {};
                result={alias,name,entry,st,m,digest};
            }
        }
    }
    return result.current(native)?result:PrivateFile{};
}
struct Aliases {
    struct Entry {PrivateFile file;uint64_t validate{},used{},retry{};bool review{};};
    std::map<std::string,Entry,std::less<>> verified;
    std::future<PrivateFile> job;
    std::string loading;
    uint64_t requested{},version{};
    void reset(){++version;verified.clear();}
    // Opening the panel requests an exact-content check. Keep using only the immutable
    // bytes already verified and attached, never a new file from the same
    // path. A stale async result cannot publish across refresh or scene exit.
    void review(){
        ++version;
        for(auto& [_,x]:verified){x.validate=0;x.retry=0;x.review=true;}
    }
    void poll(uint64_t now){
        if(job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            PrivateFile result;
            try{result=job.get();}catch(...){}
            if(requested==version){
                auto& x=verified[loading];x.file=std::move(result);
                x.retry=now+2000;x.validate=0;x.used=now;x.review=false;
            }
            loading.clear();
        }
        std::erase_if(verified,[&](auto& entry){return now>entry.second.used+3000;});
    }
    // Missing/ambiguous identities never generate a guessed body slot.
    const PrivateFile* find(const fs::path& native,View name,uint64_t now){
        if(!privatePath(name))return nullptr;
        const PrivateFile* proven=nullptr;
        auto it=verified.find(name);
        if(it!=verified.end()){
            auto& x=it->second;x.used=now;
            if(!x.file.path.empty()){
                if(now<x.validate)proven=&x.file;
                else{
                    x.validate=now+500;
                    try{if(x.file.current(native))proven=&x.file;}catch(...){}
                    if(!proven){x.file={};x.retry=now;x.review=false;}
                }
                if(proven&&!x.review)return proven;
            }
            if(now<x.retry)return proven;
        }
        if(!job.valid()&&(it!=verified.end()||verified.size()<capacity*5)){
            loading=name;requested=version;
            try{job=std::async(std::launch::async,resolveFile,native,loading);}
            catch(...){
                // Failure to start does not replace a proven entry with an
                // empty mapping. Back off and retry the review.
                auto& x=verified[loading];x.used=now;x.retry=now+2000;loading.clear();
            }
        }
        return proven;
    }
};
}
