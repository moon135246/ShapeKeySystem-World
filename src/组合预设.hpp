#pragma once
#include "../sdk/WorldShapeKeys.h"
#include "面板方案.hpp"
#include "键名库.hpp"
#include <atomic>
#include <sstream>
#include <unordered_map>
#include <tuple>
#include <limits>

namespace sks::combo {
using S=std::string;
namespace fs=std::filesystem;
using U=uint32_t;
using T=uint64_t;
inline bool utf8(const S& s,size_t cap=64){
    return s.size()<cap && s.find_first_of("\r\n\t\0",0,4)==S::npos &&
        (s.empty()||MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0)>0);
}
template<size_t N> inline void put(char(&out)[N],const S& s){
    if(s.size()>=N){out[0]=0;return;}
    memcpy(out,s.c_str(),s.size()+1);
}
inline S readString(const char* p){
    if(!p)return {};
    auto n=strnlen(p,64);return n<64?S(p,n):S(64,'?');
}
inline S canonical(S p){
    for(auto& c:p)if(c=='\\')c='/';else if(c>='A'&&c<='Z')c+=32;
    return p;
}
inline float ease(U c,float t){
    t=std::clamp(t,0.f,1.f);
    switch(c){
        case WSK_SMOOTH:return t*t*(3-2*t);
        case WSK_EASE_IN:return t*t;
        case WSK_EASE_OUT:return t*(2-t);
        case WSK_STEP:return t==1?1.f:0.f;
        default:return t;
    }
}
struct Transition {U in=0,out=0,curve=0;};
struct Channel {
    int part=-1;
    S path,signature,key,signal;
    float amount=0,bias=0,smooth=0;
    int native=-1,cameraSlot=-1;
    U period=0,curve=0;
    std::vector<std::pair<U,float>> frames;
    bool extended=false;
};
// @set uses a concrete member path as an anchor, keeping old exact and global WSK1 selectors intact.
inline bool linkedChannel(const Channel& c){return c.part==-1&&c.signature=="@set"&&c.path!="*";}
inline bool matchesChannel(const Channel& c,const WSK_Key& k){
    if(linkedChannel(c))return !(k.flags&(WSK_ABSOLUTE|WSK_SEPARATOR))&&
        linked::scope(c.path)==linked::scope(k.path)&&c.key==linked::name(k.name);
    return c.key==k.name&&(c.part<0||c.part==int(k.part))&&(c.path=="*"||c.path==k.path)&&
        (c.signature=="*"||(c.signature==k.signature&&!(k.flags&WSK_AMBIGUOUS)&&c.path!="*"&&c.part>=0));
}
struct Filter {S input;float lo{},hi{};int native=-1;};
struct Option {S name;std::vector<Channel> keys;std::vector<Filter> when;bool any=false;};
struct Group {S name,initial;float scale=1;Transition fade;std::vector<Option> options;};
struct Label {S category,alias,note;};
// Keep the authored text intact. Match the entire decimal suffix, never a prefix.
inline bool npcScope(std::string_view scope,const WSK_Actor& a){
    if((a.kind!=WSK_NPC&&a.kind!=WSK_CINEMATIC)||!a.npc||!scope.starts_with("npc"))return false;
    scope.remove_prefix(3);
    U value=0;
    for(char c:scope){
        if(c<'0'||c>'9')return false;
        U digit=U(c-'0');
        if(value>(UINT32_MAX-digit)/10)return false;
        value=value*10+digit;
    }
    return value==a.npc;
}
struct Preset {
    S name,bind,scope;
    int priority{};bool capture{};U interval{};
    std::vector<Group> groups;
    std::map<S,Label> labels;
    bool accepts(const WSK_Actor& a)const{
        return scope=="all"||(scope=="local"&&a.kind<=WSK_PREVIEW)||(scope=="peer"&&a.kind==WSK_PEER)||
            (scope=="npc"&&a.kind>=WSK_NPC)||(scope=="cinema"&&a.kind==WSK_CINEMATIC)||
            npcScope(scope,a);
    }
};
inline int nativeIndex(const S& s){for(int i=0;i<SignalCount;i++)if(s==signalSpecs[i].name)return i;return -1;}
inline bool validInput(const S& s){
    return s=="hp"||s=="hurt"||s=="heal"||s=="motion"||s=="frame"||s=="blink"||s=="breath"||
        s=="combat"||s=="face"||s=="preview"||s=="base"||nativeIndex(s)>=0||s.starts_with("in.");
}
template<class V> inline auto named(V& list,const S& key){
    return std::find_if(list.begin(),list.end(),[&](auto& x){return x.name==key;});
}
inline Preset parse(const S& bytes){
    check(bytes.size()<=1024*1024 && bytes.find('\0')==S::npos,"invalid file");
    std::istringstream text(bytes.starts_with("\xef\xbb\xbf")?bytes.substr(3):bytes);
    Preset p;Group* g=nullptr;Option* o=nullptr;
    S line;int no=0,nKeys=0,nFrames=0,nOptions=0,nConditions=0;
    while(std::getline(text,line)){
        ++no;std::istringstream f(line);f.imbue(std::locale::classic());S type;
        if(!(f>>type)||type.starts_with('#'))continue;
        try{
            auto word=[&](int cap=64){S a;check(bool(f>>std::quoted(a))&&utf8(a,cap)&&!a.empty(),"bad text");return a;};
            auto num=[&](float lo,float hi){float a;check(bool(f>>a)&&std::isfinite(a)&&lo<=a&&a<=hi,"bad number");return a;};
            auto integer=[&](int lo,int hi){int i;check(bool(f>>i)&&i>=lo&&i<=hi,"bad integer");return i;};
            const bool expanded=type=="key+"||type=="track+"||type=="map+"||type=="group+";
            if(expanded)type.pop_back();
            if(p.name.empty()){
                check(type=="WSK1","missing WSK1");p.name=word();p.scope=word();p.bind=canonical(word(256));p.priority=integer(0,100);
                check(p.scope=="all"||p.scope=="local"||p.scope=="peer"||p.scope=="npc"||p.scope=="cinema"||
                    (p.scope.starts_with("npc")&&p.scope.size()>3&&p.scope.find_first_not_of("0123456789",3)==S::npos),"bad scope");
            }else if(type=="interval"){p.interval=integer(0,250);
            }else if(type=="capture"){p.capture=true;
            }else if(type=="label"){
                S key=word();Label l{word(),word(),word(160)};
                check(p.labels.size()<2048&&p.labels.emplace(key,l).second,"duplicate label");
            }else if(type=="group"){
                S name=word();check(named(p.groups,name)==p.groups.end()&&p.groups.size()<64,"duplicate group");
                g=&p.groups.emplace_back();g->name=name;g->initial=word();if(g->initial=="-")g->initial.clear();
                g->scale=expanded?num(-10,10):num(0,1);
                g->fade={U(integer(0,60000)),U(integer(0,60000)),U(integer(0,4))};o=nullptr;
            }else if(type=="option"&&g){
                S name=word();check(name!="-"&&named(g->options,name)==g->options.end()&&++nOptions<=256,"duplicate option");
                o=&g->options.emplace_back();o->name=name;
            }else if(type=="when"&&o){
                Filter rule;rule.input=word();rule.native=nativeIndex(rule.input);
                check(validInput(rule.input)&&rule.input!="base"&&++nConditions<=512,"bad condition");
                rule.lo=num(-1e10f,1e10f);rule.hi=num(rule.lo,1e10f);o->when.push_back(rule);
            }else if(type=="any"&&o)o->any=true;
            else if((type=="key"||type=="track"||type=="map")&&o){
                check(++nKeys<=4096,"channel limit");
                auto& c=o->keys.emplace_back();c.extended=expanded;c.part=integer(-1,faceSlot);c.path=canonical(word(256));c.signature=word(192);c.key=word();
                if(c.signature=="@set")check(linkedChannel(c),"invalid linked selector");
                if(type=="key")c.amount=num(-1e8f,1e8f);
                if(type=="map"){
                    c.signal=word();c.native=nativeIndex(c.signal);
                    if(c.signal.starts_with("rig.")){
                        int rig=catalog::templateIndex(c.signal.substr(4));
                        check(rig>=0,"unknown rig");
                        const auto& index=catalog::indices()[rig];
                        for(auto& name:catalog::lookupNames(c.key)){
                            auto it=index.find(name);if(it!=index.end()){c.cameraSlot=it->second.slot;break;}
                        }
                        check(c.cameraSlot>=0,"unknown rig key");
                    }else check(validInput(c.signal),"unknown input");
                    c.amount=num(-10000,10000);c.bias=num(-1e8f,1e8f);c.smooth=num(0,60000);
                }else if(type=="track"){
                    c.period=integer(0,3600000);c.curve=integer(0,4);
                    for(;;){
                        f>>std::ws;if(f.eof())break;
                        U at=integer(0,3600000);
                        check(++nFrames<=32768&&(c.frames.empty()?at==0:at>c.frames.back().first),"unordered time");
                        c.frames.emplace_back(at,num(-1e8f,1e8f));
                    }
                    check(c.frames.size()>=2&&(!c.period||c.period>=c.frames.back().first),"invalid duration");
                }
            }else throw std::runtime_error("unexpected directive");
            S extra;check(!(f>>extra),"extra field");
        }catch(const std::exception& e){throw std::runtime_error(std::to_string(no)+" · "+e.what());}
    }
    check(!p.name.empty(),"missing header");
    for(auto& group:p.groups){
        check(!group.options.empty()&&(group.initial.empty()||named(group.options,group.initial)!=group.options.end()),"unknown initial option");
        for(auto& opt:group.options)check(!opt.keys.empty(),"empty option");
    }
    return p;
}
inline float track(const Channel& c,T age){
    U t=c.period?U(age%c.period):U(std::min<T>(age,3600000));
    auto h=std::upper_bound(c.frames.begin(),c.frames.end(),t,[](U time,const auto& pair){return time<pair.first;});
    if(h==c.frames.end())return c.frames.back().second;
    auto a=h-1;
    return std::lerp(a->second,h->second,ease(c.curve,float(t-a->first)/(h->first-a->first)));
}
struct Library {
    std::map<S,Preset> list;std::map<S,S> files;
    size_t bytes{};
    void add(const S& data){
        auto p=parse(data);check(bytes+data.size()<=4*1024*1024&&list.size()<64,"preset library full");
        files.emplace(p.name,data);check(list.try_emplace(p.name,std::move(p)).second,"duplicate preset");bytes+=data.size();
    }
};
inline S loadText(const fs::path& file){
    auto n=fs::file_size(file);check(n<=1024*1024,"1 MiB limit");
    S s(size_t(n),'\0');std::ifstream in(file,std::ios::binary);
    check(bool(in.read(s.data(),s.size()))&&in.peek()==EOF,"read failed");
    return s;
}
inline Library loadLibrary(const fs::path& dir){
    Library lib;
    if(fs::exists(dir))for(auto& f:fs::directory_iterator(dir))if(f.path().extension()==L".wsk"&&f.is_regular_file())lib.add(loadText(f.path()));
    return lib;
}
}
