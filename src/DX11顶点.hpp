// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "分人绘制.hpp"
#include "实例预算.hpp"
#include <wrl/client.h>

namespace sks::instance::dx11 {
using Microsoft::WRL::ComPtr;
inline PoolBudget budget;
inline std::atomic<uint64_t> reserved{},peak{},verified{},uploads{},neutral{},bad{},busy{},waiting{};
inline std::atomic<unsigned> usageMask{};
// Only at the game's frame boundary, on first capture or a throttled retry.
// No factory, swap-chain interception or immediate context on the worker.
inline void sampleBudget(ID3D11Device* dev){
    D3D11_FEATURE_DATA_D3D11_OPTIONS2 features{};
    const bool discrete=SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2,&features,sizeof(features)))&&
        !features.UnifiedMemoryArchitecture;
    ComPtr<IDXGIDevice> dxgi;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIAdapter3> a;
    if(SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&dxgi)))&&dxgi&&
       SUCCEEDED(dxgi->GetAdapter(&adapter))&&adapter)adapter.As(&a);
    budget.sample(a.Get(),discrete);
}
inline bool compatible(const D3D11_BUFFER_DESC& d,unsigned bytes,UINT bind){
    return bytes&&d.ByteWidth>=bytes&&(d.BindFlags&bind)&&
        (d.Usage==D3D11_USAGE_DEFAULT||d.Usage==D3D11_USAGE_IMMUTABLE||d.Usage==D3D11_USAGE_DYNAMIC);
}
inline bool sameDevice(ID3D11Device* a,ID3D11Device* b){
    if(!a||!b)return false;
    if(a==b)return true;
    ComPtr<IUnknown> left,right;
    return SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&left)))&&left&&
           SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(&right)))&&left==right;
}
inline D3D11_BOX range(UINT start,UINT bytes){
    return {start,0,0,start+bytes,1,1};
}
// One private vertex stream per attachment. The worker owns no context. The
// draw callback captures references from IA, never from a stale model pointer.
// Only the game's DX11 frame boundary issues copies, reads or updates.
struct Stream {
    struct Window {unsigned start;const Mesh* mesh;};
    std::shared_ptr<const Model> model;
    std::vector<Window> windows;
    unsigned width{},charge{};
    std::atomic<uint64_t> approved{};
    enum State { Empty, Capturing, Captured, Reading, Ready, Failed };
    std::atomic<State> state{Empty};
    ComPtr<ID3D11Buffer> source,indices,staging,output;
    std::atomic<const char*> error{};
    uint64_t started{},retryAt{};
    bool local{};
    std::atomic<bool> deferred{};
    void clearWait(){if(deferred.exchange(false))--waiting;}
    ~Stream(){clearWait();reserved.fetch_sub(charge);}
    unsigned add(const Mesh& mesh){
        // Compact the MOD3 gaps, retaining space for base + sub before each
        // window so the draw never needs different index arguments.
        uint64_t prefix=(uint64_t(mesh.sub)+mesh.base)*mesh.stride;
        check(mesh.stride&&mesh.base>=0&&mesh.vertexOffset>=prefix,"DX11 vertex prefix");
        auto start=std::max<uint64_t>(prefix,(width+3u)&~3u);
        check(start<=streamLimit&&mesh.neutral.size()<=streamLimit-start&&!mesh.neutral.empty(),"DX11 vertex memory limit");
        windows.push_back({unsigned(start),&mesh});width=unsigned(start+mesh.neutral.size());
        return unsigned(start-prefix);
    }
    bool fail(const char* why){
        if(charge&&state.load()!=Ready){
            staging.Reset();output.Reset();reserved.fetch_sub(charge);charge=0;
        }
        clearWait();error.store(why);state.store(Failed);++bad;return false;
    }
    void capture(ID3D11Buffer* vb,ID3D11Buffer* ib,const Equipped& e){
        if(!vb||!ib||vb!=e.vertex11||ib!=e.index11)return;
        State was=Empty;
        if(!state.compare_exchange_strong(was,Capturing))return;
        D3D11_BUFFER_DESC v{},i{};vb->GetDesc(&v);ib->GetDesc(&i);
        if(!compatible(v,e.size,D3D11_BIND_VERTEX_BUFFER)||!compatible(i,e.indexBytes11,D3D11_BIND_INDEX_BUFFER))
            {fail("DX11 vertex description");return;}
        usageMask.fetch_or(1u<<v.Usage);
        source=vb;indices=ib;local=!e.owner.remote();state.store(Captured);
    }
    bool validate(ID3D11Device* dev,ID3D11DeviceContext* ctx,uint64_t tick){
        auto s=state.load();
        if(s==Ready)return true;
        if(s==Captured){
            if(tick<retryAt)return false;
            ComPtr<ID3D11Device> v,i;
            source->GetDevice(&v);indices->GetDevice(&i);
            if(!sameDevice(dev,v.Get())||!sameDevice(dev,i.Get()))return fail("DX11 different render device");
            if(!width||width>streamLimit)return fail("DX11 vertex memory limit");
            sampleBudget(dev);
            auto used=reserved.load();
            do{
                if(!budget.fits(used,width,local)){
                    // Retain only the original IA references. A short overlap
                    // between plans must not tear down and re-decode the model.
                    if(!deferred.exchange(true)){budget.reject(local);++waiting;}
                    retryAt=tick+(local?100:500);return false;
                }
            }while(!reserved.compare_exchange_weak(used,used+width));
            clearWait();charge=width;auto total=used+width;
            auto high=peak.load();while(total>high&&!peak.compare_exchange_weak(high,total)){}
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=width;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(dev->CreateBuffer(&desc,nullptr,&staging))||!staging){
                ++budget.failures;return fail("DX11 staging buffer");
            }
            for(auto& w:windows){
                auto box=range(UINT(w.mesh->vertexOffset),UINT(w.mesh->neutral.size()));
                ctx->CopySubresourceRegion(staging.Get(),0,w.start,0,0,source.Get(),0,&box);
            }
            started=tick;state.store(Reading);return false;
        }
        if(s!=Reading)return false;
        D3D11_MAPPED_SUBRESOURCE map{};
        auto hr=ctx->Map(staging.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&map);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING&&tick-started<5000){++busy;return false;}
        if(FAILED(hr))return fail("DX11 vertex readback");
        bool ok=map.pData!=nullptr;
        for(auto& w:windows)if(ok)
            ok=!memcmp(static_cast<const uint8_t*>(map.pData)+w.start,w.mesh->neutral.data(),w.mesh->neutral.size());
        ctx->Unmap(staging.Get(),0);staging.Reset();
        if(!ok)return fail("GPU basis differs from installed MOD3");
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=width;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        if(FAILED(dev->CreateBuffer(&desc,nullptr,&output))||!output||output==source){
            ++budget.failures;return fail("DX11 private vertex buffer");
        }
        ++verified;state.store(Ready);return true;
    }
    void apply(ID3D11DeviceContext* ctx,const Route& r){
        auto& b=*r.bindings;
        if(state.load()!=Ready||b.applied11.load()==r.serial11)return;
        if(r.pose11){
            const auto size=r.pose11->size();
            if(!size||size>r.bytes||uint64_t(b.offset11)+r.bytes>width){fail("DX11 vertex window");return;}
            auto box=range(UINT(b.offset11+r.bytes-size),UINT(size));
            ctx->UpdateSubresource(output.Get(),0,&box,r.pose11->data(),0,0);
            ++uploads;
        }else ++neutral;
        // A null pose returns to the actual game binding, including later
        // changes made by the game or another plugin.
        b.applied11.store(r.serial11);
    }
};

// Keep the actual IA reference (including a possible proxy) until the exact
// draw returns. The command stream owns its own references after recording.
struct Saved {
    uintptr_t stack{};
    ID3D11DeviceContext* ctx{};
    ComPtr<ID3D11Buffer> original;
    UINT stride{},offset{};
    std::shared_ptr<Bindings> binding;
    uint64_t serial{};
    bool bind(uintptr_t key,ID3D11DeviceContext* context,const Route& route,uint64_t tag){
        if(ctx||!context||!tag||!route.bindings||!route.bindings->stream11)return false;
        auto& gpu=*route.bindings->stream11;
        if(gpu.state.load()!=Stream::Ready||gpu.approved.load()==0||!gpu.output||
           route.bindings->applied11.load()!=tag||uint64_t(route.bindings->offset11)+route.bytes>gpu.width)return false;
        ComPtr<ID3D11Buffer> vertex,index;UINT indexOffset{};DXGI_FORMAT format{};
        context->IAGetVertexBuffers(0,1,&vertex,&stride,&offset);
        context->IAGetIndexBuffer(&index,&format,&indexOffset);
        if(vertex.Get()!=route.id.vertex11||index.Get()!=route.id.index11||
           offset!=route.stream||stride!=route.stride||indexOffset||format!=DXGI_FORMAT_R16_UINT)return false;
        stack=key;ctx=context;original=std::move(vertex);binding=route.bindings;serial=tag;
        auto* next=gpu.output.Get();
        ctx->IASetVertexBuffers(0,1,&next,&stride,&binding->offset11);
        ++binding->count;return true;
    }
    bool restore(uintptr_t key){
        if(!ctx||stack!=key)return false;
        auto* previous=original.Get();
        ctx->IASetVertexBuffers(0,1,&previous,&stride,&offset);
        binding->drawSerial.store(serial);binding->lastDraw.store(GetTickCount64());
        ++binding->restored;*this={};return true;
    }
};
}
