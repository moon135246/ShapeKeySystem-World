// SPDX-License-Identifier: GPL-3.0-only
// Synthetic inputs only. No game process, loader, game files or GPU required.
#define NOMINMAX
#define SKS_EYE_TEST
#include "版本.hpp"
#include "顶点堆.hpp"
#include "世界装备接口.hpp"
#include "表情节拍.hpp"
#include "自动信号.hpp"
#include "自适应表情.hpp"
#include "面板方案.hpp"
#include "表情镜同步.hpp"
#include "镜窗贴图.hpp"
#include "镜窗层级.hpp"
#include "本机差分读取.hpp"
#include "平台接入.hpp"
#include "NPC身份.hpp"
#include "NPC差分.hpp"
#include "组合接口.hpp"
#include "同场表情.hpp"
#include "编辑角色.hpp"
#include <roapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include "键名资源.inc"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <map>
#include <barrier>
#include <thread>

namespace {
using namespace sks;
namespace fs = std::filesystem;

template<class T> void put(Bytes& b, size_t at, T v) {
    if (at + sizeof v > b.size()) b.resize(at + sizeof v);
    std::memcpy(b.data() + at, &v, sizeof v);
}
template<class T> void add(Bytes& b, T v) { put(b, b.size(), v); }
#include "test_eyelids.inc"
#include "test_adaptive.inc"
#include "test_visitors.inc"
#include "test_scene_exit.inc"
#include "test_vertex.inc"
#include "test_placeholder.inc"
#include "test_npc_alias.inc"
void name(Bytes& b, const std::string& s) {
    add(b, uint16_t(s.size()));
    b.insert(b.end(), s.begin(), s.end());
}
template<class F> void rejects(F fn, const char* expected) {
    try { fn(); }
    catch (const std::runtime_error& e) {
        if (std::string_view(e.what()) == expected) return;
        throw;
    }
    throw std::runtime_error(std::string("Expected rejection: ") + expected);
}

#include "test_mirror_textures.inc"

void mirrorLightTest(){
    using namespace sks::mirror;
    Lamp spot{};
    spot.fields[0]=0x01000203;
    const float cone[]={10.f,.7f,5.f};memcpy(spot.fields+1,cone,sizeof cone);
    spot.position[1]=140;spot.position[2]=-100;spot.position[3]=300;
    spot.direction[2]=1;
    spot.color[0]=spot.color[1]=spot.color[2]=100;
    float sh[7][4]{};
    LightPlan plan;
    check(plan.contrast(sh)==0,"dark room with no direct light");
    auto away=spot;away.direction[2]=-1;
    auto distant=spot;distant.position[2]=-500;
    auto sun=spot;sun.fields[0]=0x01000201;
    auto point=spot;point.fields[0]=0x01000202;
    plan.add(0,away,{});plan.add(1,distant,{});plan.add(2,spot,{});plan.add(3,point,{});
    check(plan.count==3&&plan.direct>0&&plan.contrast(sh)==1,"spot cone, range and shadow support");
    plan.prioritize(4);
    check(plan.candidates[0].index==0,"retain order when all lights fit");
    plan.add(4,sun,{});plan.add(5,spot,{});plan.add(6,spot,{});
    plan.prioritize(4);
    const unsigned expected[]={4,2,5,6,0,1};
    check(plan.count==std::size(expected),"unsupported light must not take a shadow tile");
    for(unsigned i=0;i<plan.count;++i)check(plan.candidates[i].index==expected[i],"shadow tile priority");
    for(auto& term:sh)term[3]=plan.direct/300.f;
    check(std::abs(plan.contrast(sh)-.5f)<.001f,"intermediate spotlight contrast");
    for(auto& term:sh)term[3]=plan.direct/100.f;
    check(plan.contrast(sh)==0,"preserve soft fill");
    LightData sky{};
    sky.flags=4;sky.offset=16;sky.primary=17;
    for(auto& term:sky.sh)term[3]=1.f;
    sun.fields[0]=0x1b00ff01;
    const float scale=sky.primaryScale(1,sun);
    check(std::abs(scale-.05f)<.001f&&sky.primaryScale(0,sun)==1,"shadowed sun in a roofed hub");
    sky.primary=1;
    check(sky.primaryScale(1,sun)==scale&&sky.primaryScale(1,spot)==1,"relative index and local light");
    sky.flags=0;
    check(sky.primaryScale(1,sun)==1,"no frame occlusion or projected mask");
    sun.fields[0]|=0x04000000;
    check(sky.primaryScale(1,sun)==scale,"projected primary remains bounded");
    sun.color[0]=sun.color[1]=sun.color[2]=1;
    check(sky.primaryScale(1,sun)==1,"weak sun stays unchanged");
    sun.color[0]=sun.color[1]=sun.color[2]=110;
    plan.observePrimary(sun,scale);
    plan.direct=10;
    check(plan.contrast(sky.sh)==0&&plan.dimSun==0,"sky without strong spots");
    plan.direct=140;
    check(std::abs(plan.contrast(sky.sh)-.475f)<.001f,"local key under sky fill");
    auto dim=[&](float key){
        sun.color[0]=sun.color[1]=sun.color[2]=key;
        plan.observePrimary(sun,scale);
        return plan.dimSun;
    };
    const float night=dim(38),dawn=dim(60),morning=dim(72);
    check(night>.55f&&night<.65f&&dawn>0&&dawn<.12f&&morning==0,"dim sky and dawn transition");
    check(dim(12)==dim(24),"cap low light correction");
    plan.direct=410;
    check(plan.contrast(sky.sh)==1,"strong studio spots");
    std::cout<<"PASS mirror shadow priority, coverage and contrast\n";
}

// One triangle, one mask and two keys. No production asset is embedded.
Bytes triangle(bool relative = true, std::string target = "左眼", float frame = 26.f, uint8_t mode = 0) {
    constexpr size_t table = 320, vb = 400;
    const uint8_t stride=mode?24:12;
    const size_t ib=vb+3*stride,tail=ib+12;
    Bytes file(tail + 24);
    put(file, 0, uint32_t(0x444f4d));
    put(file, 4, uint16_t(237));
    put(file, 8, uint16_t(1));
    put(file, 72, uint64_t(table));
    put(file, 80, uint64_t(vb));
    put(file, 88, uint64_t(ib));
    put(file, 96, uint64_t(tail));
    put(file, table+2, uint16_t(3));
    put(file, table+14, stride);
    put(file, table+32, uint32_t(3));
    put(file, vb+stride, 1.f);
    put(file, vb+2*stride+4, 1.f);
    if(mode){
        put(file,vb+14,int8_t(127));
        put(file,vb+16,int8_t(127));
        put(file,vb+19,int8_t(-127));
    }
    put(file, ib+2, uint16_t(1));
    put(file, ib+4, uint16_t(2));
    Bytes b;
    for (uint32_t v : {1u, 0u, 3u, 2u, 1u, unsigned(relative)}) add(b, v);
    add(b, 13.f);
    if(mode)add(b, mode);
    name(b, "mask");
    for (float value : {0.5f, 0.f, 1.f}) add(b, value);
    for (uint32_t k : {0u, 1u}) {
        name(b, k ? target : "Basis");
        add(b, 0u); add(b, int32_t(k ? 0 : -1));
        for (float v : {k ? frame : 0.f, 0.f, 1.f, 0.f}) add(b, v);
        add(b, uint8_t(0)); add(b, uint8_t(k)); add(b, k);
        if (k) {
            add(b, 0u); add(b, 4.f); add(b, 0.f); add(b, 0.f);
        }
        if(mode){
            add(b,uint8_t(0));add(b,k);
            if(k){
                add(b,0u);add(b,int8_t(127));add(b,int8_t(0));add(b,int8_t(0));
            }
        }
    }
    constexpr char magic[] = "MHWKEYS";
    file.insert(file.end(), std::begin(magic), std::end(magic));
    add(file, mode?2u:1u); add(file, uint64_t(b.size())); add(file, crc32(b));
    file.insert(file.end(), b.begin(), b.end());
    return file;
}

void cinematicTest() {
    constexpr char path[] = R"(npc\npc002\mod\npc002_130\npc002_130)";
    check(npc::sceneNumber(path)==2 && npc::sceneNumber(R"(npc\npc026\mod\npc026)")==26,
          "cinematic body number");
    for (auto p : {R"(npc\npcbs\npcbs002\npcbs002)", R"(npc\npc002\mod\npc022)",
                   R"(npc\npc002\mod\npc002_130\npc002_130_hair)", R"(npc\npc002\mod\npc002_130\npc002_01)"})
        check(!npc::sceneNumber(p), "invalid cinematic body");

    // Unmapped reads fail, including attempts to use ordinary NPC data on a scene actor.
    struct Scene {
        uintptr_t base{0x10000000};
        std::map<uintptr_t,uintptr_t> fields;
        uintptr_t ptr(uintptr_t at) const { return fields.at(at); }
        unsigned word(uintptr_t at) const { return unsigned(ptr(at)); }
        bool is(uintptr_t at,uintptr_t tag) const { return ptr(at)==base+tag; }
    } s;
    constexpr uintptr_t owner=0x10000, other=0x30000, face=0x50000;
    npc::Identity id{};
    id.units=1; id.data=2; id.bodyRig=3; id.faceModel=4; id.bodyCount=171;
    id.actorTag=npc::sceneActor; id.faceTag=npc::sceneFace; id.face=face; id.number=2;
    std::array<char,64> body{};
    std::memcpy(body.data()+12,path,sizeof path);
    std::memcpy(id.bodyName.data(),path,sizeof path);
    id.body=reinterpret_cast<uintptr_t>(body.data());
    auto& m=s.fields;
    m[s.base+npc::managerOffset]=id.units;
    m[owner]=s.base+id.actorTag; m[owner+12]=2; m[owner+0x2a0]=id.body;
    m[owner+0x4a8]=id.data; m[owner+0x4a0]=m[id.body+0xb0]=id.bodyCount;
    m[id.body+0xa8]=id.bodyRig;
    m[face]=s.base+id.faceTag; m[face+12]=2; m[face+0x2a0]=id.faceModel;
    m[face+0xb70]=owner; m[face+0x998]=other;
    check(npc::current(s,owner,id), "cinematic face owner");
    m[face+0x998]=owner; m[face+0xb70]=other;
    check(!npc::current(s,owner,id), "ordinary owner must not substitute");
    m[face+0xb70]=owner; ++m[owner+0x4a8];
    check(!npc::current(s,owner,id), "retired actor pose");
    m[owner+0x4a8]=id.data; body[12+9]='3';
    check(!npc::current(s,owner,id), "reused body resource");
    std::cout << "PASS cinematic NPC identity, owner and lifetime\n";
}

void baseLayerTest(){
    Mesh m{};m.relative=true;m.keys.resize(2);
    auto& k=m.keys[1];k.name="shape";k.value=.3f;k.high=1;k.mask=-1;
    InputPose input;input.mode="auto";input.face=true;input.available.set();
    RowSettings row;row.bindings[k.name]=SmileL;
    Control control;
    auto value=[&]{
        auto p=resolvePose(input,&row,control,0,&m);
        return effectiveWeight(k,p.weights,&p.enabled);
    };
    for(auto [signal,expected]:{std::pair{0.f,.3f},{.25f,.475f},{.5f,.65f},{1.f,1.f},{0.f,.3f}}){
        input.signals[SmileL]=signal;
        check(std::abs(value()-expected)<1e-6f,"automatic expression erased authored shape");
    }
    auto expect=[&](float v){check(std::abs(value()-v)<1e-6f,"wrong expression rest, range or priority");};
    input.signals[FrownR]=1;expect(.3f);
    input.signals[FrownL]=.5f;expect(.15f);
    input.signals[FrownL]=1;expect(0);
    input.available.reset(FrownL);expect(.3f);
    input.available.set();
    for(auto [src,other]:{std::pair{GazeUp,GazeDown},{GazeLeft,GazeRight},{EyePitchPosL,EyePitchNegL},
                           {EyeYawNegR,EyeYawPosR},{HalfL,EyeWideL},{EyeWideR,ShutR},{PressL,Open},
                           {BrowDownR,BrowUpR},{FrownL,SmileL},{PuffR,CheekInR}}){
        row.bindings[k.name]=src;input.signals={};
        input.signals[other]=.5f;expect(.15f);
        input.signals[other]=1;expect(0);
        input.signals[other]=0;expect(.3f);
    }
    row.bindings[k.name]=SmileL;
    input.signals[SmileL]=.5f;
    row.manual[k.name]=0;expect(0);row.manual.clear();expect(.65f);
    control.manual[k.name]=0;input.base[k.name]=0;expect(0);
    control.manual.clear();input.base.clear();
    k.mute=1;expect(.5f);input.signals[SmileL]=0;expect(0);
    k.low=.1f;expect(0);k.mute=0;expect(.3f);k.low=0;
    input.signals[SmileL]=.5f;k.high=3;expect(.65f);
    k.value=1.4f;expect(1.4f);k.value=0;expect(.5f);
    k.value=.2f;k.high=.5f;input.signals[SmileL]=.25f;expect(.35f);
    k.value=0;expect(.25f);input.signals[SmileL]=1;expect(.5f);
    k.value=-.4f;k.low=-1;k.high=1;input.signals[SmileL]=.5f;expect(.3f);
    k.high=-.1f;expect(-.25f);k.high=k.low;expect(-1);
    k.value=.3f;k.low=0;k.high=1;
    input.automatic[k.name]=SmileL;input.base[k.name]=.5f;
    row.bindings.clear();expect(.65f);
    auto inherited=resolvePose(input,nullptr,control,0,&m);
    check(inherited.weights.at(k.name)==value(),"legacy automatic with no profile");
    row.bindings[k.name]=-1;expect(.3f);
    row.bindings[k.name]=SmileL;row.suppressed.insert(k.name);expect(.3f);
    row.suppressed.clear();input.available.reset(SmileL);expect(.3f);
    input.available.set();expect(.65f);
    for(auto mode:{"play","motion","manual"}){
        input.mode=mode;expect(.5f);
    }
    input.mode="auto";
    auto replacement=m;replacement.keys[1].value=.74f;
    check(std::abs(resolvePose(input,&row,control,0,&replacement).weights.at(k.name)-.87f)<1e-6f,"replacement rest");
    expect(.65f);

    // Same vertex, independent body delta and expression, with a 50% mask.
    for(uint8_t version:std::array<uint8_t,2>{0,1}){
        auto geo=decodeModel(triangle(true,k.name,10.f,version)).meshes.at(0);
        geo.keys[1].value=.3f;geo.keys[1].mute=0;geo.keys.push_back(geo.keys[1]);
        auto& body=geo.keys.back();body.name="custom";body.value=.4f;body.rows[0].v={0,2,0};
        body.normals.clear();
        const auto pose=resolvePose(input,&row,control,0,&geo);
        auto vb=evaluate(geo,pose.weights,pose.time,&pose.enabled);
        check(std::abs(at<float>(vb,0)-1.3f)<1e-6f&&at<float>(vb,4)==.4f,"overlapping vertex");
        check(vb==evaluate(geo,{{"shape",.65f},{"custom",.4f}},0),"v1/v2 applied twice");
        auto outfit=std::make_shared<mirror::Outfit>();outfit->pieces[2].rows=1;
        outfit->keyed.push_back({2,0,geo.count,geo.stride,0,version!=0});
        mirror::Body sample;sample.outfit=outfit;
        mirror::ShapePose shape;shape.points=mirror::positions(vb,geo.stride);
        if(version)shape.shading=mirror::shadingStream(vb,geo.stride);
        mirror::Publisher publisher;mirror::Link link;
        std::array<float,3> meters={effectiveWeight(geo.keys[1],pose.weights,&pose.enabled),0,.15f};
        publisher.push(link,{shape},&meters,1,1,mirror::Mode::Automatic,std::move(sample));
        auto frame=link.latest.load();
        check(frame&&frame->eyeAndMouth&&frame->left==meters[0]&&frame->right==0&&frame->jaw==.15f&&
              frame->shapes[0].points==shape.points&&frame->shapes[0].shading==shape.shading,"mirror pose diverged");
    }
    Mesh custom{};custom.relative=true;custom.keys.resize(4);
    RowSettings customRow;
    for(size_t i=1;i<=3;++i){
        auto& meter=custom.keys[i];meter.name="meter"+std::to_string(i);
        meter.high=1;meter.value=.1f*float(i);
        customRow.bindings[meter.name]=int(i-1);
    }
    const auto hud=expressionMeters(custom,&customRow,Control{});
    check(hud[0]==&custom.keys[1]&&hud[1]==&custom.keys[2]&&hud[2]==&custom.keys[3],"custom mirror aliases");
    customRow.manual[hud[0]->name]=0;input.signals[Open]=.5f;
    auto p=resolvePose(input,&customRow,control,0,&custom);
    check(effectiveWeight(*hud[0],p.weights,&p.enabled)==0&&
          std::abs(effectiveWeight(*hud[2],p.weights,&p.enabled)-.65f)<1e-6f,"mirror final values");
    std::cout<<"PASS 0.300 0.475 0.650 1.000 0.300, opposition, ranges, mute, manual, reload and shared vertices\n";
}

#include "test_linked.inc"
#include "test_range.inc"
#include "test_handoff.inc"
#include "test_general.inc"
#include "test_roles.inc"
void templateRestTest(){
    namespace c=catalog;
    size_t profiles=0,bindings=0,curved=0,split=0,meters=0;
    for(const auto& t:c::templates){
        std::vector<std::string_view> names;
        for(int k=t.first;k<t.first+t.count;++k)names.push_back(c::rules[k].name);
        RowSettings row;applyCharacter(row,c::matchNames(names),c::templateIndex(t.id),Control{});
        Mesh m{};m.relative=true;m.keys.resize(2);
        auto& key=m.keys[1];key.high=1;
        size_t before=bindings;
        for(auto& [name,ch]:row.bindings)if(ch>=0){
            ++bindings;key.name=name;key.value=.3f;
            InputPose in;in.mode="auto";in.face=true;in.available.set();
            auto automatic=[&](float tongue=0){return resolvePose(in,&row,Control{},tongue,&m).weights.at(name);};
            check(automatic()==.3f,"neutral template");
            // Exercise one positive input at a time so the reference signal
            // includes each profile's curves, not a guessed raw coefficient.
            bool active=false;
            for(int i=0;i<SignalCount;++i){
                const bool up=i==GazeUp||i==EyePitchPosL||i==EyePitchPosR;
                in.signals={};in.signals[i]=up?.33f:.73f;
                const bool detail=row.character=="mizuki"&&(ch==HalfL||ch==HalfR||ch==SquintL||ch==SquintR);
                if(detail)
                    in.signals[BlinkL]=in.signals[BlinkR]=1; // leave room for lid detail
                const float s=signalValue(ch,in,.52f).value_or(0.f);
                if(!s)continue;
                // A full blink releases the authored half/squint rest.
                const float expected=detail?s:up?.3f+.12f*s/.42f:.3f+.7f*s;
                check(std::abs(automatic(.52f)-expected)<1e-6f,"template gain");
                key.value=0;check(automatic(.52f)==s,"changed zero rest");
                key.value=.3f;active=true;break;
            }
            if(!active){ // Products and thresholds requiring more than one input.
                in.signals={};in.signals[SmileL]=in.signals[SmileR]=in.signals[LidLiftL]=in.signals[LidLiftR]=.5f;
                in.signals[WideL]=in.signals[WideR]=.8f;
                if(row.character=="endfield")in.signals[Open]=.6f;
                in.signals[BlinkL]=in.signals[BlinkR]=in.signals[JoyL]=in.signals[JoyR]=.4f;
                auto s=signalValue(ch,in,0);
                check(s&&*s>0&&std::abs(automatic()-(.3f+.7f*(*s)))<1e-6f,"compound formula");
            }
            if(ch>=c::ruleBase)++curved;
            in.signals={};in.signals[EyePitchPosL]=in.signals[EyePitchPosR]=1;
            if(signalValue(ch,in,0)==1.f){
                in.signals={};in.signals[EyePitchNegL]=.5f;in.signals[EyePitchNegR]=.5f;
                check(std::abs(automatic()-.15f)<1e-6f,"paired eye direction formula");++split;
            }
        }
        if(bindings>before)++profiles;
        Mesh all{};all.relative=true;all.keys.resize(1);
        for(auto name:names)all.keys.emplace_back().name=name;
        auto hud=expressionMeters(all,&row,Control{});
        if(hud[0]&&hud[1]&&hud[2])++meters;
    }
    check(profiles==std::size(c::templates)&&meters==profiles&&split&&curved,"template coverage");
    std::cout<<"PASS authored rest across "<<profiles<<" profiles, "<<bindings<<" mapped keys, "<<curved
             <<" formula bindings, "<<meters<<" mirror sets, "<<split<<" bilateral or per-eye pitch bindings\n";
}

void takeoverRestTest(){
    Mesh m{};m.relative=true;m.materialName="demo";m.keys.resize(2);
    auto& k=m.keys[1];k.high=1;k.name="custom";k.value=.3f;
    RowSettings row;row.bindings[k.name]=Open;
    InputPose input;input.mode="auto";input.face=true;input.available.set();input.signals[Open]=.5f;
    combo::Library lib;
    combo::Snapshot snap;snap.actor.kind=WSK_LOCAL;snap.add(m,2,"pl/test",1,2);snap.initialize(lib,false);
    auto& published=snap.keys.at(0);
    EquippedRow entry{};entry.part=2;entry.id={"pl/test",0};entry.signature=meshSignature(m);entry.mesh=&m;
    snap.actor.status=WSK_OK;
    auto tick=[&](uint64_t now,float expected){
        auto pose=resolvePose(input,&row,Control{},0,&m);
        snap.mix(2,0,pose,&row,now);
        check(published.initial==.3f&&std::abs(published.current-expected)<1e-6f&&
              published.current==pose.weights.at(k.name),"override differs from output");
    };
    tick(1,.65f);
    snap.plan[1]={"WorldDiff",nullptr,0.f,1.f,{0,100,0},1};tick(5,0);
    check(snap.controlledValue(entry,1)==0,"panel missed explicit zero");
    snap.actor.kind=WSK_PEER;check(!snap.controlledValue(entry,1),"stale peer on local panel");snap.actor.kind=WSK_LOCAL;
    check(std::abs(published.base-.65f)<1e-6f,"WSK base lost");
    input.signals[Open]=0;snap.plan.clear();tick(10,0);tick(60,.15f);tick(110,.3f);
    check(!published.owner[0]&&!snap.controlledValue(entry,1),"lease retained");
    combo::Channel channel;snap.plan[1]={"@preset",&channel,.2f,1.f,{},2};tick(120,.2f);
    snap.plan.clear();tick(130,.3f);
    std::cout<<"PASS explicit group, WSK zero and return to live authored rest\n";
}

void npcEquipmentTest(){
    WSK_Actor a{};a.npc=2;
    for(auto kind:{WSK_NPC,WSK_CINEMATIC}){
        a.kind=kind;
        check(combo::npcScope("npc2",a)&&combo::npcScope("npc002",a)&&combo::npcScope("npc0002",a),"NPC decimal scope");
        for(auto s:{"npc","npc0","npc002x","npc-2","npc2.0","npc20","npc4294967298"})
            check(!combo::npcScope(s,a),"malformed/overflow scope");
    }
    a.kind=WSK_PEER;check(!combo::npcScope("npc002",a),"peer scope");
    Mesh cloth{};cloth.materialName="Cape";cloth.ordinal=2;cloth.relative=true;
    cloth.count=3;cloth.indices=3;cloth.keys.resize(2);cloth.keys[0].name="Basis";
    auto& shape=cloth.keys[1];shape.name="Fit";shape.high=1;shape.mask=-1;
    shape.rows.push_back({0,{0,1,0}});
    Mesh face=cloth;face.ordinal=3;face.materialName="Face";face.keys[1].name="eye_close_L";
    Mesh mixed=cloth;mixed.keys.push_back(face.keys.back());
    check(combo::hasEquipment(cloth)&&!combo::hasEquipment(mixed)&&!combo::hasEquipment(face),"face veto");
    Mesh empty=cloth;empty.keys[1].rows.clear();check(!combo::hasEquipment(empty),"empty delta");
    Mesh masked=cloth;masked.keys[1].mask=0;masked.masks={{0,1,1}};
    check(!combo::hasEquipment(masked),"masked out delta");
    combo::Library lib;
    lib.add("WSK1 Gear npc002 * 1\ngroup Demo Set 1 0 0 0\noption Set\nkey 2 * * Fit 0.5\nkey 2 * * eye_close_L 1\n");
    combo::Snapshot snap;snap.actor.kind=WSK_NPC;snap.actor.npc=2;
    snap.add(cloth,2,"pl/test",1,2);snap.add(face,2,"pl/test",1,2);snap.initialize(lib,true);
    check(snap.readyStatus()==WSK_PARTIAL&&snap.keys[0].flags&WSK_EQUIPMENT&&
        snap.keys[1].status==WSK_UNAVAILABLE&&combo::blocked(snap.keys[1]),"key capabilities");
    InputPose input;input.mode="auto";snap.begin(1);snap.planFrame(input,1,-1);
    RowPose bodyPose,facePose;snap.mix(2,2,bodyPose,nullptr,1);snap.mix(2,3,facePose,nullptr,1);
    check(bodyPose.weights.at("Fit")==.5f&&facePose.weights.empty(),"preset filtering");
    WSK_Edit e{};e.op=WSK_VALUE;e.key=2;e.value=1;WSK_Result result{};
    check(combo::applyEdit(snap,"Test",e,result,1)==WSK_UNAVAILABLE&&snap.leases.empty(),"blocked lease");
    e.key=1;result={};check(combo::applyEdit(snap,"Test",e,result,1)==WSK_PENDING,"allowed lease");
    e.op=WSK_VALUE_EXT;e.value=-.5f;e.key=2;result={};
    check(combo::applyEdit(snap,"Test",e,result,1)==WSK_UNAVAILABLE&&result.missing==1,
          "extended edit bypassed NPC face restriction");
    e.key=1;result={};
    check(combo::applyEdit(snap,"Test",e,result,1)==WSK_PENDING&&result.value==-.5f&&snap.leases.size()==1,
          "extended equipment edit or duplicate lease");
    for(bool ambiguous:{false,true}){
        combo::Snapshot none;none.actor.kind=WSK_CINEMATIC;
        if(ambiguous){none.add(cloth,2,"pl/test",1,2);none.add(cloth,2,"pl/test",1,2);}
        else none.add(face,2,"pl/test",1,2);
        none.initialize(lib,true);
        check(none.readyStatus()==WSK_UNAVAILABLE,"invalid equipment admitted");
    }
    check(combo::table(WSK_ABI,sizeof(WSK_API))->features&WSK_NPC_EQUIPMENT,"feature");
    std::cout<<"PASS npc2/npc002, equipment without face, mixed preset, leases, invalid channels\n";
}

void pickerTest() {
    using namespace sks::picker;
    std::string_view previous;
    for(auto& item:names){
        check(item.id>previous&&item.id.starts_with("npc")&&!item.title.empty(),"ordered npc ids");
        check(npcName(unsigned(std::stoi(std::string(item.id.substr(3)))))==item.title,"name index");
        previous=item.id;
    }
    check(std::size(names)>=122&&npcName(708)==L"酒场的活动接待员"&&npcName(714)==L"酒场的船员","gathering hub");
    std::vector<Choice> rows;
    auto add=[&](uint32_t kind,uint32_t npc,uint32_t slot=UINT_MAX){
        auto& c=rows.emplace_back();
        c.actor.kind=kind;c.actor.npc=npc;c.actor.slot=slot;c.actor.target.id=rows.size();
        c.actor.keyCount=501;c.separators=12;
        c.models={"pl/f_equip/pl106_0000/arm/mod/f_arm106_0000"};
    };
    add(WSK_NPC,713);add(WSK_NPC,713);add(WSK_NPC,2);add(WSK_CINEMATIC,2);
    add(WSK_PEER,0,5);add(WSK_PREVIEW,0);add(WSK_LOCAL,0);
    arrange(rows);
    check(rows[0].name==L"我的猎人"&&rows[1].name==L"选档猎人"&&rows[2].name==L"队友 6","actor order");
    check(rows[3].name==L"接待员"&&rows[6].name==L"过场 · 接待员","separate CG");
    check(rows[4].name!=rows[5].name&&rows[4].actor.target.id==1,"distinguish instances");
    check(rows[4].outfit==L"浴场"&&rows[4].count==L"489 个键","keys and costume");
    rows[0].models.push_back("pl/f_equip/pl105_0000/body/mod/f_body105_0000");
    rows[1].models={"plugins/worldmakeover/cache/unknown"};
    rows[2].actor.keyCount=rows[2].times=1;rows[2].separators=0;
    arrange(rows);
    check(rows[0].outfit==L"混搭"&&rows[1].outfit==L"未知装备"&&rows[2].count==L"1 条时间轴","mixed and unknown");
    check(npcName(999)==L"未命名角色 999","unknown NPC");
    std::cout<<"PASS Chinese picker, NPC names, duplicate instances, scene role, peer slot, outfit and key counts\n";
}
void namesTest(const fs::path& output) {
    winrt::init_apartment();
    labels::moduleHandle=GetModuleHandleW(nullptr);
    auto folder=output/(L"names-"+std::to_wstring(GetTickCount64()));
    check(labels::loadTables(folder),"embedded names");
    auto bank=labels::shared.load();
    check(bank->builtin.size()>=4853,"dictionary entries");
    check(bank->describe("node.Anger_____怒__L_LOD1").zh==L"左皱眉"&&
          bank->describe("anger_____怒__L").zh!=L"左皱眉","Mizuki brow vs eyelid");
    check(bank->describe("瞳_上").zh==L"瞳孔上移"&&bank->describe("up_____瞳_上").zh==L"向上看","Mizuki iris alias");
    auto blink=bank->describe("node.Eye_Left_Blink_LOD1");
    check(blink.zh==L"左眼：闭眼"&&blink.raw==L"node.Eye_Left_Blink_LOD1","alias");
    check(bank->describe("ｳｨﾝｸ２右").zh==L"右眼：wink2","width");
    check(bank->describe("=====EYE=====").display(0)==L"眼部","divider");
    check(bank->describe("unlisted_3").display(0)==L"unlisted_3","unknown");
    check(blink.display(1)==blink.raw&&blink.display(2).find(blink.raw)!=std::wstring::npos,"raw mode");
    check(blink.display(0,L"自定义")==L"自定义"&&labels::searchText(blink.search()).find(L"左眼闭眼")!=std::wstring::npos,"search");
    fs::create_directories(folder/"mods/names");fs::create_directories(folder/"user/names");
    std::ofstream(folder/"mods/names/a.json")<<R"({"labels":{"eye_close_L":"作者"}})";
    auto user=folder/"user/names/user.json";
    std::ofstream(user)<<R"({"schema":"sks.names/1","labels":{"eye_close_L":"玩家"}})";
    check(labels::loadTables(folder)&&labels::shared.load()->describe("eye_close_L").zh==L"玩家","override");
    std::ofstream(user)<<"{";
    check(!labels::loadTables(folder)&&labels::shared.load()->describe("eye_close_L").zh==L"玩家","partial file");
    combo::Capture::Weights coeff{};
    const auto& names=combo::Capture::names();
    auto channel=std::find(names.begin(),names.end(),"in.eyeBlinkLeft");
    check(names.size()==52&&channel!=names.end(),"52 inputs");
    coeff[channel-names.begin()]=.83f;
    auto preset=combo::parse("WSK1 t local * 0\ncapture\ngroup g a 1 0 0 0\noption a\nmap -1 * * eye_close_L rig.shinano 1 0 0\n");
    combo::CameraPose camera(coeff);
    check(camera.resolve(preset.groups[0].options[0].keys[0].cameraSlot)==.83f,"phone left");
    check(camera.resolve(catalog::lookup("shinano","eye_close_R"))==0.f,"phone right");
    check(!camera.resolve(catalog::lookup("shinano","eye_halfclose_R")),"missing phone signal");
    std::cout<<"PASS embedded translations, alias, name overrides, partial file and capture rig\n";
}
void mirrorDisplayTest(const fs::path& out){
    using View=mirror::DiffView;
    mirror::Outfit::Piece arm;arm.rows=303;arm.bones=98;arm.path="test-arm";
    View::Binding owner{0x1000,0x2000,true};
    View::Row row{};row.ready=row.hits=row.original=1;row.index=302;
    row.meshCount=arm.rows;row.resource=owner.model;row.query=owner.queries+80ull*row.index;
    strcpy_s(row.path,arm.path.c_str());
    check(arm.rows<=mirror::rowLimit&&View::matches(row,arm,owner,1),"mirror full LOD table");
    mirror::Masks mask;mask.observed.set(row.index);mask.hidden.set(row.index);
    check(!mask.show(302,true)&&mask.show(46,true),"mirror high row not truncated");
    row.index=303;row.query+=80;
    check(!View::matches(row,arm,owner,1),"mirror row past piece");
    row.index=mirror::rowLimit;row.meshCount=arm.rows=row.index+1;row.query=owner.queries+80ull*row.index;
    check(!View::matches(row,arm,owner,1),"mirror row past capacity");
    std::cout<<"PASS mirror 303-row piece, high-index visibility and bounds\n";
    auto config=[&](const char* mode){
        auto path=out/(std::string("mirror-")+mode+".ini");
        std::ofstream file(path);
        file<<"[GraphicsOption]\nScreenMode="<<mode<<"\n[Window]\nPosX=0\n[GraphicsOption]\nScreenMode="<<mode<<"\n";
        file.close();check(bool(file),"mode fixture");return path;
    };
    auto full=config("FullScreen"),borderless=config("Borderless"),window=config("Windowed");
    mirror::FullscreenMirror policy;
    policy.refresh((out/L"missing-settings.ini").c_str(),0);
    check(policy.canShow(nullptr),"missing display preference");
    policy.refresh(full.c_str(),1000);
    check(!policy.canShow(nullptr),"no popup during fullscreen handoff");
    policy.refresh(borderless.c_str(),1100);
    check(!policy.canShow(nullptr),"throttle preference reads");
    policy.refresh(borderless.c_str(),2000);
    check(policy.canShow(nullptr),"borderless mirror remains independent");
    policy.refresh(config("Fullscreen").c_str(),3000);
    check(!policy.canShow(nullptr),"mixed case fullscreen");
    policy.refresh(window.c_str(),4000);
    check(policy.canShow(nullptr),"windowed mirror remains independent");
    std::cout<<"PASS fullscreen mirror handoff, borderless and windowed preferences\n";
}
void shortcutTest(const fs::path& out) {
    namespace ui=platform;
    MSG msg{};
    msg.message=WM_HOTKEY;
    msg.wParam=ui::popupKeyId;
    msg.lParam=MAKELPARAM(0,VK_NEXT);
    check(ui::popupKey==VK_NEXT && std::wstring_view(ui::popupKeyName)==L"PgDn"
          && ui::popupKeyMessage(msg), "standalone Page Down");
    {
        const auto root=out/L"mock-opti";
        fs::create_directories(root);
        auto choose=[&](bool active=true){
            return ui::standaloneShortcuts(root,active).bind([](UINT){return true;});
        };
        auto config=[&](const char* body){
            std::ofstream file(root/L"OptiScaler.ini",std::ios::binary);
            file<<"[Menu]\r\n"<<body;file.close();check(bool(file),"shortcut config");
        };
        config("FpsCycleShortcutKey=auto\r\nShortcutKey=0x2D\r\n");
        check(choose(false)==VK_NEXT&&!ui::optiActive(root),"leftover INI");
        check(choose()==VK_F11&&!ui::popupKeyMessage(msg,VK_F11),"OptiScaler default");
        auto keys=ui::standaloneShortcuts(root,true);
        check(keys.bind([](UINT key){return key!=VK_F11;})==VK_F6&&!keys.contains(VK_F7),"registered F11, leave F7 for Lua");
        check(!keys.contains(VK_NEXT)&&!keys.bind([](UINT){return false;}),"all alternatives unavailable");
        config("FpsCycleShortcutKey=-1\r\n");
        check(choose()==VK_NEXT,"disabled cycle key");
        config("FpsCycleShortcutKey=0x23\r\n");
        check(choose()==VK_NEXT,"rebound cycle key");
        config("OverlayMenu=false\r\n");
        check(choose()==VK_NEXT,"disabled menu");
        config("ShortcutKey=0x7A\r\nFpsCycleShortcutKey=0x22\r\n");
        check(choose()==VK_F6,"avoid conflicting F11");
        config("FpsCycleShortcutKey=0x7A\r\nFpsShortcutKey=22\r\nFGShortcutKey=0x75\r\n");
        check(choose()==VK_F5,"hex key and reserved alternatives");
        config("FpsCycleShortcutKey=0x22\r\nFpsShortcutKey=0x7a\r\nShortcutKey=0x75\r\nFGShortcutKey=0x74\r\n");
        check(choose()==VK_F3,"last alternative");
        MSG alt=msg;alt.lParam=MAKELPARAM(MOD_CONTROL,VK_F11);
        check(ui::popupKeyMessage(alt,VK_F11)&&!ui::popupKeyMessage(alt)&&!ui::popupKeyMessage(alt,0),"alternate hotkey");
        alt.lParam=MAKELPARAM(0,VK_F11);
        check(!ui::popupKeyMessage(alt,VK_F11),"modifier required");
        std::cout<<"PASS OptiScaler shortcut defaults, overrides, modifier and stale messages\n";
    }
    for (const auto other : {VK_F8,VK_HOME,VK_F9,VK_PRIOR}) {
        msg.lParam=MAKELPARAM(0,other);
        check(!ui::popupKeyMessage(msg), "unexpected standalone shortcut");
    }
    msg.lParam=MAKELPARAM(0,VK_NEXT);
    ++msg.wParam;
    check(!ui::popupKeyMessage(msg), "different registration");
    --msg.wParam;
    msg.message=WM_KEYDOWN;
    check(!ui::popupKeyMessage(msg), "ordinary key event");
    ui::Registration r;
    r.poll(0,nullptr,nullptr,nullptr);
    check(r.allowShortcut(), "standalone when Hub absent");
    WphApiV1 api{sizeof(WphApiV1),WPH_ABI_V1,
        [](const WphPluginV1*, WphHandle* h)->WphResult { *h=7; return WPH_OK; },
        [](WphHandle)->WphResult { return WPH_OK; }};
    r.poll(900,&api,[](HWND,void*)->HWND {return nullptr;},nullptr);
    check(!r.allowShortcut() && r.handle==7, "exclusive Hub entry");
    r.recover();
    check(!r.allowShortcut(), "Hub still retiring");
    r.poll(1800,&api,nullptr,nullptr);
    check(!r.handle && r.allowShortcut(), "restore PgDn after retirement");
    r.stop();
    check(!r.allowShortcut(), "no shortcut after shutdown");
    std::cout << "PASS standalone PgDn only, Hub takeover, fallback and shutdown\n";
}

void checksumCacheTest(const fs::path& out){
    const uint8_t known[]={'1','2','3','4','5','6','7','8','9'};
    check(crc32(known)==0xcbf43926u&&crc32({})==0,"IEEE CRC");
    Bytes data(2100);
    for(size_t i=0;i<data.size();i++)data[i]=uint8_t(i*71u+i/9);
    for(unsigned offset=0;offset<16;offset++){
        uint32_t c=~0u;
        for(unsigned n=0;n<2048;n++){
            if(n<33||n>=2032||n%73==0)
                check(crc32(std::span<const uint8_t>(data).subspan(offset,n))==~c,"unaligned CRC");
            c^=data[offset+n];
            for(unsigned j=0;j<8;j++)c=(c>>1)^((c&1)?0xedb88320u:0u);
        }
    }
    auto write=[](const fs::path& path,const Bytes& b){
        std::ofstream file(path,std::ios::binary);
        file.write(reinterpret_cast<const char*>(b.data()),b.size());
        check(bool(file),"write model fixture");
    };
    auto a=out/"synthetic-a.mod3",b=out/"synthetic-b.mod3";
    const auto base=triangle();
    write(a,base);write(b,base);
    ModelCache pool;pool.capacity=2;
    const auto one=pool.reload(a);auto cost=pool.total;
    check(one&&pool.reload(b)==one&&pool.total==cost&&pool.items.size()==1,"one model per content");
    const auto stamp=fs::last_write_time(b);
    auto different=base;put(different,400,1.f);write(b,different);
    fs::last_write_time(b,stamp);
    auto two=pool.reload(b);
    check(two!=one&&pool.reload(a)==one&&pool.total==2*cost,"same stamp replacement and promotion");
    check(pool.reload(a,true)!=one&&pool.items.size()==2&&pool.total==2*cost,"masked isolation");
    check(pool.reload(b)!=two&&pool.items.size()==2,"LRU eviction");
    auto masked=base;put(masked,352,0u);
    check(!pool.loadBytes(true,masked),"empty masked mesh");
    rejects([&]{pool.loadBytes(false,masked);},"invalid draw range");
    auto bad=base;bad.back()^=1;
    rejects([&]{pool.loadBytes(false,bad);},"invalid MHWKEYS length or checksum");
    ModelCache tiny;tiny.limit=cost-1;
    check(tiny.reload(a)&&tiny.items.empty()&&!tiny.total,"oversized model bypass");
    std::cout<<"PASS IEEE CRC tails, cross-path model reuse, hot reload, mode isolation and LRU\n";
}
void indexedVertexTest(){
    auto m=decodeModel(triangle(true,"parent",10.f,1)).meshes.front();
    for(unsigned i=2;i<258;i++){
        auto k=m.keys[1];k.name="index-"+std::to_string(i);
        k.parent=i%3?0:1;k.mute=i%2;k.low=-.4f;k.value=i%19==0?.17f:0;
        k.rows[0].v[0]=float(i)*.017f;
        if(i%7==0)k.rows.clear();
        if(i%5==0){k.staticNormals=true;k.normals.clear();}
        m.keys.push_back(std::move(k));
    }
    m.keys[3].low=.12f;
    auto other=m;other.keys[4].value=.75f;
    auto absolute=decodeModel(triangle(false,"abs",10.f,2)).meshes.front();
    VertexKeys cache;
    Bytes vb;
    auto compare=[&](const Mesh& mesh,const Weights& w,const std::set<std::string>* enabled){
        evaluateInto(vb,mesh,w,5.f,enabled,&cache);
        check(vb==evaluate(mesh,w,5.f,enabled),"indexed vertex output");
    };
    Weights w{{"parent",.75f},{"index-7",.5f},{"index-15",-.5f}};
    std::set<std::string> enabled{"parent","index-3","index-7","index-19"};
    compare(m,w,&enabled);check(cache.index&&cache.index->source==&m,"sparse index active");
    compare(m,w,nullptr);w["parent"]=.1f;enabled.erase("index-7");compare(m,w,&enabled);
    w.erase("index-7");w["index-5"]=1;compare(m,w,&enabled);
    compare(other,w,&enabled);compare(absolute,w,&enabled);compare(m,{},&enabled);
    for(auto& k:m.keys)w[k.name]=.15f;
    check(!cache.select(m,w),"dense fallback");
    compare(m,w,&enabled);compare(m,{},&enabled);
    std::cout<<"PASS indexed defaults, changed names, enabled, parent, masks, normals, dense and absolute\n";
}
void modelTest() {
    const Bytes bytes = triangle();
    const auto model = decodeModel(bytes);
    check(model.meshes.size()==1, "shape mesh");
    const auto& m = model.meshes.front();
    const Weights w{{"左眼", 0.5f}};
    const std::set<std::string> enabled{"左眼"};
    check(evaluate(m,w,0)==m.neutral, "mute");
    check(at<float>(evaluate(m,w,0,&enabled),0)==1.f, "mask");
    check(at<float>(evaluate(m,{{"左眼",2.f}},0,&enabled),0)==2.f, "upper bound");
    auto ordinary = bytes; ordinary.resize(448+24);
    check(decodeModel(ordinary).meshes.empty(), "ordinary MOD3");
    auto invalid = bytes; invalid.back() ^= 1;
    rejects([&]{ decodeModel(invalid); }, "invalid MHWKEYS length or checksum");
    invalid = bytes; put(invalid, 436, uint16_t(3));
    rejects([&]{ decodeModel(invalid); }, "invalid model index");
    rejects([]{ decodeModel(triangle(true, "Basis")); }, "duplicate key");
    rejects([]{ decodeModel(triangle(true, std::string("a\0b",3))); }, "invalid UTF-8 name");
    rejects([]{ decodeModel(triangle(true, "\xff")); }, "invalid UTF-8 name");
    rejects([]{ decodeModel(triangle(false, "eye", 0)); }, "unordered absolute frames");
    std::cout << "PASS MOD3 / MHWKEYS v1, mask, mute, range, invalid inputs\n";
}

void normalTest() {
    const auto relative=decodeModel(triangle(true,"turn",10.f,1)).meshes.at(0);
    const auto absolute=decodeModel(triangle(false,"turn",10.f,2)).meshes.at(0);
    const Weights full{{"turn",1.f}};
    const std::set<std::string> enabled{"turn"};
    check(evaluate(relative,full,0)==relative.neutral,"muted normal");
    auto half=evaluate(relative,full,0,&enabled);
    check(half[12]==90&&half[14]==90&&half[19]==uint8_t(-127),"masked normal or tangent sign");
    check(half==evaluate(absolute,{},5.f),"normal interpolation");
    auto end=evaluate(absolute,{},10.f);
    check(end[12]==127&&end[14]==0&&end[16]==0,"final normal and perpendicular tangent");
    auto fixed=relative;
    fixed.keys[1].staticNormals=true;
    auto out=evaluate(fixed,full,0,&enabled);
    check(out!=fixed.neutral&&!memcmp(out.data()+12,fixed.neutral.data()+12,12),"static normals");
    auto only=relative;
    only.keys[1].rows.clear();
    const auto lit=evaluate(only,full,0,&enabled);
    check(lit!=only.neutral&&!memcmp(lit.data(),only.neutral.data(),12),"normal-only key");
    check(lit[15]==only.neutral[15]&&!memcmp(lit.data()+19,only.neutral.data()+19,lit.size()-19),"immutable vertex fields");
    only.keys[1].mute=0;
    auto child=only.keys[1];child.name="child";child.parent=1;child.normals.clear();
    only.keys.push_back(child);
    const Weights both{{"turn",1.f},{"child",1.f}};
    check(evaluate(only,both,0)==only.neutral,"relative normals cancel");
    only.keys.back().staticNormals=true;
    check(evaluate(only,both,0)==lit,"fixed relative child");
    auto invalid=[](size_t fromEnd,uint8_t byte,const char* why){
        auto b=triangle(true,"turn",10.f,1);
        b[b.size()-fromEnd]=byte;
        auto start=at<uint64_t>(b,96)+48;
        put(b,start-4,crc32(std::span<const uint8_t>(b).subspan(start)));
        rejects([&]{decodeModel(b);},why);
    };
    auto stat=triangle(true,"turn",10.f,1);
    auto start=at<uint64_t>(stat,96)+48;
    stat[start+4+24]=0;
    stat.resize(stat.size()-7);put(stat,stat.size()-4,0u);
    put(stat,start-12,uint64_t(stat.size()-start));
    put(stat,start-4,crc32(std::span<const uint8_t>(stat).subspan(start)));
    const auto staticRow=decodeModel(stat).meshes.at(0);
    check(!staticRow.normalMode&&evaluate(staticRow,full,0,&enabled)==out,"v2 static mesh");
    invalid(3,128,"invalid normal vector");
    invalid(3,69,"invalid normal vector");
    invalid(7,3,"invalid normal index");
    invalid(12,1,"invalid normal count");
    invalid(12,2,"invalid normal count");
    invalid(11,2,"invalid normal count");
    rejects([]{decodeModel(triangle(true,"turn",10.f,3));},"invalid morph normal mode");
    std::cout<<"PASS MHWKEYS v2, masked and static normals, absolute interpolation and tangent sign\n";
}

void timeTest() {
    const auto m = decodeModel(triangle(false)).meshes.at(0);
    InputPose p; p.mode="manual";
    RowSettings edits;
    auto time = [&]{ return resolvePose(p,&edits,Control{},0,&m).time; };
    check(time()==13 && at<float>(evaluate(m,{},time()),0)==2.f, "model time");
    p.hasTime=true; p.absolute=0;
    check(time()==0 && evaluate(m,{},time())==m.neutral, "explicit zero");
    p.absolute=26; edits.time=0.f;
    check(time()==0, "manual zero");
    edits.time.reset();
    check(at<float>(evaluate(m,{},time()),0)==4.f, "last frame");
    std::istringstream script("mode play\nduration 3\nframe 0 0 eye_close_L\nframe 1 1 eye_close_L\nframe 1.2 0 eye_close_L\nframe 3 0 eye_close_L\n");
    const auto ctl=parseControl(script);
    Weights w;
    sample(ctl.tracks,0.5f,w);
    check(w.at("eye_close_L")==0.5f, "interpolation");
    std::istringstream dup("mode play\nframe 0 1 key\nframe 0 0 key\n");
    rejects([&]{ parseControl(dup); }, "invalid timeline");
    std::cout << "PASS absolute time 13 / explicit 0, track interpolation and validation\n";
}

void upwardGazeTest() {
    namespace c = catalog;
    auto equal = [](float x, float y) { return std::abs(x-y) < 0.000002f; };
    for (int channel = 0; channel < SignalCount; ++channel) {
        const auto& spec = signalSpecs[channel];
        const bool up = channel==GazeUp || channel==EyePitchPosL || channel==EyePitchPosR;
        float last = 0.f;
        for (int i = -6000; i <= 6000; ++i) {
            const float angle = i * .01f;
            const float value = defaultSignalWeight(channel,angle);
            if (!up || i<=356)
                check(equal(value,faceWeight(angle,spec.zero,spec.full)), "unrelated signal or small glance");
            else
                check(value>last && value<.42f, "upward gaze lost range");
            last = value;
        }
        if (up) check(equal(defaultSignalWeight(channel,13.f),.37254902f) &&
                      equal(defaultSignalWeight(channel,22.7f),.3937247f), "upward gaze response");
    }

    Mesh face{};face.relative=true;face.keys.resize(2);
    auto& iris=face.keys[1];iris.name="custom_up";iris.high=1;iris.value=.3f;
    RowSettings look;look.bindings[iris.name]=GazeUp;
    InputPose probe;probe.mode="auto";probe.face=true;probe.available.set();
    auto read=[&]{return resolvePose(probe,&look,Control{},0,&face).weights.at(iris.name);};
    probe.signals[GazeUp]=defaultSignalWeight(GazeUp,13.f);
    std::cout<<"Automatic up with rest 0.3 at 13 degrees: "<<read()<<"\n";
    check(equal(read(),.3f+.12f*probe.signals[GazeUp]/.42f),"upward gaze exceeded remaining travel");
    for(int ch:{GazeUp,EyePitchPosL,EyePitchPosR}){
        look.bindings[iris.name]=ch;probe.signals={};
        for(float rest:{0.f,.08f,.3f,.42f,.65f}){
            iris.value=rest;
            float last=rest;
            for(float angle:{0.f,1.2f,3.56f,6.f,13.f,22.7f,60.f}){
                const float signal=defaultSignalWeight(ch,angle);
                probe.signals[ch]=signal;
                float value=read();
                check(equal(value,rest+std::max(.42f-rest,0.f)*signal/.42f)&&
                      value>=last&&value<=std::max(.42f,rest)+1e-6f,"gaze rest or endpoint");
                if(rest==0)check(value==signal,"zero rest gaze changed");
                if(rest>=.42f)check(value==rest,"authored high rest drifted");
                last=value;
            }
            probe.signals[ch]=0;check(read()==rest,"gaze did not return to rest");
        }
    }
    probe.signals={};iris.value=.3f;look.bindings[iris.name]=GazeUp;
    probe.signals[GazeDown]=.5f;check(equal(read(),.15f),"gaze opposite release");
    probe.signals={};probe.signals[GazeUp]=.2f;iris.high=.35f;
    check(equal(read(),.3f+.05f*.2f/.35f),"narrow upward range");
    iris.high=2;check(equal(read(),.3f+.12f*.2f/.42f),"wide upward range");
    iris.mute=1;check(read()==.2f,"muted upward rest");
    iris.mute=0;iris.high=1;
    Control custom;custom.signals.push_back({GazeUp,0,10,iris.name});
    probe.signals[GazeUp]=.5f;
    check(equal(resolvePose(probe,&look,custom,0,&face).weights.at(iris.name),.65f),"explicit linear range clipped");
    probe.automatic[iris.name]=GazeUp;probe.base[iris.name]=.5f;
    check(equal(resolvePose(probe,nullptr,custom,0,&face).weights.at(iris.name),.65f),"inherited range clipped");
    // Distinguish a shared direction from averaging eye weights and driving each eye.
    InputPose input; input.mode="auto"; input.face=true; input.available.set();
    InputPose original=input;
    for (int channel : {GazeUp,EyePitchPosL,EyePitchPosR}) {
        const float angle = channel==GazeUp ? 13.f : (channel==EyePitchPosL ? 20.f : 6.f);
        input.signals[channel]=defaultSignalWeight(channel,angle);
        original.signals[channel]=faceWeight(angle,1.2f,13.f);
    }
    const float left=input.signals[EyePitchPosL], right=input.signals[EyePitchPosR];
    int profiles=0, shared=0, averaged=0, single=0;
    for (const auto& t : c::templates) {
        std::vector<std::string_view> names;
        for (int k=t.first; k<t.first+t.count; ++k) names.push_back(c::rules[k].name);
        RowSettings row;
        applyCharacter(row,c::matchNames(names),c::templateIndex(t.id),Control{});
        const auto automatic=resolvePose(input,&row,Control{});
        bool changed=false;
        for (int k=t.first; k<t.first+t.count; ++k) {
            const auto source=c::source(k);
            const auto v=signalValue(source,input,0.f);
            if (v==signalValue(source,original,0.f)) continue;
            const auto key=c::rules[k].name;
            check(v && std::string_view(c::rules[k].group)=="gaze" &&
                  automatic.weights.at(key)==*v, "unexpected change outside gaze");
            if (equal(*v,input.signals[GazeUp])) ++shared;
            else if (equal(*v,(left+right)/2)) ++averaged;
            else if (equal(*v,left) || equal(*v,right)) ++single;
            else throw std::runtime_error("invalid upward gaze mix");
            if (std::string_view(t.id)=="kaguya") {
                const bool isLeft=std::string_view(key)=="Iris_up_L";
                check(equal(*v,isLeft ? left : right), "left and right gaze swapped");
            }
            iris.name=key;iris.value=.3f;
            auto actual=[&](const Control& config){
                return resolvePose(input,&row,config,0,&face).weights.at(iris.name);
            };
            check(equal(actual({}),.3f+.12f*(*v)/.42f),"authored gaze formula");
            Control linear;linear.signals.push_back({EyePitchPosL,0,45,iris.name});
            float limit=equal(*v,left)?1.f:equal(*v,(left+right)/2)?.71f:.42f;
            check(equal(actual(linear),.3f+(limit-.3f)*(*v)/limit),"single eye linear override");
            row.manual[key]=0.f;check(actual({})==0.f,"manual zero gaze");
            row.manual[key]=1.f;
            check(actual({})==1.f, "manual gaze clipped");
            row.manual.erase(key);
            changed=true;
        }
        profiles+=changed;
    }
    check(profiles==18 && shared==2 && averaged==12 && single==12, "upward gaze mappings");
    std::cout << "PASS upward gaze plus authored rest, 18 profiles, 26 mappings, custom and manual ranges\n";
}

void mizukiTest(const fs::path& out){
    namespace c=catalog;
    int p=c::templateIndex("mizuki");
    check(p>=0,"Mizuki template");
    auto& t=c::templates[p];
    std::vector<std::string_view> names={"vrc.Blink","まばたき","ウィンク２","ｳｨﾝｸ２右","あ","上",
                                         "瞳_上","anger_____怒__L","anger_____怒__R","目_上"};
    for(int i=t.first;i<t.first+t.count;i++)names.push_back(c::rules[i].name);
    auto matches=c::matchNames(names);
    check(c::suggested(matches)==p&&matches[p].score()==41&&matches[p].keys.size()==41,"Mizuki over MMD");
    for(int i=t.first;i<t.first+t.count;i++)
        check(matches[p].keys.at(c::rules[i].name)==i,"Mizuki exact key");
    auto alias=c::matchNames({"Body.瞳_上_LOD0","Body.close_____まばたき__L_LOD2","Body.anger_____怒__L_LOD1"});
    check(alias[p].score()==2&&c::source(alias[p].keys.at("Body.瞳_上_LOD0"))==GazeUp,"Mizuki aliases");
    check(!c::matchNames({"まばたき","あ","う","ウィンク２","びっくり"})[p].count,"MMD alone");
    Profile profile;RowId id{"face",0};auto& row=profile.rows[id];
    applyCharacter(row,matches,c::templateIndex("mmd"),{});
    check(applyCharacter(row,matches,p,{})==41&&!row.bindings.contains("ウィンク２"),"replace MMD");
    auto path=out/"mizuki-test.txt";saveProfile(profile,path);
    check(readProfile(path).rows.at(id).bindings==row.bindings,"Mizuki profile round trip");
    auto pose=[&](float l,float r,float smile,float jaw=0.f){
        RawFace raw{};InputPose in{};in.mode="auto";in.face=true;
        raw.set(BlinkL,1.30f*(1-l));raw.set(BlinkR,1.27f*(1-r));
        raw.set(Open,.52f+1.68f*jaw);raw.set(SmileL,smile*.53f);
        raw.detail[0].cheekUp=.27f;
        automaticSignals(raw,nullptr,profile,{},in,in.base);
        return resolvePose(in,&row,{}).weights;
    };
    auto left=pose(1,0,0,1),right=pose(0,1,0),joy=pose(1,0,1);
    check(left.at("close_____まばたき__L")==1&&left.at("close_____まばたき__R")==0&&
          left.at("mouth_a_____あ")>.999f&&right.at("close_____まばたき__R")==1,"Mizuki wink and jaw");
    check(joy.at("close_____まばたき__L")==0&&joy.at("joy_____笑い__L")==1,"Mizuki joy double close");
    auto trimmed=row;
    trimmed.bindings.erase("joy_____笑い__L");
    trimmed.bindings.erase("narrow_____薄目__L");
    trimmed.bindings.erase("Anger_____怒__L");
    InputPose mixed{};mixed.mode="auto";mixed.face=true;mixed.available.set();
    mixed.signals[BlinkL]=1;mixed.signals[JoyL]=1;
    mixed.signals[BrowDownL]=mixed.signals[BringL]=1;
    auto reduced=resolvePose(mixed,&trimmed,{}).weights;
    check(reduced.at("close_____まばたき__L")==1&&reduced.at("down_____下__L")==1,"Mizuki missing auxiliaries");
    auto full=resolvePose(mixed,&row,{}).weights;
    check(std::abs(full.at("down_____下__L")-.15f)<1e-6f,"Mizuki brow compensation");
    mixed.signals={};mixed.signals[BlinkL]=.5f;mixed.signals[HalfL]=1;
    check(std::abs(resolvePose(mixed,&row,{}).weights.at("close_____まばたき__L")-.21f)<1e-6f&&
          resolvePose(mixed,&trimmed,{}).weights.at("close_____まばたき__L")==.5f,"Mizuki lid sharing");
    mixed.signals={};mixed.signals[EyeWideL]=1;
    auto mesh=decodeModel(triangle(true,"close_____まばたき__L",10.f)).meshes.at(0);
    mesh.keys[1].value=.3f;mesh.keys[1].mute=0;
    check(resolvePose(mixed,&row,{},0,&mesh).weights.at(mesh.keys[1].name)==0,"Mizuki lid rest release");
    mixed.signals={};
    check(resolvePose(mixed,&row,{},0,&mesh).weights.at(mesh.keys[1].name)==.3f,"Mizuki lid rest return");
    mixed.signals[BlinkL]=.7986f;mixed.signals[JoyL]=.7536f;mixed.signals[HalfL]=.6332f;
    mixed.signals[BlinkR]=mixed.signals[JoyR]=.898f;
    mixed.signals[HalfR]=.3664f;mixed.signals[SquintR]=.0807f;mixed.signals[E]=1;
    auto driven=resolvePose(mixed,&row,{});
    check(std::abs(driven.weights.at("narrow_____薄目__L")-.045f/.29f)<1e-6f&&
          driven.weights.at("joy_____笑い__L")==.7536f&&driven.weights.at("narrow_____薄目__R")==0&&
          driven.weights.at("eyelid_lower_up_____下瞼_上__R")==0,"Mizuki asymmetric joy with lid detail");
    Mesh face{};face.relative=true;face.keys.resize(1);
    for(auto& [name,ch]:row.bindings){
        auto& k=face.keys.emplace_back();k.name=name;k.high=1;k.rows.push_back({0,{0,1,0}});
    }
    auto hud=mirrorMeters(face,&row,{});
    auto meter=[&](int i){return hud[i].read(driven.weights,driven.enabled);};
    check(std::abs(meter(0)-.7986f)<1e-6f&&std::abs(meter(1)-.898f)<1e-6f&&
          std::abs(meter(2)-.813f)<1e-6f,"Mizuki combined expression meters");
    auto empty=face;for(auto& k:empty.keys)k.rows.clear();
    auto shadow=mirrorMeters(empty,&row,{});
    for(int i=0;i<3;++i)check(hud[i].support>shadow[i].support,"face over empty duplicate");
    driven.weights["mouth_e_____え"]=0;driven.weights["mouth_o_____お"]=1;
    check(std::abs(meter(2)-.887f)<1e-6f,"meter reads final overrides");
    auto ref=c::templates[c::templateIndex("shinano")];
    std::vector<std::string_view> sn;
    for(int i=ref.first;i<ref.first+ref.count;++i)sn.push_back(c::rules[i].name);
    RowSettings shinano;
    applyCharacter(shinano,c::matchNames(sn),c::templateIndex("shinano"),{});
    Mesh other{};other.relative=true;other.keys.resize(1);
    for(auto name:sn){auto& k=other.keys.emplace_back();k.name=name;k.high=1;}
    auto benchmark=mirrorMeters(other,&shinano,{});
    Weights live{{"eye_halfclose_L",.5f},{"eye_joy_L",.6f},{"eye_close_R",1.f},{"mouth_e1",1.f}};
    check(std::abs(benchmark[0].read(live,{})-.635f)<1e-6f&&benchmark[1].read(live,{})==1&&
          std::abs(benchmark[2].read(live,{})-.473f)<1e-6f,"Shinano final expression meters");
    auto single=row;single.bindings.erase("close_____まばたき__L");
    check(resolvePose(mixed,&single,{}).weights.at("narrow_____薄目__L")==.6332f,"independent half lid without blink");
    profile.blinkScope="mizuki";profile.setBlink("mizuki",150);
    check(std::abs(pose(.5f,0,0).at("close_____まばたき__L")-blinkResponse(.5f,150))<1e-6f,"Mizuki gain once");
    row.manual["close_____まばたき__L"]=0;
    check(pose(1,0,0).at("close_____まばたき__L")==0,"Mizuki manual zero");
    std::cout<<"PASS Mizuki 41, MMD switch, case, gaze alias, wink, joy, gain, jaw, trimmed mesh, rest, save, manual zero and composite meters\n";
}

void blinkTest(const fs::path& out){
    for(int n=0;n<=1000;++n){
        const float v=float(n)/1000;
        check(blinkResponse(v,100)==v,"legacy blink");
        check(blinkResponse(v,50)==v*.5f,"weaker blink");
        check(blinkResponse(v,300)>=v&&blinkResponse(v,300)<=1,"bounded blink");
        if(n<=200)check(blinkResponse(v,300)==v,"slight squint");
    }
    check(blinkResponse(.476f,300)==1&&blinkResponse(.581f,300)==1,"full blink");
    check(blinkResponse(.39259f,425)==1&&blinkResponse(.2f,blinkMax)==.2f,"asymmetric weak blink");
    const auto file=out/L"blink-profile.txt";
    // The old blink-only file has implicit 100s for all five other parts.
    std::istringstream v3("WorldShapeKeys 3\nblink \"mmd\" 300\nblink \"shinano\" 70\n");
    auto p=parseProfile(v3);
    saveProfile(p,file);auto loaded=readProfile(file);
    check(loaded.customGains==p.customGains&&loaded.blinkPercent()==100,"blink persistence and scope");
    loaded.blinkScope="mmd";check(loaded.blinkPercent()==300,"active adjustment");
    loaded.setBlink("mmd",100);check(loaded.blinkPercent()==100,"blink reset");
    loaded.blinkScope="shinano";check(loaded.blinkPercent()==70,"other role");
    loaded.setBlink("shinano",100);saveProfile(loaded,file);
    std::string line;std::ifstream saved(file);std::getline(saved,line);
    check(line=="WorldShapeKeys 2"&&readProfile(file).customGains.empty(),"legacy save after reset");saved.close();
    for(auto value:{"49","451","nan"}){
        std::ofstream(file)<<"WorldShapeKeys 3\nblink \"mmd\" "<<value<<"\n";
        bool failed=false;try{readProfile(file);}catch(const std::exception&){failed=true;}
        check(failed,"invalid blink profile accepted");
    }
    BlinkMeter meter;InputPose in;in.mode="auto";in.face=true;in.available.set();
    in.signals[BlinkL]=1;meter.sample(in,100,1,2);
    in.signals[BlinkL]=0;in.signals[BlinkR]=.5f;meter.sample(in,125,1,2);
    check(in.blinkPeaks[0]==1&&in.blinkPeaks[1]==.5f&&in.signals[BlinkL]==0,"blink peak isolation");
    in.signals[BlinkR]=0;meter.sample(in,1100,1,2);
    check(in.blinkPeaks[0]==0&&in.blinkPeaks[1]==.5f,"peak expiry");
    meter.sample(in,1110,2,2);check(in.blinkPeaks[1]==0,"new face peaks");
    in.signals[BlinkR]=1;meter.sample(in,1120,2,2);in.signals[BlinkR]=0;
    meter.sample(in,1130,2,3);check(in.blinkPeaks[1]==0,"new profile peaks");
    std::cout<<"PASS automatic blink, per-role persistence, reset, individual peaks and invalid settings\n";
}
void profileTest(const fs::path& out) {
    blinkTest(out);
    namespace c = catalog;
    check(std::size(c::templates)==19, "unexpected profile count");
    const int shinano=c::templateIndex("shinano");
    check(shinano>=0, "missing Shinano");
    std::vector<std::string_view> names;
    const auto& t=c::templates[shinano];
    for (int k=t.first; k<t.first+t.count; ++k) names.push_back(c::rules[k].name);
    auto matches=c::matchNames(names);
    check(c::suggested(matches)==shinano && matches[shinano].score()==42, "Shinano matching");
    const auto alias=c::matchNames({"Face.EYE_CLOSE_L_LOD1", "ｅｙｅ-close-R"});
    check(alias[shinano].score()==2, "normalization");
    const RowId id{"demo",0};
    Profile original;
    auto& edits=original.rows[id];
    check(applyCharacter(edits,matches,shinano,Control{})==42, "automatic bindings");
    edits.bindings["eye_close_R"]=-1;
    edits.manual["eye_close_L"]=0.25f;
    edits.time=0.f;
    const fs::path file=out / L"synthetic-profile.txt";
    saveProfile(original,file);
    const auto restored=readProfile(file);
    const auto& row=restored.rows.at(id);
    check(row.bindings==edits.bindings && row.time==edits.time && row.manual==edits.manual, "profile roundtrip");
    InputPose input; input.mode="auto"; input.face=true;
    input.available.set(); input.signals.fill(1.f);
    auto resolved=resolvePose(input,&edits,Control{});
    check(resolved.weights.at("eye_close_L")==0.25f && !resolved.weights.contains("eye_close_R"), "manual / unbound");
    edits.manual.clear();
    check(resolvePose(input,&edits,Control{}).weights.at("eye_close_L")!=0.25f, "resume");
    PanelData panel; panel.resolve();
    const auto snapshot=captureSave(panel);
    ++panel.revision;
    check(!commitSave(panel,snapshot) && panel.dirty, "stale save");
    check(commitSave(panel,captureSave(panel)) && !panel.dirty, "fresh save");
    std::cout << "PASS 19 profiles, Shinano 42, alias, binding, resume and save conflict\n";
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc!=2 || !fs::path(argv[1]).is_absolute()) throw std::runtime_error("expected an absolute build output directory");
        mirrorDisplayTest(argv[1]);mirrorTextureTest(argv[1]);mirrorLightTest();vertexPolicyTest();placeholderTest();
        sceneExitTest();linkedTest(argv[1]);rangeTest(argv[1]);handoffTest();eyelidTest();adaptiveTest();visitorFitTest();
        baseLayerTest(); templateRestTest(); takeoverRestTest();
        checksumCacheTest(argv[1]);indexedVertexTest();npcAliasTest(argv[1]);
        regionalTest(argv[1]);roleTest(argv[1]);extensionTest();passiveTest();passiveRosterTest();wakeTest();cadenceTest();
        npcEquipmentTest(); pickerTest(); namesTest(argv[1]); shortcutTest(argv[1]); cinematicTest(); modelTest(); normalTest(); timeTest(); upwardGazeTest(); profileTest(argv[1]); mizukiTest(argv[1]);
        std::cout << "PASS World ShapeKeySystem " SKS_VERSION " offline tests\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
