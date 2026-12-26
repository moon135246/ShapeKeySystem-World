#pragma once
#include "模型部位.hpp"
#include "顶点缓冲.hpp"
#include "角色场景.hpp"
#include "绘制寿命.hpp"
#include "实例预算.hpp"
#include <atomic>

namespace sks::instance {
// Preserve the original index arguments. Pack only the decoded, non-overlapping
// vertex windows, retaining a prefix for sub + base, just as on DX11.
struct PrivateLayout {
    size_t extent{},original{};
    std::vector<size_t> starts;
    static size_t aligned(size_t bytes){return (bytes+65535)&~size_t(65535);}
    void build(const Model& model,size_t sourceBytes){
        extent=original=0;starts.clear();
        starts.reserve(model.meshes.size());
        for(auto& mesh:model.meshes){
            const auto n=mesh.neutral.size();
            const uint64_t prefix=(uint64_t(mesh.sub)+mesh.base)*mesh.stride;
            check(mesh.base>=0&&mesh.stride&&n&&mesh.vertexOffset>=prefix&&
                mesh.vertexOffset<=sourceBytes&&n<=sourceBytes-mesh.vertexOffset,"invalid private vertex window");
            original=std::max(original,mesh.vertexOffset+n);
            const auto start=extent<=prefix?prefix:prefix+((extent-prefix+3)&~size_t(3));
            starts.push_back(start);extent=start+n;
        }
        // Mesh records need not be sorted. Never pay more than the previous
        // layout or change the address calculation for no page savings.
        if(aligned(extent)>=aligned(original)){
            extent=original;
            for(size_t i=0;i<starts.size();++i)starts[i]=model.meshes[i].vertexOffset;
        }
        check(extent&&extent<=streamLimit,"invalid instance view");
    }
};
struct PoolFull : std::runtime_error {
    size_t bytes;
    explicit PoolFull(size_t n):std::runtime_error("instance memory limit"),bytes(n){}
};

struct AdapterBudget {
    ComPtr<IDXGIAdapter3> adapter;
    bool discrete{};
    uint64_t due{};
    void open(ID3D12Device* device){
        *this={};
        D3D12_FEATURE_DATA_ARCHITECTURE a{};
        discrete=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&a,sizeof(a)))&&!a.UMA;
        ComPtr<IDXGIFactory4> f;
        if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))&&f)
            f->EnumAdapterByLuid(device->GetAdapterLuid(),IID_PPV_ARGS(&adapter));
    }
    void refresh(PoolBudget& target,uint64_t now){
        if(now<due)return;
        due=now+1000;target.sample(adapter.Get(),discrete);
    }
};
// COM ownership follows the source allocation. Only the shape worker can loan
// a retired entry. A live route, saved draw callback, or uncertain GPU use wins
// over memory pressure. Never redirect a different actor into an active buffer.
class __declspec(uuid("8e6f9a21-5571-40eb-a8b7-13fc028dda86")) Views final : public IUnknown {
    struct Entry {
        ActorRef ref;unsigned slot;size_t bytes;
        std::shared_ptr<DrawUse> use;
        uint64_t assigned{},idle{};
    };
    std::atomic<ULONG> refs{1};
    using Entries=std::vector<Entry>;
    std::shared_ptr<Entries> views=std::make_shared<Entries>();
    // Worker-only weak index. Locking the vector keeps its own lease alive
    // during a sweep without holding on to the source COM object.
    static inline std::vector<std::weak_ptr<Entries>> sources;
    std::shared_ptr<StampPage> page;
    UINT nextCell{};
    uint64_t turn{};
    bool attempted{},churn{};
    void tryPage(Transfer& gpu){
        if(attempted)return;
        attempted=true;
        D3D12_FEATURE_DATA_D3D12_OPTIONS3 feature{};
        if(FAILED(gpu.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3,&feature,sizeof(feature)))||
            !(feature.WriteBufferImmediateSupportFlags&D3D12_COMMAND_LIST_SUPPORT_FLAG_DIRECT))return;
        try{
            auto p=std::make_shared<StampPage>();
            auto readback=gpu.buffer(StampPage::bytes,D3D12_HEAP_TYPE_READBACK);
            if(p->open(gpu.device.Get(),readback.Get()))page=std::move(p);
        }catch(const std::exception&){/* conservative source lifetime without tracking */}
    }
    ~Views()=default;
public:
    static inline PoolBudget budget;
    static inline auto& allocated=DrawUse::reserved;
    static inline std::atomic<size_t> high{};
    static inline std::atomic<uint64_t> recycled{},loans{},trimmed{};
    static void collect(Transfer& gpu,uint64_t generation,uint64_t now,bool pressure=false){
        std::erase_if(sources,[&](auto& weak){
            auto entries=weak.lock();
            if(!entries)return true;
            for(auto& v:*entries){
                if(!v.use->charged||v.use->pinned.load())continue;
                if(v.use.use_count()!=1){v.idle=0;continue;}
                if(!v.idle)v.idle=now;
                if(!v.use->complete(gpu.queue.Get(),generation)||(!pressure&&now<v.idle+3000))continue;
                // Keep the marker lane and its sequence. Restarting at one on
                // a used readback page could mistake an old mark for a new one.
                v.use->assign();v.use->vertex.Reset();
                allocated.fetch_sub(v.use->charged);v.use->charged=0;++trimmed;
            }
            return false;
        });
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{
        auto n=--refs;if(!n)delete this;return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out)override{
        if(!out)return E_POINTER;*out=nullptr;
        if(id!=__uuidof(IUnknown)&&id!=__uuidof(Views))return E_NOINTERFACE;
        *out=static_cast<IUnknown*>(this);AddRef();return S_OK;
    }
    static ComPtr<ID3D12Resource> acquire(Transfer& gpu,ID3D12Resource* source,const ActorRef& actor,unsigned slot,
                                         size_t bytes,uint64_t generation,std::shared_ptr<DrawUse>& use,bool probe=false){
        check(source&&actor.actor&&slot<modelSlots&&bytes&&bytes<=streamLimit,"invalid instance view");
        const size_t aligned=PrivateLayout::aligned(bytes);
        const bool local=!actor.remote();
        if(probe&&budget.fits(allocated.load(),aligned,local))return {};
        ComPtr<Views> set;ComPtr<IUnknown> saved;
        UINT n=sizeof(IUnknown*);
        auto status=source->GetPrivateData(__uuidof(Views),&n,saved.GetAddressOf());
        if(status==DXGI_ERROR_NOT_FOUND){
            set.Attach(new Views());
            sources.push_back(set->views);
            dx(source->SetPrivateDataInterface(__uuidof(Views),set.Get()),"retain private vertex buffers");
        }else{
            dx(status,"instance views");
            check(n==sizeof(IUnknown*)&&saved,"instance view tag");
            dx(saved.As(&set),"instance view interface");
        }
        const auto t=set->turn+1;
        Entry *best=nullptr,*empty=nullptr;
        for(auto& v:*set->views){
            if(v.slot!=slot||v.bytes!=aligned||v.use.use_count()!=1)continue;
            // Never reuse based on slot/actor equality alone, even on re-entry.
            if(!v.use->complete(gpu.queue.Get(),generation)){
                if(v.use->pinned.load())set->churn=true;
                continue;
            }
            if(!v.use->charged){empty=&v;continue;}
            if(v.ref==actor){best=&v;break;}
            if(!best&&t-v.assigned>1)best=&v;
        }
        if(best){
            if(probe)return {};
            ++recycled;use=best->use;use->assign();best->ref=actor;best->assigned=++set->turn;best->idle=0;
            return use->vertex;
        }
        if(!budget.fits(allocated.load(),aligned,local)){
            collect(gpu,generation,GetTickCount64(),true);
            if(!budget.fits(allocated.load(),aligned,local)){
                budget.reject(local);throw PoolFull(bytes);
            }
        }
        if(probe)return {};
        ComPtr<ID3D12Resource> view;
        try{view=gpu.buffer(aligned,D3D12_HEAP_TYPE_DEFAULT);}
        catch(...){++budget.failures;throw;}
        if(empty){
            use=empty->use;empty->ref=actor;empty->assigned=++set->turn;empty->idle=0;
        }else{
            use=std::make_shared<DrawUse>();use->queueId=uintptr_t(gpu.queue.Get());use->deviceEpoch=generation;
            set->views->push_back({actor,slot,aligned,use,++set->turn});
        }
        // A large outfit can issue more than 128 draws before a single GPU
        // submission. Track it early on native devices. Keep the original
        // churn-only trigger for small models and split/proxied devices.
        const bool large=aligned>=8*MiB;
        const bool native=gpu.owners&&!gpu.owners->mhwss&&
            gpu.owners->queueDevice==gpu.owners->childDevice;
        const UINT cells=large?1024:StampPage::ring;
        if(!use->page&&((large&&native)||(set->churn&&set->views->size()>3))&&
           set->nextCell+cells<=StampPage::lanes*StampPage::ring){
            set->tryPage(gpu);
            if(set->page){
                use->page=set->page;use->offset=set->nextCell;use->cells=cells;set->nextCell+=cells;
            }
        }
        use->vertex=view; // keep the VA valid for a callback holding a retired binding
        use->charged=aligned;++loans;
        auto total=allocated.fetch_add(aligned)+aligned;
        if(total>high.load())high=total;
        return view;
    }
};
}
