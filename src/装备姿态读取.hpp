#pragma once
#include "世界装备接口.hpp"
#include "本机差分读取.hpp"
namespace sks::mirror {
struct PoseReader {
    struct Ref {
        uintptr_t actor{},part{},model{},skeleton{},meshes{},pose{};
        unsigned count{},rows{};
        bool owner{};
        bool operator==(const Ref&)const=default;
    };
    using Refs=std::array<Ref,slots>;
    std::shared_ptr<const Outfit> layout;
    Refs last{};
    DiffView visibility;
    LightHistory lighting;
    uint64_t changes{},lastGeneration{},lastReload{},lastGood{};
    void release(){
        lighting={};
        if(layout||visibility.file){layout.reset();visibility.close();lastGood=0;last={};}
    }
    using EmptyQuads=std::array<EmptyQuad,slots>;
    static bool refs(const Equipped* all,Refs& refs,Origin& origin,const EmptyQuads& emptyQuads){
        __try{
            auto actor=presentActor(all[1].owner)&&!all[1].owner.peer()?all[1].actor:0;
            if(!actor)return false;
            auto armor=field<uintptr_t>(actor,0xc928);
            constexpr unsigned offsets[]={0x300,0,0x80,0x100,0x180};
            origin.position=field<Vec3>(actor,0x160);
            origin.x=field<float>(actor,0x190);origin.z=field<float>(actor,0x198);
            if(!origin.init())return false;
            for(unsigned i=0;i<slots;i++){
                const auto& e=all[i];
                if(!e.model)continue;
                if(e.actor!=actor||e.owner!=all[1].owner||!stillEquipped(i,e))return false;
                auto& r=refs[i];
                r.actor=actor;r.part=e.part;r.model=e.model;
                r.owner=i<armorSlots&&armor&&field<uintptr_t>(armor,0)==actor&&field<uintptr_t>(armor,offsets[i])==r.part;
                r.count=field<unsigned>(e.part,0x4a0);r.pose=field<uintptr_t>(e.part,0x4a8);
                r.skeleton=field<uintptr_t>(e.model,0xa8);r.meshes=field<uintptr_t>(e.model,0xc8);
                r.rows=field<unsigned>(e.model,0xd0);
                if(!r.meshes||!r.rows||r.rows>rowLimit)return false;
                // A placeholder helmet still publishes unused native facial joints, some with NaNs.
                const auto& hint=emptyQuads[i];
                const bool quad=r.rows==1&&matchesEmptyQuad(hint,{reinterpret_cast<const uint8_t*>(r.meshes),80});
                if(quad||(r.rows==1&&field<uint16_t>(r.meshes,2)<=3&&field<unsigned>(r.meshes,32)<=3)){
                    r.count=0;r.pose=0;r.skeleton=0;
                }else if(!r.pose||!r.skeleton||!r.count||r.count>boneLimit)return false;
            }
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static bool describe(const Ref& r,Outfit::Piece& p){
        __try{
            p.bones=r.count;p.rows=r.rows;
            for(unsigned j=0;j<r.count;j++)p.ids[j]=field<uint16_t>(r.skeleton,j*24);
            for(unsigned j=0;j<r.rows;j++){
                p.materials[j]=field<uint16_t>(r.meshes,j*80+6);
                p.groups[j]=field<uint16_t>(r.meshes,j*80+4);
                p.lod[j]=field<uint16_t>(r.meshes,j*80+8);
            }
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static bool matrices(const Ref& r,Matrix* out,bool compare){
        __try{
            for(unsigned j=0;j<r.count;j++){
                auto src=reinterpret_cast<const void*>(r.pose+j*192+32);
                if(compare){if(memcmp(out+j,src,sizeof(Matrix)))return false;}
                else memcpy(out+j,src,sizeof(Matrix));
            }
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    // Steam 421810. Observe the live viewport only. Never install a camera or alter culling.
    static bool mainView(LensSample& out,const Origin& origin){
        __try{
            const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            const auto c=field<uintptr_t>(base,0x51c4400);
            if(!c||field<uintptr_t>(c,0)!=base+0x33f82a8)return false;
            const auto v=c+0x50;
            auto cam=field<uintptr_t>(v,8);
            if(!cam||field<uintptr_t>(v,0)!=base+0x350d160||!field<uint8_t>(v,0x20)||field<uintptr_t>(v,24))return false;
            auto rect=field<RECT>(v,0x28),screen=field<RECT>(c,0x50+8*0x1a0);
            if(rect.left<0||rect.top<0||rect.right>32768||rect.bottom>32768||rect.right<=rect.left||rect.bottom<=rect.top)return false;
            out.x=rect.left;out.y=rect.top;out.w=rect.right-rect.left;out.h=rect.bottom-rect.top;
            out.screenW=screen.left==0&&screen.right>=rect.right&&screen.right<=32768?screen.right:rect.right;
            out.screenH=screen.top==0&&screen.bottom>=rect.bottom&&screen.bottom<=32768?screen.bottom:rect.bottom;
            out.view=field<Matrix>(v,0xa0);out.proj=field<Matrix>(v,0xe0);
            MemoryBarrier();
            if(field<uintptr_t>(base,0x51c4400)!=c||field<uintptr_t>(v,8)!=cam||
               memcmp(&out.view,reinterpret_cast<void*>(v+0xa0),sizeof(Matrix))||
               memcmp(&out.proj,reinterpret_cast<void*>(v+0xe0),sizeof(Matrix)))return false;
            out.position=origin.position;out.cosine=origin.x;out.sine=origin.z;
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static bool captureLights(SceneLight& scene,const LensSample& lens,const ActorRef& owner){
        // Measured on Steam 421810, DX12. The material pass points at the primary scene
        // table. The default CPU CBLightParameters entry is empty on this build.
        __try{
            const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            const auto render=field<uintptr_t>(base,0x51c4480);
            if(!render||field<uintptr_t>(render,0)!=base+0x31e2e70||!presentActor(owner))return false;
            const auto gpu=field<uintptr_t>(render,0x78),table=render+0x64b0;
            if(!gpu||(!field<uintptr_t>(gpu,0x1470)&&!swapIdentity11(gpu)))return false;
            auto view=field<uintptr_t>(table,11*8),screen=field<uintptr_t>(table,12*8);
            auto time=field<uintptr_t>(table,144*8),lights=field<uintptr_t>(table,23*8);
            auto global=field<uintptr_t>(table,433*8);
            if(!screen||!view||!time||!lights||!global)return false;
            if(field<float>(screen,16)!=lens.w||field<float>(screen,20)!=lens.h)return false;
            auto current=field<Matrix>(view,64);
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)
                if(!(std::abs(current.a[i][j]-lens.view.a[i][j])<.16f))return false;
            memcpy(scene.timing,reinterpret_cast<void*>(time),sizeof(scene.timing));
            const unsigned ring=scene.timing[0]%3;
            const auto lp=field<uintptr_t>(gpu,0x1018+ring*8);
            if(!lp)return false;
            scene.data=field<LightData>(lights,0);
            if(!scene.data.count||scene.data.count>256||scene.data.offset>256-scene.data.count)return false;
            size_t bytes=sizeof(Lamp)*scene.data.count;
            auto src=reinterpret_cast<const void*>(lp+sizeof(Lamp)*scene.data.offset);
            memcpy(scene.params.data(),src,bytes);
            memcpy(scene.global,reinterpret_cast<void*>(global),sizeof(scene.global));
            MemoryBarrier();
            return field<uintptr_t>(base,0x51c4480)==render&&field<uintptr_t>(render,0x78)==gpu&&
                   field<uintptr_t>(gpu,0x1018+ring*8)==lp&&field<uintptr_t>(table,23*8)==lights&&
                   field<uintptr_t>(table,144*8)==time&&field<unsigned>(time,0)==scene.timing[0]&&
                   field<uintptr_t>(table,433*8)==global&&!memcmp(scene.global,reinterpret_cast<void*>(global),sizeof(scene.global))&&
                   !memcmp(&scene.data,reinterpret_cast<void*>(lights),sizeof(LightData))&&
                   !memcmp(scene.params.data(),src,bytes)&&presentActor(owner);
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool collect(const Equipped* all,Body& b,uint64_t generation,uint64_t reload,std::span<const KeyedMesh> keyed,bool wantScene=false,const EmptyQuads& emptyQuads={}){
        Refs current{};Origin origin{};
        if(!refs(all,current,origin,emptyQuads))return false;
        bool changed=!layout||last!=current||generation!=lastGeneration||reload!=lastReload||!std::ranges::equal(layout->keyed,keyed);
        if(!changed)for(unsigned i=0;i<slots;i++)if(layout->pieces[i].path!=all[i].path){changed=true;break;}
        if(changed){
            lastGood=0;lighting={};
            auto next=std::make_shared<Outfit>();next->change=++changes;next->keyed.assign(keyed.begin(),keyed.end());
            for(unsigned i=0;i<slots;i++)if(current[i].model){
                auto& p=next->pieces[i];p.path=all[i].path;
                if(!describe(current[i],p))return false;
            }
            layout=next;last=current;lastGeneration=generation;lastReload=reload;
        }
        for(unsigned i=0;i<slots;i++)b.pose[i].resize(current[i].count);
        bool complete=false;
        for(int attempt=0;attempt<3&&!complete;attempt++){
            if(attempt){
                Refs again{};if(!refs(all,again,origin,emptyQuads)||again!=current)return false;
            }
            for(unsigned i=0;i<slots;i++)if(!matrices(current[i],b.pose[i].data(),false))return false;
            MemoryBarrier();
            complete=true;
            for(unsigned i=0;i<slots;i++)if(!matrices(current[i],b.pose[i].data(),true)){complete=false;break;}
            Refs end{};Origin finish{};
            if(!refs(all,end,finish,emptyQuads)||end!=current)return false;
            if(origin.position!=finish.position||origin.x!=finish.x||origin.z!=finish.z)complete=false;
        }
        if(!complete)return false;
        DiffView::Bindings ids{};
        for(unsigned i=0;i<slots;i++){
            const auto& r=current[i];ids[i]={r.model,r.meshes,r.owner};
            for(auto& m:b.pose[i])if(!origin.center(m))return false;
        }
        // A common root catches a partial equipment update even when each individual array was stable.
        const auto& main=b.pose[1];
        if(!main.empty()&&layout->pieces[1].ids[0]==0)for(unsigned i=2;i<armorSlots;i++){
            if(b.pose[i].empty()||layout->pieces[i].ids[0]!=0)continue;
            for(unsigned j=0;j<3;j++)if(std::abs(main[0].a[3][j]-b.pose[i][0].a[3][j])>2.5f)return false;
        }
        // A face has a separate root near the neck. Only the shared head
        // joint (ID 4, not array index 4) is comparable with the body.
        if(!b.pose[faceSlot].empty()){
            auto head=[&](unsigned i)->const Matrix*{
                auto& ids=layout->pieces[i].ids;
                for(size_t j=0;j<b.pose[i].size();++j)if(ids[j]==4)return &b.pose[i][j];
                return nullptr;
            };
            auto a=head(1),f=head(faceSlot);
            if(a&&f)for(unsigned j=0;j<3;j++)if(std::abs(a->a[3][j]-f->a[3][j])>2.5f)return false;
        }
        b.lens.ready=mainView(b.lens,origin)||mainView(b.lens,origin);
        b.lens.position=origin.position;b.lens.cosine=origin.x;b.lens.sine=origin.z;
        if(wantScene&&b.lens.ready){
            auto scene=std::make_shared<SceneLight>();
            for(int i=0;i<3;++i)if(captureLights(*scene,b.lens,all[1].owner)&&scene->valid()){
                b.lighting=std::move(scene);break;
            }
        }
        if(wantScene)lighting.submit(b,layout->change,GetTickCount64());
        else lighting={};
        b.outfit=layout;
        nativeMotion(all[1].owner,b.motion,b.time);
        visibility.sample(b,ids,GetTickCount64());
        lastGood=GetTickCount64();return true;
    }
};
}
