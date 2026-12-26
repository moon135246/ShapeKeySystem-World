// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <dxgi1_4.h>
#include <wrl/client.h>

namespace sks::instance {
inline constexpr uint64_t MiB=1ull<<20;
inline constexpr uint64_t streamLimit=128*MiB;
struct MemorySample {
    bool discrete{},systemKnown{};
    uint64_t dedicated{},budget{},usage{},system{};
    static uint64_t spare(uint64_t bytes,uint64_t keep){return bytes>keep?bytes-keep:0;}
    uint64_t capacity()const{
        // A ceiling on new admissions, never a reservation with the OS. No
        // growth on UMA, software, unknown architecture or missing telemetry.
        uint64_t cap=streamLimit;
        if(discrete&&systemKnown&&budget)
            cap=std::clamp(std::min(dedicated,budget)/16,streamLimit,384*MiB);
        // Leave room for game allocations, uploads, readback and CPU poses.
        if(budget)cap=std::min(cap,spare(spare(budget,usage),128*MiB)/4);
        if(systemKnown)cap=std::min(cap,spare(system,512*MiB)/8);
        return cap/(16*MiB)*(16*MiB);
    }
};
struct PoolBudget {
    std::atomic<uint64_t> limit{streamLimit},video{},usage{},system{},denied{},localDenied{},failures{};
    std::atomic<bool> discrete{};
    static uint64_t headroom(uint64_t cap){return std::min(64*MiB,cap/5);}
    bool fits(uint64_t used,uint64_t bytes,bool local)const{
        const auto cap=limit.load();
        const auto top=local?cap:cap-headroom(cap);
        return bytes&&bytes<=streamLimit&&bytes<=top&&used<=top-bytes;
    }
    void reject(bool local){++denied;if(local)++localDenied;}
    void sample(IDXGIAdapter3* adapter,bool dedicatedDevice){
        MemorySample s;
        DXGI_ADAPTER_DESC1 desc{};
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if(adapter&&SUCCEEDED(adapter->GetDesc1(&desc))&&
           SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info))){
            s.discrete=dedicatedDevice&&!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE);
            s.dedicated=desc.DedicatedVideoMemory;s.budget=info.Budget;s.usage=info.CurrentUsage;
        }
        MEMORYSTATUSEX ram{};ram.dwLength=sizeof(ram);
        if(GlobalMemoryStatusEx(&ram)){
            s.systemKnown=true;s.system=std::min(ram.ullAvailPhys,ram.ullAvailPageFile);
        }
        video=s.budget;usage=s.usage;system=s.system;discrete=s.discrete;
        limit=s.capacity();
    }
};
}
