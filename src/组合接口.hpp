#pragma once
#include "分人组合.hpp"
#include "界面偏好.hpp"
#include <cstddef>

namespace sks::combo {
struct Registry {
    std::mutex lock;
    std::map<T,Snapshot> actors;
    Library library;
    fs::path dir;
    S error;
    std::atomic<bool> requested{},rescan{};
    T revision=1,sequence=0,frame=0;
    bool running=false;
    void replace(Library src){
        std::lock_guard guard(lock);
        actors.clear();library=std::move(src);error.clear();++revision;
        if(!library.list.empty())requested=true;
    }
    bool reload(){
        try{replace(loadLibrary(dir));return true;}
        catch(const std::exception& e){std::lock_guard guard(lock);error=e.what();return false;}
    }
    Snapshot* lookup(WSK_Target who){
        auto i=actors.find(who.id);
        return i!=actors.end()&&i->second.actor.target.revision==who.revision?&i->second:nullptr;
    }
    void sweep(){
        std::lock_guard guard(lock);
        if(std::erase_if(actors,[&](auto& q){return q.second.seen!=frame;}))++revision;
    }
};
inline Registry& service(){static Registry r;return r;}
inline T tick(){
#ifdef WSK_FIXTURE
    extern T fixtureTime;
    return fixtureTime;
#else
    return GetTickCount64();
#endif
}
template<class Fn> inline int locked(Fn&& fn)noexcept{
    try{auto& r=service();std::lock_guard guard(r.lock);return fn(r);}catch(...){return WSK_ERROR;}
}
inline T apiRevision()noexcept{
    try{auto& r=service();std::lock_guard guard(r.lock);r.requested=true;return r.running?r.revision:0;}
    catch(...){return 0;}
}
inline int enumerate(WSK_Actor* items,U cap)noexcept{
    return locked([&](Registry& r)->int{
        if(!items&&cap)return WSK_INVALID;
        r.requested=true;
        if(!r.running)return WSK_UNAVAILABLE;
        U i=0;for(auto& [_,a]:r.actors){if(i<cap)items[i]=a.actor;++i;}return int(i);
    });
}
// Supply display metadata only in the caller's copy. IDs and matching stay raw.
inline void describeKey(WSK_Key& out,const labels::Bank& bank){
    if(!labels::header(out.name).empty())out.flags|=WSK_SEPARATOR;
    if(out.alias[0]&&out.category[0])return;
    auto info=bank.describe(out.name);
    if(!out.alias[0]&&!info.zh.empty()){
        put(out.alias,labels::utf(info.zh));
        if(out.alias[0])out.flags|=WSK_TRANSLATED;
    }
    if(!out.category[0])put(out.category,labels::utf(info.category));
}
template<class V> inline int list(WSK_Target t,V* items,U cap)noexcept{
    int result=locked([&](Registry& r)->int{
        if(!items&&cap)return WSK_INVALID;
        auto a=r.lookup(t);if(!a)return WSK_STALE;
        auto& rows=[&]()->auto&{if constexpr(std::is_same_v<V,WSK_Key>)return a->keys;else return a->entries;}();
        if(cap&&!rows.empty())std::copy_n(rows.data(),std::min(size_t(cap),rows.size()),items);
        return int(rows.size());
    });
    if constexpr(std::is_same_v<V,WSK_Key>){
        if(result>0&&items)try{
            auto bank=labels::shared.load();
            for(U i=0;i<std::min(U(result),cap);++i)describeKey(items[i],*bank);
        }catch(...){return WSK_ERROR;}
    }
    return result;
}
inline int getKey(WSK_Target t,U key,WSK_Key* out)noexcept{
    bool found=false;
    int result=locked([&](Registry& r)->int{
        auto a=r.lookup(t);if(!a)return WSK_STALE;
        if(!key||key>a->keys.size())return WSK_NOT_FOUND;
        if(!out)return WSK_INVALID;
        *out=a->keys[key-1];found=true;return out->status;
    });
    if(found)try{describeKey(*out,*labels::shared.load());}catch(...){return WSK_ERROR;}
    return result;
}
inline bool isOwner(const S& owner){return !owner.empty()&&utf8(owner)&&!owner.starts_with('@');}
inline int applyEdit(Snapshot& a,const S& owner,const WSK_Edit& e,WSK_Result& result,T now,bool extended=false){
    S name=readString(e.name),option=readString(e.option);
    if(!utf8(name)||!utf8(option)||!std::isfinite(e.value)||e.curve>WSK_STEP||e.enterMs>60000||
        e.exitMs>60000||e.ttlMs>60000||e.priority>100||e.release>1)return WSK_INVALID;
    // Range is a property of this write, never a second lease or a batch flag.
    // Normalize before release, arbitration, panel handoff and claims.
    const bool extendedValue=e.op==WSK_VALUE_EXT;
    const U op=extendedValue?U(WSK_VALUE):e.op;
    if(op<WSK_VALUE||op>WSK_INPUT)return WSK_INVALID;
    Address id{op,op==WSK_VALUE?e.key:0,(op==WSK_GROUP||op==WSK_INPUT)?name:""};
    if(e.release){
        auto slot=a.leases.find(id);if(slot!=a.leases.end())slot->second.erase(owner);
        return WSK_OK;
    }
    if(a.actor.status<0)return a.actor.status;
    if(a.noFaceInput&&!a.equipment)return WSK_UNAVAILABLE;
    float value=e.value;
    if(op==WSK_VALUE){
        if(!id.key||id.key>a.keys.size())return WSK_NOT_FOUND;
        auto& k=a.keys[id.key-1];
        if(blocked(k)){result.missing=1;return WSK_UNAVAILABLE;}
        value=WeightRange{k.low,k.high}.limit(value,(extended||extendedValue)&&!(k.flags&WSK_ABSOLUTE));
        result.matched=1;
    }else if(op==WSK_PRESET){
        if(std::none_of(a.presets.begin(),a.presets.end(),[&](auto p){return p->name==name;}))return WSK_NOT_FOUND;
        option=name;value=1;
    }else if(op==WSK_GROUP){
        auto p=a.selected(now);if(!p)return WSK_NOT_FOUND;
        auto g=named(p->groups,name);if(g==p->groups.end())return WSK_NOT_FOUND;
        if(!option.empty()){
            auto o=named(g->options,option);if(o==g->options.end())return WSK_NOT_FOUND;
            if(a.noFaceInput&&a.loaded!=p){
                // A preset and an option can arrive in the same batch, before begin().
                for(auto& channel:o->keys){
                    bool found=false;
                    for(auto& k:a.keys){
                        if(!matchesChannel(channel,k))continue;
                        if(!blocked(k)){found=true;break;}
                    }
                    if(found)++result.matched;else ++result.missing;
                }
                if(result.missing&&!result.matched)return WSK_UNAVAILABLE;
            }else
            if(auto i=a.links.find(&*o);i!=a.links.end()){
                result.matched=U(i->second.keys.size());result.missing=i->second.missing+i->second.blocked;
                if(!result.matched&&i->second.blocked)return WSK_UNAVAILABLE;
            }
        }
        if(extended?std::abs(value)>10:WeightRange::beyondUnit(value))return WSK_INVALID;
    }else if(!(name=="combat"||name.starts_with("in."))||std::abs(value)>1e6f)return WSK_INVALID;
    if(a.leases.size()>=4096&&!a.leases.contains(id))return WSK_LIMIT;
    auto& set=a.leases[id];
    if(set.size()>=8&&!set.contains(owner))return WSK_LIMIT;
    auto& l=set[owner];result.value=value;
    // A heartbeat never promotes a losing source, restarts a fade, or rewinds a clip.
    if(!l.order||l.option!=option||l.value!=value||l.priority!=e.priority){
        l.order=++a.serial;l.value=value;l.option=option;l.owner=owner;l.priority=e.priority;
    }
    l.fade={e.enterMs,e.exitMs,e.curve};l.until=now+(e.ttlMs?e.ttlMs:500);
    auto best=winner(set,now);put(result.owner,best->owner);
    if(!a.paused&&id.op==WSK_VALUE&&a.panelHolds(id.key,best->order)){
        result.owner[0]=0;return WSK_CONFLICT;
    }
    if(best!=&l)return WSK_CONFLICT;
    if(a.paused)return WSK_DISABLED;
    return result.missing?WSK_PARTIAL:WSK_PENDING;
}
inline int submitEdits(const char* sender,WSK_Target who,const WSK_Edit* edits,U count,WSK_Result* results,bool extended)noexcept{
    return locked([&](Registry& r)->int{
        S owner=readString(sender);if(!isOwner(owner)||!count||count>2048||!edits||!results)return WSK_INVALID;
        auto a=r.lookup(who);T now=tick();
        if(a)a->expire(now);
        int status=WSK_OK;
        for(U i=0;i<count;++i){
            auto& out=results[i];out={};
            out.status=a?applyEdit(*a,owner,edits[i],out,now,extended):WSK_STALE;
            if(out.status<0||out.status>=WSK_PARTIAL)status=WSK_PARTIAL;
        }
        return a?status:WSK_STALE;
    });
}
inline int submit(const char* sender,WSK_Target who,const WSK_Edit* edits,U count,WSK_Result* results)noexcept{
    return submitEdits(sender,who,edits,count,results,false);
}
inline int keep(const char* sender,WSK_Target who,U ttl,bool release)noexcept{
    return locked([&](Registry& r)->int{
        S owner=readString(sender);
        if(!isOwner(owner)||ttl>60000)return WSK_INVALID;
        if((!release||who.id||who.revision)&&!r.lookup(who))return WSK_STALE;
        T now=tick();bool found=false;
        for(auto& [id,a]:r.actors)if(!who.id||who.id==id){
            a.expire(now);
            for(auto& [_,set]:a.leases)if(auto i=set.find(owner);i!=set.end()){
                found=true;
                if(release)set.erase(i);else i->second.until=now+(ttl?ttl:500);
            }
        }
        return found||release?WSK_OK:WSK_NOT_FOUND;
    });
}
inline int rescan()noexcept{
    return locked([](Registry& r)->int{
        if(!r.running)return WSK_UNAVAILABLE;
        r.rescan=true;r.requested=true;return WSK_PENDING;
    });
}
inline int claims(WSK_Target t,WSK_Claim* items,U cap)noexcept{
    return locked([&](Registry& r)->int{
        if(!items&&cap)return WSK_INVALID;
        auto a=r.lookup(t);if(!a)return WSK_STALE;
        T now=tick();U count=0;
        for(auto& [id,set]:a->leases){
            auto best=winner(set,now);
            for(auto& [name,l]:set)if(l.until>now){
                if(count<cap){
                    auto& item=items[count];item={};item.op=id.op;item.key=id.key;
                    put(item.name,id.op==WSK_PRESET?l.option:id.name);
                    put(item.owner,name);put(item.option,l.option);item.value=l.value;
                    item.remainingMs=U(l.until-now);item.priority=l.priority;
                    item.status=&l!=best?WSK_CONFLICT:a->paused?WSK_DISABLED:
                        l.order>a->applied?WSK_PENDING:WSK_OK;
                    if(item.status==WSK_OK&&id.op==WSK_VALUE&&a->panelHolds(id.key,l.order))item.status=WSK_CONFLICT;
                    if(item.status==WSK_OK&&id.op==WSK_GROUP)
                        for(auto& e:a->entries)if(e.type==WSK_LIST_GROUP&&id.name==e.group)item.status=e.status;
                    if(item.status==WSK_OK&&id.op==WSK_PRESET&&a->audition)item.status=WSK_CONFLICT;
                }
                ++count;
            }
        }
        return int(count);
    });
}
inline int readSignals(WSK_Target t,WSK_Signal* items,U cap)noexcept{
    return locked([&](Registry& r)->int{
        if(!items&&cap)return WSK_INVALID;
        auto a=r.lookup(t);if(!a)return WSK_STALE;
        for(U i=0;i<cap&&i<SignalCount;i++){
            items[i]={i,U(a->available[i]),a->values[i]};put(items[i].name,signalSpecs[i].name);
        }
        return SignalCount;
    });
}
inline int weightRange(int mode)noexcept{
    if(mode < -1||mode>2)return WSK_INVALID;
    int current=skin::appearance.chooseWeightRange(mode,true);
    return current<0?WSK_UNAVAILABLE:current;
}
inline const WSK_API* table(U abi,U size)noexcept{
    static const WSK_API api{WSK_ABI,sizeof(WSK_API),
        WSK_RAW|WSK_TIME|WSK_SELECTION|WSK_LEASES|WSK_PER_ACTOR|WSK_SIGNALS|WSK_INSPECT|WSK_NPC_EQUIPMENT|WSK_INDEPENDENT_FACE|
        WSK_EXTENDED_VALUE|WSK_WEIGHT_RANGE,0,
        sizeof(WSK_Actor),sizeof(WSK_Key),sizeof(WSK_Entry),sizeof(WSK_Edit),sizeof(WSK_Result),sizeof(WSK_Target),
        apiRevision,enumerate,list<WSK_Key>,list<WSK_Entry>,getKey,submit,
        [](const char* o,WSK_Target t,U ttl){return keep(o,t,ttl,false);},
        [](const char* o,WSK_Target t){return keep(o,t,0,true);},rescan,sizeof(WSK_Claim),sizeof(WSK_Signal),claims,readSignals,
        weightRange};
    // Preserve every legacy prefix. The optional pointer must fit in full.
    constexpr auto prefix=offsetof(WSK_API,weightRange);
    return abi==WSK_ABI&&(size<=prefix||size==sizeof(api))?&api:nullptr;
}
}
