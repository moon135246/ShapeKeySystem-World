#pragma once
#include "形态模型.hpp"
#include <sstream>
#include "原生表情.hpp"
namespace sks {
using Track=std::vector<std::pair<float,float>>;
using Tracks=std::map<std::string,Track>;
struct Control {
    struct Binding {unsigned channel;float zero,full;std::string name;};
    std::string mode="auto"; float length=4, absolute=0; bool hasTime=false;
    std::vector<Binding> signals;
    bool fitBlink=true,fitContact=true,extended=false;
    Weights manual; Tracks tracks; std::map<unsigned,Tracks> motions;
};
inline Control parseControl(std::istream& input) {
    Control c;std::string line;
    while(std::getline(input,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        std::istringstream s(line);std::string cmd;
        if(!(s>>cmd)||cmd[0]=='#')continue;
        if(cmd=="mode"){
            check(bool(s>>c.mode),"missing mode");check(c.mode=="off"||c.mode=="manual"||c.mode=="play"||c.mode=="motion"||c.mode=="auto","unknown mode");
        }else if(cmd=="extended_range"){
            int enabled;check(bool(s>>enabled)&&(enabled==0||enabled==1),"invalid extended range");
            c.extended=enabled!=0;
        }else if(cmd=="blink_correction"||cmd=="contact_correction"){
            int enabled;check(bool(s>>enabled)&&(enabled==0||enabled==1),"invalid correction flag");
            (cmd=="blink_correction"?c.fitBlink:c.fitContact)=enabled!=0;
        }else if(cmd=="duration"){check(bool(s>>c.length)&&std::isfinite(c.length)&&c.length>0,"invalid duration");}
        else if(cmd=="time"){check(bool(s>>c.absolute)&&std::isfinite(c.absolute),"invalid eval time");c.hasTime=true;}
        else if(cmd=="signal"){
            std::string source;Control::Binding b{};
            check(bool(s>>source>>b.zero>>b.full)&&std::isfinite(b.zero)&&std::isfinite(b.full)&&std::abs(b.full-b.zero)>1e-5f,"invalid signal range");
            auto channel=std::find_if(signalSpecs.begin(),signalSpecs.end(),[&](const auto& spec){return source==spec.name;});
            check(channel!=signalSpecs.end(),"unknown face signal");b.channel=unsigned(channel-signalSpecs.begin());
            std::getline(s>>std::ws,b.name);check(!b.name.empty(),"missing target name");
            c.signals.push_back(std::move(b));
        }else {
            check(cmd=="weight"||cmd=="frame"||cmd=="motion","unknown setting");
            unsigned id=0;float t=0,w=0;std::string name;
            if(cmd=="motion")check(bool(s>>id),"invalid motion ID");
            if(cmd!="weight")check(bool(s>>t)&&std::isfinite(t)&&t>=0,"invalid keyframe");
            check(bool(s>>w)&&std::isfinite(w),"invalid weight");
            std::getline(s>>std::ws,name);check(!name.empty(),"missing shape name");
            if(cmd=="weight")c.manual[name]=w;
            else (cmd=="motion"?c.motions[id]:c.tracks)[name].emplace_back(t,w);
        }
    }
    auto validate=[](Tracks& tracks,float limit){
        for(auto& [name,keys]:tracks){
            std::sort(keys.begin(),keys.end());
            for(size_t i=0;i<keys.size();++i)
                check(keys[i].first<=limit&&(!i||keys[i-1].first<keys[i].first),"invalid timeline");
        }
    };
    validate(c.tracks,c.length);
    for(auto& [id,tracks]:c.motions)validate(tracks,std::numeric_limits<float>::max());
    return c;
}
inline void sample(const Tracks& tracks,float x,Weights& out) {
    for(const auto& [name,keys]:tracks){
        auto hi=std::upper_bound(keys.begin(),keys.end(),std::pair{x,std::numeric_limits<float>::max()});
        if(hi==keys.begin())out[name]=hi->second;
        else if(hi==keys.end())out[name]=keys.back().second;
        else {auto lo=hi-1;out[name]=std::lerp(lo->second,hi->second,(x-lo->first)/(hi->first-lo->first));}
    }
}
}
