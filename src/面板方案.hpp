#pragma once
#include "模型部位.hpp"
#include "自动表情权重.hpp"
#include "镜窗读数.hpp"
#include "装备名称.hpp"
#include "同名形态键.hpp"
#include "键名库.hpp"
#include "联机状态.hpp"
#include <iomanip>
#include <sstream>
#include <deque>
#include <optional>
#include <set>
#include <memory>
#include <mutex>
#include <windows.h>

namespace sks {
using RowId=std::pair<std::string,uint32_t>;
struct MotionCue {unsigned motion;float frame;};
struct RowSettings {
    std::string character,signature;bool reviewed=false;
    std::optional<MotionCue> tongueCue;
    // Keep compatibility rows local even after the runtime resolves a template.
    bool localOnly=false;
    std::optional<uint32_t> fileOrdinal; // Stable when a different outfit borrows this ordinal.
    Weights manual;
    Weights following; // Resolved master values, never serialized as per-mesh pins.
    std::map<std::string,int> bindings; // -1 explicitly disables the inherited automatic signal.
    std::optional<float> time;
    void releaseManual(){manual.clear();following.clear();time.reset();}
    std::set<std::string> suppressed; // Derived from this outfit only. Never serialized.
};
inline constexpr int blinkMin=50,blinkMax=450;
inline float blinkResponse(float v,int percent){
    // Keep slight lid motion intact when boosting. No time filter, so a wink
    // never recruits the other eye or changes the timing of the source clip.
    if(percent==100)return v;
    const float gain=float(percent)*.01f;
    if(percent<100)return v*gain;
    constexpr float knee=.2f;
    return v<=knee?v:std::min(1.f,knee+(v-knee)*gain);
}
enum GainPart {GainBlink,GainBrow,GainEye,GainGaze,GainMouth,GainCorner,GainCount};
inline constexpr const char* gainId[]={"blink","brow","eye","gaze","mouth","corner"};
inline constexpr int gainMax=200;
using Strengths=std::array<int,GainCount>;
// Missing fields in old profiles always mean 100, even when defaults change.
inline constexpr Strengths legacyStrengths{100,100,100,100,100,100};
inline constexpr auto roleStrengths=[]{
    std::array<Strengths,std::size(catalog::templates)> values{};
    for(auto& s:values)s={100,100,100,100,80,50};
    return values;
}();
inline const Strengths& defaultStrengths(std::string_view id){
    const int index=catalog::templateIndex(id);
    return index<0?legacyStrengths:roleStrengths[index]; // Mixed, custom and unassigned.
}
inline void checkStrength(std::string_view id,int part,int value){
    check((id=="@custom"||id=="@mixed"||catalog::templateIndex(id)>=0)&&part>=0&&part<GainCount&&
          (part==GainBlink?value>=blinkMin&&value<=blinkMax:value>=0&&value<=gainMax),"invalid strength");
}
struct Profile {
    std::string mode; // empty follows control.txt
    std::map<RowId,RowSettings> rows;
    std::map<linked::Id,float> masters;
    // A mesh can be manually switched between compatible templates. Selection
    // stays local, the inactive template retains its own bindings and pins.
    using Identity=std::pair<std::string,std::string>;
    std::map<Identity,std::string> selected;
    struct MasterTarget {
        std::string scope;
        std::set<Identity> meshes;
        auto operator<=>(const MasterTarget&)const=default;
    };
    using Total=std::pair<linked::Id,MasterTarget>;
    std::map<Total,float> totals; // New totals are local to the verified group.
    // A single edit freezes the entire role. Even six explicit 100s must
    // survive saves. Only Reset all returns the role to following defaults.
    std::map<std::string,Strengths> customGains;
    std::string blinkScope; // Resolved per outfit, not serialized.
    const Strengths& strengths(const std::string& scope)const{
        auto it=customGains.find(scope);
        return it==customGains.end()?defaultStrengths(scope):it->second;
    }
    int percent(int part)const{return strengths(blinkScope).at(part);}
    int blinkPercent()const{return percent(GainBlink);}
    void setPercent(const std::string& scope,int part,int value){
        checkStrength(scope,part,value);
        customGains.try_emplace(scope,defaultStrengths(scope)).first->second[part]=value;
    }
    void setBlink(const std::string& scope,int value){setPercent(scope,GainBlink,value);}
    void resetStrengths(const std::string& scope){customGains.erase(scope);}
};
inline bool panelMode(const std::string& mode){
    return mode.empty()||mode=="auto"||mode=="manual"||mode=="play"||mode=="motion"||mode=="off";
}
inline bool retiredProfile(std::string_view id){return id=="re9_minimal"||id=="re9_mmd";}
inline Profile parseProfile(std::istream& f){
    Profile result;
    auto oldGain=[&](const std::string& id,int part,int value){
        checkStrength(id,part,value);
        result.customGains.try_emplace(id,legacyStrengths).first->second[part]=value;
    };
    std::string line;
    check(bool(std::getline(f,line)),"empty profile");
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    check(line=="WorldShapeKeys 1"||line=="WorldShapeKeys 2"||line=="WorldShapeKeys 3"||line=="WorldShapeKeys 4"||line=="WorldShapeKeys 5","invalid profile header");
    RowSettings* row=nullptr;
    std::string cmd;
    while(f>>cmd){
        auto& s=f;std::string name;
        if(cmd=="mode"){
            check(bool(s>>std::quoted(result.mode))&&panelMode(result.mode),"invalid profile mode");
        }else if(cmd=="linked"){
            std::string scope;float v{};
            check((line=="WorldShapeKeys 4"||line=="WorldShapeKeys 5")&&bool(s>>std::quoted(scope)>>std::quoted(name)>>v)&&
                  !scope.empty()&&scope.size()<256&&!name.empty()&&name.size()<64&&std::isfinite(v),"invalid linked weight");
            result.masters[{scope,name}]=v;
        }else if(cmd=="gain"){
            std::string part;int v{};
            check(line=="WorldShapeKeys 5"&&bool(s>>std::quoted(name)>>part>>v),"invalid gain");
            int i=GainBrow;
            while(i<GainCount&&part!=gainId[i])++i;
            oldGain(name,i,v);
        }else if(cmd=="blink"){
            int v{};check(bool(s>>std::quoted(name)>>v),"invalid blink setting");
            oldGain(name,GainBlink,v);
        }else if(cmd=="mesh"){
            RowId id;check(bool(s>>std::quoted(id.first)>>id.second)&&!id.first.empty(),"invalid profile mesh");
            row=&result.rows[id];
        }else if(cmd=="identity"){
            check(row&&bool(s>>std::quoted(row->signature)>>row->reviewed),"invalid mesh identity");
        }else if(cmd=="character"){
            check(row&&bool(s>>std::quoted(name)),"invalid character");
            if(retiredProfile(name)){row->character.clear();continue;}
            check(catalog::templateIndex(name)>=0,"invalid character");row->character=name;
        }else if(cmd=="rule"){
            std::string id,channel;
            check(row&&bool(s>>std::quoted(name)>>std::quoted(id)>>std::quoted(channel))&&!name.empty(),"invalid rule");
            if(retiredProfile(id)){row->bindings.erase(name);continue;}
            int slot=catalog::lookup(id,channel);
            check(slot>=0&&catalog::source(slot)>=0,"unknown rule");row->bindings[name]=catalog::source(slot);
        }else if(cmd=="tongue"){
            MotionCue cue{};
            check(row&&bool(s>>cue.motion>>cue.frame)&&cue.motion<=0x7fffffff&&std::isfinite(cue.frame)&&cue.frame>=0,"invalid tongue cue");
            row->tongueCue=cue;
        }else if(cmd=="time"){
            float value{};check(row&&bool(s>>value)&&std::isfinite(value),"invalid absolute time");row->time=value;
        }else if(cmd=="weight"){
            float value{};check(row&&bool(s>>std::quoted(name)>>value)&&!name.empty()&&std::isfinite(value),"invalid manual weight");
            row->manual[name]=value;
        }else if(cmd=="bind"){
            int ch{};check(row&&bool(s>>std::quoted(name)>>ch)&&!name.empty()&&ch>=-1&&ch<SignalCount,"invalid binding");
            row->bindings[name]=ch;
        }else throw std::runtime_error("invalid profile line");
    }
    check(f.eof()&&!f.bad(),"profile read failed");
    // Classify once, after all fields (including repeated assignments) have resolved.
    std::erase_if(result.customGains,[](const auto& item){return item.second==legacyStrengths;});
    return result;
}
inline Profile readProfile(const std::filesystem::path& path){
    if(!std::filesystem::exists(path))return {};
    std::ifstream f(path,std::ios::binary);return parseProfile(f);
}
inline bool storedRow(const RowSettings& row){
    return !row.manual.empty()||!row.bindings.empty()||!row.character.empty()||row.time||row.tongueCue;
}
inline void writeProfile(std::ostream& f,const Profile& profile,bool legacy=true,bool includeEmpty=false){
    f<<std::setprecision(std::numeric_limits<float>::max_digits10);
    if(legacy){
        int version=profile.masters.empty()?2:4;
        for(auto& [_,values]:profile.customGains){
            if(values[GainBlink]!=100)version=std::max(version,3);
            for(int i=GainBrow;i<GainCount;++i)if(values[i]!=100)version=5;
        }
        f<<"WorldShapeKeys "<<version<<"\nmode "<<std::quoted(profile.mode)<<"\n";
    }
    for(auto& [id,v]:profile.masters)
        f<<"linked "<<std::quoted(id.first)<<" "<<std::quoted(id.second)<<" "<<v<<"\n";
    if(legacy){
        for(auto& [id,values]:profile.customGains)for(int i=GainBrow;i<GainCount;++i)
            if(values[i]!=100)f<<"gain "<<std::quoted(id)<<" "<<gainId[i]<<" "<<values[i]<<"\n";
        for(auto& [id,values]:profile.customGains)if(values[GainBlink]!=100)
            f<<"blink "<<std::quoted(id)<<" "<<values[GainBlink]<<"\n";
    }
    for(const auto& [id,row]:profile.rows){
        if(!storedRow(row)&&legacy&&!includeEmpty)continue;
        f<<"mesh "<<std::quoted(id.first)<<" "<<id.second<<"\n";
        f<<"identity "<<std::quoted(row.signature)<<" "<<row.reviewed<<"\n";
        if(!row.character.empty())f<<"character "<<std::quoted(row.character)<<"\n";
        if(row.tongueCue)f<<"tongue "<<row.tongueCue->motion<<" "<<row.tongueCue->frame<<"\n";
        if(row.time)f<<"time "<<*row.time<<"\n";
        for(const auto& [name,value]:row.manual)f<<"weight "<<std::quoted(name)<<" "<<value<<"\n";
        for(const auto& [name,ch]:row.bindings){
            if(ch>=catalog::ruleBase){
                const auto& rule=catalog::rules[ch-catalog::ruleBase];
                f<<"rule "<<std::quoted(name)<<" "<<std::quoted(rule.profile)<<" "<<std::quoted(rule.name)<<"\n";
            }else f<<"bind "<<std::quoted(name)<<" "<<ch<<"\n";
        }
    }
}
inline void saveProfile(const Profile& profile,const std::filesystem::path& path){
    auto temp=path;temp+=L".tmp";
    std::ofstream f(temp,std::ios::binary|std::ios::trunc);
    check(bool(f),"open profile failed");writeProfile(f,profile);
    f.close();check(bool(f),"profile write failed");
    check(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE,"profile replace failed");
}
struct InputPose {
    std::string mode="off";
    Weights base;float absolute{};bool hasTime=false;
    std::map<std::string,int> automatic; // Provenance for inherited control.txt signals only.
    FaceValues signals{};FaceMask available{};bool face{};
    std::array<float,2> blinkPeaks{};
    std::map<RowId,Weights> corrected; // Display only, populated after leases and never saved.
    unsigned motion=UINT_MAX;float frame{};
    RowId previewRow{};float preview=0;std::set<RowId> previewRows;
};
// Local UI only. Keep a trailing second of maxima at worker frequency rather
// than sampling at the panel timer. Never feed these values into a pose.
struct BlinkMeter {
    std::deque<std::pair<uint64_t,float>> eyes[2];
    uint64_t generation{},revision{};
    void sample(InputPose& input,uint64_t tick,uint64_t rig,uint64_t rev){
        const bool live=input.face&&input.mode=="auto";
        for(int i=0;i<2;++i){
            auto& q=eyes[i];
            const bool valid=live&&input.available[BlinkL+i];
            if(!valid||rig!=generation||rev!=revision)q.clear();
            input.blinkPeaks[i]=0;
            if(!valid)continue;
            const float value=input.signals[BlinkL+i];
            while(!q.empty()&&tick-q.front().first>=1000)q.pop_front();
            while(!q.empty()&&q.back().second<=value)q.pop_back();
            q.emplace_back(tick,value);
            input.blinkPeaks[i]=q.front().second;
        }
        generation=rig;revision=rev;
    }
};
inline float tongueWeight(const InputPose& input,const RowSettings* edit,const RowId& row){
    if(input.mode!="auto"||!edit)return 0;
    float v=input.preview>0&&(input.previewRow==row||input.previewRows.contains(row))?input.preview:0;
    if(edit->tongueCue&&edit->tongueCue->motion==input.motion){
        float t=std::clamp(1.f-std::abs(input.frame-edit->tongueCue->frame)/10.f,0.f,1.f);
        v=std::max(v,t*t*(3-2*t));
    }
    return v;
}
// Compute the contributions on this mesh once. A shared signal may drive
// different layers on another mesh. Never rescale the actor's raw input.
struct RowSignals {
    const InputPose& input;
    const RowSettings* row;
    std::optional<FaceValues> bound;
    std::array<bool,2> closure{};
    const FaceValues& layers(){
        if(bound)return *bound;
        auto& v=bound.emplace();
        for(const auto& [name,source]:row->bindings){
            if(row->suppressed.contains(name))continue;
            int axis=catalog::layerChannel(source);
            if(axis>=0&&input.available[axis])v[axis]=input.signals[axis];
            if(source>=catalog::ruleBase&&size_t(source-catalog::ruleBase)<std::size(catalog::rules)){
                const int f=catalog::rules[source-catalog::ruleBase].formula;
                if(f==catalog::mizukiCloseL||f==catalog::mizukiCloseR)
                    closure[f-catalog::mizukiCloseL]=true;
            }
        }
        for(int side=0;side<2;++side){
            const int blink=BlinkL+side;
            v[blink]=input.signals[blink];
            v[BrowDownL+side]=input.signals[BrowDownL+side];
            if(!closure[side]||!input.available[blink])continue;
            // Joy can already close the entire eye. Give half and squint
            // only the remaining excursion, preserving their relative mix.
            const float room=std::max(0.f,v[blink]-v[JoyL+side]);
            const float detail=catalog::mizukiDetail(v,side);
            if(detail>room){
                v[HalfL+side]*=room/detail;
                v[SquintL+side]*=room/detail;
            }
        }
        return v;
    }
    std::optional<float> value(int ch,float tongue){
        if(ch==TongueCue)return tongue;
        if(ch>=catalog::ruleBase){
            if(size_t(ch-catalog::ruleBase)>=std::size(catalog::rules))return {};
            int f=catalog::rules[ch-catalog::ruleBase].formula;
            if(!input.face||!catalog::formulaReady(f,input.available))return {};
            const auto& s=row&&catalog::compensatedChannel(f)>=0?layers():input.signals;
            return catalog::formulaValue(f,s);
        }
        if(ch<0||ch>=SignalCount||!input.available[ch])return {};
        if(row&&row->character=="mizuki"&&(ch==HalfL||ch==HalfR||ch==SquintL||ch==SquintR))
            return layers()[ch];
        return input.signals[ch];
    }
};
inline std::optional<float> signalValue(int ch,const InputPose& input,float tongue,const RowSettings* row=nullptr){
    return RowSignals{input,row,{}}.value(ch,tongue);
}
// The mirror reports final key weights, not the source signal. Resolve the
// three meters once per outfit/profile revision, including aliases and split LODs.
using MeterKeys=std::array<const Key*,3>;
inline MeterKeys legacyMeters(const Mesh& mesh){
    MeterKeys keys{};
    if(mesh.relative)for(size_t i=1;i<mesh.keys.size();++i){
        auto& k=mesh.keys[i];
        if(k.name=="eye_close_L")keys[0]=&k;
        if(k.name=="eye_close_R")keys[1]=&k;
        if(k.name=="mouth_a1")keys[2]=&k;
    }
    return keys;
}
inline MeterKeys expressionMeters(const Mesh& mesh,const RowSettings* row,const Control& control){
    MeterKeys keys{};
    if(!mesh.relative)return keys;
    // Probe the actual binding function. A bilateral blink can feed both
    // meters, but an independent eye takes precedence over a shared channel.
    auto responds=[](int ch,FaceSignal signal){
        if(ch<catalog::ruleBase)return ch==signal;
        if(size_t(ch-catalog::ruleBase)>=std::size(catalog::rules))return false;
        FaceValues probe{};probe[signal]=1;
        return catalog::formulaValue(catalog::rules[ch-catalog::ruleBase].formula,probe)>0;
    };
    const Key* both=nullptr;
    for(size_t i=1;i<mesh.keys.size();++i){
        const auto& k=mesh.keys[i];
        int ch=-2;
        if(row){
            if(row->suppressed.contains(k.name))continue;
            if(auto it=row->bindings.find(k.name);it!=row->bindings.end())ch=it->second;
        }
        if(ch==-2)for(auto& b:control.signals)if(b.name==k.name)ch=int(b.channel);
        if(ch<0)continue;
        bool left=ch==ShutL||responds(ch,BlinkL),right=ch==ShutR||responds(ch,BlinkR);
        if(left&&right)both=&k;
        else if(left&&!keys[0])keys[0]=&k;
        else if(right&&!keys[1])keys[1]=&k;
        if(!keys[2]&&(ch==A||responds(ch,Open)))keys[2]=&k;
    }
    for(size_t i=0;i<2;++i)if(!keys[i])keys[i]=both;
    auto fallback=legacyMeters(mesh);
    for(size_t i=0;i<3;++i)if(!keys[i])keys[i]=fallback[i];
    return keys;
}
inline MirrorMeters mirrorMeters(const Mesh& mesh,const RowSettings* row,const Control& control){
    MirrorMeters out{};
    const auto keys=expressionMeters(mesh,row,control);
    out[0].eye=out[1].eye=true;
    for(size_t j=0;j<keys.size();++j)if(keys[j])out[j].add(0,*keys[j],1);
    if(!mesh.relative||!row)return out;
    const bool mizuki=row->character=="mizuki";
    if(!mizuki&&row->character!="shinano")return out;
    // Relative change in the central lip gap vs A, measured on each base
    // mesh. This estimates visible opening, not speech or the raw jaw axis.
    const std::array<float,4> lips=mizuki?std::array{.283f,.710f,.813f,.887f}:
                                         std::array{.413f,.544f,.473f,.808f};
    for(size_t i=1;i<mesh.keys.size();++i){
        const auto& k=mesh.keys[i];
        auto it=row->bindings.find(k.name);
        if(it==row->bindings.end()||row->suppressed.contains(k.name))continue;
        const int axis=catalog::layerChannel(it->second);
        for(int side=0;side<2;++side){
            if(axis==JoyL+side)out[side].add(1,k,mizuki?1.f:.9f);
            if(axis==HalfL+side)out[side].add(2,k,mizuki?catalog::mizukiHalf:.19f);
            if(axis==SquintL+side)out[side].add(3,k,mizuki?catalog::mizukiSquint:.25f);
        }
        constexpr int vowels[]={IShape,U,E,O};
        for(size_t j=0;j<lips.size();++j)if(axis==vowels[j])out[2].add(j+1,k,lips[j]);
    }
    return out;
}
inline int assignedTemplate(const RowSettings* row,const catalog::Matches& matches){
    if(!row)return -1;
    if(!row->character.empty())return catalog::templateIndex(row->character);
    int legacy=0;
    for(const auto& [name,slot]:matches[0].keys){
        auto it=row->bindings.find(name);
        if(it!=row->bindings.end()&&it->second==catalog::source(slot))++legacy;
    }
    return legacy>=3?0:-1;
}
inline int applyCharacter(RowSettings& row,const catalog::Matches& matches,int next,const Control& control){
    int old=assignedTemplate(&row,matches),count=0;
    if(old>=0&&old!=next)for(const auto& [name,slot]:matches[old].keys){
        auto it=row.bindings.find(name);
        if(it!=row.bindings.end()&&it->second==catalog::source(slot))row.bindings.erase(it);
    }
    for(const auto& [name,slot]:matches[next].keys){
        int ch=catalog::source(slot);if(ch<0)continue;
        row.bindings[name]=ch;++count;
    }
    if(next!=0)for(const auto& b:control.signals){
        if((b.name=="eye_close_L"||b.name=="eye_close_R"||b.name=="mouth_a1")&&matches[0].keys.contains(b.name))
            row.bindings.try_emplace(b.name,-1);
    }
    row.character=catalog::templates[next].id;row.reviewed=true;
    return count;
}
struct RowPose {
    Weights weights;std::set<std::string> enabled;
    float time{};
    ExtendedKeys extended;
    float weight(const Key& k)const{return effectiveWeight(k,weights,&enabled,extended);}
    void allowExtension(const std::string& key,float value){
        if(value>=0&&value<=1)return;
        if(!extended)extended.emplace();
        extended->insert(key);
    }
    void setManual(const std::string& key,float value){
        weights[key]=value;enabled.insert(key);allowExtension(key,value);
    }
};
inline RowPose resolvePose(const InputPose& input,const RowSettings* edit,const Control& control,float tongue=0,const Mesh* m=nullptr){
    RowPose out{input.base,{},input.hasTime||!m?input.absolute:m->time};
    if(input.mode=="off")return out;
    for(const auto& [name,_]:input.base)out.enabled.insert(name);
    if(edit&&edit->time)out.time=*edit->time;
    if(input.mode=="auto"){
        RowSignals signals{input,edit,{}};
        if(edit)for(const auto& [key,ch]:edit->bindings){
            if(auto it=control.manual.find(key);it!=control.manual.end()){
                out.weights[key]=it->second;out.enabled.insert(key);
                continue;
            }
            out.weights.erase(key);out.enabled.erase(key);
            if(edit->suppressed.contains(key))continue;
            if(auto v=signals.value(ch,tongue)){out.weights[key]=*v;out.enabled.insert(key);}
        }
        // The same input may drive several meshes with different rest values.
        // Never bake a mesh's offset into the shared input, profile or leases.
        if(m&&m->relative&&!out.weights.empty()){
            std::optional<expression::Opposites> opposing;
            for(size_t i=1;i<m->keys.size();++i){
                const auto& k=m->keys[i];
                if(k.mute){
                    if(k.low<=0&&k.high>=0)continue;
                }else if(k.value==0)continue;
                auto it=out.weights.find(k.name);
                if(it==out.weights.end()||control.manual.contains(k.name)||(edit&&edit->manual.contains(k.name)))continue;
                int ch=-1;
                if(edit)if(auto b=edit->bindings.find(k.name);b!=edit->bindings.end())ch=b->second;
                if(ch<0)if(auto b=input.automatic.find(k.name);b!=input.automatic.end())ch=b->second;
                if(ch<0)continue;
                if(k.mute){
                    // Zero is outside this muted slider. Clamping an idle
                    // automatic signal would silently enable a nonzero pose.
                    if(it->second==0){out.weights.erase(it);out.enabled.erase(k.name);}
                    continue;
                }
                if(!opposing)opposing.emplace(input.signals,input.available);
                it->second=expression::compose(k,it->second,opposing->amount(ch),expression::automaticLimit(ch,control));
                // Only the authored component may lie outside the automatic
                // endpoints. Do not opt unrelated inputs into extended range.
                if(WeightRange{k.low,k.high}.unit()&&WeightRange::beyondUnit(k.value))
                    out.allowExtension(k.name,it->second);
            }
        }
    }
    if(control.extended)for(const auto& [key,value]:out.weights)
        if(input.mode!="auto"||control.manual.contains(key))out.allowExtension(key,value);
    if(edit)for(const auto& [key,value]:edit->following)out.setManual(key,value);
    if(edit)for(const auto& [key,value]:edit->manual)out.setManual(key,value);
    return out;
}
struct SlotView {
    std::string path;std::shared_ptr<const Model> model;bool drawable=false;uint64_t epoch=0;bool resolved=false;
    bool operator==(const SlotView&) const=default;
};
struct EquippedRow {
    int part;
    RowId id;
    const Mesh* mesh; // owned by Outfit::slots
    catalog::Matches matches;
    std::string meshLabel,equipmentLabel,signature;
    std::vector<std::pair<std::string,int>> excluded;
};
inline std::string meshSignature(const Mesh& m);
struct Outfit {
    linked::Index channels;
    std::array<SlotView,modelSlots> slots{};
    std::vector<EquippedRow> rows;
    catalog::Matches combined;
    size_t keyCount=0;
    bool savePreview=false;
    explicit Outfit(const std::array<SlotView,modelSlots>& worn={}):slots(worn){
        std::vector<std::string_view> names;
        for(int part=0;part<int(slots.size());++part){
            const auto& slot=slots[part];if(!slot.model)continue;
            const auto armor=armorLabel(slot.path);
            std::map<std::string_view,size_t> materialUses;
            for(const auto& m:slot.model->meshes)if(m.keys.size()>1)++materialUses[m.materialName];
            for(const auto& m:slot.model->meshes){
                if(m.keys.size()<2)continue;
                auto meshName=m.materialName;
                if(meshName.empty())meshName="未命名网格 "+std::to_string(m.ordinal+1);
                else if(materialUses[meshName]>1)meshName+=" #"+std::to_string(m.ordinal+1);
                auto label=armor.name+"  ·  "+meshName;
                if(!armor.id.empty())label+="  ·  "+armor.id;
                rows.push_back({part,{slot.path,m.ordinal},&m,catalog::matchMesh(m),meshName,label,meshSignature(m)});
                keyCount+=m.keys.size()-1;
                for(size_t i=1;i<m.keys.size();++i){
                    const auto& k=m.keys[i];
                    if(m.relative)names.push_back(k.name);
                    channels.add({rows.size()-1,i},slot.path,k.name,k.low,k.high,m.relative&&labels::header(k.name).empty());
                }
            }
        }
        combined=rows.size()==1?rows.front().matches:catalog::matchNames(names);
        // One alias and exclusion decision for the whole outfit. Keep all copies of a winning key.
        if(rows.size()>1)for(auto& row:rows)for(size_t p=0;p<combined.size();++p){
            auto& local=row.matches[p];std::set<int> matchedSlots;
            std::erase_if(local.keys,[&](const auto& kv){
                if(!combined[p].keys.contains(kv.first)){
                    row.excluded.emplace_back(kv.first,kv.second);return true;
                }
                matchedSlots.insert(kv.second);return false;
            });
            local.count=int(matchedSlots.size());
            local.drivable=int(std::count_if(matchedSlots.begin(),matchedSlots.end(),[](int i){return catalog::source(i)>=0;}));
        }
    }
    int savedChoice(const Profile& profile) const{
        int choice=-1;
        for(const auto& row:rows){
            auto it=profile.rows.find(row.id);if(it==profile.rows.end())continue;
            if(!row.mesh->relative)continue;
            int p=assignedTemplate(&it->second,row.matches);
            if(p<0||!combined[p].score())continue;
            if(choice>=0&&p!=choice)return -2;
            choice=p;
        }
        return choice;
    }
    int defaultChoice(const Profile& profile) const{
        int saved=savedChoice(profile);
        return saved!=-1?saved:catalog::suggested(combined);
    }
};
#include "方案迁移.inc"
#include "角色存储.inc"
struct PanelData {
    std::mutex lock;
    std::atomic<bool> wantNetwork{};
    std::atomic<int> uiMode{0}; // Published by the panel worker, consumed by the runtime log.
    std::atomic<UINT> standaloneKey{};
    std::shared_ptr<const OnlineStatus> network;
    std::shared_ptr<const Outfit> outfit=std::make_shared<Outfit>();
    std::shared_ptr<const Profile> profile=std::make_shared<Profile>();
    std::shared_ptr<const Control> control=std::make_shared<Control>();
    std::wstring health=L"等待驱动",partIssue;
    // Showing a panel wakes the normal equipment checks. Only an explicit
    // rescan should invalidate target handles and the mirror's outfit.
    uint64_t revision=0,reviewRequest=0,reloadRequest=0;
    uint64_t neutralRequest=0,previewStart=0;RowId previewRow{};std::set<RowId> previewRows;
    uint64_t localId{},localRevision{};
    InputPose live;std::filesystem::path file;bool dirty=false,loadFailed=false;
    std::shared_ptr<const Profile> effective=profile,saved=profile;
    roles::Files onDisk; // Startup, then owned only by the single save worker.
    // Caller holds lock; recalculated only on equipment, configuration or user edits.
    void resolve(){
        ++revision;
        // Stamp legacy rows on first observation, without persisting defaults or touching the user's file.
        std::shared_ptr<Profile> identified;
        for(auto& r:outfit->rows){
            auto found=profile->rows.find(r.id);
            if(found==profile->rows.end()||!found->second.signature.empty())continue;
            if(!legacyFits(found->second,r))continue;
            if(!identified)identified=std::make_shared<Profile>(*profile);
            identified->rows.at(r.id).signature=r.signature;
        }
        if(identified)profile=identified;
        effective=std::make_shared<Profile>(outfitDefaults(*profile,*outfit,*control));
    }
};
struct SaveSnapshot {
    uint64_t revision;
    std::shared_ptr<const Profile> profile;
    std::filesystem::path path;
    bool failed;
};
inline SaveSnapshot captureSave(PanelData& data){
    return {data.revision,data.profile,data.file,data.loadFailed};
}
inline bool commitSave(PanelData& data,const SaveSnapshot& s){
    data.saved=s.profile;
    if(data.revision!=s.revision){data.dirty=true;return false;}
    data.profile=s.profile;data.dirty=false;data.loadFailed=false;return true;
}
inline bool hasManual(const Mesh& m,const Key& k,const RowSettings* r){
    return r&&(m.relative?(r->manual.contains(k.name)||r->following.contains(k.name)):r->time.has_value());
}
void startPanel(PanelData& data);
}
