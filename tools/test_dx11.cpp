// SPDX-License-Identifier: GPL-3.0-only
// Headless D3D11, synthetic data only. No game, loader, swap chain or hooks.
#define NOMINMAX
#include "DX11顶点.hpp"
#include "自适应表情.hpp"
#include <iostream>
using namespace sks;
using namespace sks::instance;
using namespace sks::instance::dx11;

namespace {
struct Device {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    bool open(D3D_DRIVER_TYPE type){
        return SUCCEEDED(D3D11CreateDevice(nullptr,type,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
    }
    ComPtr<ID3D11Buffer> make(UINT flags,D3D11_USAGE usage,const Bytes& bytes){
        D3D11_BUFFER_DESC d{};d.ByteWidth=UINT(bytes.size());d.BindFlags=flags;d.Usage=usage;
        if(usage==D3D11_USAGE_DYNAMIC)d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        D3D11_SUBRESOURCE_DATA data{bytes.data()};
        ComPtr<ID3D11Buffer> b;
        check(SUCCEEDED(dev->CreateBuffer(&d,&data,&b)),"create fixture");return b;
    }
    Bytes read(ID3D11Buffer* buffer){
        D3D11_BUFFER_DESC desc{};buffer->GetDesc(&desc);
        desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Buffer> tmp;
        check(SUCCEEDED(dev->CreateBuffer(&desc,nullptr,&tmp)),"test readback");
        ctx->CopyResource(tmp.Get(),buffer);
        D3D11_MAPPED_SUBRESOURCE raw{};
        check(SUCCEEDED(ctx->Map(tmp.Get(),0,D3D11_MAP_READ,0,&raw)),"test map");
        auto p=static_cast<const uint8_t*>(raw.pData);
        Bytes out(p,p+desc.ByteWidth);ctx->Unmap(tmp.Get(),0);return out;
    }
    bool prepare(Stream& g){
        g.validate(dev.Get(),ctx.Get(),GetTickCount64());ctx->Flush();
        for(int j=0;j<1000&&g.state==Stream::Reading;j++){
            g.validate(dev.Get(),ctx.Get(),GetTickCount64());Sleep(1);
        }
        return g.state==Stream::Ready;
    }
};
#include "test_mirror_light.inc"
void extendedBlink(Device& a){
    Mesh m{};m.relative=true;m.count=32;m.stride=16;m.neutral.resize(m.count*m.stride);
    m.keys.resize(3);for(auto& k:m.keys){k.high=1;k.mask=-1;}
    m.keys[1].name="blink";m.keys[2].name="open";m.keys[2].value=.5f;
    for(unsigned i=0;i<m.count;++i){
        Vec3 pos{float(i%16)*.2f,i<16?1.f:0.f,0};
        memcpy(m.neutral.data()+i*m.stride,&pos,sizeof(pos));
        m.keys[1].rows.push_back({i,{0,i<16?-.8f:.2f,0}});
        if(i<16)m.keys[2].rows.push_back({i,{0,.5f,0}});
    }
    auto vb=a.make(D3D11_BIND_VERTEX_BUFFER,D3D11_USAGE_DEFAULT,m.neutral);
    auto ib=a.make(D3D11_BIND_INDEX_BUFFER,D3D11_USAGE_IMMUTABLE,Bytes(24));
    Route r{};r.stride=m.stride;r.bytes=r.id.size=UINT(m.neutral.size());r.id.indexBytes11=24;
    r.id.vertex11=vb.Get();r.id.index11=ib.Get();r.bindings=std::make_shared<Bindings>();
    auto& g=r.bindings->stream11;g=std::make_shared<Stream>();r.bindings->offset11=g->add(m);
    g->capture(vb.Get(),ib.Get(),r.id);check(a.prepare(*g),"blink stream");g->approved=1;
    RowSettings row;row.bindings["blink"]=BlinkL;
    InputPose input;input.mode="auto";input.face=true;input.available.set();
    fit::State state;state.prepare(m,&row,{},1);
    VertexKeys index;
    for(float signal:{0.f,.5f,1.f,0.f}){
        input.signals[BlinkL]=signal;
        auto p=resolvePose(input,&row,{},0,&m);
        state.adjust(m,p,row,{},1,[](uint32_t){return false;});
        auto bytes=std::make_shared<Bytes>();
        evaluateInto(*bytes,m,p.weights,p.time,&p.enabled,&index,p.extended);
        r.pose11=bytes;++r.serial11;g->apply(a.ctx.Get(),r);
        auto out=a.read(g->output.Get());
        float expected=signal==1?0:1.25f-signal;
        check(out==*bytes&&std::abs(at<float>(out,4)-at<float>(out,16*m.stride+4)-expected)<1.e-5f,
              "main DX11 blink readback");
    }
    std::cout<<"PASS automatic 1.25 blink, DX11 draw stream seam and release\n";
}
void exercise(Device& a,Device& other,D3D11_USAGE usage){
    Bytes bytes(1024);for(size_t i=0;i<bytes.size();i++)bytes[i]=uint8_t(7*i+5);
    auto vb=a.make(D3D11_BIND_VERTEX_BUFFER,usage,bytes);
    auto ib=a.make(D3D11_BIND_INDEX_BUFFER,D3D11_USAGE_IMMUTABLE,Bytes(24));
    auto vb2=a.make(D3D11_BIND_VERTEX_BUFFER,usage,bytes);
    Equipped e{};e.size=UINT(bytes.size());e.indexBytes11=24;e.vertex11=vb.Get();e.index11=ib.Get();
    Mesh mesh{};mesh.vertexOffset=512;mesh.base=2;mesh.sub=3;mesh.stride=16;
    mesh.neutral.assign(bytes.begin()+512,bytes.begin()+768);
    Mesh first=mesh;first.vertexOffset=128;first.base=0;first.sub=0;first.neutral.assign(bytes.begin()+128,bytes.begin()+256);
    auto route=[&](Device& device,const Mesh& m){
        Route r;r.id=e;r.stride=16;r.stream=432;r.bytes=336;
        r.bindings=std::make_shared<Bindings>();
        auto& g=r.bindings->stream11;g=std::make_shared<Stream>();
        g->add(first);r.bindings->offset11=g->add(m);
        g->capture(vb2.Get(),ib.Get(),e);check(g->state==Stream::Empty,"foreign vertex accepted");
        g->capture(vb.Get(),ib.Get(),e);device.prepare(*g);g->approved=1;
        return r;
    };
    auto wrong=mesh;wrong.neutral.back()^=1;
    check(route(a,wrong).bindings->stream11->state==Stream::Failed,"mismatched basis accepted");
    check(route(other,mesh).bindings->stream11->state==Stream::Failed,"foreign device accepted");
    // Emulate an old draw plan still holding the budget at a frame boundary.
    // The actual driver only sees the tiny fixture once the plan is dropped.
    for(bool local:{true,false}){
        auto actor=e;actor.owner.kind=local?ActorKind::Local:ActorKind::Npc;
        Stream stream;stream.add(mesh);stream.capture(vb.Get(),ib.Get(),actor);
        const auto rejections=budget.denied.load(),self=budget.localDenied.load(),errors=bad.load();
        reserved+=384*MiB;
        const auto start=GetTickCount64()-1001;
        auto validate=[&](uint64_t tick){return stream.validate(a.dev.Get(),a.ctx.Get(),start+tick);};
        check(!validate(1)&&!validate(2)&&!validate(501)&&stream.deferred&&waiting==1&&
            stream.state==Stream::Captured&&!stream.charge&&!stream.staging&&!stream.output,"retained pressure allocation");
        check(budget.denied==rejections+1&&budget.localDenied==self+local&&bad==errors,"DX11 pressure counter");
        reserved-=384*MiB;
        check(!validate(502)&&stream.state==Stream::Captured,"retry backoff");
        check(!validate(1001)&&stream.state==Stream::Reading&&!stream.deferred&&!waiting,"retry did not resume");
        check(a.prepare(stream)&&stream.charge==stream.width&&reserved==stream.width,"retry did not validate");
    }
    check(!reserved&&!waiting,"retry charge leaked");
    auto left=route(a,mesh),right=route(a,mesh);
    auto& l=*left.bindings->stream11;auto& r=*right.bindings->stream11;
    check(l.output&&r.output&&l.output!=r.output&&l.output!=vb&&r.output!=vb,"private buffer alias");
    auto update=[&](Route& x,unsigned serial,uint8_t val){
        x.serial11=serial;x.pose11=std::make_shared<Bytes>(256,val);
        auto& g=*x.bindings->stream11;
        g.apply(a.ctx.Get(),x);
        auto out=a.read(g.output.Get());
        check(out.size()==384&&std::equal(x.pose11->begin(),x.pose11->end(),out.begin()+128),"wrong pose bytes");
    };
    update(left,1,0x42);update(right,2,0x67);
    auto peer=a.read(r.output.Get());
    for(unsigned j=3;j<35;j++)update(left,j,uint8_t(j));
    check(peer==a.read(r.output.Get()),"cross-owner write");
    auto drawing=[&](ID3D11DeviceContext* ctx){
        auto* input=vb.Get();UINT stride=16,offset=432;
        ctx->IASetVertexBuffers(0,1,&input,&stride,&offset);
        ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R16_UINT,0);
        Saved save;
        check(!save.bind(17,ctx,left,33),"stale pose");
        left.stride=12;check(!save.bind(17,ctx,left,34),"wrong stride");left.stride=16;
        ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R16_UINT,2);
        check(!save.bind(17,ctx,left,34),"wrong index offset");
        ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R16_UINT,0);
        check(save.bind(17,ctx,left,34),"bind");
        ComPtr<ID3D11Buffer> got;
        ctx->IAGetVertexBuffers(0,1,&got,&stride,&offset);
        check(got==l.output&&stride==16&&offset==48,"wrong IA view");
        check(!save.restore(18)&&save.restore(17)&&!save.restore(17),"restore pairing");
        ctx->IAGetVertexBuffers(0,1,&got,&stride,&offset);
        check(got==vb&&stride==16&&offset==432,"original not restored");
        ctx->ClearState();
    };
    drawing(a.ctx.Get());
    ComPtr<ID3D11DeviceContext> deferred;
    if(SUCCEEDED(a.dev->CreateDeferredContext(0,&deferred)))drawing(deferred.Get());
    left.pose11.reset();left.serial11=0;l.apply(a.ctx.Get(),left);
    check(!left.bindings->applied11.load()&&left.bindings->count==left.bindings->restored,"neutral");
    check(a.read(vb.Get())==bytes,"source modified");
    std::cout<<" usage="<<int(usage)<<" captures="<<left.bindings->restored<<" budget="<<budget.limit<<" deferred recovery ok\n";
}
}
int main(){
    try{
        Device warp,other,hardware;
        check(warp.open(D3D_DRIVER_TYPE_WARP)&&other.open(D3D_DRIVER_TYPE_WARP),"WARP unavailable");
        auto run=[&](Device& a){
            mirrorResolve(a);
            extendedBlink(a);
            for(auto mode:{D3D11_USAGE_DEFAULT,D3D11_USAGE_IMMUTABLE,D3D11_USAGE_DYNAMIC}){
                exercise(a,other,mode);check(reserved==0,"stream lifetime");
            }
        };
        std::cout<<"WARP\n";run(warp);
        if(hardware.open(D3D_DRIVER_TYPE_HARDWARE)){std::cout<<"hardware\n";run(hardware);}
        else std::cout<<"hardware skipped\n";
        std::cout<<"DX11 PASS, verified="<<verified<<" uploads="<<uploads<<" deliberate rejections="<<bad<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"DX11 FAIL: "<<e.what()<<"\n";return 1;}
}
