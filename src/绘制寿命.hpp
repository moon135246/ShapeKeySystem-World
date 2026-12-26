#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <memory>
#include <atomic>
#include <cstdint>
#include <algorithm>
namespace sks::instance {
// A transfer fence alone cannot cover game command lists still being recorded.
// Under churn, one bounded readback page per source tracks completion of native
// draws. There is no copying of vertices and no wait on the rendering thread.
struct StampPage {
    static constexpr UINT lanes=128,ring=128,bytes=lanes*ring*sizeof(UINT);
    static inline std::atomic<size_t> footprint{};
    Microsoft::WRL::ComPtr<ID3D12Resource> data;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    volatile const UINT* mapped{};
    D3D12_GPU_VIRTUAL_ADDRESS address{};
    uint64_t serial{};
    ~StampPage(){
        if(mapped){D3D12_RANGE none{};data->Unmap(0,&none);footprint.fetch_sub(bytes);}
    }
    bool open(ID3D12Device* dev,ID3D12Resource* buffer){
        data=buffer;
        if(!dev||!buffer||FAILED(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))))return false;
        address=buffer->GetGPUVirtualAddress();
        void* p=nullptr;
        if(!address||FAILED(buffer->Map(0,nullptr,&p))||!p)return false;
        mapped=static_cast<const UINT*>(p);footprint.fetch_add(bytes);return true;
    }
};
struct DrawUse {
    static inline std::atomic<uint64_t> written{},blocked{},completed{};
    static inline std::atomic<size_t> reserved{};
    Microsoft::WRL::ComPtr<ID3D12Resource> vertex;
    size_t charged{};
    ~DrawUse(){if(charged)reserved.fetch_sub(charged);}
    std::shared_ptr<StampPage> page;
    UINT offset{},cells=StampPage::ring;
    std::atomic<unsigned long long> entered{},issued{};
    std::atomic<bool> pinned{};
    uint64_t retirement{},atIssue{};
    uintptr_t queueId{};
    uint64_t deviceEpoch{};
    void begin()noexcept{entered.fetch_add(1,std::memory_order_relaxed);}
    void pin()noexcept{if(!pinned.exchange(true))++blocked;}
    void end(ID3D12GraphicsCommandList* list)noexcept{
        if(pinned.load(std::memory_order_relaxed))return;
        // First few owners use the zero-extra-command path. A drawn, untracked
        // view is then pinned to its source rather than lent to another actor.
        if(!page||!list){pin();return;}
        const UINT ring=cells;
        const auto i=issued.fetch_add(1,std::memory_order_acq_rel);
        if(i>=UINT_MAX){pin();return;}
        const UINT cell=offset+UINT(i%ring);
        if((i>=ring&&page->mapped[cell]!=UINT(i+1-ring))||list->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT){
            pin();return;
        }
        ID3D12GraphicsCommandList2* recorder=nullptr;
        if(FAILED(list->QueryInterface(IID_PPV_ARGS(&recorder)))||!recorder){pin();return;}
        D3D12_WRITEBUFFERIMMEDIATE_PARAMETER mark{page->address+cell*sizeof(UINT),UINT(i+1)};
        const D3D12_WRITEBUFFERIMMEDIATE_MODE afterDraw=D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_OUT;
        recorder->WriteBufferImmediate(1,&mark,&afterDraw);
        recorder->Release();++written;
    }
    // Worker only. Call after ALL Parts, plans and in-progress callbacks have
    // released their references. Proof must cover every recording, in any order.
    bool complete(ID3D12CommandQueue* q,uint64_t generation){
        if(pinned.load()||queueId!=uintptr_t(q)||deviceEpoch!=generation)return false;
        auto n=entered.load(std::memory_order_acquire);
        if(!n||n==atIssue)return true; // no native work since the previous loan
        if(!page||issued.load(std::memory_order_acquire)!=n||n>UINT_MAX)return false;
        if(!retirement){
            const auto count=std::min<uint64_t>(n-atIssue,cells);
            for(uint64_t i=n-count;i<n;i++)
                if(page->mapped[offset+i%cells]!=UINT(i+1))return false;
            // Cover the tail of the submission too. A failed signal or device
            // removal cannot authorize recycling. Never block a frame here.
            retirement=++page->serial;
            if(FAILED(q->Signal(page->fence.Get(),retirement)))pin();
            return false;
        }
        auto done=page->fence->GetCompletedValue();
        if(done==UINT64_MAX||done<retirement)return false;
        return true;
    }
    void assign(){
        if(retirement)++completed;
        retirement=0;atIssue=entered.load();
    }
};
}
