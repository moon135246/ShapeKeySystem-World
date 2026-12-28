#pragma once
#include "世界装备接口.hpp"
#include "绘制寿命.hpp"
#include "设备归属.hpp"
#include <atomic>
#include <filesystem>
#include <memory>
#include <vector>
#include <algorithm>
#include <array>
namespace sks::instance {
namespace dx11 {struct Stream;}
// Per allocation. Draw plans own GPU references but never own a game actor.
struct Bindings {
    std::shared_ptr<dx11::Stream> stream11;
    unsigned offset11{};
    std::atomic<uint64_t> applied11{};
    std::shared_ptr<DrawUse> use;
    std::atomic<uint64_t> count{},restored{},lastDraw{},submitted{},drawSerial{};
};
enum class SetupStage : uint8_t { Idle,WaitDlss,CheckStart,CheckBody,CheckEnd,CreateBegin,CreateEnd,CheckLength,EnableEnd,EnableBegin,Ready };
struct SetupResult {
    SetupStage stage=SetupStage::Idle;
    int detail=0;
    uint64_t checkUs{},createUs{},enableUs{};
    int nearPool{}; // 1 reserved, 0 standard path, -1 retrying
    bool ok()const{return stage==SetupStage::Ready;}
    const char* name()const{
        constexpr const char* labels[]={"idle","wait-dlss","check-start","check-body","check-end","create-begin","create-end","check-length","enable-end","enable-begin","ready"};
        return labels[static_cast<unsigned>(stage)];
    }
    const wchar_t* label()const{
        constexpr const wchar_t* labels[]={L"等待设备",L"等待 DLSS 启动",L"入口兼容检查",L"绘制段兼容检查",L"出口兼容检查",L"创建入口",L"创建出口",L"指令长度检查",L"启用出口",L"启用入口",L"已就绪"};
        return labels[static_cast<unsigned>(stage)];
    }
};
// Immutable draw identity. The native command list and its binding never leave a draw.
struct Route {
    Equipped id{};
    unsigned slot{},ordinal{},first{},count{},stride{},bytes{},stream{},rowCount{},indexBytes{};
    int base{};
    uintptr_t rows{};
    UINT64 indexAddress{},output{};
    unsigned outputStream{},outputSize{};
    IDXGISwapChain* swap11{};
    std::shared_ptr<const Bytes> pose11;
    uint64_t serial11{};
    ID3D12CommandQueue* queue{}; // identity only, never dereferenced
    std::shared_ptr<const DeviceOwners> devices;
    std::shared_ptr<Bindings> bindings;
    FacePose::Identity face{};
    LocalSeat seat{};
    bool operator==(const Route& b) const{
        return slot==b.slot&&ordinal==b.ordinal&&first==b.first&&count==b.count&&base==b.base&&
            stride==b.stride&&bytes==b.bytes&&stream==b.stream&&rowCount==b.rowCount&&
            indexBytes==b.indexBytes&&rows==b.rows&&indexAddress==b.indexAddress&&
            outputStream==b.outputStream&&outputSize==b.outputSize&&
            swap11==b.swap11&&pose11==b.pose11&&serial11==b.serial11&&
            seat==b.seat&&face.sameRig(b.face)&&bindings==b.bindings&&devices==b.devices&&queue==b.queue&&output==b.output&&sameResource(id,b.id);
    }
};
using Routes=std::vector<Route>;
struct Draw {
    uintptr_t owner{},model{},rows{};
    unsigned rowCount{},first{},count{};
    int base{};
    D3D12_INDEX_BUFFER_VIEW indices{};
    D3D12_VERTEX_BUFFER_VIEW stream{};
};
inline bool match(const Route& r,const Draw& d){
    return r.id.part==d.owner&&r.id.model==d.model&&r.rows==d.rows&&r.rowCount==d.rowCount&&
        r.indexAddress==d.indices.BufferLocation&&d.indices.Format==DXGI_FORMAT_R16_UINT&&
        d.indices.SizeInBytes==r.indexBytes&&r.first==d.first&&r.count==d.count&&r.base==d.base;
}
inline bool viewFor(const Route& r,const D3D12_VERTEX_BUFFER_VIEW& v,D3D12_VERTEX_BUFFER_VIEW& next){
    if(!r.output||!r.stride||r.output==r.id.va||r.stream>=r.id.size||r.bytes>r.id.size-r.stream||
       v.BufferLocation!=r.id.va+r.stream||v.StrideInBytes!=r.stride||v.SizeInBytes<r.bytes||
       v.SizeInBytes>r.id.size-r.stream)return false;
    const auto offset=r.outputSize?r.outputStream:r.stream;
    if(r.outputSize&&(offset>=r.outputSize||r.bytes>r.outputSize-offset))return false;
    next=v;next.BufferLocation=r.output+offset;
    next.SizeInBytes=r.bytes;
    return true;
}
inline const Route* unique(const Routes& plan,const Draw& d){
    const Route* found=nullptr;
    for(auto& r:plan)if(match(r,d)){
        if(found)return nullptr;
        found=&r;
    }
    return found;
}
// Publish routes and their lookup together. Buckets only narrow candidates.
// The index contains positions, never GPU references, owners or pose data.
struct DrawPlan {
    static constexpr unsigned none=UINT_MAX;
    static size_t bucket(uint64_t v){
        v^=v>>27;
        return size_t((v*0x9e3779b97f4a7c15ULL)>>56);
    }
    static size_t drawBucket(UINT64 address,uintptr_t owner,unsigned first){
        return bucket((address<<5)^owner^(uint64_t(first)*0x1326515));
    }
    struct Index {
        struct Link {unsigned buffer,draw;};
        std::array<unsigned,256> buffers,draws;
        std::vector<Link> links;
        explicit Index(const Routes& rows){
            check(rows.size()<none,"too many draw routes");
            buffers.fill(none);draws.fill(none);links.resize(rows.size());
            // Reverse insertion keeps the first matching buffer for DX11.
            for(unsigned i=unsigned(rows.size());i--;){
                const auto& r=rows[i];
                auto& buffer=buffers[bucket(r.indexAddress)];
                auto& draw=draws[drawBucket(r.indexAddress,r.id.part,r.first)];
                links[i]={buffer,draw};
                if(!i||r.indexAddress!=rows[i-1].indexAddress||r.indexBytes!=rows[i-1].indexBytes)buffer=i;
                draw=i;
            }
        }
    };
    // DX11 can publish new pose bytes every tick. Only the ordered inputs
    // used to build the chains must match. All live checks use the new rows.
    static bool sameLayout(const Routes& a,const Routes& b){
        return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](const Route& x,const Route& y){
            return x.indexAddress==y.indexAddress&&x.indexBytes==y.indexBytes&&
                   x.id.part==y.id.part&&x.first==y.first;
        });
    }
    const std::shared_ptr<const Index> index;
    const Routes routes;
    static std::shared_ptr<const Index> indexFor(const Routes& next,const DrawPlan* old){
        if(next.size()<=8)return {};
        if(old&&old->index&&sameLayout(old->routes,next))return old->index;
        return std::make_shared<const Index>(next);
    }
    explicit DrawPlan(const Routes& next,const DrawPlan* old=nullptr)
        :index(indexFor(next,old)),routes(next){}
    const Route* bufferFor(UINT64 address,const unsigned* bytes=nullptr)const{
        auto fits=[&](const Route& r){return r.indexAddress==address&&(!bytes||r.indexBytes==*bytes);};
        if(!index){
            for(const auto& r:routes)if(fits(r))return &r;
        }else for(auto i=index->buffers[bucket(address)];i!=none;i=index->links[i].buffer){
            if(fits(routes[i]))return &routes[i];
        }
        return nullptr;
    }
    const Route* find(const Draw& d)const{
        if(!index)return unique(routes,d);
        const Route* found=nullptr;
        for(auto i=index->draws[drawBucket(d.indices.BufferLocation,d.owner,d.first)];i!=none;i=index->links[i].draw){
            if(!match(routes[i],d))continue;
            if(found)return nullptr;
            found=&routes[i];
        }
        return found;
    }
};
inline bool indexBinding(uintptr_t model,UINT64& address,unsigned& size){
    auto x=field<uintptr_t>(model,0x108);
    auto b=x?field<uintptr_t>(x,0x60):0;
    if(!b)return false;
    address=field<UINT64>(b,0x40);size=field<unsigned>(b,0x10);
    return address&&size;
}
inline bool geometryMatches(const Route& r){
    auto row=r.rows+size_t(r.ordinal)*80;
    return field<unsigned>(row,0x1c)==r.first&&field<unsigned>(row,0x20)==r.count&&
        field<int>(row,0x24)==r.base&&field<uint8_t>(row,14)==r.stride&&field<unsigned>(row,20)==r.stream;
}
inline bool identify(Route& r,const Equipped& id,unsigned slot,const Mesh& mesh,UINT64 target){
    __try{
        if(!id.part||!id.model||!mesh.stride||!mesh.indices||mesh.indices%3||mesh.base<0)return false;
        if(id.vertex11){if(!id.index11||target||id.resource||id.va)return false;}
        else if(!id.va||!id.resource)return false;
        r.id=id;r.slot=slot;r.ordinal=mesh.ordinal;r.first=mesh.first;r.count=mesh.indices;
        r.base=mesh.base;r.stride=mesh.stride;r.output=target;
        const uint64_t prefix=(uint64_t(mesh.sub)+mesh.base)*mesh.stride;
        if(mesh.vertexOffset<prefix||mesh.vertexOffset>id.size||mesh.neutral.size()>id.size-mesh.vertexOffset)return false;
        r.stream=unsigned(mesh.vertexOffset-prefix);r.bytes=unsigned(prefix+mesh.neutral.size());
        r.rowCount=field<unsigned>(id.model,0xd0);r.rows=field<uintptr_t>(id.model,0xc8);
        if(r.rowCount>65535||r.ordinal>=r.rowCount||!r.rows||!geometryMatches(r))return false;
        if(id.vertex11){
            r.indexAddress=reinterpret_cast<uintptr_t>(id.index11);r.indexBytes=id.indexBytes11;
        }else if(!indexBinding(id.model,r.indexAddress,r.indexBytes))return false;
        if(uint64_t(r.first)+r.count>r.indexBytes/2)return false;
        for(unsigned i=0;i<r.rowCount;i++)if(i!=r.ordinal){
            auto row=r.rows+size_t(i)*80;
            if(field<unsigned>(row,0x1c)==r.first&&field<unsigned>(row,0x20)==r.count&&field<int>(row,0x24)==r.base)return false;
        }
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#ifdef SKS_FAULT_TEST
inline int primeDrawPool(const std::filesystem::path&){return 0;}
inline void pollDrawPool(uint64_t){}
inline SetupResult prepare11(){return {SetupStage::Ready};}
inline SetupResult prepare(){return {SetupStage::Ready};}
inline void publish(const Routes&){}
inline void suspend(){}
inline std::string report(){return {};}
#else
int primeDrawPool(const std::filesystem::path& root) noexcept;
void pollDrawPool(uint64_t now) noexcept;
SetupResult prepare11();
SetupResult prepare();
void publish(const Routes&);
void suspend();
std::string report();
#endif
}
