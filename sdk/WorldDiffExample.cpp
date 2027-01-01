// Win64 example. No game offsets, injection or link dependency on WorldShapeKeys.dll.
// In a plugin call FindShapeKeys() on a normal update, and retry if it returns null.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "WorldShapeKeys.h"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <stdexcept>
#include <thread>
#include <atomic>
static const WSK_API* FindShapeKeys(){
    HMODULE h=GetModuleHandleW(L"WorldShapeKeys.dll");
    if(!h)return nullptr;
    auto query=reinterpret_cast<WSK_GetAPI>(GetProcAddress(h,WSK_EXPORT_NAME));
    constexpr uint32_t required=offsetof(WSK_API,weightRange); // through signals
    auto api=query?query(WSK_ABI,required):nullptr;
    return api&&api->abi==WSK_ABI&&api->size>=required&&api->keySize==sizeof(WSK_Key)&&
        api->actorSize==sizeof(WSK_Actor)&&api->entrySize==sizeof(WSK_Entry)&&api->editSize==sizeof(WSK_Edit)&&
        api->targetSize==sizeof(WSK_Target)&&api->resultSize==sizeof(WSK_Result)?api:nullptr;
}
static constexpr char source[]="WorldDiff.Example";
static WSK_Edit value(uint32_t id,float x){
    WSK_Edit e{};e.op=WSK_VALUE;e.key=id;e.value=x;e.priority=25;e.ttlMs=1000;
    e.enterMs=200;e.exitMs=400;e.curve=WSK_SMOOTH;return e;
}
static WSK_Edit selectGroup(const char* name,const char* option,float strength=1){
    WSK_Edit e=value(0,strength);e.op=WSK_GROUP;
    strcpy_s(e.name,name);strcpy_s(e.option,option);return e;
}
// Example: resolve an exact, persistable selector. Skip ambiguous rows.
// Also compare actor/record/token and attachment/model with the current WorldDiff instance.
static uint32_t resolve(const WSK_API* api,WSK_Target t,uint32_t part,const char* path,
                        const char* signature,const char* name){
    int n=api->keys(t,nullptr,0);if(n<=0)return 0;
    std::vector<WSK_Key> keys(n);if(api->keys(t,keys.data(),n)!=n)return 0;
    uint32_t result=0;
    for(auto& k:keys)if(k.part==part&&!strcmp(k.path,path)&&!strcmp(k.signature,signature)&&!strcmp(k.name,name)){
        if(result||k.flags&WSK_AMBIGUOUS)return 0;
        result=k.id;
    }
    return result;
}
#ifdef WSK_EXAMPLE_TEST
#define REQUIRE(x) do{if(!(x))throw std::runtime_error("line " #x);}while(0)
static bool closeTo(float x,float y){return fabsf(x-y)<.0001f;}
using Advance=int(*)(uint32_t,uint32_t);
int wmain(int argc,wchar_t** argv){
    try{
        REQUIRE(!FindShapeKeys());
        if(argc<2)return 2;
        auto lib=LoadLibraryW(argv[1]);REQUIRE(lib);
        auto query=(WSK_GetAPI)GetProcAddress(lib,WSK_EXPORT_NAME);REQUIRE(query);
        auto api=FindShapeKeys();REQUIRE(api&&(api->features&127u)==127u);
        REQUIRE(!query(0,sizeof(WSK_API))&&!query(WSK_ABI,api->size+1));
        REQUIRE(api->actors(nullptr,0)==WSK_UNAVAILABLE&&!api->revision());
        auto step=(Advance)GetProcAddress(lib,"FixtureStep");
        if(!step){puts("PASS production DLL: absent, late load, ABI, waiting for game (no test export)");return 0;}
        REQUIRE(step(1,0)==0);
        WSK_Actor actors[5]{};REQUIRE(api->actors(actors,5)==5);
        WSK_Target t=actors[0].target;
        auto key=[&](unsigned id,unsigned index=0){
            WSK_Key k{};REQUIRE(api->get(actors[index].target,id,&k)>=0);return k;
        };
        auto one=[&](WSK_Edit e,const char* owner=source,unsigned index=0){
            WSK_Result r{};api->submit(owner,actors[index].target,&e,1,&r);return r.status;
        };
        auto frame=[&](unsigned ms=0,unsigned mode=0){REQUIRE(step(ms,mode)==0);};
        WSK_Signal inputs[128]{};
        REQUIRE(api->signals(t,inputs,128)>=89&&strcmp(inputs[0].name,"blink_L")==0);
        auto clothing=key(1);REQUIRE(resolve(api,t,2,"pl/test",clothing.signature,"size")==1);
        REQUIRE(key(1).low==-1&&key(1).high==2&&closeTo(key(1).base,.2f));
        REQUIRE(key(4).part==4&&key(5).flags&WSK_ABSOLUTE&&key(5).current==13);
        REQUIRE(!strcmp(key(1).alias,"Fit")&&api->catalog(t,nullptr,0)>=5);
        auto g=selectGroup("Style","Winter");g.enterMs=0;g.exitMs=0;
        REQUIRE(one(g)==WSK_PENDING);frame();
        REQUIRE(closeTo(key(1).current,1)&&closeTo(key(2).current,.75f)&&closeTo(key(4).current,.25f));
        REQUIRE(key(3).current==.8f); // blink remains automatic
        auto zero=value(1,0);zero.enterMs=zero.exitMs=0;
        REQUIRE(one(zero)==WSK_PENDING);frame();
        REQUIRE(key(1).current==0&&key(2).current==.75f&&!strcmp(key(1).owner,source));
        zero.release=1;one(zero);frame();REQUIRE(key(1).current==1);
        g.option[0]=0;one(g);frame();REQUIRE(closeTo(key(1).current,.2f));
        WSK_Entry cat[32]{};int n=api->catalog(t,cat,32);bool explicitOff=false;
        for(int i=0;i<n;i++)if(cat[i].type==WSK_LIST_GROUP&&cat[i].selected&&!cat[i].option[0])explicitOff=true;
        REQUIRE(explicitOff);
        g.release=1;one(g);frame();REQUIRE(closeTo(key(1).current,.4f));
        g=selectGroup("Style","Lost");REQUIRE(one(g)==WSK_PARTIAL);
        api->release(source,t);frame();
        puts("PASS preset, unselected, explicit off, group, zero, release, missing, same-name exception, blink");
        WSK_Edit batch[]={value(1,1.4f),value(5,0),value(999,.1f)};
        WSK_Result result[3]{};
        REQUIRE(api->submit(source,t,batch,3,result)==WSK_PARTIAL&&result[2].status==WSK_NOT_FOUND);
        frame();frame(100);
        REQUIRE(closeTo(key(1).current,.9f)&&closeTo(key(5).current,6.5f));
        one(batch[0]);api->renew(source,t,1000);frame(100);
        REQUIRE(closeTo(key(1).current,1.4f)&&closeTo(key(5).current,0));
        auto reverse=value(1,.4f);one(reverse);frame();frame(100);REQUIRE(closeTo(key(1).current,.9f));
        one(batch[0]);frame();REQUIRE(closeTo(key(1).current,.9f));frame(100);REQUIRE(closeTo(key(1).current,1.15f));
        auto weak=value(1,-.5f);weak.priority=10;weak.enterMs=0;weak.exitMs=0;
        REQUIRE(one(weak,"Other")==WSK_CONFLICT);frame();REQUIRE(!strcmp(key(1).owner,source));
        WSK_Claim claims[8]{};int count=api->claims(t,claims,8);bool blocked=false;
        for(int i=0;i<count;i++)if(!strcmp(claims[i].owner,"Other"))blocked=claims[i].status==WSK_CONFLICT;
        REQUIRE(blocked);
        api->release(source,t);frame();REQUIRE(!strcmp(key(1).owner,"Other"));
        frame(400);REQUIRE(closeTo(key(5).current,13));frame(600);REQUIRE(closeTo(key(1).current,.4f));
        puts("PASS raw batch, absolute 13/0, partial, renewal, reversal, owner conflict, release 400ms, TTL");
        for(unsigned i=0;i<5;i++){
            auto e=value(1,float(i)*.25f);e.enterMs=0;e.exitMs=0;REQUIRE(one(e,source,i)==WSK_PENDING);
        }
        frame();for(unsigned i=0;i<5;i++)REQUIRE(closeTo(key(1,i).current,float(i)*.25f));
        REQUIRE(api->release(source,{})==WSK_OK);frame();
        WSK_Edit cfg=value(0,0);cfg.op=WSK_PRESET;cfg.enterMs=cfg.exitMs=0;strcpy_s(cfg.name,"Action");
        REQUIRE(one(cfg)==WSK_PENDING);frame();frame(50);
        REQUIRE(closeTo(key(1).current,.5f));frame(1,1);REQUIRE(closeTo(key(1).current,-.5f));
        frame(1,2);REQUIRE(closeTo(key(1).current,.75f));
        frame(1,3);REQUIRE(closeTo(key(1).current,.9f));
        auto in=cfg;in.op=WSK_INPUT;strcpy_s(in.name,"in.touch");in.value=.625f;one(in);frame();
        REQUIRE(closeTo(key(2).current,.625f));
        in.value=.75f;one(in);frame();REQUIRE(closeTo(key(2).current,.75f));
        api->release(source,t);frame();
        puts("PASS same model on 5 actors, timed clip, hp, hurt, motion, input, preset switch");
        auto before=api->revision();
        REQUIRE(api->rescan()==WSK_PENDING);frame();REQUIRE(api->revision()!=before);
        REQUIRE(one(value(1,.9f))==WSK_STALE&&api->keys(t,nullptr,0)==WSK_STALE);
        REQUIRE(api->actors(actors,5)==5);REQUIRE(closeTo(key(1).current,.4f));
        std::atomic<bool> bad{false};
        std::thread poll([&]{for(int i=0;i<3000;i++){
            WSK_Key out{};if(api->get(actors[0].target,1,&out)!=0)bad=true;}});
        for(int i=0;i<500;i++){one(value(1,.2f));frame(1);}
        poll.join();REQUIRE(!bad);
        frame(0,4);REQUIRE(api->actors(nullptr,0)==0&&api->renew(source,actors[0].target,500)==WSK_STALE);
        puts("PASS old handles, rescan, concurrent poll, actor departure");
        return 0;
    }catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}
}
#endif
