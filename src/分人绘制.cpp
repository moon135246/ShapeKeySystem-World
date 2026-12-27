#define NOMINMAX
#include "分人绘制.hpp"
#include "DX11顶点.hpp"
#include <safetyhook.hpp>

namespace sks::instance {
namespace {
// Steam 421810: after the material setup and before resource barriers, then
// immediately after the normal draw, including the WorldDiff dissolve branch.
// Do not replace DrawIndexedInstanced, patch WorldDiff, or touch its setup site.
constexpr uintptr_t indexed=0x259d740;
constexpr uintptr_t frame11=0x23aa309;
// mhw_dlss (Astera Loader) hashes this whole function before it starts, and stays
// on "Starting" for good when the bytes differ. Its last step is its own hook on
// the entry, so a changed entry means the checks are over. The two draw hooks
// sit further down and are still original then.
constexpr unsigned char entryBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x48};
constexpr uint64_t dlssWaitMs=120000;
// Only the SKS worker touches this pool. A late allocation can fall back to
// 14 bytes at both sites after the scene fills nearby address space. Reserve
// one SafetyHook block while space is still available, without creating any
// hook or editing the 214-byte function inspected by MHW DLSS.
struct DrawPool {
    std::shared_ptr<safetyhook::Allocator> allocator;
    uint64_t retryAt{},startupUntil{};
    int status()const{return allocator?1:startupUntil?-1:0;}
    void reserve(unsigned char* draw,uint64_t now){
        if(allocator||now<retryAt)return;
        retryAt=now+(now<startupUntil?250:2000);
        auto pool=safetyhook::Allocator::create();
        // At startup the API is still unknown. All five DX11 locations
        // and the two DX12 locations are between these two endpoints.
        auto first=startupUntil?draw-(indexed-frame11):draw+0x63;
        auto page=pool->allocate_near({first,draw+0xd0},4096,0x7ffe0000);
        if(page)allocator=std::move(pool);
        // Allocation destruction returns the slice to this dedicated pool.
        // The pool retains the backing block for both MidHook::create calls.
    }
};
DrawPool& drawPool(){
    static DrawPool pool;
    return pool;
}
constexpr unsigned char beforeBytes[]={0x4c,0x8b,0x81,0x60,0x01,0,0,0x48,0x8b,0x91,0x68,0x01,0,0};
constexpr unsigned char endBytes[]={0x48,0x83,0xc4,0x30,0x5f,0xc3};
constexpr unsigned char savedRegs[]={0x48,0x8b,0x5c,0x24,0x40,0x48,0x8b,0x74,0x24,0x48};
struct Hooks {safetyhook::MidHook begin,end;};
bool installed=false;
std::atomic<uint64_t> pending{},heartbeat{},indicesSeen{},draws{},bound{},restored{},skipped{};
std::atomic<std::shared_ptr<const Routes>> active;
std::atomic<uint64_t> rejectedDevice{},mhwssLists{},otherLists{};
struct Restore {
    ID3D12GraphicsCommandList* list{};
    D3D12_VERTEX_BUFFER_VIEW view{};
    uintptr_t packet{};
    std::shared_ptr<Bindings> binding;
    uint64_t serial{};
};
thread_local Restore saved;
inline uint64_t bit(UINT64 va){return 1ull<<(((va>>16)^(va>>9)^(va>>4))&63);}
bool validBytes(const unsigned char* start,const unsigned char* expected,size_t n){
    __try{return !memcmp(start,expected,n);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool relevant(uintptr_t backend,uint64_t mask,Draw& d){
    __try{
        d.indices=field<D3D12_INDEX_BUFFER_VIEW>(backend,0x88);
        return d.indices.BufferLocation&&(mask&bit(d.indices.BufferLocation));
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool waitingForDlss(const unsigned char* draw){
    static uint64_t since=0;
    if(!GetModuleHandleW(L"mhw_dlss.dll")||!validBytes(draw,entryBytes,sizeof(entryBytes)))return false;
    const auto now=GetTickCount64();
    if(!since)since=now;
    // DLSS may never arm (unsupported GPU, failed start). Do not hold faces forever.
    return now-since<dlssWaitMs;
}
// The material's VS mapping, not a fixed shader register, identifies CBModel.
// Model, actor, both index address and draw arguments must all agree.
bool inspectOwner(uintptr_t worker,uintptr_t packet,Draw& d){
    __try{
        if(!worker||!packet||(field<unsigned char>(packet,0)&31)!=1)return false;
        const auto material=field<uintptr_t>(packet,0x20);
        const auto shaders=material?field<uintptr_t>(material,8):0;
        const auto vs=shaders?field<uintptr_t>(shaders,0):0;
        if(!vs)return false;
        const auto map=field<uintptr_t>(vs,0);
        const auto n=field<uint16_t>(vs,8),begin=field<uint16_t>(vs,10);
        if(!map||!n||n>256||begin>1024)return false;
        for(unsigned i=0;i<n;i++){
            auto e=field<unsigned>(map,4*(begin+i));
            if((e&15)||((e>>12)&4095)!=51)continue;
            auto cb=field<uintptr_t>(worker,0x1860+8*51);
            if(!cb)return false;
            d.owner=field<uintptr_t>(cb,160);break;
        }
        if(!d.owner)return false;
        d.first=field<unsigned>(packet,0x44);d.count=field<unsigned>(packet,0x40);d.base=field<int>(packet,0x48);
        d.model=field<uintptr_t>(d.owner,0x2a0);if(!d.model)return false;
        d.rows=field<uintptr_t>(d.model,0xc8);d.rowCount=field<unsigned>(d.model,0xd0);
        return d.rows&&d.rowCount;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool inspect(uintptr_t backend,uintptr_t worker,uintptr_t packet,Draw& d,ID3D12GraphicsCommandList*& list){
    __try{
        if(field<uintptr_t>(backend,0x158)!=packet||!inspectOwner(worker,packet,d))return false;
        list=field<ID3D12GraphicsCommandList*>(backend,0x20);
        return list!=nullptr;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool readStream(uintptr_t backend,const Route& r,Draw& d){
    __try{
        UINT64 index=0;unsigned size=0;
        if(!indexBinding(d.model,index,size)||index!=r.indexAddress||size!=r.indexBytes||!geometryMatches(r))return false;
        d.stream=field<D3D12_VERTEX_BUFFER_VIEW>(backend,0x48);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void before(safetyhook::Context& ctx){
    const auto mask=pending.load(std::memory_order_acquire);
    if(!mask||saved.list)return;
    Draw d;const auto backend=ctx.rcx;
    if(!relevant(backend,mask,d))return;
    auto plan=active.load(std::memory_order_acquire);
    if(!plan||GetTickCount64()-heartbeat.load()>400)return;
    if(!std::any_of(plan->begin(),plan->end(),[&](const Route& r){
        return r.indexAddress==d.indices.BufferLocation&&r.indexBytes==d.indices.SizeInBytes;
    }))return;
    ++indicesSeen;
    ID3D12GraphicsCommandList* list=nullptr;
    if(!inspect(backend,ctx.rbx,ctx.rdi,d,list))return;
    const auto* route=unique(*plan,d);
    if(!route)return;
    ++draws;
    D3D12_VERTEX_BUFFER_VIEW view{};
    if(!readStream(backend,*route,d)||!viewFor(*route,d.stream,view)||
       !stillEquipped(route->slot,route->id)||!route->seat.current(route->id.owner)||!FacePose::currentOwner(route->id.owner,route->face)||!route->queue||route->queue!=queueIdentity()||
       !pending.load(std::memory_order_acquire)||active.load(std::memory_order_acquire)!=plan){
        ++skipped;return;
    }
    // Verify the actual list used by this draw, without unwrapping it.
    // Never retain it beyond its existing draw/restore pair.
    if(!route->devices||route->devices->match(list)==DeviceOwners::Match::None){
        ++rejectedDevice;++skipped;return;
    }
    if(route->devices->mhwss){
        thread_local const void* previousTable=nullptr;
        thread_local bool wrapped=false;
        const void* table=nullptr;std::memcpy(&table,list,sizeof(table));
        if(previousTable!=table){previousTable=table;wrapped=route->devices->wrapped(list);}
        (wrapped?mhwssLists:otherLists).fetch_add(1,std::memory_order_relaxed);
    }
    if(route->queue!=queueIdentity()||active.load(std::memory_order_acquire)!=plan){++skipped;return;}
    saved={list,d.stream,ctx.rdi,route->bindings,route->bindings?route->bindings->submitted.load(std::memory_order_acquire):0};
    if(saved.binding&&saved.binding->use)saved.binding->use->begin();
    list->IASetVertexBuffers(0,1,&view);
    if(route->bindings)route->bindings->count.fetch_add(1,std::memory_order_relaxed);
    ++bound;
}
void after(safetyhook::Context& ctx){
    if(!saved.list||saved.packet!=ctx.rdi)return;
    auto previous=std::move(saved);saved={};
    previous.list->IASetVertexBuffers(0,1,&previous.view);
    if(auto& b=previous.binding){
        if(b->use)b->use->end(previous.list);
        b->drawSerial.store(previous.serial,std::memory_order_relaxed);
        b->lastDraw.store(GetTickCount64(),std::memory_order_relaxed);
        auto count=b->restored.fetch_add(1,std::memory_order_release)+1;
    }
    ++restored;
}
}
#include "DX11绘制.inc"
void pollDrawPool(uint64_t now) noexcept {
    auto& pool=drawPool();
    if(!pool.startupUntil||pool.allocator||now<pool.retryAt)return;
    // Failure is a missed opportunity only. The existing setup and length
    // checks still run, with the normal allocator if there is no reservation.
    try{pool.reserve(reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+indexed,now);}
    catch(...){}
}
int primeDrawPool(const std::filesystem::path& root) noexcept {
    try{
        // SPL's managed runtime can exhaust nearby space before UI startup.
        // A system winmm.dll, or leftover config on its own, is not SPL.
        if(!GetModuleHandleW((root/L"winmm.dll").c_str()))return 0;
        std::error_code ec;
        if(!std::filesystem::is_regular_file(root/L"nativePC/plugins/CSharp/Loader/SharpPluginLoader.runtimeconfig.json",ec))return 0;
        auto now=GetTickCount64();
        auto& pool=drawPool();
        pool.startupUntil=now+15000;
        pollDrawPool(now);
        return pool.status();
    }catch(...){return 0;}
}
SetupResult prepare(){
    if(installed)return {SetupStage::Ready};
    using C=std::chrono::steady_clock;
    auto started=C::now();SetupResult result;
    auto mark=[&](uint64_t& field){
        const auto t=C::now();
        field=std::chrono::duration_cast<std::chrono::microseconds>(t-started).count();started=t;
    };
    auto bad=[&](SetupStage step,int detail=0){
        if(step<=SetupStage::CheckEnd)mark(result.checkUs);
        else if(step<=SetupStage::CheckLength)mark(result.createUs);
        else mark(result.enableUs);
        result.stage=step;result.detail=detail;return result;
    };
    using M=safetyhook::MidHook;
    auto code=[](const M::Error& e){
        return e.type==M::Error::BAD_INLINE_HOOK?100+int(e.inline_hook_error.type):1;
    };
    auto draw=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+indexed;
    auto& pool=drawPool();
    if(waitingForDlss(draw)){
        pool.reserve(draw,GetTickCount64());
        result.nearPool=pool.allocator?1:-1;
        return bad(SetupStage::WaitDlss);
    }
    result.nearPool=pool.status();
    if(!validBytes(draw+0x63,beforeBytes,sizeof(beforeBytes)))return bad(SetupStage::CheckStart);
    if(!validBytes(draw+0xc6,savedRegs,sizeof(savedRegs)))return bad(SetupStage::CheckBody);
    if(!validBytes(draw+0xd0,endBytes,sizeof(endBytes)))return bad(SetupStage::CheckEnd);
    mark(result.checkUs);
    auto allocator=pool.allocator?pool.allocator:safetyhook::Allocator::global();
    auto start=M::create(allocator,draw+0x63,before,M::StartDisabled);
    if(!start)return bad(SetupStage::CreateBegin,code(start.error()));
    auto finish=M::create(allocator,draw+0xd0,after,M::StartDisabled);
    if(!finish)return bad(SetupStage::CreateEnd,code(finish.error()));
    if(start->original_bytes().size()!=7||finish->original_bytes().size()!=5)
        return bad(SetupStage::CheckLength,int(100*start->original_bytes().size()+finish->original_bytes().size()));
    // Revalidate after construction as well. An intervening plugin update
    // must not turn a correct length into permission to replace different code.
    if(!validBytes(draw+0x63,beforeBytes,sizeof(beforeBytes))||
       memcmp(start->original_bytes().data(),beforeBytes,7))return bad(SetupStage::CheckStart);
    if(!validBytes(draw+0xc6,savedRegs,sizeof(savedRegs)))return bad(SetupStage::CheckBody);
    if(!validBytes(draw+0xd0,endBytes,sizeof(endBytes))||
       memcmp(finish->original_bytes().data(),endBytes,5))return bad(SetupStage::CheckEnd);
    auto hooks=std::make_unique<Hooks>();
    hooks->begin=std::move(*start);hooks->end=std::move(*finish);
    mark(result.createUs);
    auto out=hooks->end.enable();
    if(!out)return bad(SetupStage::EnableEnd,code(out.error()));
    auto in=hooks->begin.enable();
    if(!in)return bad(SetupStage::EnableBegin,code(in.error()));
    // Hooks are pinned for the lifetime of this module, independent of device generations.
    hooks.release();installed=true;mark(result.enableUs);result.stage=SetupStage::Ready;
    return result;
}
void suspend(){
    if(pending.exchange(0))active.store(nullptr);
}
void publish(const Routes& next){
    if(next.empty()||!(next.front().swap11?dx11::installed11:installed)){suspend();return;}
    auto old=active.load();
    if(!old||*old!=next){
        uint64_t mask=0;
        for(auto& r:next)mask|=bit(r.indexAddress);
        active.store(std::make_shared<const Routes>(next));
        pending.store(mask,std::memory_order_release);
    }
    heartbeat=GetTickCount64();
}
std::string report(){
    std::string s=std::string("instances enabled=")+(installed?"1":"0")+" index="+std::to_string(indicesSeen.load())+
        " matched="+std::to_string(draws.load())+" bound="+std::to_string(bound.load())+" restored="+std::to_string(restored.load())+
        " skipped="+std::to_string(skipped.load())+" listDeviceRejected="+std::to_string(rejectedDevice.load())+
        " mhwssLists="+std::to_string(mhwssLists.load())+" otherLists="+std::to_string(otherLists.load());
    return dx11::installed11?dx11::report11():s;
}
}
