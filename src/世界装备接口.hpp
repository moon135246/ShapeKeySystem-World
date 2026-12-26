#pragma once
#include "模型部位.hpp"
#include <windows.h>
#include <d3d12.h>
#include <d3d11.h>
#include <cstdint>
#include <cstring>
#include <cmath>
#include "角色场景.hpp"
#include "原生表情.hpp"
#include "猎人眼睑.hpp"
#include "运行状态.hpp"
#include "姿态发布检查.hpp"
#include "NPC表情.hpp"
#include <vector>
#include <chrono>

namespace sks {
// Steam 421810, x64. Type identities and resource sizes were measured in the running game.
// The queue belongs to the renderer of the same swap chain used for the game window.
template<class T> T field(uintptr_t base, size_t offset) {
    T x; memcpy(&x,reinterpret_cast<const void*>(base+offset),sizeof x); return x;
}
struct Equipped {uintptr_t actor{},part{},backing{};bool empty=false;char path[256]{}; uintptr_t model{}; ID3D12Resource* resource{}; uint64_t va{}; unsigned size{};ActorRef owner{};
    // Non-owning identities. Acquire references only from the live draw context.
    ID3D11Buffer* vertex11{};
    ID3D11Buffer* index11{};
    unsigned indexBytes11{};
    uintptr_t rows{},indices{},controller{},work{};bool loading{};
    npc::Attachment attachment{};
    uintptr_t placeholder{},placeholderModel{},mountRig{},mountType{};
    unsigned mountCount{};
    const char* rendered()const{return attachment.part?attachment.render.data():path;}
    bool masked()const{return attachment.part&&std::strcmp(path,rendered())!=0;}
};
// Controller is the primary owner. The verified armor table is useful during
// controller reconstruction and in avatar contexts that expose only armor.
inline uintptr_t playerPart(uintptr_t actor,unsigned slot,bool& viaArmor){
    viaArmor=false;
    if(!actor||slot>=5)return 0;
    auto ctrl=field<uintptr_t>(actor,0x126c8);
    if(ctrl&&field<uintptr_t>(ctrl,0x60)==actor){
        if(auto part=field<uintptr_t>(ctrl,0x70+slot*0x80))return part;
    }
    auto armor=field<uintptr_t>(actor,0xc928);
    constexpr unsigned offsets[]={0x300,0,0x80,0x100,0x180};
    viaArmor=armor&&field<uintptr_t>(armor,0)==actor;
    return viaArmor?field<uintptr_t>(armor,offsets[slot]):0;
}
inline bool armorPath(const char* path,unsigned slot){
    constexpr const char* folders[]={"\\helm\\mod\\","\\body\\mod\\","\\arm\\mod\\","\\wst\\mod\\","\\leg\\mod\\"};
    return slot<5&&(!_strnicmp(path,"pl\\f_equip\\",11)||!_strnicmp(path,"pl\\m_equip\\",11))&&
           strstr(path,folders[slot])!=nullptr;
}
inline uintptr_t playerFace(uintptr_t actor){
    if(!actor)return 0;
    auto ctrl=field<uintptr_t>(actor,0x126c8);
    if(ctrl&&field<uintptr_t>(ctrl,0x60)==actor)
        if(auto face=field<uintptr_t>(ctrl,0x70+7*0x80))return face;
    // +0x300 can also be a helmet. Accept only a native face model here.
    const auto armor=field<uintptr_t>(actor,0xc928);
    if(!armor||field<uintptr_t>(armor,0)!=actor)return 0;
    auto face=field<uintptr_t>(armor,0x300);
    auto model=face?field<uintptr_t>(face,0x2a0):0;
    if(!model)return 0;
    const auto path=reinterpret_cast<const char*>(model+12);
    if(strnlen_s(path,256)>=256)return 0;
    auto name=strrchr(path,'\\');
    if(!name||(_strnicmp(name+1,"f_face",6)&&_strnicmp(name+1,"m_face",6)))return 0;
    return face;
}
// HelmFace leaves a placeholder in slot 0, but the actual draw owner
// is the face unit. Only accept an unambiguous pair on the same controller.
// Disk decoding and all GPU checks still run on the worker, never here.
inline bool faceHelmPair(Equipped& out,uintptr_t& part,uintptr_t& model){
    const char* placeholder=reinterpret_cast<const char*>(model+12);
    if(_strnicmp(placeholder,"pl\\HelmFace\\empty_helm",sizeof("pl\\HelmFace\\empty_helm")))return false;
    auto ctrl=field<uintptr_t>(out.actor,0x126c8);
    if(!ctrl||field<uintptr_t>(ctrl,0x60)!=out.actor||field<uintptr_t>(ctrl,0x70)!=part)return false;
    auto face=field<uintptr_t>(ctrl,0x70+7*0x80);
    if(!face||face==part)return false;
    // Steam 421810 uFacialModel / uPlFace, same owner field as HunterFace.
    auto type=field<uintptr_t>(face,0)-reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if(type!=npc::genericFace&&type!=npc::storyFace)return false;
    if(field<uintptr_t>(face,npc::faceOwnerOffset(type))!=out.actor||!(field<unsigned char>(face,12)&14)||
       !field<uintptr_t>(face,0x4a8))return false;
    auto actual=field<uintptr_t>(face,0x2a0);
    if(!actual||actual==model)return false;
    const auto count=field<unsigned>(face,0x4a0);
    const auto skeleton=field<uintptr_t>(actual,0xa8);
    if(!count||count>1024||!skeleton||count!=field<unsigned>(actual,0xb0))return false;
    auto path=reinterpret_cast<const char*>(actual+12);
    if(strnlen_s(path,sizeof out.path)>=sizeof out.path||!armorPath(path,0))return false;
    const char* folder=strstr(path,"\\helm\\mod\\");
    const char* name=folder+sizeof("\\helm\\mod\\")-1;
    if(folder==path+11||strchr(name,'\\')||strchr(path,'/')||strchr(path,':')||strstr(path,"..")||
       _strnicmp(name,path[3]=='f'||path[3]=='F'?"f_helm":"m_helm",6)||!name[6])return false;
    // Check both ends of the pair again after reading the rig. A pose
    // buffer can rotate without a costume change, so never pin its address.
    if(field<uintptr_t>(out.actor,0x126c8)!=ctrl||field<uintptr_t>(ctrl,0x70)!=part||
       field<uintptr_t>(ctrl,0x70+7*0x80)!=face||field<uintptr_t>(part,0x2a0)!=model||
       field<uintptr_t>(face,0x2a0)!=actual)return false;
    out.placeholder=part;out.placeholderModel=model;
    out.mountRig=skeleton;out.mountType=type;out.mountCount=count;
    part=out.part=face;model=actual;
    return true;
}
// Native facial models are also independent draw owners. Never infer ownership
// from a costume number, the hunter's sex, or the shared model pointer alone.
inline bool independentFaceMount(Equipped& out,uintptr_t part,uintptr_t model){
    auto ctrl=field<uintptr_t>(out.actor,0x126c8);
    if(!ctrl||field<uintptr_t>(ctrl,0x60)!=out.actor||field<uintptr_t>(ctrl,0x70+7*0x80)!=part)return false;
    auto type=field<uintptr_t>(part,0)-reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if(type!=npc::genericFace&&type!=npc::storyFace)return false;
    if(field<uintptr_t>(part,npc::faceOwnerOffset(type))!=out.actor||!(field<unsigned char>(part,12)&14)||
       !field<uintptr_t>(part,0x4a8))return false;
    auto count=field<unsigned>(part,0x4a0);
    auto rig=field<uintptr_t>(model,0xa8);
    if(!count||count>1024||!rig||count!=field<unsigned>(model,0xb0))return false;
    if(field<uintptr_t>(out.actor,0x126c8)!=ctrl||field<uintptr_t>(ctrl,0x70+7*0x80)!=part||
       field<uintptr_t>(part,0x2a0)!=model)return false;
    out.controller=ctrl;out.mountRig=rig;out.mountType=type;out.mountCount=count;
    return true;
}
inline bool equipped(const ActorRef& owner,unsigned slot, Equipped& out,const npc::Attachment* wear=nullptr) {
    __try {
        auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        if(slot>=modelSlots||!presentActor(owner))return false;
        auto actor=owner.actor;
        out.owner=owner;out.actor=actor;out.placeholder=out.placeholderModel=out.mountRig=out.mountType=0;out.mountCount=0;
        if(slot==faceSlot&&owner.nonPlayer()){out.empty=true;return false;}
        // 421810 hunter work is part of World, independent of World Makeover.
        // Never require its cosmetic IDs. They can arrive minutes after the
        // actual attachment. Positive loading evidence invalidates the route.
        if(owner.peer()){
            out.work=field<uintptr_t>(actor,0x12610);
            if(out.work&&(field<uintptr_t>(out.work,8)!=actor||field<unsigned char>(out.work,0x2a0))){
                out.loading=true;return false;
            }
        }
        bool viaArmor=false;
        if(owner.nonPlayer()){
            if(!wear||!wear->part){out.empty=true;return false;}
            if(!npc::attached(worldScene(),actor,*wear))return false;
            out.attachment=*wear;
        }
        auto part=out.part=owner.nonPlayer()?wear->part:slot==faceSlot?playerFace(actor):playerPart(actor,slot,viaArmor);
        if(!part&&!viaArmor){
            auto ctrl=field<uintptr_t>(actor,0x126c8);
            out.empty=ctrl&&field<uintptr_t>(ctrl,0x60)==actor;
            return false;
        }
        if(out.work&&part){
            auto ctrl=field<uintptr_t>(actor,0x126c8);
            if(!(field<unsigned char>(part,12)&14)||(viaArmor&&ctrl&&field<uintptr_t>(ctrl,0x60)==actor)){
                out.loading=true;return false;
            }
        }
        auto res=part?field<uintptr_t>(part,0x2a0):0;
        if(!res){out.empty=!part;return false;}
        if(owner.nonPlayer()&&res!=wear->model)return false;
        if(slot==0&&!owner.nonPlayer()&&!viaArmor)faceHelmPair(out,part,res);
        auto path=owner.nonPlayer()?wear->logical.data():reinterpret_cast<const char*>(res+12);
        auto n=strnlen_s(path,sizeof out.path);
        if(!n||n==sizeof out.path)return false;
        memcpy(out.path,path,n+1);
        if(slot==faceSlot){
            if(!independentFacePath(out.path)){out.empty=true;return false;}
            if(!independentFaceMount(out,part,res))return false;
        }
        if(viaArmor&&!armorPath(out.path,slot)){out.empty=true;return false;}
        out.model=res;out.rows=field<uintptr_t>(res,0xc8);out.indices=field<uintptr_t>(res,0x108);
        if(slot!=faceSlot)out.controller=owner.nonPlayer()?owner.character.units:viaArmor?field<uintptr_t>(actor,0xc928):field<uintptr_t>(actor,0x126c8);
        auto vb=field<uintptr_t>(res,0x110);
        if(!vb||field<uintptr_t>(vb,0)!=base+0x354d158)return true;
        auto backing=out.backing=field<uintptr_t>(vb,0x60);
        if(!backing)return true;
        if(field<uintptr_t>(backing,0)==base+0x35455a8){
            auto ib=out.indices?field<uintptr_t>(out.indices,0x60):0;
            if(!ib||field<uintptr_t>(ib,0)!=base+0x35455f0)return true;
            auto size=field<unsigned>(backing,0x10);
            if(!size||size!=field<unsigned>(res,0x100))return true;
            out.size=size;out.indexBytes11=field<unsigned>(ib,0x10);
            out.vertex11=field<ID3D11Buffer*>(backing,0x18);
            out.index11=field<ID3D11Buffer*>(ib,0x18);
            return true;
        }
        if(field<uintptr_t>(backing,0)!=base+0x3539948)return true;
        auto size=field<unsigned>(backing,0x10);
        if(!size||size!=field<unsigned>(res,0x100))return true;
        out.va=field<uint64_t>(backing,0x40);out.size=size;
        out.resource=field<ID3D12Resource*>(backing,0x20);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool sameResource(const Equipped& a,const Equipped& b){
    return a.placeholder==b.placeholder&&a.placeholderModel==b.placeholderModel&&
           a.mountRig==b.mountRig&&a.mountCount==b.mountCount&&a.mountType==b.mountType&&
           a.owner==b.owner&&a.actor==b.actor&&a.part==b.part&&a.model==b.model&&a.backing==b.backing&&
           a.controller==b.controller&&a.work==b.work&&a.rows==b.rows&&a.indices==b.indices&&a.resource==b.resource&&
           a.vertex11==b.vertex11&&a.index11==b.index11&&a.indexBytes11==b.indexBytes11&&a.size==b.size&&a.va==b.va&&!strcmp(a.path,b.path)&&a.attachment==b.attachment;
}
inline bool stillEquipped(unsigned slot,const Equipped& e){
    Equipped current{};return equipped(e.owner,slot,current,&e.attachment)&&sameResource(current,e)&&presentActor(e.owner);
}
inline ID3D12Resource* retainBuffer(unsigned slot,const Equipped& e) {
    __try {
        if(!stillEquipped(slot,e))return nullptr;
        ID3D12Resource* resource=nullptr;
        if(FAILED(e.resource->QueryInterface(IID_PPV_ARGS(&resource))))return nullptr;
        if(!stillEquipped(slot,e)){resource->Release();return nullptr;}
        return resource;
    } __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
// 421810 selects a different swap-chain array for DX11. Never infer the
// game API from loaded DLLs (the mirror and Hub also have DX11 devices).
inline IDXGISwapChain* swapIdentity11(uintptr_t expected=0) noexcept {
    __try {
        auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        auto singleton=field<uintptr_t>(base,0x51c4480);
        if(!singleton||field<uintptr_t>(singleton,0)!=base+0x31e2e70)return nullptr;
        auto renderer=field<uintptr_t>(singleton,0x78);
        if(!renderer||(expected&&renderer!=expected)||field<uintptr_t>(renderer,0x1470))return nullptr;
        auto count=field<unsigned>(renderer,0x14a0);
        return count&&count<=8?field<IDXGISwapChain*>(renderer,0x1488):nullptr;
    } __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
inline ID3D12CommandQueue* queueIdentity() noexcept {
    __try {
        auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        auto singleton=field<uintptr_t>(base,0x51c4480);
        if(!singleton||field<uintptr_t>(singleton,0)!=base+0x31e2e70)return nullptr;
        auto renderer=field<uintptr_t>(singleton,0x78);
        if(!renderer||!field<uintptr_t>(renderer,0x1470))return nullptr;
        return field<ID3D12CommandQueue*>(renderer,0x20);
    } __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
inline ID3D12CommandQueue* renderQueue(){
    __try {
        auto queue=queueIdentity();
        ID3D12CommandQueue* result=nullptr;
        if(!queue||FAILED(queue->QueryInterface(IID_PPV_ARGS(&result))))return nullptr;
        // Validate the interface but retain the exact renderer queue. A proxy
        // may hand out a different interface for QI. Never submit on that alias.
        if(!result)return nullptr;
        if(result!=queue){queue->AddRef();result->Release();}
        if(queue!=queueIdentity()){queue->Release();return nullptr;}
        return queue;
    } __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
inline bool nativeMotion(const ActorRef& owner,unsigned& id,float& frame) {
    __try {
        auto actor=presentActor(owner)?owner.actor:0;
        auto layer=actor?field<uintptr_t>(actor,0x468):0;
        if(!layer)return false;
        id=field<unsigned>(layer,0xe9c4);frame=field<float>(layer,0x10c);
        float last=field<float>(layer,0x114);
        return id<=0x7fffffff && std::isfinite(frame)&&std::isfinite(last)&&frame>=0&&frame<=last+1&&last>0&&presentActor(owner);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Steam 421810 native face. Use local poses because the displayed helmet can
// hide the original face. Skeleton indices vary; resolve each ID and its parent.
struct FaceCenters {
    NeutralProgress calibration{};
    std::array<NeutralAxis,10> neutral{};
    std::array<std::array<NeutralAxis,12>,2> expressionNeutral{};
    std::array<NeutralAxis,3> mouthCenter{};
    template<typename Fn> void axes(Fn f){
        for(auto& a:neutral)f(a);
        for(auto& group:expressionNeutral)for(auto& a:group)f(a);
        for(auto& a:mouthCenter)f(a);
    }
};
struct FacePose : FaceCenters {
    ActorRef source{};
    struct Identity {
        uintptr_t actor{},face{},model{},skeleton{},pose{};unsigned count{};
        bool operator==(const Identity&) const=default;
        bool sameRig(const Identity& b) const {
            return actor==b.actor&&face==b.face&&model==b.model&&skeleton==b.skeleton&&count==b.count;
        }
    };
    struct Joint {std::array<float,4> q;std::array<float,3> xyz;};
    using Snapshot=std::array<Joint,119>; // native face IDs 300 through 418
    using Clock=std::chrono::steady_clock;
    Identity rig{};
    std::array<int,119> index{},parent{};
    std::vector<std::array<unsigned char,192>> buffer;
    Snapshot first{},current{},pendingPose{},confirmedPose{};
    // Separate neutral history for explicit control.txt ranges in native units.
    FaceCenters originalCenters{};
    RawFace original{};
    eyelids::Settings eyeSettings{};
    eyelids::Map eyeMap{};
    eyelids::Stamp firstEyes{};
    eyelids::Sample lids{};
    bool eyeLayout=false;
    npc::FaceLayout npcRig{};
    npc::Calibration npcScale{};
    uint64_t changes{},computations{},lastChange{},lastSample{},generation{};
    bool hasConfirmed{};
    PivotGuard pivots{};
    static constexpr unsigned pivotIds[]={314,327,340,373,418};
    PivotMask present{};std::array<Point3,5> bind{};
    PivotMask atBind(const Snapshot& snapshot,std::array<Point3,5>& values) const {
        PivotMask mask;
        for(unsigned i=0;i<5;++i){
            values[i]=snapshot[pivotIds[i]-300].xyz;
            if(present[i]&&nearPoint(values[i],bind[i],.00001f))mask.set(i);
        }
        return mask;
    }
    float strength=1;RawFace accepted{};Clock::time_point lastAccepted{};
    uint64_t mismatches=0,holds=0,commits=0,resetReads=0,blockedPivots=0;
    mutable uint64_t updatingReuses=0;
    void resetNeutral(){
        neutral={};expressionNeutral={};mouthCenter={};accepted={};lastAccepted={};
        originalCenters={};original={};lids={};confirmedPose={};
        calibration={};if(source.nonPlayer()&&npcRig.compatible)npcScale.reset();
        lastChange=lastSample=0;hasConfirmed=false;++generation;
    }
    static Identity identityOf(const ActorRef& source) {
        Identity s;
        s.actor=presentActor(source)?source.actor:0;
        s.face=source.nonPlayer()?(s.actor?source.character.face:0):playerFace(s.actor);
        s.model=s.face?field<uintptr_t>(s.face,0x2a0):0;
        if(!s.model||(source.nonPlayer()&&s.model!=source.character.faceModel))return {};
        s.count=field<unsigned>(s.face,0x4a0);
        if(source.nonPlayer()&&(s.count>255||field<unsigned>(s.model,0xb0)!=s.count))return {};
        s.skeleton=field<uintptr_t>(s.model,0xa8);s.pose=field<uintptr_t>(s.face,0x4a8);
        return s.count&&s.count<=1024&&s.skeleton?s:Identity{};
    }
    Identity identity()const{return identityOf(source);}
    static bool currentOwner(const ActorRef& actor,const Identity& expected){
        if(!expected.face)return true;
        __try{return expected.sameRig(identityOf(actor));}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    void attach(const Identity& s){
        npcRig={};npcScale={};
        eyeLayout=false;eyeSettings={};eyeMap={};
        resetNeutral();index.fill(-1);parent.fill(-1);buffer.resize(s.count);
        bool unique=true;unsigned heads=0;
        for(unsigned i=0;i<s.count;++i){
            unsigned id=field<uint16_t>(s.skeleton,24*i);
            if(id==4)++heads;
            if(id<300||id>418)continue;
            if(index[id-300]>=0)unique=false;
            unsigned p=field<uint8_t>(s.skeleton,24*i+2);
            index[id-300]=int(i);
            if(p<s.count)parent[id-300]=field<uint16_t>(s.skeleton,24*p);
        }
        if(source.nonPlayer()){
            npcRig.check(index,parent,unique&&heads==1);
            if(s.face==s.actor&&!npcRig.feline)npcRig.compatible=false;
            if(npcRig.compatible){
                npcScale.feline=npcRig.feline;
                if(npcRig.feline)npcScale.hinge=field<Point3>(s.pose,192*index[399-300]+0x60);
                for(unsigned i=0;i<npcScale.rest.size();++i){
                    int j=index[npcScale.id(i)-300];
                    npcScale.rest[i]=field<Point3>(s.pose,192*j+0x60);
                }
                if(!npcScale.reset())npcRig.compatible=false;
            }
        }
        eyeLayout=!source.nonPlayer()&&unique&&heads==1&&
            parent[21]==314&&parent[25]==314&&parent[34]==327&&parent[38]==327;
        present.reset();pivots={};pendingPose={};
        for(unsigned i=0;i<5&&!npcRig.flat;++i){
            int j=index[pivotIds[i]-300];if(j<0)continue;
            present.set(i);bind[i]=field<Point3>(s.pose,192*j+0x60);
        }
        first={};current={};rig=s;
    }
    bool copyPose(uintptr_t pose,Snapshot& snapshot){
        // Copy the live publication in one pass, then extract immutable locals.
        memcpy(buffer.data(),reinterpret_cast<const void*>(pose),buffer.size()*sizeof(buffer[0]));
        for(size_t i=0;i<index.size();++i)if(index[i]>=0){
            const auto& bytes=buffer[index[i]];
            memcpy(snapshot[i].q.data(),bytes.data()+0x70,16);
            memcpy(snapshot[i].xyz.data(),bytes.data()+0x90,12);
            if(source.nonPlayer()){
                // A re-used publication can have the same byte count but
                // a different bone order, or contain a partially reset pose.
                uint32_t id{};memcpy(&id,bytes.data()+0xa0,sizeof id);
                if(id!=300u+i)return false;
                const auto& j=snapshot[i];
                float norm=0;for(float c:j.q)norm+=c*c;
                if(!(norm>.9f&&norm<1.1f))return false;
                for(float c:j.xyz)if(!(std::abs(c)<40.f))return false;
            }
        }
        return true;
    }
    float position(unsigned id,unsigned p,unsigned axis) const {
        if(source.nonPlayer()?!npcRig.parentMatches(id,parent[id-300],p):parent[id-300]!=int(p))return NAN;
        float v=current[id-300].xyz[axis];return std::abs(v)<40.f?v:NAN;
    }
    bool eyeDirection(unsigned id,unsigned p,float (&v)[3]) const {
        if(source.nonPlayer()?!npcRig.parentMatches(id,parent[id-300],p):parent[id-300]!=int(p))return false;
        auto q=current[id-300].q;
        auto [x,y,z,w]=q;float norm=x*x+y*y+z*z+w*w;
        if(!(norm>.9f&&norm<1.1f))return false;
        v[0]=2*(x*z+w*y)/norm;v[1]=2*(y*z-w*x)/norm;v[2]=1-2*(x*x+y*y)/norm;
        return v[2]>.5f;
    }
    bool eyeStamp(const Identity& s,eyelids::Stamp& stamp)const noexcept{
        __try{return readEyeStamp(s,stamp);}
        __except(EXCEPTION_EXECUTE_HANDLER){stamp={};return false;}
    }
    bool readEyeStamp(const Identity& s,eyelids::Stamp& stamp)const{
        if(!eyeLayout){stamp={};return true;}
        if(s.model&&s.pose&&s.face&&s.actor){
            const auto* path=reinterpret_cast<const char*>(s.model+12);
            const std::string_view name(path,strnlen_s(path,256));
            if(independentFacePath(name)&&!name.ends_with("000")){
                Equipped live{};live.actor=s.actor;
                if(!independentFaceMount(live,s.face,s.model)||live.mountRig!=s.skeleton||live.mountCount!=s.count)return false;
                eyelids::Four restLids{};
                for(unsigned j=0;j<4;++j){
                    const int row=index[eyelids::bones[j]-300];
                    if(row<0||unsigned(row)>=s.count)return false;
                    restLids[j]=field<float>(s.pose,192*row+0x64);
                }
                stamp={};stamp.config=eyelids::dedicatedSettings(restLids);
                return true;
            }
        }
        return eyelids::capture({sizeof(eyelids::Request),1,s.actor,s.face,s.model,s.skeleton,s.pose,s.count,0},stamp,source.preview());
    }
    // Present only data that already passed both reads. The provider can
    // start the next animation update even between GPU staging and drawing.
    // Do not let a busy writer drop the whole outfit back to its basis.
    bool canPresentFace(const Identity& s)const{
        if(!s.sameRig(rig))return false;
        eyelids::Stamp now;
        if(eyeStamp(s,now))return now.config==eyeSettings;
        if(!s.pose||!hasConfirmed||!accepted.valid.any()||!now.updatingTarget(eyeSettings))return false;
        const auto age=Clock::now()-lastAccepted;
        if(age<Clock::duration::zero()||age>std::chrono::milliseconds(64))return false;
        ++updatingReuses;
        return true;
    }
    static eyelids::Four heights(const Snapshot& frame){
        return {frame[21].xyz[1],frame[25].xyz[1],frame[34].xyz[1],frame[38].xyz[1]};
    }
    bool prepareEyes(const Identity& s){
        if(!eyeStamp(s,firstEyes))return false;
        auto& next=firstEyes.config;
        if(next!=eyeSettings){
            resetNeutral();pivots={};pendingPose={};eyeMap={};
            if(next.enabled()){
                auto transform=eyelids::Map::prepare(next.actual,next.reference);
                if(!transform)return false;
                eyeMap=*transform;
            }
            eyeSettings=next;
        }
        return true;
    }
    bool stableEyes(const Identity& s,const eyelids::Stamp& before,const Snapshot& pose)const{
        eyelids::Stamp after;
        return eyeStamp(s,after)&&before.matches(after,heights(pose))&&after.config==eyeSettings;
    }
    bool busy()const{return calibration.busy()||(!eyeMap.identity&&originalCenters.calibration.busy());}
    static void gaze(RawFace& r,const float (&a)[3],const float (&b)[3]){
        float x=a[0]+b[0],y=a[1]+b[1],z=a[2]+b[2];
        constexpr float degrees=57.2957795f;
        float yaw=std::atan2(x,z)*degrees,pitch=std::atan2(y,std::hypot(x,z))*degrees;
        r.set(GazeLeft,yaw);r.set(GazeRight,-yaw);r.set(GazeUp,pitch);r.set(GazeDown,-pitch);
    }
    void eyeSignals(RawFace& r,bool left,unsigned id,unsigned parentId)const{
        float direction[3];
        if(!eyeDirection(id,parentId,direction))return;
        constexpr float degrees=57.2957795f;
        float yaw=std::atan2(direction[0],direction[2])*degrees;
        float pitch=std::atan2(direction[1],std::hypot(direction[0],direction[2]))*degrees;
        r.set(left?EyeYawPosL:EyeYawPosR,yaw);r.set(left?EyeYawNegL:EyeYawNegR,-yaw);
        r.set(left?EyePitchPosL:EyePitchPosR,pitch);r.set(left?EyePitchNegL:EyePitchNegR,-pitch);
    }
#include "艾露表情.inc"
    void measure(RawFace& r,bool changed){
        if(source.nonPlayer()&&npcRig.feline){measureOtomo(r,changed);return;}
        const eyelids::Four y{position(321,314,1),position(325,314,1),position(334,327,1),position(338,327,1)};
        lids={y,y};
        if(!eyeMap.identity){
            auto corrected=eyeMap.apply(y);
            if(!corrected)return;
            lids=*corrected;
            original={};measureDomain(original,changed,y,originalCenters);
            originalCenters.axes([&](auto& a){originalCenters.calibration.settling|=a.moving;});
        }
        measureDomain(r,changed,lids.reference,*this);
        if(eyeMap.identity)original=r;
    }
    void measureDomain(RawFace& r,bool changed,const eyelids::Four& y,FaceCenters& centers){
        float l=y[0]-y[1],right=y[2]-y[3];
        float jaw=position(381,373,1)-position(388,373,1);
        if(source.nonPlayer())npcScale.adapt(l,right,jaw,changed);
        r.set(BlinkL,l);r.set(BlinkR,right);r.set(Open,jaw);
        float a[3],b[3];
        if(eyeDirection(315,314,a)&&eyeDirection(328,327,b))gaze(r,a,b);
        centers.calibration.advance(r,changed);
        if(source.nonPlayer())centers.calibration.settling|=npcScale.moving();
        centers.axes([&](auto& a){a.begin(centers.calibration);});
        float lipX=.5f*(position(381,373,0)+position(388,373,0));
        centers.mouthCenter[0].measure(r,lipX,LipLeft,LipRight);
        centers.mouthCenter[1].measure(r,.5f*(position(381,373,1)+position(388,373,1)),LipUp,LipDown);
        centers.mouthCenter[2].measure(r,position(388,373,1),ChinUp);
        for(int side=0;side<2;++side){
            bool left=side==0;unsigned corner=left?384:385;
            float outer=.5f*(position(left?306:312,418,1)+position(left?307:311,418,1));
            auto* axis=centers.neutral.data()+side*5;
            axis[0].measure(r,outer,left?BrowUpL:BrowUpR,left?BrowDownL:BrowDownR);
            axis[1].measure(r,position(left?308:310,418,1)-outer,left?InnerUpL:InnerUpR,left?InnerDownL:InnerDownR);
            axis[2].measure(r,position(corner,373,1),left?SmileL:SmileR,left?FrownL:FrownR);
            float width=(position(corner,373,0)-lipX)*(left?1.f:-1.f);
            axis[3].measure(r,width,left?WideL:WideR,left?NarrowL:NarrowR);
            float inward=(position(309,418,0)-position(left?308:310,418,0))*(left?1.f:-1.f);
            axis[4].measure(r,inward,left?BringL:BringR);
            auto& detail=r.detail[side];auto& base=centers.expressionNeutral[side];
            detail.upper=base[0].centered(y[side*2]);
            detail.lower=base[1].centered(y[side*2+1]);
            detail.cheekUp=base[2].centered(position(left?363:368,4,1));
            // Upper/mid cheek lifts during a smile; the lower cheek expands
            // diagonally out and forward on the authored puff target.
            unsigned cheek=left?366:371;
            detail.cheekOut=base[3].centered(.55f*(left?1.f:-1.f)*position(cheek,4,0)+.45f*position(cheek,4,2));
            float seam=position(left?382:380,373,1)-position(left?387:389,373,1);
            detail.lipPress=-base[4].centered(seam);
            detail.lipForward=base[5].centered(.5f*(position(left?382:380,373,2)+position(left?387:389,373,2)));
            unsigned upperLip=left?382:380,lowerLip=left?387:389;
            base[6].measure(r,position(upperLip,373,1),left?UpperLipL:UpperLipR);
            base[7].measure(r,-position(lowerLip,373,1),left?LowerLipL:LowerLipR);
            base[8].measure(r,-position(upperLip,373,2),left?RollTopL:RollTopR);
            base[9].measure(r,-position(lowerLip,373,2),left?RollBottomL:RollBottomR);
            base[10].measure(r,position(left?348:354,340,1),left?SneerL:SneerR);
            base[11].measure(r,-position(corner,373,2),left?DimpleL:DimpleR);
            r.set(left?CheekLiftL:CheekLiftR,detail.cheekUp);
            r.set(left?CheekInL:CheekInR,-detail.cheekOut);
            r.set(left?LidLiftL:LidLiftR,detail.lower);
            eyeSignals(r,left,left?315:328,left?314:327);

        }
    }
    // Idle peers still check the 119 actual local transforms on every worker
    // tick. A cheap match is never published as a newly confirmed sample.
    bool unchanged(Identity& who)const{
        __try{
            if(!hasConfirmed||!accepted.valid.any()||busy()||pivots.pending.any())return false;
            auto s=identity();
            if(s!=rig||!s.pose)return false;
            eyelids::Stamp before;
            if(!eyeStamp(s,before)||before.config!=eyeSettings)return false;
            for(size_t i=0;i<index.size();++i)if(index[i]>=0){
                auto p=reinterpret_cast<const unsigned char*>(s.pose)+192*index[i];
                if(source.nonPlayer()&&field<uint32_t>(reinterpret_cast<uintptr_t>(p),0xa0)!=300u+i)return false;
                if(memcmp(p+0x70,confirmedPose[i].q.data(),16)||memcmp(p+0x90,confirmedPose[i].xyz.data(),12))return false;
            }
            if(!stableEyes(s,before,confirmedPose)||identity()!=s)return false;
            who=s;return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool hold(const Identity& s,RawFace& out){
        const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-lastAccepted).count();
        strength=holdStrength(lastAccepted!=Clock::time_point{}&&canPresentFace(s),age);
        if(strength>0){out=accepted;++holds;return out.valid.any();}
        return false;
    }
    // In a group, all pose reads finish before any local expression upload.
    // The owner can share a face model and skeleton, never a live pose buffer.
    Identity pending{};
    Clock::time_point primed{};
    void prime(){
        pending={};primed={};
        __try{
            auto s=identity();
            if(!s.face||!s.pose)return;
            if(!s.sameRig(rig))attach(s);
            if(source.nonPlayer()&&!npcRig.compatible)return;
            if(!prepareEyes(s)||!copyPose(s.pose,first))return;
            if(identity()==s){pending=s;primed=Clock::now();}
        }__except(EXCEPTION_EXECUTE_HANDLER){pending={};}
    }
    Identity liveIdentity()const{
        __try{return identity();}
        __except(EXCEPTION_EXECUTE_HANDLER){return {};}
    }
    bool sample(RawFace& out,bool staged=false,bool* retry=nullptr){
        strength=1;
        auto s=identity();
        if(!s.face){rig={};resetNeutral();return false;}
        if(!s.pose){if(!s.sameRig(rig)){rig={};resetNeutral();return false;}return hold(s,out);}
        if(!s.sameRig(rig))attach(s);
        if(source.nonPlayer()&&!npcRig.compatible)return false;
        if(staged&&(pending!=s||primed==Clock::time_point{}||Clock::now()-primed>std::chrono::milliseconds(60))){
            if(retry){*retry=true;return false;}
            return hold(s,out);
        }
        for(int attempt=0;attempt<(staged?1:2);++attempt){
            if(!staged&&(!prepareEyes(s)||!copyPose(s.pose,first))){++mismatches;continue;}
            std::array<Point3,5> values;
            if((atBind(first,values)&pivots.learned).any())++resetReads;
            if(!staged)Sleep(2);
            auto end=identity();
            if(!s.sameRig(end)){rig={};resetNeutral();return false;}
            if(!end.pose)return hold(end,out);
            if(end.pose==s.pose){
                if(copyPose(end.pose,current)&&!memcmp(first.data(),current.data(),sizeof(first))&&
                   stableEyes(end,firstEyes,current)&&identity()==end){
                    bool changed=false;auto rest=atBind(current,values);
                    bool moving=pivots.pending.any()&&memcmp(current.data(),pendingPose.data(),sizeof(current))!=0;
                    if(!pivots.accept(present,rest,values,moving,GetTickCount64(),changed)){
                        pendingPose=current;++blockedPivots;continue;
                    }
                    if(changed)resetNeutral();
                    if(source.nonPlayer()){
                        // Flat rigs lack all five hunter pivots. An exact simultaneous
                        // reset of all ten anchors is not a blink. Reject a transient
                        // bind publication and use the existing short hold/fade.
                        if(npcRig.flat&&npcScale.atRest(current)){
                            if(npcScale.animated){++blockedPivots;continue;}
                        }else npcScale.animated=true;
                    }
                    const auto tick=GetTickCount64();
                    const bool different=!hasConfirmed||memcmp(current.data(),confirmedPose.data(),sizeof(current))!=0;
                    if(different){confirmedPose=current;++changes;lastChange=tick;}
                    if(different||busy()){
                        out={};measure(out,different);++computations;
                        axes([&](auto& a){calibration.settling|=a.moving;});
                        accepted=out;
                    }else out=accepted;
                    hasConfirmed=true;rig=end;lastSample=tick;lastAccepted=Clock::now();++commits;
                    return out.valid.any();
                }
            }
            ++mismatches;s=end;
        }
        auto currentId=identity();
        if(!currentId.sameRig(rig)){rig={};resetNeutral();return false;}
        if(retry){*retry=true;return false;}
        return hold(currentId,out);
    }
    bool finish(RawFace& out,bool* retry){
        __try{return sample(out,true,retry);}
        __except(EXCEPTION_EXECUTE_HANDLER){rig={};resetNeutral();out={};return false;}
    }
    bool read(RawFace& out){
        __try{return sample(out);}
        __except(EXCEPTION_EXECUTE_HANDLER){rig={};resetNeutral();out={};return false;}
    }
};
}
