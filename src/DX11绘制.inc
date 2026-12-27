// SPDX-License-Identifier: GPL-3.0-only
// Included inside sks::instance. No DXGI Present, API vtable, global context,
// DX12 draw or third-party patch. The two 421810 DrawIndexed paths use
// different registers and restore immediately after the original call.
namespace dx11 {
bool installed11=false;
std::atomic<uint64_t> frames{},seen{},owners{},matched{},rejected{},batch{},deviceErrors{},partial{};
thread_local Saved saved11;
bool streamInfo(uintptr_t backend,ID3D11DeviceContext*& ctx,uintptr_t& ib){
    __try{
        ib=field<uintptr_t>(backend,0x60);
        ctx=field<ID3D11DeviceContext*>(backend,8);
        return ib&&ctx;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool currentGeometry(const Route& r){
    __try{return geometryMatches(r);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Preview GUI registrations can disappear on exit. Their full guarded lookup
// runs at the frame boundary, once per attachment, not for every material pass.
// The packet owner, live model, geometry and actual IA views still have to
// match on every draw. Never read a cached GUI pointer here.
bool previewDraw(const Route& r){
    __try{
        const auto& e=r.id;
        if(!(field<unsigned>(e.actor,0x14)&2)||field<uintptr_t>(e.actor,0x126c8)!=e.owner.controller||
           field<uintptr_t>(e.actor,0xc928)!=e.owner.armor||field<uintptr_t>(e.part,0x2a0)!=e.model)return false;
        bool armor=false;
        const auto holder=r.slot==faceSlot||e.placeholder?playerFace(e.actor):playerPart(e.actor,r.slot,armor);
        if(holder!=e.part)return false;
        if(r.face.face&&(playerFace(e.actor)!=r.face.face||field<uintptr_t>(r.face.face,0x2a0)!=r.face.model||
           field<uintptr_t>(r.face.model,0xa8)!=r.face.skeleton))return false;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool live11(const Route& r){
    return stillEquipped(r.slot,r.id)&&r.seat.current(r.id.owner)&&FacePose::currentOwner(r.id.owner,r.face);
}
void bind11(safetyhook::Context& c,bool combined){
    auto mask=pending.load(std::memory_order_acquire);
    if(!mask||saved11.ctx)return;
    ID3D11DeviceContext* ctx=nullptr;
    uintptr_t ib=0;
    if(!combined&&(!streamInfo(c.rdi,ctx,ib)||!(mask&bit(ib))))return;
    auto plan=active.load();
    if(!plan||plan->empty()||!plan->front().swap11||GetTickCount64()-heartbeat.load()>400)return;
    if(combined){
        ctx=reinterpret_cast<ID3D11DeviceContext*>(c.rcx);
        if(!ctx)return;
        ComPtr<ID3D11Buffer> index;DXGI_FORMAT format{};UINT offset{};
        ctx->IAGetIndexBuffer(&index,&format,&offset);
        ib=reinterpret_cast<uintptr_t>(index.Get());
        if(!ib||!(mask&bit(ib))||offset||format!=DXGI_FORMAT_R16_UINT)return;
    }
    auto it=std::find_if(plan->begin(),plan->end(),[&](auto& r){return r.indexAddress==ib;});
    if(it==plan->end())return;
    ++seen;
    Draw d{};
    if(!inspectOwner(combined?c.rbx:c.rsi,combined?c.r9:c.rbx,d))return;
    ++owners;
    d.indices={ib,it->indexBytes,DXGI_FORMAT_R16_UINT};
    if(combined){
        ++batch;
        if(d.first!=unsigned(c.r8)||d.count!=unsigned(c.rdx)){++partial;return;}
    }
    const auto* r=unique(*plan,d);
    if(!r||!r->bindings||!r->bindings->stream11)return;
    ++matched;
    auto& b=*r->bindings;auto& stream=*b.stream11;
    auto state=stream.state.load();
    if(state!=Stream::Empty&&state!=Stream::Ready)return;
    auto serial=b.applied11.load();
    if(state==Stream::Ready&&(!serial||stream.approved.load()!=frames.load()))return;
    const bool preview=r->id.owner.preview()&&state==Stream::Ready;
    if(!currentGeometry(*r)||!(preview?previewDraw(*r):live11(*r))||swapIdentity11()!=r->swap11){++skipped;return;}
    if(state==Stream::Empty){
        ComPtr<ID3D11Buffer> vertex,index;
        UINT stride{},offset{},indexOffset{};DXGI_FORMAT format{};
        ctx->IAGetVertexBuffers(0,1,&vertex,&stride,&offset);
        ctx->IAGetIndexBuffer(&index,&format,&indexOffset);
        if(stride!=r->stride||offset!=r->stream||indexOffset||format!=DXGI_FORMAT_R16_UINT)return;
        stream.capture(vertex.Get(),index.Get(),r->id);return;
    }
    if(!stream.output||!pending.load())return;
    // A new weight can arrive halfway through a frame. It takes effect at the
    // next boundary. Only withdrawal of this binding invalidates the current pass.
    if(auto next=active.load();next!=plan){
        auto* current=next?unique(*next,d):nullptr;
        if(!current||current->bindings!=r->bindings||current->seat!=r->seat||
           !current->face.sameRig(r->face)||!sameResource(current->id,r->id))return;
    }
    if(saved11.bind(c.rsp,ctx,*r,serial))++bound;
    else ++rejected;
}
void before11(safetyhook::Context& c){bind11(c,false);}
void combined11(safetyhook::Context& c){bind11(c,true);}
void after11(safetyhook::Context& c){
    if(saved11.restore(c.rsp))++restored;
}
void boundary11(safetyhook::Context& c){
    if(!pending.load())return;
    auto plan=active.load();
    if(!plan||plan->empty()||GetTickCount64()-heartbeat.load()>400)return;
    const auto frame=++frames;
    auto* swap=swapIdentity11(c.rdi);
    if(!swap||swap!=plan->front().swap11)return;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(swap->GetDevice(IID_PPV_ARGS(&dev)))||!dev||FAILED(dev->GetDeviceRemovedReason())){
        ++deviceErrors;return;
    }
    dev->GetImmediateContext(&ctx);
    if(!ctx||ctx->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE){++deviceErrors;return;}
    const auto tick=GetTickCount64();
    Stream* last=nullptr;bool ok=false;
    for(auto& r:*plan){
        auto* stream=r.bindings->stream11.get();
        if(!stream||r.swap11!=swap)continue;
        if(last!=stream){
            last=stream;
            ok=live11(r)&&stream->validate(dev.Get(),ctx.Get(),tick);
            if(ok)stream->approved.store(frame);
        }
        if(ok)stream->apply(ctx.Get(),r);
    }
}
std::string report11(){
    auto n=[](auto& v){return std::to_string(v.load());};
    return "DX11 frames="+n(frames)+" indexed="+n(seen)+" owner="+n(owners)+" matched="+n(matched)+
        " verified="+n(verified)+" uploads="+n(uploads)+" neutral="+n(neutral)+" bound="+n(bound)+
        " restored="+n(restored)+" skipped="+n(skipped)+" viewRejected="+n(rejected)+" deviceRejected="+n(deviceErrors)+
        " failed="+n(bad)+" busy="+n(busy)+" usageMask="+n(usageMask)+" bytes="+n(reserved)+
        " combined="+n(batch)+" nonExact="+n(partial);
}
}
SetupResult prepare11(){
    using namespace dx11;
    if(installed11)return {SetupStage::Ready};
    using M=safetyhook::MidHook;
    // Start after material setup, end before any branch. At the frame site
    // the game has completed recording and has not entered the Present loop.
    static constexpr unsigned char direct[]={0x48,0x8b,0x4f,8,0x44,0x8b,0x4b,0x48,0x44,0x8b,0x43,0x44,
        0x8b,0x53,0x40,0x48,0x8b,1,0xff,0x50,0x60,0x48,0x8b,0x4b,0x28,0x48,0x8b,0x51,0x28};
    static constexpr unsigned char combined[]={0x48,0x8b,1,0x45,0x8b,0x49,0x48,0xff,0x50,0x60,
        0x33,0xc0,0x48,0x89,0x83,0x40,0x18,0,0};
    static constexpr unsigned char boundary[]={0x33,0xdb,0x39,0x9f,0xa0,0x14,0,0,0x76,0x37};
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* a=base+0x25990fc;auto* b=base+0x2599197;auto* f=base+frame11;
    auto& pool=drawPool();
    auto result=[&](SetupStage stage,int detail=0){
        SetupResult r{stage,detail};r.nearPool=pool.status();return r;
    };
    auto inspect=[&](){
        if(!validBytes(a,direct,sizeof direct))return SetupStage::CheckStart;
        if(!validBytes(b,combined,sizeof combined))return SetupStage::CheckBody;
        if(!validBytes(f,boundary,sizeof boundary))return SetupStage::CheckEnd;
        return SetupStage::Ready;
    };
    if(auto stage=inspect();stage!=SetupStage::Ready)return result(stage,11);
    auto hooks=std::make_unique<std::array<M,5>>();
    auto allocator=pool.allocator?pool.allocator:safetyhook::Allocator::global();
    struct Site {unsigned char* at;void (*fn)(safetyhook::Context&);size_t size;};
    const Site sites[]={{a+21,after11,8},{b+10,after11,9},{f,boundary11,8},
                        {a,before11,8},{b,combined11,7}};
    for(int i=0;i<5;i++){
        auto h=M::create(allocator,sites[i].at,sites[i].fn,M::StartDisabled);
        if(!h)return result(SetupStage::CreateBegin,i+1);
        if(h->original_bytes().size()!=sites[i].size)return result(SetupStage::CheckLength,i+1);
        (*hooks)[i]=std::move(*h);
    }
    // WorldDiff waits for both sides of the direct draw. Check the whole
    // sequence, including the intervening arguments, before enabling either.
    if(auto stage=inspect();stage!=SetupStage::Ready)return result(stage,11);
    for(int i=0;i<5;i++)if(!validBytes(sites[i].at,(*hooks)[i].original_bytes().data(),sites[i].size))
        return result(SetupStage::CheckBody,i+1);
    for(int i=0;i<5;i++)if(!(*hooks)[i].enable())return result(SetupStage::EnableBegin,i+1);
    hooks.release();installed11=true;
    return result(SetupStage::Ready);
}
