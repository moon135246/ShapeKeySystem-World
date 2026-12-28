// SPDX-License-Identifier: GPL-3.0-only
#define NOMINMAX
#include "版本.hpp"
#include "世界装备接口.hpp"
#include "NPC装配.hpp"
#include "自动信号.hpp"
#include "顶点缓冲.hpp"
#include "分人绘制.hpp"
#include "DX11顶点.hpp"
#include "实例缓冲.hpp"
#include "面板方案.hpp"
#include "独立快捷键.hpp"
#include "组合接口.hpp"
#include "组合编辑.hpp"
#include "表情镜同步.hpp"
#include "装备姿态读取.hpp"
#include "表情节拍.hpp"
#include <chrono>
#include <memory>

namespace fs=std::filesystem;
using namespace sks;
using Clock=std::chrono::steady_clock;
namespace {
fs::path root,settings,logPath;
PanelData panel;
void log(const std::string& s){
    std::ofstream out(logPath,std::ios::app);out<<GetTickCount64()<<" "<<s<<"\n";
}
#include "装备驱动.inc"
    fs::file_time_type stamp{};uint64_t badControlUntil=0;Control config,remoteControl;
    uint64_t lastNeutralRequest=0;
    BlinkMeter blinkMeter;
    void settingsUpdate(){
        std::error_code ec;auto next=fs::last_write_time(settings,ec);
        if(ec||stamp==next||GetTickCount64()<badControlUntil)return;
        std::ifstream f(settings);if(!f)return;
        try {check(f.peek()!=std::ifstream::traits_type::eof(),"empty control file");
            auto updated=parseControl(f);check(!f.bad()&&next==fs::last_write_time(settings),"control file changed");stamp=next;config=std::move(updated);started=Clock::now();
            remoteControl={};remoteControl.signals=config.signals;
            remoteControl.fitBlink=config.fitBlink;remoteControl.fitContact=config.fitContact;++controlVersion;
            {std::lock_guard guard(panel.lock);panel.control=std::make_shared<Control>(config);panel.resolve();}
            for(auto& slot:parts)for(auto& row:slot.active.rows)row.evaluated=false;lastMotion=UINT_MAX;log("mode "+config.mode);
        }catch(const std::exception& ex){badControlUntil=GetTickCount64()+2000;log(std::string("control error ")+ex.what());}
    }
    void pose(){
        stagedCopies.clear();pose(*this,&stagedCopies);finishGroup();
    }
    void pose(Driver& actor,PeerCopies* deferred=nullptr){
        auto& parts=actor.parts;auto& subject=actor.subject;
        const bool remote=subject.remote();
        const auto& config=remote?remoteControl:this->config;
        auto& face=actor.face;auto& faceValid=actor.faceValid;auto& lastMode=actor.lastMode;
        auto& lastMotion=actor.lastMotion;auto& started=actor.started;auto& nextSampleReport=actor.nextSampleReport;
        std::shared_ptr<const Profile> profile;
        InputPose input;uint64_t revision;
        if(remote){profile=actor.bound;revision=actor.revision;}
        else {std::lock_guard guard(panel.lock);profile=panel.effective;revision=panel.revision;
         auto elapsed=GetTickCount64()-panel.previewStart;
         if(panel.previewStart&&elapsed<800){float t=float(elapsed)/800.f;input.preview=std::sin(3.14159265f*t);input.previewRow=panel.previewRow;input.previewRows=panel.previewRows;}
         if(lastNeutralRequest!=panel.neutralRequest){face.resetNeutral();actor.faceWindow.clear();lastNeutralRequest=panel.neutralRequest;}}
        actor.expected={};
        input.mode=profile->mode.empty()?config.mode:profile->mode;
        if(lastMode!=input.mode){
            for(auto& slot:parts)for(auto& row:slot.active.rows)row.evaluated=false;
            lastMode=input.mode;started=Clock::now();lastMotion=UINT_MAX;
        }
        Weights w=config.manual;float absolute=config.absolute;input.hasTime=config.hasTime;
        if(input.mode=="auto"){
            RawFace raw;
            if(actor.faceWindow.ready){
                // A pose pointer may flip buffers. The live person, attachment
                // and skeleton must still be the one that produced this sample.
                auto& f=actor.faceWindow;
                input.face=f.good&&face.canPresentFace(face.liveIdentity())&&f.owner.sameRig(face.rig)&&
                    (!subject.nonPlayer()||(f.owner.face&&face.npcRig.compatible&&f.data.valid.any()));
                f.used=input.face;
                if(input.face){
                    actor.expected=f.owner;
                    if(remote&&!actor.animateCombo&&actor.reusable&&!actor.hasCues&&face.strength==1&&(f.confirmed||f.probed)&&
                       actor.solvedGeneration==face.generation&&actor.solvedRevision==revision&&
                       (actor.solved==face.computations||actor.behindCamera(frameTick))&&
                       std::all_of(parts.begin(),parts.end(),[](auto& s){
                           return !s.ready||std::all_of(s.active.rows.begin(),s.active.rows.end(),[](auto& r){return r.evaluated;});
                       })){
                        ++actor.reused;return;
                    }
                    raw=f.data;
                }
            }else{
                input.face=face.read(raw);if(input.face)actor.expected=face.rig;
            }
            actor.reusable=remote&&input.face&&face.strength==1&&(actor.faceWindow.confirmed||actor.faceWindow.probed);
            if(actor.solvedGeneration!=face.generation){
                for(auto& slot:parts)for(auto& row:slot.active.rows)row.evaluated=false;
                if(!remote)blinkMeter={};
            }
            actor.solved=face.computations;actor.solvedGeneration=face.generation;actor.solvedRevision=revision;
            if(remote)actor.lastSolveAt=frameTick;
            input.available=raw.valid;
            if(!remote&&input.face!=faceValid){log(input.face?"native face signals active":"native face signals unavailable");faceValid=input.face;}
            automaticSignals(raw,input.face&&!face.eyeMap.identity?&face.original:nullptr,*profile,config,input,w);
            if(input.face&&face.strength<1){
                for(auto& value:input.signals)value*=face.strength;
                for(auto& [key,value]:w)if(!config.manual.contains(key))value*=face.strength;
            }
            input.available=raw.valid;
            unsigned motion;float frame;
            if(!subject.nonPlayer()&&(!remote||actor.hasCues)&&nativeMotion(subject,motion,frame)){input.motion=motion;input.frame=frame;}
            auto tick=GetTickCount64();
            if(!remote&&input.face&&tick>=nextSampleReport){nextSampleReport=tick+30000;
                const auto& eyes=face.eyeSettings;
                const char* path=eyes.path==eyelids::Path::dedicated?"independent face":
                    eyes.path==eyelids::Path::oldPlugin?"original (no WMP face API)":
                    eyes.path==eyelids::Path::unknown?"original (WMP missing)":
                    eyes.path==eyelids::Path::unsupported?"original (unverified tables)":
                    eyes.path==eyelids::Path::native?"native":eyes.path==eyelids::Path::snapshot?"WMP":"original";
                log(std::string("lids source=")+path+" map="+(face.eyeMap.identity?"identity":"reference")+
                    " credible="+std::to_string(face.calibration.credible)+" generation="+std::to_string(face.generation));
                log("face snapshots committed="+std::to_string(face.commits)+" changedDuringRead="+std::to_string(face.mismatches)+" held="+std::to_string(face.holds)+" resetCandidates="+std::to_string(face.resetReads)+" stableResetRejected="+std::to_string(face.blockedPivots)+" wmpBusyReuses="+std::to_string(face.updatingReuses));}
        }else if(input.mode=="play"){
            float t=fmodf(std::chrono::duration<float>(Clock::now()-started).count(),config.length);
            sample(config.tracks,t,w);absolute=t*24;input.hasTime=true;
        }else if(input.mode=="motion"){
            unsigned id{};float frame{};
            if(nativeMotion(subject,id,frame)){
                if(id!=lastMotion){log("native motion="+std::to_string(id)+" frame="+std::to_string(frame));lastMotion=id;}
                auto it=config.motions.find(id);if(it!=config.motions.end())sample(it->second,frame,w);
                absolute=frame;input.hasTime=true;
            }
        }
        input.base=w;input.absolute=absolute;
        if(!remote)blinkMeter.sample(input,GetTickCount64(),face.generation,revision);
#include "姿态提交.inc"
DWORD WINAPI worker(void*){
    try{
        wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);root=fs::path(exe).parent_path();
        if(_wcsicmp(fs::path(exe).filename().c_str(),L"MonsterHunterWorld.exe"))return 0;
        const int earlyPool=instance::primeDrawPool(root);
        auto dir=root/L"nativePC/plugins/WorldShapeKeys";logPath=dir/L"runtime.log";settings=dir/L"control.txt";
        std::ofstream(logPath,std::ios::trunc)<<"World ShapeKeySystem " SKS_VERSION "\n";
        if(earlyPool)log("SPL startup near_pool="+std::to_string(earlyPool));
        panel.file=dir/L"profiles.txt";
        try{panel.profile=std::make_shared<Profile>(readProfile(panel.file));}
        catch(const std::exception& ex){panel.loadFailed=true;log(ex.what());}
        panel.saved=panel.profile;panel.resolve();
        auto& interfaceState=combo::service();
        interfaceState.dir=dir/L"presets";
        if(!interfaceState.reload())log("presets: "+interfaceState.error);
        {std::lock_guard guard(interfaceState.lock);interfaceState.running=true;}
        startPanel(panel);
        auto run=std::make_unique<Runtime>();
        run->run();
    }catch(...){}
    return 0;
}
}
extern "C" __declspec(dllexport) const WSK_API* WorldShapeKeys_GetAPI(uint32_t abi,uint32_t size)noexcept{
    return sks::combo::table(abi,size);
}
BOOL APIENTRY DllMain(HMODULE mod,DWORD why,LPVOID){
    if(why==DLL_PROCESS_ATTACH){
        DisableThreadLibraryCalls(mod);
        HMODULE pinned{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&worker),&pinned))return FALSE;
        HANDLE thread=CreateThread(nullptr,0,worker,nullptr,0,nullptr);if(!thread)return FALSE;CloseHandle(thread);
    }
    return TRUE;
}
