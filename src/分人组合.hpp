#pragma once
#include "面捕转接.hpp"
#include "NPC装备通道.hpp"

namespace sks::combo {
namespace studio {inline constexpr char player[]="WorldShapeKeys.Editor";}
// Published snapshots contain no game-owned references. The worker alone resolves
// a plan to RowPose. The public API only edits leases under the registry mutex.
struct Lease {
    S owner,option;
    T order{},until{};
    U priority{};
    float value{};
    Transition fade{};
};
struct Address {
    U op{},key{};S name;
    auto operator<=>(const Address&)const=default;
};
using Owners=std::map<S,Lease>;
inline const Lease* winner(const Owners& owners,T now){
    const Lease* best=nullptr;
    for(auto& [_,l]:owners)if(l.until>now&&(!best||std::tie(l.priority,l.order)>std::tie(best->priority,best->order)))best=&l;
    return best;
}
struct Trigger {
    const Option* option{};
    T since{};
};
struct Target {
    S owner;
    const Channel* channel{};
    float value{},scale=1;
    Transition fade{};
    T token{};
};
struct Blend {
    S owner;
    const Channel* channel{};
    Transition fade{};
    T token{},since{},last{};
    float from{},filtered{};
    bool releasing{},sculpt{};
    U ramp{},shape{};
    void apply(WSK_Key& k,float base,const Target* aim,T now){
        const bool take=aim!=nullptr;
        const bool changed=take?(releasing||owner!=aim->owner||channel!=aim->channel||token!=aim->token):(!owner.empty()&&!releasing);
        if(changed){
            from=last?k.current:base;since=now;last=now;filtered=from;
            // Falling through to a pre-existing source uses the exit fade.
            bool returning=!take||(!releasing&&token&&token!=UINT64_MAX&&aim->token<token);
            ramp=returning?fade.out:aim->fade.in;
            shape=returning?fade.curve:aim->fade.curve;
            if(take){
                fade=aim->fade;token=aim->token;channel=aim->channel;owner=aim->owner;
                // Preserve the source during fade-out, when channel is cleared.
                sculpt=channel?channel->frames.empty()&&channel->signal.empty():owner==studio::player;
            }else {channel=nullptr;token=0;}
            releasing=!take;
        }
        k.flags&=~WSK_BLENDING;k.base=base;k.target=base;
        if(take){
            // Direct leases were bounded on admission. An ordinary preset
            // still saturates at the model limits. When fading from an
            // extended base, zero group strength must keep that base intact.
            WeightRange range{k.low,k.high};
            bool extend=!(k.flags&WSK_ABSOLUTE)&&(!channel||channel->extended);
            // Group strength extrapolates the authored displacement from this
            // frame's base. Keep legacy channel endpoints bounded even then.
            if(range.unit()&&!(k.flags&WSK_ABSOLUTE)&&WeightRange::beyondUnit(aim->scale))
                k.target=range.limit(std::lerp(base,range.limit(aim->value,extend),aim->scale),true);
            else if(!extend&&range.unit()&&range.outside(base)&&!(k.flags&WSK_ABSOLUTE))
                k.target=std::lerp(base,range.limit(aim->value),aim->scale);
            else k.target=range.limit(std::lerp(base,aim->value,aim->scale),extend);
        }
        float goal=k.target;
        if(take&&channel&&channel->smooth>0){
            filtered=std::lerp(filtered,goal,1-std::exp(-float(now-last)/channel->smooth));
            if(std::abs(filtered-goal)<1e-5f)filtered=goal;
            goal=filtered;
        }
        last=now;
        U ms=ramp;
        if(!owner.empty()&&ms&&now-since<ms){
            k.current=std::lerp(from,goal,ease(shape,float(now-since)/ms));
            k.flags|=WSK_BLENDING;
        }else{
            k.current=goal;
            if(releasing)*this={};
        }
        if(goal!=k.target)k.flags|=WSK_BLENDING;
        put(k.owner,owner);
    }
};
struct Resolved {
    std::vector<std::pair<U,const Channel*>> keys;
    U missing{},blocked{};
};
struct Row {
    U part{},ordinal{},first{},end{};
    // Indexes into one target's key vector. A remount builds a new Snapshot.
    std::unordered_map<S,U> byName;
    std::vector<U> touched;
    bool passive{};
};
struct Snapshot {
    WSK_Actor actor{};
    std::vector<WSK_Key> keys;
    std::vector<Row> rows;
    std::vector<Blend> blends;
    std::map<Address,Owners> leases;
    // Runtime only. A saved profile is still the base layer. An actual slider
    // gesture supersedes older single-key requests on this mount only.
    struct PanelOrder {
        T master{},pin{},held{};
        void resolve(const WSK_Key& k,const RowSettings* edit,Target*& aim,Blend& blend){
            held=0;
            // The worker may still have a pre-gesture profile. Keep the
            // gesture for the next frame, but never apply it without a value.
            if(!edit||!(k.flags&WSK_MANUAL))return;
            const T through=edit->manual.contains(k.name)?pin:master;
            if(aim){
                if(aim->channel||!aim->token||aim->token>through)return;
                held=aim->token;
                aim=nullptr;
                blend={};
            }else if(!blend.channel&&blend.token&&blend.token<=through){
                blend={}; // released between the gesture and this frame
            }
        }
    };
    std::unordered_map<U,PanelOrder> panelOrders;
    std::vector<const Preset*> presets;
    const Preset* automatic{};
    const Preset* loaded{};
    std::shared_ptr<const Preset> audition,nextAudition;
    bool auditionPending{};
    std::map<const Option*,Resolved> links;
    std::map<S,Trigger> triggers;
    std::vector<WSK_Entry> entries;
    std::map<U,Target> plan;
    T nextSample{},sampledAt{};FaceValues sampledSignals{};FaceMask sampledMask{};
    std::map<S,float> inputs;
    T serial{},applied{},seen{},started{},hurtUntil{},healUntil{},lastTick{};
    float hp=-1;
    FaceValues values{};FaceMask available{};
    bool paused=false,dirty=true,needsHealth=false,needsMotion=false,active=false,tie=false;
    bool blending=false;
    // Renewing a settled direct value does not animate a frozen face. Check
    // releases and deadlines too: neither necessarily increments serial.
    bool steadyValues(T now)const{
        if(!active||dirty||blending||paused||automatic||loaded||audition||auditionPending||
           !panelOrders.empty()||serial!=applied||leases.empty()||leases.size()!=plan.size())return false;
        for(auto& [addr,set]:leases){
            if(addr.op!=WSK_VALUE||set.size()!=1)return false;
            auto it=plan.find(addr.key);
            const auto& l=set.begin()->second;
            if(l.until<=now||it==plan.end()||it->second.channel||it->second.token!=l.order)return false;
        }
        return true;
    }
    std::vector<S> models;
    U separators{},times{},duplicates{};
    // Immutable for this target. A different input capability rotates the handle.
    bool noFaceInput{},equipment{};
    int readyStatus()const{
        if(paused)return WSK_DISABLED;
        if(noFaceInput)return equipment?WSK_PARTIAL:WSK_UNAVAILABLE;
        return tie&&!loaded?WSK_CONFLICT:WSK_OK;
    }
    void add(const Mesh& m,U part,const S& path,T attachment,T model){
        Row row{part,m.ordinal,U(keys.size())};
        const auto sig=meshSignature(m);
        const auto file=canonical(path);
        if(std::find(models.begin(),models.end(),file)==models.end())models.push_back(file);
        auto push=[&](S name,float low,float high,float initial,U flags){
            check(keys.size()<32768&&utf8(sig,192)&&utf8(file,256),"catalog size");
            WSK_Key k{};
            if(flags&WSK_ABSOLUTE)++times;
            else if(!labels::header(name).empty()){flags|=WSK_SEPARATOR;++separators;}
            k.id=U(keys.size()+1);k.part=part;k.mesh=m.ordinal;k.lod=m.lod;k.flags=flags;
            k.attachment=attachment;k.model=model;k.status=WSK_PENDING;
            k.low=low;k.high=high;k.initial=initial;k.base=k.current=k.target=initial;
            put(k.path,file);put(k.material,m.materialName);put(k.name,name);put(k.signature,sig);keys.push_back(k);
        };
        if(!m.relative)push("@time",m.keys.front().frame,m.keys.back().frame,m.time,WSK_ABSOLUTE);
        else for(size_t i=1;i<m.keys.size();i++){
            auto& k=m.keys[i];push(k.name,k.low,k.high,initialWeight(k),k.mute?WSK_MUTED:0);
            if(!(keys.back().flags&WSK_SEPARATOR)&&linked::noDelta(m,i))keys.back().flags|=WSK_NO_DELTA;
        }
        row.end=U(keys.size());
        if(m.relative&&row.end-row.first>=32){
            row.byName.reserve(row.end-row.first);
            for(U i=row.first;i<row.end;++i)if(!row.byName.emplace(keys[i].name,i).second){
                row.byName.clear();break; // ambiguous catalog: keep full evaluation
            }
        }
        rows.push_back(std::move(row));
        if((actor.kind==WSK_NPC||actor.kind==WSK_CINEMATIC)&&attachment&&model&&part<5&&hasEquipment(m))
            for(U i=rows.back().first;i<rows.back().end;++i)
                if(!m.relative||equipmentDelta(m,1+i-rows.back().first))keys[i].flags|=WSK_EQUIPMENT;
    }
    const WSK_Key* panelKey(const EquippedRow& row,size_t index)const{
        if(actor.kind!=WSK_LOCAL&&actor.kind!=WSK_PREVIEW)return {};
        if(!row.mesh||!index||index>=row.mesh->keys.size())return {};
        for(auto& r:rows)if(r.part==U(row.part)&&r.ordinal==row.mesh->ordinal){
            const auto offset=row.mesh->relative?index-1:0;
            if(offset>=r.end-r.first)return {};
            const auto& k=keys[r.first+offset];
            if(row.signature==k.signature&&canonical(row.id.first)==k.path&&
               (row.mesh->relative?row.mesh->keys[index].name==k.name:bool(k.flags&WSK_ABSOLUTE)))return &k;
        }
        return {};
    }
    void panelEdit(const EquippedRow& row,size_t index,bool master){
        if(!serial)return;
        auto k=panelKey(row,index);
        if(!k||!row.mesh->relative||blocked(*k))return;
        auto& b=blends[k->id-1];
        if(!leases.contains({WSK_VALUE,k->id})&&(b.owner.empty()||b.channel))return;
        auto& order=panelOrders[k->id];
        (master?order.master:order.pin)=serial;
        if(!b.channel)order.held=b.token;
        if(b.releasing)b={};
    }
    bool panelHolds(U key,T order)const{
        auto it=panelOrders.find(key);
        return order&&it!=panelOrders.end()&&it->second.held==order;
    }
    std::optional<float> controlledValue(const EquippedRow& row,size_t index)const{
        auto k=panelKey(row,index);
        if(actor.status==WSK_OK&&k&&k->status==WSK_OK&&k->owner[0]&&
           !panelHolds(k->id,blends[k->id-1].token))return k->current;
        return {};
    }
    bool matches(const Preset& p)const{
        return p.accepts(actor)&&(p.bind=="*"||std::find(models.begin(),models.end(),p.bind)!=models.end());
    }
    void initialize(const Library& lib,bool missingFace=false){
        noFaceInput=missingFace&&(actor.kind==WSK_NPC||actor.kind==WSK_CINEMATIC);
        actor.keyCount=U(keys.size());blends.resize(keys.size());
        for(auto& r:rows)r.passive=false;
        std::set<linked::Id> unique;
        duplicates=0;
        std::map<std::pair<S,S>,U> counts;
        for(auto& r:rows)if(r.end>r.first){auto& k=keys[r.first];++counts[{k.path,k.signature}];}
        for(auto& k:keys){
            if(!(k.flags&(WSK_SEPARATOR|WSK_ABSOLUTE))&&!unique.emplace(linked::id(k.path,k.name)).second)++duplicates;
            if(counts[{k.path,k.signature}]>1)k.flags|=WSK_AMBIGUOUS;
            if(k.flags&(WSK_SEPARATOR|WSK_AMBIGUOUS))k.flags&=~WSK_EQUIPMENT;
            if(k.flags&WSK_EQUIPMENT)equipment=true;
            if(noFaceInput)k.flags|=WSK_NO_FACE_INPUT;
            if(blocked(k))k.status=WSK_UNAVAILABLE;
        }
        tie=false;
        for(auto& [_,p]:lib.list)if(matches(p)){
            presets.push_back(&p);
            if(!p.priority)continue;
            if(!automatic||p.priority>automatic->priority){automatic=&p;tie=false;}
            else if(p.priority==automatic->priority)tie=true;
        }
        if(tie){automatic=nullptr;actor.status=WSK_CONFLICT;}
    }
    const Lease* claim(const Address& id,T tick)const{
        auto i=leases.find(id);return i==leases.end()?nullptr:winner(i->second,tick);
    }
    const Preset* selected(T now)const{
        if(audition)return audition.get();
        if(auto l=claim({WSK_PRESET},now)){
            for(auto p:presets)if(l->option==p->name)return p;
        }
        return automatic;
    }
    void compile(const Preset* p){
        // Never retain pointers into a preset replaced by the editor.
        links.clear();triggers.clear();plan.clear();needsHealth=needsMotion=false;
        for(auto& b:blends){b.channel=nullptr;b.token=UINT64_MAX;}
        loaded=p;nextSample=0;
        std::unordered_map<S,std::vector<U>> index;
        std::map<linked::Id,std::vector<U>> linkedIndex;
        for(auto& k:keys){
            k.alias[0]=k.note[0]=k.category[0]=0;
            if(!p)continue;
            index[k.name].push_back(k.id);
            if(!(k.flags&(WSK_ABSOLUTE|WSK_SEPARATOR)))linkedIndex[linked::id(k.path,k.name)].push_back(k.id);
            if(auto i=p->labels.find(k.name);i!=p->labels.end()){
                put(k.alias,i->second.alias);put(k.note,i->second.note);put(k.category,i->second.category);
            }
        }
        if(!p)return;
        auto need=[&](const S& id){
            needsHealth|=id=="hp"||id=="hurt"||id=="heal";
            needsMotion|=id=="motion"||id=="frame";
        };
        size_t total=0;
        for(auto& g:p->groups)for(auto& o:g.options){
            auto& r=links[&o];std::map<U,std::pair<int,const Channel*>> matches;
            for(auto& test:o.when)need(test.input);
            for(auto& c:o.keys){
                need(c.signal);U hits=0;
                auto& candidates=linkedChannel(c)?linkedIndex[{linked::scope(c.path),c.key}]:index[c.key];
                for(auto id:candidates){
                    if(++total>131072){++r.missing;break;}
                    auto& k=keys[id-1];
                    if(!linkedChannel(c)&&!matchesChannel(c,k))continue;
                    if(blocked(k)){++r.blocked; ++hits; continue;}
                    int specificity=linkedChannel(c)?2:1+(c.part>=0)+2*(c.path!="*")+4*(c.signature!="*");
                    auto& item=matches[id];
                    if(specificity>=item.first)item={specificity,&c};
                    ++hits;
                }
                if(!hits)++r.missing;
            }
            for(auto& [id,item]:matches)r.keys.emplace_back(id,item.second);
        }
    }
    void expire(T now){
        for(auto& [addr,set]:leases)std::erase_if(set,[&](auto& v){return v.second.until<=now;});
        std::erase_if(leases,[](auto& v){return v.second.empty();});
    }
    void begin(T now){
        expire(now);
        if(auditionPending){audition=std::move(nextAudition);dirty=true;auditionPending=false;}
        auto p=selected(now);
        if(p!=loaded||dirty){compile(p);dirty=false;}
    }
    void planFrame(const InputPose& input,T now,float health,const Capture* camera=nullptr){
        blending=false;
        if(!started)started=now;
        applied=serial;available=input.available;values=input.signals;
        // Optional decimation only for mapped native signals and track samples.
        // Leases, conditions, fades and original automatic bindings stay live.
        if(now>=nextSample||available!=sampledMask){
            sampledAt=now;sampledSignals=values;sampledMask=available;
            nextSample=now+(loaded?loaded->interval:0);
        }
        actor.motion=input.motion;actor.frame=input.frame;actor.healthPercent=health;
        if(hp>=0&&health>=0){
            if(health<hp-.001f)hurtUntil=now+500;
            if(health>hp+.001f)healUntil=now+500;
        }
        hp=health;
        plan.clear();inputs.clear();entries.clear();lastTick=now;
        paused=input.mode=="off";
        std::optional<CameraPose> phone;
        if(camera&&loaded&&loaded->capture&&camera->until>now&&camera->target==actor.target.id&&
           actor.kind<=WSK_PREVIEW&&Capture::names().size()==52){
            phone.emplace(camera->weights);
            for(U i=0;i<52;i++)inputs[Capture::names()[i]]=camera->weights[i];
        }
        for(auto& [a,owners]:leases)if(a.op==WSK_INPUT)
            if(auto l=winner(owners,now))inputs[a.name]=l->value;
        auto read=[&](const S& id,int signal)->std::optional<float>{
            if(signal>=0){if(input.available[signal])return input.signals[signal];return {};}
            if(id=="hp"&&hp>=0)return hp;
            if(id=="hurt"&&hp>=0)return float(now<hurtUntil);
            if(id=="heal"&&hp>=0)return float(now<healUntil);
            if(id=="motion"&&input.motion!=UINT_MAX)return float(input.motion);
            if(id=="frame"&&input.motion!=UINT_MAX)return input.frame;
            if(id=="face")return float(input.face);
            if(id=="preview")return float(actor.kind==WSK_PREVIEW);
            if(id=="breath")return .5f-.5f*std::cos(float((now-started)%4200)*.0014959965f);
            if(id=="blink"){
                auto x=(now-started+(actor.target.id%13)*192)%4700;
                return x<190?std::sin(float(x)*.0165347f):0.f;
            }
            auto i=inputs.find(id);if(i!=inputs.end())return i->second;
            return {};
        };
        const Lease* presetLease=audition?nullptr:claim({WSK_PRESET},now);
        const S source=audition?"@editor":presetLease?presetLease->owner:"@preset";
        put(actor.preset,loaded?loaded->name:"");put(actor.owner,loaded?source:"");
        for(auto p:presets){
            WSK_Entry e{};e.type=WSK_LIST_PRESET;e.selected=loaded==p;
            put(e.preset,p->name);if(e.selected)put(e.owner,source);entries.push_back(e);
        }
        if(loaded)for(auto& g:loaded->groups){
            auto* pick=claim({WSK_GROUP,0,g.name},now);
            const Option* choice=nullptr;
            if(!pick)for(auto& o:g.options)if(!o.when.empty()){
                bool ok=!o.any;
                for(auto& rule:o.when){
                    auto x=read(rule.input,rule.native);bool hit=x&&*x>=rule.lo&&*x<=rule.hi;
                    if(o.any?hit:!hit){ok=hit;break;}
                }
                if(ok){choice=&o;break;}
            }
            const S& desired=pick?pick->option:g.initial;
            if(!choice)for(auto& o:g.options)if(o.name==desired)choice=&o;
            auto& state=triggers[g.name];
            if(state.option!=choice)state={choice,now};
            float scale=pick?pick->value:g.scale;
            auto fade=pick?pick->fade:presetLease?presetLease->fade:g.fade;
            const S& owner=pick?pick->owner:source;
            WSK_Entry group{};group.type=WSK_LIST_GROUP;group.selected=pick||choice;group.scale=scale;
            put(group.preset,loaded->name);put(group.group,g.name);put(group.option,choice?choice->name:desired);
            if(group.selected)put(group.owner,owner);
            if(pick&&!choice&&!desired.empty())group.status=WSK_NOT_FOUND;
            size_t pos=entries.size();entries.push_back(group);
            for(auto& o:g.options){
                auto& r=links.at(&o);
                auto e=group;e.type=WSK_LIST_OPTION;e.selected=choice==&o;put(e.option,o.name);
                e.missing=r.missing+r.blocked;e.matched=U(r.keys.size());
                e.status=e.missing?(e.matched?WSK_PARTIAL:r.blocked?WSK_UNAVAILABLE:WSK_NOT_FOUND):WSK_OK;
                if(!e.selected)e.owner[0]=0;
                else {
                    for(auto [id,c]:r.keys){
                        float value=c->amount;
                        if(!c->frames.empty())value=track(*c,std::max(sampledAt,state.since)-state.since);
                        if(!c->signal.empty()&&c->signal!="base"){
                            auto x=c->cameraSlot<0?read(c->signal,c->native):phone?phone->resolve(c->cameraSlot):std::nullopt;
                            if(!x){++e.missing;--e.matched;e.status=e.matched?WSK_PARTIAL:WSK_UNAVAILABLE;continue;}
                            value=(c->native>=0?sampledSignals[c->native]:*x)*c->amount+c->bias;
                        }
                        if(!plan.try_emplace(id,Target{owner,c,value,scale,fade,pick?pick->order:presetLease?presetLease->order:0}).second)e.status=WSK_CONFLICT;
                    }
                    entries[pos]=e;entries[pos].type=WSK_LIST_GROUP;
                }
                entries.push_back(e);
            }
        }
        for(auto& [a,set]:leases)if(a.op==WSK_VALUE)if(auto l=winner(set,now))
            plan[a.key]={l->owner,nullptr,l->value,1,l->fade,l->order};
        // A single-key edit can deliberately take only part of a group.
        for(auto& e:entries)if(e.type==WSK_LIST_GROUP&&e.selected&&e.matched&&e.status==WSK_OK){
            auto g=named(loaded->groups,e.group);
            if(g==loaded->groups.end())continue;
            auto o=named(g->options,e.option);if(o==g->options.end())continue;
            for(auto& [id,c]:links.at(&*o).keys)if(auto i=plan.find(id);i!=plan.end()&&i->second.channel!=c){
                e.status=WSK_CONFLICT;break;
            }
        }
        // A preset switch can temporarily drop a named group. Report the
        // skipped lease until it expires or a later configuration contains it.
        for(auto& [addr,owners]:leases)if(addr.op==WSK_GROUP){
            auto l=winner(owners,now);
            if(l&&(!loaded||named(loaded->groups,addr.name)==loaded->groups.end())){
                WSK_Entry e{};e.type=WSK_LIST_GROUP;e.selected=1;e.status=WSK_NOT_FOUND;
                put(e.group,addr.name);put(e.option,l->option);put(e.owner,l->owner);entries.push_back(e);
            }
        }
        active=loaded||!leases.empty();
        for(auto& b:blends)if(!b.owner.empty()){active=true;break;}
    }
    Row* mix(U part,U ordinal,RowPose& pose,const RowSettings* edit,T now){
        for(auto& r:rows)if(part==r.part&&ordinal==r.ordinal){
            // The first passive tick always runs the full transition. Later ticks
            // only publish weights that were or are present in this exact row.
            // A releasing blend still has an owner and keeps active true.
            const bool passive=!r.byName.empty()&&!active&&!loaded&&!paused&&!noFaceInput&&
                leases.empty()&&plan.empty()&&(!edit||(edit->manual.empty()&&edit->following.empty()))&&
                pose.weights.size()<(r.end-r.first)/2;
            const bool reuse=passive&&r.passive;
            r.passive=false;
            if(passive){
                if(reuse)for(auto i:r.touched){
                    auto& k=keys[i];k.base=k.current=k.target=k.initial;
                }
                r.touched.clear();
                for(auto& [name,value]:pose.weights){
                    auto found=r.byName.find(name);if(found==r.byName.end())continue;
                    auto i=found->second;auto& k=keys[i];
                    if((k.flags&WSK_MUTED)&&!pose.enabled.contains(name))continue;
                    r.touched.push_back(i);
                    if(reuse)k.base=k.current=k.target=WeightRange{k.low,k.high}.resolve(name,value,pose.extended);
                }
                if(reuse){r.passive=true;return &r;}
            }
            for(U i=r.first;i<r.end;++i){
                auto& k=keys[i];
                if(blocked(k)){
                    k.status=WSK_UNAVAILABLE;
                    continue;
                }
                const bool time=k.flags&WSK_ABSOLUTE;
                float base=time?pose.time:k.initial;
                if(!time)if(auto it=pose.weights.find(k.name);it!=pose.weights.end()&&
                    (!(k.flags&WSK_MUTED)||pose.enabled.contains(k.name)))base=WeightRange{k.low,k.high}.resolve(it->first,it->second,pose.extended);
                k.flags&=~WSK_MANUAL;
                if(edit&&(time?edit->time.has_value():(edit->manual.contains(k.name)||edit->following.contains(k.name))))k.flags|=WSK_MANUAL;
                auto it=plan.find(k.id);Target* aim=it==plan.end()?nullptr:&it->second;
                if(aim&&aim->channel&&aim->channel->signal=="base")aim->value=base*aim->channel->amount+aim->channel->bias;
                if(aim&&aim->channel&&aim->channel->signal=="blink")aim->value=std::max(base,aim->value);
                k.status=paused?WSK_DISABLED:WSK_OK;
                auto& b=blends[i];
                if(paused){b={};k.current=k.target=0;k.owner[0]=0;k.base=base;k.flags&=~WSK_BLENDING;continue;}
                // Keep the lease alive for Follow. Renewals preserve its order,
                // while a changed target takes over from the current slider value.
                if(!panelOrders.empty())if(auto p=panelOrders.find(k.id);p!=panelOrders.end())
                    p->second.resolve(k,edit,aim,b);
                b.apply(k,base,aim,now);
                if(k.flags&WSK_BLENDING)blending=true;
                if(!b.owner.empty()){
                    if(time)pose.time=k.current;
                    else pose.setManual(k.name,k.current);
                }
            }
            r.passive=passive;
            return &r;
        }
        return nullptr;
    }
};
}
