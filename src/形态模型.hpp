#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace sks {
using Bytes = std::vector<uint8_t>;
using Vec3 = std::array<float,3>;
inline void check(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
struct Reader {
    std::span<const uint8_t> data;
    size_t pos = 0;
    auto take(size_t n) { check(pos <= data.size() && n <= data.size()-pos, "truncated MOD3"); auto out=data.subspan(pos,n); pos+=n; return out; }
    template<class T> T get() { T v; auto b=take(sizeof v); std::memcpy(&v,b.data(),sizeof v); return v; }
    std::string name() { auto n=get<uint16_t>(); check(n && n<=63,"bad key name"); auto b=take(n);
        auto p=reinterpret_cast<const char*>(b.data());
        check(!std::memchr(p,0,n)&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,p,n,nullptr,0)>0,"invalid UTF-8 name");
        return {p,b.size()}; }
    float number() { auto f=get<float>(); check(std::isfinite(f),"non-finite number"); return f; }
};
template<class T> T at(std::span<const uint8_t> data,size_t offset) { Reader r{data,offset}; return r.get<T>(); }
inline uint32_t crc32(std::span<const uint8_t> data) {
    // Reflected IEEE CRC-32, slicing by eight. The MOD3 extension can
    // start at any alignment on little-endian Windows x64.
    static const auto table=[] {
        std::array<std::array<uint32_t,256>,8> t{};
        for(uint32_t i=0;i<256;++i){
            uint32_t v=i;
            for(int j=0;j<8;++j)v=(v>>1)^((v&1)?0xedb88320u:0u);
            t[0][i]=v;
        }
        for(int j=1;j<8;++j)for(int i=0;i<256;++i){
            const auto v=t[j-1][i];
            t[j][i]=(v>>8)^t[0][v&255];
        }
        return t;
    }();
    uint32_t c=~0u;
    while(data.size()>=8){
        uint32_t x,y;
        std::memcpy(&x,data.data(),4);std::memcpy(&y,data.data()+4,4);
        x^=c;
        c=table[7][x&255]^table[6][(x>>8)&255]^table[5][(x>>16)&255]^table[4][x>>24]^
          table[3][y&255]^table[2][(y>>8)&255]^table[1][(y>>16)&255]^table[0][y>>24];
        data=data.subspan(8);
    }
    for(uint8_t v:data)c=(c>>8)^table[0][(c^v)&255];
    return ~c;
}
struct Delta {uint32_t index; Vec3 v;};
struct NormalTarget {uint32_t index; int8_t xyz[3];};
struct Key {
    std::string name; uint32_t parent; int32_t mask; float frame, low, high, value;
    uint8_t curve, mute; std::vector<Delta> rows;
    bool staticNormals{}; std::vector<NormalTarget> normals;
};
struct Mesh {
    std::string materialName;
    uint64_t vertexOffset{};
    uint32_t ordinal{}, count{}, stride{}, lod{}, sub{}, first{}, indices{}; int32_t base{};
    bool relative{}; float time{}; Bytes neutral; std::vector<std::vector<float>> masks; std::vector<Key> keys;
    uint8_t normalMode{};
    std::vector<uint16_t> triangles; // Local indices for optional expression contact fitting.
};
struct Model {std::vector<Mesh> meshes;};
// A v237 mesh is named for display by the material it references. Missing optional
// name metadata must not prevent a previously usable shape-key model from loading.
inline std::string meshMaterialName(std::span<const uint8_t> file,uint16_t id){
    auto count=at<uint16_t>(file,10);
    auto names=at<uint64_t>(file,64),meshes=at<uint64_t>(file,72);
    constexpr size_t width=128;
    if(id>=count||names<320||meshes>file.size()||names>meshes||count>(meshes-names)/width)return {};
    const char* begin=reinterpret_cast<const char*>(file.data()+names+id*width);
    auto end=static_cast<const char*>(std::memchr(begin,0,width));
    return end?std::string(begin,end):std::string{};
}
inline Bytes readModelFile(const std::filesystem::path& path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate); check(bool(f),"open MOD3 failed");
    const auto length=f.tellg(); check(length>=112 && length<=512ll*1024*1024,"bad MOD3 size");
    Bytes bytes(static_cast<size_t>(length)); f.seekg(0); check(bool(f.read(reinterpret_cast<char*>(bytes.data()),length)),"read failed");
    return bytes;
}
// A UV-only degenerate quad can carry an unused facial rig with invalid matrices.
// Hint for the mirror only. Do not classify by size alone or change the game's draw.
using EmptyQuad=std::array<uint8_t,24>;
inline EmptyQuad emptyQuadLayout(std::span<const uint8_t> b){
    if(b.size()<104||at<uint32_t>(b,0)!=0x444f4d||at<uint16_t>(b,4)!=237||at<uint16_t>(b,8)!=1)return {};
    auto table=at<uint64_t>(b,72),vb=at<uint64_t>(b,80),ib=at<uint64_t>(b,88),tail=at<uint64_t>(b,96);
    if(table<104||table>vb||vb>ib||ib>tail||tail>b.size()||vb-table<80||ib-vb!=128||
       tail-ib!=12||b.size()-tail>24)return {};
    auto row=b.subspan(table,80);
    if(at<uint16_t>(row,2)!=4||row[14]!=32||at<uint32_t>(row,32)!=6||
       at<uint32_t>(row,16)||at<uint32_t>(row,20)||at<uint32_t>(row,28)||at<uint32_t>(row,36))return {};
    for(unsigned i=0;i<6;i++)if(at<uint16_t>(b,ib+2*i)>=4)return {};
    const auto* first=b.data()+vb;
    for(unsigned i=0;i<12;i++)if(first[i]!=0)return {};
    for(unsigned i=1;i<4;i++){
        const auto* p=first+32*i;
        if(memcmp(first,p,20)||memcmp(first+24,p+24,8))return {};
    }
    // The engine replaces the on-disk layout hash at +24 with an internal index.
    EmptyQuad hint{};
    memcpy(hint.data(),row.data(),hint.size());
    return hint;
}
// Match stable fields only. The runtime rewrites the layout hash at +24.
inline bool matchesEmptyQuad(const EmptyQuad& hint,std::span<const uint8_t> row){
    return hint[2]==4&&row.size()>=40&&!memcmp(hint.data(),row.data(),hint.size())&&
        !at<uint32_t>(row,28)&&at<uint32_t>(row,32)==6&&!at<uint32_t>(row,36);
}
inline Model decodeModel(std::span<const uint8_t> b,bool maskedNpc=false) {
    check(at<uint32_t>(b,0)==0x444f4d && at<uint16_t>(b,4)==237,"not MOD3 v237");
    const auto n=at<uint16_t>(b,8);
    auto table=at<uint64_t>(b,72), vb=at<uint64_t>(b,80), ib=at<uint64_t>(b,88), tail=at<uint64_t>(b,96);
    check(table<=vb && vb<=ib && ib<=tail && tail<=b.size() && n*80ull<=vb-table,"invalid MOD3 sections");
    if(b.size()-tail<=24)return {};
    const size_t sig=std::min<size_t>(8,b.size()-tail-24);
    if(memcmp(b.data()+tail+24,"MHWKEYS\0",sig)!=0)return {};
    check(sig==8,"truncated MHWKEYS signature");
    Reader r{b,size_t(tail+32)};
    const auto version=r.get<uint32_t>();
    check(version==1||version==2,"unsupported MHWKEYS version");
    const auto size=r.get<uint64_t>(); const auto hash=r.get<uint32_t>();
    check(size==b.size()-r.pos && crc32(b.subspan(r.pos))==hash,"invalid MHWKEYS length or checksum");
    const auto records=r.get<uint32_t>(); check(records<=n,"bad shape mesh count");
    Model model; std::vector<bool> used(n);
    for(uint32_t record=0;record<records;++record) {
        Mesh m; m.ordinal=r.get<uint32_t>(); m.count=r.get<uint32_t>(); auto keys=r.get<uint32_t>(), masks=r.get<uint32_t>(), relative=r.get<uint32_t>();
        check(m.ordinal<n && !used[m.ordinal] && relative<=1 && keys>0 && keys<=32767 && masks<=keys,"invalid shape mesh");
        used[m.ordinal]=true; m.relative=relative!=0; m.time=r.number();
        auto row=b.subspan(table+80ull*m.ordinal,80);
        m.materialName=meshMaterialName(b,at<uint16_t>(row,6));
        check(m.count>0 && m.count==at<uint16_t>(row,2),"vertex count mismatch");
        m.stride=row[14]; m.lod=at<uint16_t>(row,8); m.sub=at<uint32_t>(row,16); m.first=at<uint32_t>(row,28); m.indices=at<uint32_t>(row,32); m.base=at<int32_t>(row,36);
        check(m.stride>=12 && m.base>=0 && m.sub<=65535 && (m.indices>0||maskedNpc) && (uint64_t(m.first)+m.indices)*2<=tail-ib,"invalid draw range");
        const auto start=vb+at<uint32_t>(row,20)+(uint64_t(m.sub)+m.base)*m.stride, end=start+uint64_t(m.count)*m.stride;
        check(start<=end && end<=ib,"invalid vertex range"); m.vertexOffset=start-vb; m.neutral.assign(b.begin()+start,b.begin()+end);
        for(uint32_t i=0;i<m.indices;++i) {const auto idx=at<uint16_t>(b,ib+2ull*(uint64_t(m.first)+i)); check(idx>=m.sub && idx-m.sub<m.count,"invalid model index");}
        if(m.relative&&m.indices%3==0&&m.indices<=300000&&keys>1){
            m.triangles.resize(m.indices);
            for(size_t j=0;j<m.indices;++j)m.triangles[j]=uint16_t(at<uint16_t>(b,ib+2*(size_t(m.first)+j))-m.sub);
        }
        for(auto& other:model.meshes)check(m.vertexOffset+m.neutral.size()<=other.vertexOffset||
            other.vertexOffset+other.neutral.size()<=m.vertexOffset,"overlapping shape meshes");
        if(version==2){
            m.normalMode=r.get<uint8_t>();
            check(m.normalMode<=2 && (!m.normalMode||m.stride>=20),"invalid morph normal mode");
        }
        std::set<std::string> maskNames,keyNames;
        for(uint32_t i=0;i<masks;++i) {
            check(maskNames.insert(r.name()).second,"duplicate mask"); auto& mask=m.masks.emplace_back(); mask.reserve(m.count);
            for(uint32_t v=0;v<m.count;++v) { auto w=r.number(); check(w>=0 && w<=1,"invalid mask"); mask.push_back(w); }
        }
        for(uint32_t i=0;i<keys;++i) {
            Key k; k.name=r.name(); k.parent=r.get<uint32_t>(); k.mask=r.get<int32_t>();
            k.frame=r.number(); k.low=r.number(); k.high=r.number(); k.value=r.number(); k.curve=r.get<uint8_t>(); k.mute=r.get<uint8_t>();
            auto rows=r.get<uint32_t>(); check(k.parent<keys && k.mask>=-1 && k.mask<int32_t(masks) && k.low<=k.high && k.curve<4 && k.mute<=1 && rows<=m.count && (i||!rows),"invalid key");
            check(keyNames.insert(k.name).second,"duplicate key");
            check(m.relative||i==0||k.frame>m.keys.back().frame,"unordered absolute frames");
            k.rows.reserve(rows);
            for(uint32_t j=0;j<rows;++j) { Delta d; d.index=r.get<uint32_t>(); check(d.index<m.count && (!j||d.index>k.rows.back().index),"bad delta index");
                for(float& x:d.v)x=r.number(); k.rows.push_back(d); }
            if(version==2){
                const auto fixed=r.get<uint8_t>();
                auto count=r.get<uint32_t>();
                check(fixed<=1 && count<=m.count && count<=(b.size()-r.pos)/7 &&
                      (!count||(i&&m.normalMode&&!fixed)),"invalid normal count");
                k.staticNormals=fixed!=0;
                k.normals.reserve(count);
                for(uint32_t j=0;j<count;++j){
                    NormalTarget t{}; t.index=r.get<uint32_t>();
                    check(t.index<m.count && (!j||t.index>k.normals.back().index),"invalid normal index");
                    int largest=0;
                    for(auto& x:t.xyz){
                        x=r.get<int8_t>();largest=std::max(largest,std::abs(int(x)));
                    }
                    check(largest>=70&&largest<=127,"invalid normal vector");
                    k.normals.push_back(t);
                }
            }
            m.keys.push_back(std::move(k));
        }
        model.meshes.push_back(std::move(m));
    }
    check(r.pos==b.size(),"unexpected trailing MHWKEYS data");
    // Only an authenticated WMP cache may have zero-index keyed rows.
    // Decode and validate the extension first, then keep visible rows only.
    if(maskedNpc)std::erase_if(model.meshes,[](const Mesh& m){return !m.indices;});
    return model;
}
inline Model load(const std::filesystem::path& path) {return decodeModel(readModelFile(path));}
using Weights=std::map<std::string,float>;
// Leave the per-pose tree unallocated on the normal automatic path.
using ExtendedKeys=std::optional<std::set<std::string>>;
// A 0..1 relative key carries a unit displacement, even on older exports.
// Explicit edits and an authored rest may extrapolate that displacement.
// Custom ranges, locked keys and absolute evaluation times remain separate.
struct WeightRange {
    float low,high;
    static bool beyondUnit(float v){return v<0||v>1;}
    bool unit()const{return low==0&&high==1;}
    bool outside(float v)const{return v<low||v>high;}
    WeightRange expanded(int mode)const{
        if(!mode||!unit())return *this;
        return mode==1?WeightRange{-1,2}:WeightRange{-10,10};
    }
    float limit(float v,bool extend=false)const{
        auto bounds=expanded(extend?2:0);
        return std::clamp(v,bounds.low,bounds.high);
    }
    float resolve(const std::string& name,float v,const ExtendedKeys& extended)const{
        return outside(v)?limit(v,extended&&extended->contains(name)):v;
    }
};
inline void apply(Bytes& vb, const Mesh& m, const Key& key, int mask, float weight) {
    for(const auto& d:key.rows) {
        auto p=vb.data()+size_t(d.index)*m.stride; Vec3 v; memcpy(v.data(),p,12);
        const float w=weight*(mask<0?1.f:m.masks[mask][d.index]);
        for(int c=0;c<3;++c)v[c]+=w*d.v[c];
        memcpy(p,v.data(),12);
    }
}
// Only MHWKEYS v2 binds extra channels. Accumulate in float before quantizing
// once, preserving both signed-byte padding and tangent handedness.
namespace morph {
inline float dot(Vec3 a,Vec3 b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline bool normalize(Vec3& v){
    const float d=dot(v,v);
    if(!(d>1e-12f)||!std::isfinite(d))return false;
    const float inv=1.f/std::sqrt(d);
    for(auto& x:v)x*=inv;
    return true;
}
inline Vec3 direction(const void* p){
    int8_t xyz[3];std::memcpy(xyz,p,3);
    Vec3 v{float(xyz[0]),float(xyz[1]),float(xyz[2])};
    normalize(v);return v;
}
inline void pack(uint8_t* p,const Vec3& v){
    for(int i=0;i<3;i++)p[i]=uint8_t(int(std::round(std::clamp(v[i],-1.f,1.f)*127.f)));
}
inline void applyNormals(std::vector<Vec3>& offsets,const Mesh& m,const Key& key,int mask,float weight){
    if(!weight||key.staticNormals||key.normals.empty())return;
    if(offsets.empty())offsets.resize(m.count);
    for(const auto& t:key.normals){
        const float w=weight*(mask<0?1.f:m.masks[mask][t.index]);
        if(!w)continue;
        const Vec3 base=direction(m.neutral.data()+t.index*m.stride+12);
        const Vec3 goal=direction(t.xyz);
        for(int c=0;c<3;c++)offsets[t.index][c]+=w*(goal[c]-base[c]);
    }
}
inline void finish(Bytes& vb,const Mesh& m,const std::vector<Vec3>& offsets){
    for(size_t i=0;i<offsets.size();++i){
        auto d=offsets[i];
        if(dot(d,d)<1e-12f)continue;
        auto p=vb.data()+i*m.stride+12;
        auto n=direction(p),t=direction(p+4);
        for(int c=0;c<3;c++)n[c]+=d[c];
        if(!normalize(n))continue;
        pack(p,n);
        if(!std::memcmp(p,m.neutral.data()+i*m.stride+12,3))continue;
        const float along=dot(n,t);
        for(int c=0;c<3;c++)t[c]-=n[c]*along;
        if(!normalize(t)){
            t=std::abs(n[0])<.8f?Vec3{0,n[2],-n[1]}:Vec3{-n[2],0,n[0]};
            normalize(t);
        }
        pack(p+4,t);
    }
}
}
// Relative keys only. A file may store a signed rest with the default
// slider endpoints. Do not widen those endpoints for ordinary drivers.
inline float relativeRest(const Key& k){
    return WeightRange{k.low,k.high}.limit(k.value,true);
}
inline float initialWeight(const Key& k){
    return k.mute?0.f:relativeRest(k);
}
inline float effectiveWeight(const Key& k,const Weights& weights,const std::set<std::string>* enabled,const ExtendedKeys& extended={}){
    if(k.mute&&(!enabled||!enabled->contains(k.name)))return 0;
    auto it=weights.find(k.name);
    return it==weights.end()?relativeRest(k):WeightRange{k.low,k.high}.resolve(k.name,it->second,extended);
}
// Owned by one Region for the lifetime of its immutable mesh. Cache the
// selection in file order, never a pointer into a transient weight map.
struct VertexKeys {
    struct Entry {unsigned key;int value;};
    struct Index {
        const Mesh* source{};
        std::vector<std::string> names;
        std::vector<float> values;
        std::vector<Entry> keys;
        bool update(const Mesh& m,const Weights& weights){
            if(source!=&m||names.size()!=weights.size())return false;
            size_t pos=0;
            for(const auto& [name,w]:weights){
                if(names[pos]!=name)return false;
                values[pos++]=w;
            }
            return true;
        }
        void rebuild(const Mesh& m,const Weights& weights){
            source=nullptr;names.clear();values.clear();keys.clear();
            for(const auto& [name,w]:weights){names.push_back(name);values.push_back(w);}
            for(unsigned i=1;i<m.keys.size();++i){
                const auto& k=m.keys[i];
                if(k.parent==i)continue;
                const auto it=std::lower_bound(names.begin(),names.end(),k.name);
                if(it!=names.end()&&*it==k.name)keys.push_back({i,int(it-names.begin())});
                // Enabled can unmute a nonzero default without a named weight.
                else if(relativeRest(k)!=0)keys.push_back({i,-1});
            }
            source=&m;
        }
    };
    std::unique_ptr<Index> index;
    const Index* select(const Mesh& m,const Weights& weights){
        if(!m.relative||m.keys.size()<128||weights.size()>=m.keys.size()/2)return nullptr;
        if(!index)index=std::make_unique<Index>();
        if(!index->update(m,weights))index->rebuild(m,weights);
        return index.get();
    }
};
inline void evaluateInto(Bytes& vb,const Mesh& m,const Weights& weights,float time,
                         const std::set<std::string>* enabled,VertexKeys* selection=nullptr,const ExtendedKeys& extended={}){
    vb=m.neutral;
    std::vector<Vec3> normals;
    auto blend=[&](const Key& key,int mask,float w,bool shade=true){
        apply(vb,m,key,mask,w);
        if(shade&&m.normalMode)morph::applyNormals(normals,m,key,mask,w);
    };
    if(m.relative) {
        auto relative=[&](const Key& k,float w){
            if(!w)return;
            blend(k,k.mask,w,!k.staticNormals);
            blend(m.keys[k.parent],k.mask,-w,!k.staticNormals);
        };
        if(auto index=selection?selection->select(m,weights):nullptr){
            for(auto e:index->keys){
                const auto& k=m.keys[e.key];
                if(k.mute&&(!enabled||!enabled->contains(k.name)))continue;
                relative(k,e.value<0?relativeRest(k):WeightRange{k.low,k.high}.resolve(k.name,index->values[e.value],extended));
            }
        }else for(size_t i=1;i<m.keys.size();++i){
            const auto& k=m.keys[i];
            if(k.parent!=i)relative(k,effectiveWeight(k,weights,enabled,extended));
        }
    } else {
        const auto& ks=m.keys;
        // Blender 4.3 absolute interpolation includes muted keyframes.
        check(std::isfinite(time),"invalid evaluation time");
        if(time<=ks.front().frame)return;
        if(time>=ks.back().frame){blend(ks.back(),-1,1);morph::finish(vb,m,normals);return;}
        auto hi=std::upper_bound(ks.begin(),ks.end(),time,[](float t,const Key& k){return t<k.frame;});
        const size_t j=hi-ks.begin(),i=j-1;
        float t=(time-ks[i].frame)/(ks[j].frame-ks[i].frame), t2=t*t,t3=t2*t;
        auto coeff=[&](uint8_t type)->std::array<float,4> {
            if(type==0)return {0,1-t,t,0};
            if(type==3)return {(1-3*t+3*t2-t3)/6,(4-6*t2+3*t3)/6,(1+3*t+3*t2-3*t3)/6,t3/6};
            float a=type==1?.71f:.5f; return {-a*t3+2*a*t2-a*t,(2-a)*t3+(a-3)*t2+1,(a-2)*t3+(3-2*a)*t2+a*t,a*t3-a*t2};
        };
        auto left=coeff(ks[i].curve),right=coeff(ks[j].curve);
        size_t indices[]={i?i-1:0,i,j,std::min(j+1,ks.size()-1)};
        for(int c=0;c<4;++c)blend(ks[indices[c]],-1,(1-t)*left[c]+t*right[c]);
    }
    morph::finish(vb,m,normals);
}
inline Bytes evaluate(const Mesh& m,const Weights& w,float time,const std::set<std::string>* enabled=nullptr){
    Bytes vb;evaluateInto(vb,m,w,time,enabled);return vb;
}
} // namespace sks
