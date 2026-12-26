// SPDX-License-Identifier: GPL-3.0-only
// Synthetic vertex streams. No process, game assets, hooks or window.
#define NOMINMAX
#include "分人绘制.hpp"
#include "实例缓冲.hpp"
#include <iostream>
using namespace sks;
using namespace sks::instance;

namespace {
void policy(){
    MemorySample s{true,true,16*1024*MiB,12*1024*MiB,2048*MiB,8192*MiB};
    check(s.capacity()==384*MiB,"hard cap");
    s.discrete=false;check(s.capacity()==128*MiB,"UMA");
    s.discrete=true;s.budget=0;check(s.capacity()==128*MiB,"missing DXGI");
    s.budget=4096*MiB;s.systemKnown=false;check(s.capacity()==128*MiB,"missing RAM");
    s.systemKnown=true;check(s.capacity()==256*MiB,"midrange");
    s.system=1024*MiB;check(s.capacity()==64*MiB,"low memory");
    s.system=8192*MiB;s.usage=s.budget-256*MiB;check(s.capacity()==32*MiB,"video pressure");
    s.usage=s.budget+1;check(!s.capacity(),"over budget");
    PoolBudget pool;
    check(pool.fits(100*MiB,24*MiB,true)&&!pool.fits(100*MiB,24*MiB,false),"local priority");
    check(!pool.fits(128*MiB,1,true)&&!pool.fits(0,streamLimit+1,true),"byte bound");
    std::cout<<"PASS cap, UMA, unknown, VRAM, RAM, local reserve\n";
}
void offsets(Transfer& gpu){
    Model model;
    for(unsigned j=0;j<2;j++){
        Mesh m;m.stride=16;m.base=2;m.sub=3;m.vertexOffset=MiB*(j+1)+80;
        m.neutral.assign(256,uint8_t(j+1));model.meshes.push_back(std::move(m));
    }
    PrivateLayout layout;layout.build(model,3*MiB);
    check(layout.starts==std::vector<size_t>{80,336}&&layout.extent==592,"compact offsets");
    auto vb=gpu.buffer(layout.extent,D3D12_HEAP_TYPE_DEFAULT);
    Region row[2];std::vector<CopyOp> init;
    for(unsigned i=0;i<2;i++){
        auto& w=row[i];auto& mesh=model.meshes[i];w.mesh=&mesh;
        w.upload=gpu.buffer(256,D3D12_HEAP_TYPE_UPLOAD);w.readback=gpu.buffer(256,D3D12_HEAP_TYPE_READBACK);
        check(w.probe(vb.Get()).src==mesh.vertexOffset,"original offset");
        w.privateOffset=layout.starts[i];init.push_back(w.stage(vb.Get(),mesh.neutral));
        Route r;r.id.va=4096;r.id.size=3*MiB;r.stride=16;r.bytes=336;r.stream=unsigned(mesh.vertexOffset-80);
        r.output=vb->GetGPUVirtualAddress();r.outputStream=unsigned(layout.starts[i]-80);r.outputSize=unsigned(layout.extent);
        D3D12_VERTEX_BUFFER_VIEW original{r.id.va+r.stream,1024,16},view{};
        check(viewFor(r,original,view)&&view.BufferLocation+80==r.output+w.offset()&&view.SizeInBytes==336,"IA binding");
        ++original.BufferLocation;check(!viewFor(r,original,view),"foreign IA");
        --original.BufferLocation;r.outputSize=unsigned(w.offset()+255);check(!viewFor(r,original,view),"overflow");
    }
    gpu.batch(init,[]{return true;});
    gpu.batch({row[1].stage(vb.Get(),Bytes(256,123))},[]{return true;});
    check(row[0].read(gpu,vb.Get())==model.meshes.front().neutral&&row[1].read(gpu,vb.Get())==Bytes(256,123),"private audit");
    std::cout<<"PASS nonzero source, prefix, two packed offsets, isolated update and readback\n";
}
void rotations(Transfer& gpu){
    auto wolf=gpu.buffer(65536,D3D12_HEAP_TYPE_DEFAULT),bath=gpu.buffer(65536,D3D12_HEAP_TYPE_DEFAULT);
    auto flush=gpu.buffer(4,D3D12_HEAP_TYPE_READBACK);
    auto wait=[&]{gpu.batch({{flush,0,wolf,0,4}},[]{return true;});};
    std::shared_ptr<DrawUse> guests[6],self;
    constexpr size_t large=22904380,bathBytes=2738771;
    auto mount=[&](bool big,unsigned id,std::shared_ptr<DrawUse>& out){
        ActorRef a{};a.actor=id;a.kind=id==7?ActorKind::Local:ActorKind::Npc;
        Views::acquire(gpu,(big?wolf:bath).Get(),a,2,big?large:bathBytes,1,out);
    };
    auto& budget=Views::budget;
    budget.limit=128*MiB;
    for(unsigned i=0;i<6;i++)mount(i<3,i+1,guests[i]);
    mount(true,7,self);
    std::shared_ptr<DrawUse> extra;
    auto denials=budget.denied.load();
    try{mount(true,8,extra);}catch(const PoolFull&){}
    check(!extra&&budget.denied==denials+1,"missing remote refusal");
    auto saved=self;self.reset();
    Views::collect(gpu,1,100,true);
    check(saved->vertex&&Views::allocated>=4*large+3*bathBytes,"held route retired");
    const bool marks=bool(saved->page);
    auto record=[&]{
        auto& f=*gpu.state;
        dx(f.allocator->Reset(),"reset");dx(f.commands->Reset(f.allocator.Get(),nullptr),"commands");
        for(int i=0;i<180;i++){saved->begin();saved->end(f.commands.Get());}
        dx(f.commands->Close(),"close");
    };
    auto execute=[&]{
        auto& f=*gpu.state;ID3D12CommandList* list=f.commands.Get();gpu.queue->ExecuteCommandLists(1,&list);
        dx(gpu.queue->Signal(f.fence.Get(),++f.serial),"signal");
        dx(f.fence->SetEventOnCompletion(f.serial,f.event),"event");
        check(WaitForSingleObject(f.event,2000)==WAIT_OBJECT_0,"completion");
    };
    if(marks)record();
    saved.reset();
    if(marks){
        auto before=Views::allocated.load();
        Views::collect(gpu,1,200,true);
        check(Views::allocated==before,"unsubmitted list reclaimed");
        execute();
        Views::collect(gpu,2,300,true);check(Views::allocated==before,"foreign generation");
        Views::collect(gpu,1,300,true);check(Views::allocated==before,"missing retirement fence");
        wait();Views::collect(gpu,1,400,true);
        check(Views::allocated<before,"retirement stalled");
    }
    auto start=Views::recycled.load();
    for(unsigned j=0;j<32;++j){
        mount(false,7,self);self.reset();mount(true,7,self);
        if(marks){
            saved=std::move(self);record();execute();
            saved.reset();Views::collect(gpu,1,500+j);wait();
        }
        self.reset();
    }
    check(Views::recycled-start>=62&&budget.denied==denials+1&&!budget.localDenied&&Views::allocated<=128*MiB,"local remounts");
    guests[0]->pin();guests[0].reset();
    auto held=Views::allocated.load();
    Views::collect(gpu,1,5000,true);
    check(Views::allocated>=3*large+3*bathBytes&&Views::allocated<held,"idle trim or pinned guard");
    std::cout<<"PASS 6 guests + 32 local swap pairs, retained route, trim, pinned, markers="<<marks
        <<" reused="<<Views::recycled-start<<" peak="<<Views::high<<" local_denied="<<budget.localDenied<<"\n";
}
void exercise(IDXGIAdapter* adapter){
    ComPtr<ID3D12Device> dev;
    dx(D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)),"device");
    Transfer gpu;D3D12_COMMAND_QUEUE_DESC desc{};
    dx(dev->CreateCommandQueue(&desc,IID_PPV_ARGS(&gpu.queue)),"queue");gpu.open();
    AdapterBudget probe;probe.open(dev.Get());probe.refresh(Views::budget,1);
    std::cout<<vertexArchitecture(dev.Get())<<" budget="<<Views::budget.limit<<" video="<<Views::budget.video<<"\n";
    offsets(gpu);rotations(gpu);
    check(!Views::allocated&&!StampPage::footprint,"source release");
}
}
int main()try{
    policy();
    ComPtr<IDXGIFactory4> factory;dx(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"factory");
    ComPtr<IDXGIAdapter> warp;dx(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)),"WARP");
    exercise(warp.Get());
    if(SUCCEEDED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),nullptr)))exercise(nullptr);
    else std::cout<<"hardware skipped\n";
    return 0;
}catch(const std::exception& ex){std::cerr<<"FAIL "<<ex.what()<<"\n";return 1;}
