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
    memcpy(target,entryBytes,sizeof(entryBytes));
    memcpy(target+0x63,beforeBytes,sizeof(beforeBytes));
    memcpy(target+0xc6,savedRegs,sizeof(savedRegs));
    memcpy(target+0xd0,endBytes,sizeof(endBytes));
    const auto pristine=image;
    modules={L"WorldMakeover.dll",L"WorldDiff.dll",L"WorldPluginHub.dll",L"nvngx_dlss.dll",L"MHWI-HelmFace.dll"};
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
