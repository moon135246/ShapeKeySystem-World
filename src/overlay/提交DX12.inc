// Only the game's own native swap chain. Never replace a global DXGI entry.
// Do not retain a back buffer across Present or wait for GPU work on the game thread.
IDXGISwapChain* identity12(ID3D12CommandQueue* queue) noexcept {
    __try{
        auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        auto render=field<uintptr_t>(base,0x51c4480);
        if(!render||field<uintptr_t>(render,0)!=base+0x31e2e70)return nullptr;
        auto device=field<uintptr_t>(render,0x78);
        if(!device||field<UINT>(device,0x14a0)!=1||field<ID3D12CommandQueue*>(device,0x20)!=queue)return nullptr;
        return field<IDXGISwapChain*>(device,0x1470);
    }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
struct Upload {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Resource> buffer;
    UINT capacity{};
    uint64_t complete{};
    bool prepare(ID3D12Device* device,UINT bytes){
        if(capacity<bytes){
            D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_UPLOAD};
            D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_BUFFER,0,bytes,1,1,1,DXGI_FORMAT_UNKNOWN,
                {1,0},D3D12_TEXTURE_LAYOUT_ROW_MAJOR,D3D12_RESOURCE_FLAG_NONE};
            buffer.Reset();capacity=0;
            if(FAILED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&buffer))))return false;
            capacity=bytes;
        }
        if(!allocator&&FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator))))return false;
        if(!list)return SUCCEEDED(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,
            allocator.Get(),nullptr,IID_PPV_ARGS(&list)));
        return SUCCEEDED(allocator->Reset())&&SUCCEEDED(list->Reset(allocator.Get(),nullptr));
    }
    bool record(ID3D12Resource* target,const Layers& layers){
        uint8_t* start{};
        D3D12_RANGE none{};
        if(FAILED(buffer->Map(0,&none,reinterpret_cast<void**>(&start))))return false;
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition={target,0,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST};
        list->ResourceBarrier(1,&barrier);
        D3D12_TEXTURE_COPY_LOCATION dst{target,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        UINT offset=0;
        for(auto& im:layers.images)if(im){
            UINT pitch=im->pitch();
            for(UINT i=0;i<im->h;++i)
                memcpy(start+offset+i*pitch,im->data.data()+i*im->w,4*im->w);
            D3D12_TEXTURE_COPY_LOCATION src{buffer.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
            src.PlacedFootprint={offset,{im->format,im->w,im->h,1,pitch}};
            list->CopyTextureRegion(&dst,im->x,im->y,0,&src,nullptr);
            offset+=im->bytes();
        }
        D3D12_RANGE written{0,offset};
        buffer->Unmap(0,&written);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        list->ResourceBarrier(1,&barrier);
        return SUCCEEDED(list->Close());
    }
};
using Present=HRESULT (WINAPI*)(IDXGISwapChain*,UINT,UINT);
struct Display {
    safetyhook::VmtHook table;
    safetyhook::VmHook present;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    Upload slots[3];
    uint64_t next{};
    std::atomic_flag drawing{};
    bool draw(IDXGISwapChain* chain){
        Layers layers;
        if(!layers.collect(chain))return true;
        ComPtr<IDXGISwapChain3> swap;
        ComPtr<ID3D12Resource> target;
        if(FAILED(chain->QueryInterface(IID_PPV_ARGS(&swap)))||
            FAILED(swap->GetBuffer(swap->GetCurrentBackBufferIndex(),IID_PPV_ARGS(&target)))||
            !DeviceOwners::same(device.Get(),DeviceOwners::owner(target.Get()).Get()))return false;
        auto b=target->GetDesc();
        if(b.Width!=t.width||b.Height!=t.height||b.Format!=t.format||b.SampleDesc.Count!=1||
            b.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||b.MipLevels!=1||b.DepthOrArraySize!=1)return false;
        auto completed=fence->GetCompletedValue();
        if(completed==UINT64_MAX)return false;
        auto& slot=slots[next%3];
        if(slot.complete>completed){++t.busy;return true;}
        UINT bytes=0;
        for(auto& im:layers.images)if(im)bytes+=im->bytes();
        if(!slot.prepare(device.Get(),bytes)||!slot.record(target.Get(),layers))return false;
        ID3D12CommandList* lists[]={slot.list.Get()};
        queue->ExecuteCommandLists(1,lists);
        slot.complete=++next;
        if(FAILED(queue->Signal(fence.Get(),next)))return false;
        layers.count();
        return true;
    }
};
Display& display=*new Display;
std::atomic<Present> forward{};
HRESULT WINAPI endFrame(IDXGISwapChain* chain,UINT sync,UINT flags){
    if(t.enabled&&!t.fault&&!(flags&DXGI_PRESENT_TEST)&&identity12(display.queue.Get())==chain&&
       !display.drawing.test_and_set()){
        if(!display.draw(chain)){++t.errors;t.fault=true;}
        display.drawing.clear();
    }
    return forward.load()(chain,sync,flags);
}
bool install12(ID3D12CommandQueue* queue){
    if(!queue||queue!=queueIdentity()||queue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)return false;
    auto chain=identity12(queue);
    if(!chain)return false;
    auto table=*reinterpret_cast<void***>(chain);
    MEMORY_BASIC_INFORMATION info{};
    wchar_t library[MAX_PATH]{};
    auto len=GetSystemDirectoryW(library,MAX_PATH);
    if(!len||len>=MAX_PATH-10||wcscat_s(library,L"\\dxgi.dll")||
        !VirtualQuery(table,&info,sizeof(info))||info.Type!=MEM_IMAGE||
        info.AllocationBase!=GetModuleHandleW(library))return false;
    ComPtr<IDXGISwapChain3> held;
    if(FAILED(chain->QueryInterface(IID_PPV_ARGS(&held))))return false;
    DXGI_SWAP_CHAIN_DESC desc{};
    DWORD pid{};
    if(FAILED(held->GetDesc(&desc))||!desc.OutputWindow||
       !GetWindowThreadProcessId(desc.OutputWindow,&pid)||pid!=GetCurrentProcessId())return false;
    auto device=DeviceOwners::owner(queue);
    ComPtr<ID3D12Fence> fence;
    if(!device||FAILED(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))))return false;
    if(chain!=identity12(queue)||table!=*reinterpret_cast<void***>(chain))return false;
    forward= reinterpret_cast<Present>(table[8]);
    auto hook=safetyhook::VmtHook::create(chain);
    if(!hook)return false;
    auto method=hook->hook_method(8,&endFrame);
    if(!method)return false;
    display.queue=queue;display.device=device;display.fence=fence;
    display.table=std::move(*hook);display.present=std::move(*method);
    return true;
}
