#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <memory>
#include "形态模型.hpp"
#include "自适应表情.hpp"
#include "镜窗读数.hpp"
#include "设备归属.hpp"
#include "顶点堆.hpp"

namespace sks {
using Microsoft::WRL::ComPtr;
inline void dx(HRESULT hr,const char* operation) {
    if(FAILED(hr))throw std::runtime_error(std::string(operation)+" HRESULT="+std::to_string(static_cast<unsigned>(hr)));
}
struct CopyOp {
    ComPtr<ID3D12Resource> to;uint64_t dst;
    ComPtr<ID3D12Resource> from;uint64_t src,size;
};
// Hold every object referenced by ExecuteCommandLists through completion, including on error.
// An unprovable completion blocks reuse. A later queue marker can retire a failed Signal.
struct Flight {
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    std::vector<CopyOp> refs;
    uint64_t serial=0;
    bool pending=false,marked=false;
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Flight(){if(event)CloseHandle(event);}
    bool retire(){
        if(!pending)return true;
        if(SUCCEEDED(device->GetDeviceRemovedReason())){
            if(!marked)marked=SUCCEEDED(queue->Signal(fence.Get(),serial));
            if(!marked||fence->GetCompletedValue()<serial)return false;
        }
        refs.clear();pending=false;return true;
    }
};
struct Transfer {
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Device> device;
    std::shared_ptr<const DeviceOwners> owners;
    std::unique_ptr<Flight> state;
    bool broken=false;
#ifdef SKS_FAULT_TEST
    bool injectAfterExecute=false,injectAfterSignal=false,injectRead=false;
#endif
    ~Transfer(){
        // The plug-in is pinned. Never destroy possibly in-flight objects on thread exit.
        if(state&&!state->retire())state.release();
    }
    bool reset(){
        if(state&&!state->retire())return false;
        state.reset();owners.reset();queue.Reset();device.Reset();broken=false;return true;
    }
    void open() {
        check(!state&&queue,"queue unavailable");
        auto x=std::make_unique<Flight>();check(x->event,"GPU event");x->queue=queue;
        device=DeviceOwners::owner(queue.Get());check(bool(device),"queue device unavailable");x->device=device;
        dx(device->GetDeviceRemovedReason(),"device unavailable");
        check(queue->GetDesc().Type==D3D12_COMMAND_LIST_TYPE_DIRECT,"game queue is not DIRECT");
        dx(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&x->fence)),"fence");
        dx(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&x->allocator)),"allocator");
        dx(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,x->allocator.Get(),nullptr,IID_PPV_ARGS(&x->commands)),"list");
        check(x->fence&&x->allocator&&x->commands,"null transfer object");
        dx(x->commands->Close(),"close");
        auto ids=std::make_shared<DeviceOwners>();
        ids->queueDevice=device;
        ids->mhwss=GetModuleHandleW(L"MHWSS.dll");
        // A CPU-only identity query, once per queue generation. No Map,
        // submission, game resource access or probing of private proxy layouts.
        auto witness=buffer(sizeof(UINT),D3D12_HEAP_TYPE_READBACK);
        ids->childDevice=DeviceOwners::owner(witness.Get());
        check(ids->childDevice&&SUCCEEDED(ids->childDevice->GetDeviceRemovedReason()),"readback device unavailable");
        for(ID3D12DeviceChild* obj:std::array<ID3D12DeviceChild*,3>{x->allocator.Get(),x->fence.Get(),x->commands.Get()})
            check(ids->match(obj)!=DeviceOwners::Match::None,"different transfer device");
        owners=std::move(ids);state=std::move(x);
    }
    ComPtr<ID3D12Resource> buffer(size_t size,D3D12_HEAP_TYPE type) {
        D3D12_HEAP_PROPERTIES heap{};heap.Type=type;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=size;
        desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        auto init=type==D3D12_HEAP_TYPE_UPLOAD?D3D12_RESOURCE_STATE_GENERIC_READ:
            type==D3D12_HEAP_TYPE_DEFAULT?D3D12_RESOURCE_STATE_COMMON:D3D12_RESOURCE_STATE_COPY_DEST;
        ComPtr<ID3D12Resource> result;
        dx(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,init,nullptr,IID_PPV_ARGS(&result)),"staging buffer");
        check(result&&(!owners||owners->match(result.Get())!=DeviceOwners::Match::None),"different buffer device");
        return result;
    }
    template<class Valid> void batch(const std::vector<CopyOp>& ops,Valid valid){
        if(ops.empty())return;
        check(state&&!broken&&!state->pending,"GPU transfer unavailable");
        auto& x=*state;
        x.refs=ops;
        broken=true;
        dx(x.allocator->Reset(),"allocator reset");
        dx(x.commands->Reset(x.allocator.Get(),nullptr),"list reset");
        for(auto& op:ops)x.commands->CopyBufferRegion(op.to.Get(),op.dst,op.from.Get(),op.src,op.size);
        dx(x.commands->Close(),"list close");
        dx(device->GetDeviceRemovedReason(),"device removed");
        if(!valid()){x.refs.clear();broken=false;throw std::runtime_error("stale submission");}
        ID3D12CommandList* list=x.commands.Get();
        ++x.serial;x.pending=true;x.marked=false;
        queue->ExecuteCommandLists(1,&list);
#ifdef SKS_FAULT_TEST
        if(injectAfterExecute){injectAfterExecute=false;throw std::runtime_error("injected signal failure");}
#endif
        dx(queue->Signal(x.fence.Get(),x.serial),"queue signal");x.marked=true;
#ifdef SKS_FAULT_TEST
        if(injectAfterSignal){injectAfterSignal=false;throw std::runtime_error("injected wait failure");}
#endif
        dx(x.fence->SetEventOnCompletion(x.serial,x.event),"GPU fence");
        check(WaitForSingleObject(x.event,1500)==WAIT_OBJECT_0,"GPU wait timeout");
        check(x.retire()&&x.fence->GetCompletedValue()!=UINT64_MAX,"GPU completion lost");
        broken=false;
    }
};
struct Region {
    const Mesh* mesh{};
    // Set only after checking (and, if necessary, neutralizing) the original
    // stream. All later private writes AND audit reads use the same offset.
    uint64_t privateOffset=UINT64_MAX;
    uint64_t offset()const{return privateOffset==UINT64_MAX?mesh->vertexOffset:privateOffset;}
    ComPtr<ID3D12Resource> upload,readback;
    Bytes last,scratch;
    // Captured lazily after the DX12 fence for local, visible mirror rows only.
    std::shared_ptr<const std::vector<Vec3>> points;
    std::shared_ptr<const std::vector<uint64_t>> shading;
    void clearMirrorPose(){points.reset();shading.reset();}
    uint32_t basisCRC{};
    uint64_t serial{},auditSerial{},auditAt{};
    uint32_t auditCRC{};
    bool eyeAndMouth=false,equipmentChannel=false;
    uint64_t meterRevision=UINT64_MAX;
    fit::State correction;
    VertexKeys vertexKeys;
    bool correctionReported=false;
    MirrorMeters meters{}; // Same immutable mesh lifetime as Region::mesh.
    Weights previous;std::set<std::string> enabled;ExtendedKeys extended;
    float time=0;bool evaluated=false,off=false;
    CopyOp probe(ID3D12Resource* vb)const{return {readback,0,vb,offset(),mesh->neutral.size()};}
    Bytes mappedRead(Transfer& ctx){
        size_t n=mesh->neutral.size();
        Bytes result(n);void* raw=nullptr;D3D12_RANGE range{0,n};
        dx(readback->Map(0,&range,&raw),"readback map");
        check(raw,"null readback map");memcpy(result.data(),raw,n);
#ifdef SKS_FAULT_TEST
        if(ctx.injectRead){ctx.injectRead=false;result[0]^=1;}
#endif
        D3D12_RANGE empty{};readback->Unmap(0,&empty);return result;
    }
    template<class Valid> Bytes checkedRead(Transfer& ctx,ID3D12Resource* vb,Valid valid){
        ctx.batch({probe(vb)},valid);
        return mappedRead(ctx);
    }
    Bytes read(Transfer& ctx,ID3D12Resource* vb){return checkedRead(ctx,vb,[]{return true;});}
    CopyOp stage(ID3D12Resource* vb,const Bytes& bytes){
        check(bytes.size()==mesh->neutral.size(),"invalid upload size");
        void* raw=nullptr;D3D12_RANGE empty{};dx(upload->Map(0,&empty,&raw),"upload map");check(raw,"null upload map");
        memcpy(raw,bytes.data(),bytes.size());D3D12_RANGE range{0,bytes.size()};upload->Unmap(0,&range);
        return {vb,offset(),upload,0,bytes.size()};
    }
};
}
