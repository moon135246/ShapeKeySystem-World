#pragma once
#include "形态模型.hpp"
#include <dxgiformat.h>

namespace sks::mirror {
// Account for the whole outfit before creating any views. The same image can
// be a base colour on one mesh and a mask or an emitter on another.
inline constexpr unsigned textureBudget=240u<<20, maxImages=256, maxLayered=64;
struct TexInfo {
    unsigned width{},height{},levels{},layers{},depth{},type{},format{};
    unsigned block=4,unit=16;
    DXGI_FORMAT linear{},srgb{},shared{};
    static TexInfo parse(std::span<const uint8_t> header,unsigned type){
        TexInfo t;
        t.type=type;t.levels=at<unsigned>(header,20);t.width=at<unsigned>(header,24);t.height=at<unsigned>(header,28);
        t.layers=at<unsigned>(header,32);t.format=at<unsigned>(header,36);t.depth=at<unsigned>(header,40);
        const unsigned kind=at<unsigned>(header,16);
        check(at<unsigned>(header,0)==5784916&&at<unsigned>(header,4)==16&&
            (kind==type||(type==5&&kind==2&&t.layers==1))&&
            t.width&&t.height&&t.width<=16384&&t.height<=16384&&t.levels&&t.levels<=15&&
            ((type==2&&t.layers==1)||(type==3&&t.layers==1&&t.depth&&t.depth<=512&&t.width<=2048&&t.height<=2048)||
             (type==5&&t.depth==1&&t.layers&&t.layers<=256)||(type==6&&t.depth==1&&t.layers==6&&t.width==t.height)),
             "TEX header");
        if(type==2)t.depth=1;
        check(std::max({t.width,t.height,t.depth})>>(t.levels-1),"TEX levels");
        switch(t.format){
        case 1:t.linear=DXGI_FORMAT_R32G32B32A32_FLOAT;t.block=1;break;
        case 2:t.linear=DXGI_FORMAT_R16G16B16A16_FLOAT;t.block=1;t.unit=8;break;
        case 9:t.srgb=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;t.shared=DXGI_FORMAT_R8G8B8A8_TYPELESS;[[fallthrough]];
        case 7:t.linear=DXGI_FORMAT_R8G8B8A8_UNORM;t.block=1;t.unit=4;break;
        case 19:t.linear=DXGI_FORMAT_R8G8_UNORM;t.block=1;t.unit=2;break;
        case 23:t.srgb=DXGI_FORMAT_BC1_UNORM_SRGB;t.shared=DXGI_FORMAT_BC1_TYPELESS;[[fallthrough]];
        case 22:t.linear=DXGI_FORMAT_BC1_UNORM;t.unit=8;break;
        case 24:t.linear=DXGI_FORMAT_BC4_UNORM;t.unit=8;break;
        case 26:t.linear=DXGI_FORMAT_BC5_UNORM;break;
        case 28:t.linear=DXGI_FORMAT_BC6H_UF16;break;
        case 29:t.linear=DXGI_FORMAT_BC6H_SF16;break;
        case 31:t.srgb=DXGI_FORMAT_BC7_UNORM_SRGB;t.shared=DXGI_FORMAT_BC7_TYPELESS;[[fallthrough]];
        case 30:t.linear=DXGI_FORMAT_BC7_UNORM;break;
        default:throw std::runtime_error("TEX format");
        }
        return t;
    }
    unsigned extent(unsigned i)const{return std::max(width,height)>>i;}
    unsigned pitch(unsigned i)const{return unit*((std::max(1u,width>>i)+block-1)/block);}
    uint64_t slice(unsigned i)const{return uint64_t(pitch(i))*((std::max(1u,height>>i)+block-1)/block);}
    uint64_t bytes(unsigned i)const{return slice(i)*std::max(1u,depth>>i);}
    bool classicMip(unsigned first)const{return type==2&&format==2&&extent(first)>256&&first+1<levels;}
    uint64_t cost(unsigned first,bool warp)const{
        uint64_t n=0;
        for(unsigned i=first;i<levels;++i)n+=layers*bytes(i);
        // WARP uses a separate typed resource for an encoded or lower-mip classic view.
        if(warp&&type==2){
            if(srgb)n*=2;
            else if(classicMip(first))n+=n-bytes(first);
        }
        return n;
    }
    unsigned preferred(unsigned limit)const{
        unsigned first=0;
        while(first+1<levels&&extent(first)>limit)++first;
        return first;
    }
};

// TEX v16 offsets are layer-major, mip-minor. For volumes each entry
// contains all depth slices. Validate skipped mips too, before allocating.
struct TextureFile {
    std::ifstream input;
    TexInfo info;
    std::vector<uint64_t> offsets;
    TextureFile(const std::filesystem::path& path,unsigned type):input(path,std::ios::binary|std::ios::ate){
        check(bool(input),"open TEX failed");
        const auto length=input.tellg();
        check(length>=192&&length<=512ll*1024*1024,"TEX file size");
        std::array<uint8_t,184> header;
        check(bool(input.seekg(0).read(reinterpret_cast<char*>(header.data()),header.size())),"TEX header read");
        info=TexInfo::parse(header,type);
        offsets.resize(info.layers*info.levels);
        const size_t tableBytes=sizeof(uint64_t)*offsets.size();
        check(bool(input.read(reinterpret_cast<char*>(offsets.data()),tableBytes)),"TEX mip table");
        uint64_t end=header.size()+tableBytes;
        for(unsigned i=0;i<offsets.size();++i){
            const auto offset=offsets[i],size=info.bytes(i%info.levels);
            check(offset>=end&&offset<=uint64_t(length)&&size<=uint64_t(length)-offset,"TEX mip range");
            end=offset+size;
        }
    }
};

struct TexturePlan {
    struct Request {
        TexInfo tex;
        unsigned first{},priority{};
        uint64_t size{};
        std::string error;
    };
    using Key=std::pair<std::string,unsigned>;
    std::map<Key,Request> images;
    unsigned flat{},layered{},reduced{},omitted{};
    uint64_t total{};
    // The caller inspects just the header. Never hold an open file or a
    // full-resolution CPU copy for each texture while planning the outfit.
    template<class Inspect>
    void add(const std::string& path,unsigned type,bool base,bool keyed,bool visible,bool warp,Inspect inspect){
        if(path.empty()||path.starts_with("Assets\\default_tex\\"))return;
        auto key=Key{path,type};
        const unsigned priority=(visible?2u:0u)+(keyed?2u:base?1u:0u);
        if(auto p=images.find(key);p!=images.end()){
            p->second.priority=std::max(p->second.priority,priority);
            return;
        }
        auto& count=type==2?flat:layered;
        if(count>=(type==2?maxImages:maxLayered))return;
        auto& r=images[key];++count;
        try{r.tex=inspect();}
        catch(const std::exception& e){r.error=e.what();return;}
        const unsigned limit=base?(keyed?4096:total<(32u<<20)&&r.tex.srgb?2048:1024):
                              type==2&&r.tex.format==2?512:1024;
        r.priority=priority;r.first=r.tex.preferred(limit);
        r.size=r.tex.cost(r.first,warp);
        if(r.size>textureBudget&&r.first+1==r.tex.levels){
            r.size=0;r.error="TEX budget";++omitted;return;
        }
        total+=r.size;
    }
    void fit(bool warp){
        // Trim the costliest mip relative to its use. Leave single-level
        // textures intact and keep all variants resident across mask changes.
        while(total>textureBudget){
            Request* trim=nullptr;Request* drop=nullptr;
            for(auto& [key,r]:images)if(r.size){
                if(!drop||r.priority<drop->priority||(r.priority==drop->priority&&r.size>drop->size))drop=&r;
                if(r.first+1>=r.tex.levels||r.tex.extent(r.first+1)<128)continue;
                if(!trim||(r.size>>r.priority)>(trim->size>>trim->priority))trim=&r;
            }
            auto& r=*(trim?trim:drop);
            total-=r.size;
            if(trim){r.size=r.tex.cost(++r.first,warp);total+=r.size;++reduced;}
            else{r.size=0;r.error="TEX budget";++omitted;}
        }
    }
};
}
