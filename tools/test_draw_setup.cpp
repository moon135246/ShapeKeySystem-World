// Offline fixture. No game, hooks, NVIDIA runtime or live process memory.
#define NOMINMAX
#include "分人绘制.hpp"
#include <array>
#include <iostream>
#include <string>
#include <vector>
#include <expected>
#include <chrono>
#include <algorithm>
#include <cstdint>
#include <fstream>
static bool splExpected=false,expect11=false;
static bool space=true,changeDuringCreate=false;
static unsigned reservations=0;
static std::vector<unsigned char> image(0x259d740+256,0xcc);
static auto* target=image.data()+0x259d740;
static uint64_t tick=7000;
static std::vector<std::wstring> modules;
static int created=0,enabled=0;
static HMODULE fakeModule(LPCWSTR name){
    if(!name)return reinterpret_cast<HMODULE>(image.data());
    for(const auto& m:modules)if(!_wcsicmp(m.c_str(),name))return reinterpret_cast<HMODULE>(image.data());
    return nullptr;
}
#define GetModuleHandleW fakeModule
#define GetTickCount64() ::tick
#include "分人绘制.cpp"
#undef GetModuleHandleW
#undef GetTickCount64
namespace sks {
struct DriverStub { bool swap11=false;
    struct Part{};
    struct Slot {bool ready=true;uint64_t next{};std::unique_ptr<Part> waiting;};
    struct {bool broken=false,state=true;} gpu;
    using Clock=std::chrono::steady_clock;
    bool queueCurrent(){return true;}
    void log(const std::string&){}
    #include "绘制准备.inc"
};
}
int main(int argc,char**argv)try{
    using namespace sks::instance;
    using sks::check;
    check(argc==2,"test name required");
    const std::string test=argv[1];
    expect11=test=="spl11"||test=="spl11-changed";
    if(expect11){
        constexpr unsigned char direct[]={0x48,0x8b,0x4f,8,0x44,0x8b,0x4b,0x48,0x44,0x8b,0x43,0x44,
            0x8b,0x53,0x40,0x48,0x8b,1,0xff,0x50,0x60,0x48,0x8b,0x4b,0x28,0x48,0x8b,0x51,0x28};
        constexpr unsigned char combined[]={0x48,0x8b,1,0x45,0x8b,0x49,0x48,0xff,0x50,0x60,
            0x33,0xc0,0x48,0x89,0x83,0x40,0x18,0,0};
        constexpr unsigned char boundary[]={0x33,0xdb,0x39,0x9f,0xa0,0x14,0,0,0x76,0x37};
        memcpy(image.data()+0x25990fc,direct,sizeof direct);
        memcpy(image.data()+0x2599197,combined,sizeof combined);
        memcpy(image.data()+0x23aa309,boundary,sizeof boundary);
    }
    memcpy(target,entryBytes,sizeof(entryBytes));
    memcpy(target+0x63,beforeBytes,sizeof(beforeBytes));
    memcpy(target+0xc6,savedRegs,sizeof(savedRegs));
    memcpy(target+0xd0,endBytes,sizeof(endBytes));
    const auto pristine=image;
    modules={L"WorldMakeover.dll",L"WorldDiff.dll",L"WorldPluginHub.dll",L"nvngx_dlss.dll",L"MHWI-HelmFace.dll"};
    if(test.starts_with("spl")){
        namespace fs=std::filesystem;
        const auto root=fs::current_path()/L"fake-spl";
        const auto config=root/L"nativePC/plugins/CSharp/Loader/SharpPluginLoader.runtimeconfig.json";
        fs::create_directories(config.parent_path());
        std::ofstream(config)<<"{}";
        modules.push_back(L"winmm.dll");
        check(primeDrawPool(root)==0&&!reservations,"system winmm is not SPL");
        fs::remove(config);
        modules.push_back((root/L"winmm.dll").wstring());
        check(primeDrawPool(root)==0&&!reservations,"unrelated local proxy");
        std::ofstream(config)<<"{}";
        splExpected=true;
        space=test!="spl-retry"&&test!="spl-busy";
        if(test=="spl-dlss")modules.push_back(L"mhw_dlss.dll");
        check(primeDrawPool(root)==(space?1:-1)&&reservations==1,"startup pool");
        check(!created&&!enabled&&pristine==image,"startup must not change drawing");
        if(test=="spl-retry"){
            space=true;pollDrawPool(tick+249);check(reservations==1,"retry throttle");
            tick+=250;pollDrawPool(tick);check(reservations==2&&drawPool().allocator,"early recovery");
        }
        space=false;
        if(test=="spl-dlss"){
            check(prepare().stage==SetupStage::WaitDlss&&!created&&!enabled&&reservations==1,"respect DLSS wait");
            tick+=dlssWaitMs;
        }
        if(test=="spl-busy"){
            auto r=prepare();
            check(r.stage==SetupStage::CheckLength&&r.detail==1414&&!enabled,"reject long setup");
            tick+=16000;pollDrawPool(tick);
            space=true;pollDrawPool(tick+1999);check(reservations==2,"slow retry");
            tick+=2000;pollDrawPool(tick);space=false;
        }
        if(test=="spl-mismatch"){
            target[0x63]^=1;
            check(prepare().stage==SetupStage::CheckStart&&!created&&!enabled,"signature mismatch");
            target[0x63]^=1;
        }
        if(test=="spl11-changed"){
            changeDuringCreate=true;
            auto failed=prepare11();
            check(failed.stage==SetupStage::CheckStart&&failed.nearPool==1&&created==5&&!enabled,"DX11 arguments changed");
            changeDuringCreate=false;
            image[0x25990fc+8]^=1;
        }
        auto result=expect11?prepare11():prepare();
        check(result.ok()&&result.nearPool==1&&enabled==(expect11?5:2)&&pristine==image,"reserved setup");
        fs::remove(config);
        std::cout<<"PASS "<<test<<" reservations="<<reservations<<" enabled="<<enabled<<"\n";
        return 0;
    }
    if(test=="plain")modules.clear();
    if(test=="mhwss")modules.emplace_back(L"MHWSS.dll");
    if(test=="dlss4")modules.insert(modules.end(),{L"MHW-DLSS4.dll",L"d3d12.dll",L"OptiScaler.dll"});
    const bool has=test!="plain"&&test!="mhwss"&&test!="dlss4"&&test!="four";
    if(has)modules.emplace_back(L"MHW_DLSS.DLL");
    if(test=="already")target[0]^=1;
    sks::DriverStub driver;
    auto& state=driver.renderer;
    if(test=="unavailable"||test=="retry")space=false;
    if(has&&test!="already"){
        sks::DriverStub::Slot slot;
        sks::DriverStub::Part part;
        check(driver.waitingForRenderer(slot,part,tick)&&!slot.ready&&slot.waiting.get(),"private route must be held");
        check(!installed&&!enabled&&!created&&pristine==image,"premature installation");
        check(std::string(state.last.name())=="wait-dlss"&&std::wstring(state.last.label())==L"等待 DLSS 启动","label");
        check(reservations==1&&state.last.nearPool==(space?1:-1),"reserve before wait");
        if(test=="retry"){
            space=true;tick+=1999;check(!prepare().ok()&&reservations==1,"reserve backoff");
            ++tick;check(prepare().nearPool==1&&reservations==2,"reservation did not recover");
        }
        if(test=="pressure"||test=="unavailable"||test=="retry"){
            space=false;tick=7000+119999;
            check(!prepare().ok()&&!enabled&&!created&&image==pristine,"changed a waiting function");
            ++tick;auto result=prepare();
            if(test=="unavailable"){
                check(result.stage==SetupStage::CheckLength&&result.detail==1414&&!enabled,"unsafe long form");
                space=true;check(prepare().ok()&&enabled==2,"no recovery");
            }else check(result.ok()&&result.nearPool==1&&enabled==2&&created==2,"late allocation");
            check(image==pristine,"fixture changed");
            std::cout<<"PASS "<<test<<" reservations="<<reservations<<" created="<<created<<" enabled="<<enabled<<"\n";
            return 0;
        }
        if(test=="changed"){
            target[0]^=1;changeDuringCreate=true;
            check(prepare().stage==SetupStage::CheckStart&&!enabled,"changed during setup");
            std::cout<<"PASS changed during setup\n";return 0;
        }
        tick+=39;check(!driver.prepareRenderer(tick,true)&&state.attempts==1,"retry backoff");
        tick++;
        if(test=="timeout"){
            const auto end=7000+120000;
            do{check(!driver.prepareRenderer(tick,true)&&!installed&&!created&&!enabled,"early timeout");tick=state.due;}while(tick<end);
            check(tick<end+2000,"unbounded backoff");
        }else if(test=="edge"){
            tick=7000+119999;
            check(!prepare().ok()&&!enabled&&!created,"deadline-1");tick++;
            check(prepare().ok(),"deadline");
        }else if(test=="unload")modules.pop_back();
        else {
            // An entry change is only a signal. The other three sites must still match.
            target[0]^=1;
            if(test=="mismatch"){
                for(auto [off,expected]:{std::pair{0x63,"check-start"},std::pair{0xc6,"check-body"},std::pair{0xd0,"check-end"}}){
                    target[off]^=1;auto bad=prepare();
                    check(!bad.ok()&&std::string(bad.name())==expected&&!created&&!enabled,"lost guard");target[off]^=1;
                }
            }
        }
    }
    check(driver.prepareRenderer(tick,true)&&installed&&created==2&&enabled==2,"not ready");
    check(driver.prepareRenderer(tick+10,true)&&prepare().ok()&&created==2&&enabled==2,"duplicate");
    check(reservations==unsigned(has&&test!="already"),"unexpected reservation count");
    std::cout<<"PASS "<<test<<" attempts="<<state.attempts<<" elapsed_ms="<<tick-7000<<" created="<<created<<" enabled="<<enabled<<'\n';
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
