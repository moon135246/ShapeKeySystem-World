#pragma once
#include "模型部位.hpp"
#include "形态模型.hpp"
#include <memory>
#include <bitset>
#include "场景光照.hpp"
namespace sks::mirror {
// MOD3 row indices cover every LOD, including meshes without shape keys.
// A single piece can have over 300 rows even with fewer than 100 bones.
constexpr unsigned slots=modelSlots, boneLimit=256, rowLimit=512;
// Row-vector matrices from MT Framework. Only plain values cross the thread boundary.
struct Matrix {float a[4][4];};
// Only stable layout information crosses to the mirror. Slot and ordinal disambiguate
// identical material names. The CRC is computed over the actual neutral vertex bytes.
struct KeyedMesh {
    unsigned slot{},row{},vertices{},stride{};
    uint32_t basis{};
    bool dynamicNormals{};
    bool operator==(const KeyedMesh&)const=default;
};
struct Outfit {
    struct Piece {
        std::string path;
        unsigned bones{},rows{};
        std::array<uint16_t,boneLimit> ids{};
        std::array<uint16_t,rowLimit> materials{},groups{},lod{};
    };
    std::array<Piece,slots> pieces;
    uint64_t change{};
    std::vector<KeyedMesh> keyed;
};
struct Masks {
    std::bitset<rowLimit> observed,hidden;
    bool show(unsigned row,bool fallback)const{
        return observed.test(row)?!hidden.test(row):fallback;
    }
};
struct LensSample {
    Matrix view{},proj{};
    int x{},y{},w{},h{},screenW{},screenH{};
    Vec3 position{};
    float cosine{},sine{};
    bool ready=false;
};
struct Body {
    LensSample lens;
    std::shared_ptr<const SceneLight> lighting;
    std::shared_ptr<const Outfit> outfit;
    std::array<std::vector<Matrix>,slots> pose;
    std::array<Masks,slots> mask;
    unsigned motion{},observed{};
    float time{};
    bool heldLight=false;
};
// Light tables are triple-buffered independently from the skeleton. Keep the last
// complete numeric sample across a brief swap, never across players, loads or teleports.
struct LightHistory {
    std::shared_ptr<const SceneLight> last;
    LensSample lens{};
    uint64_t identity{},stamp{};
    void submit(Body& body,uint64_t change,uint64_t now){
        body.heldLight=false;
        if(body.lens.ready&&body.lighting&&body.lighting->valid()){
            last=body.lighting;lens=body.lens;identity=change;stamp=now;return;
        }
        body.lighting.reset();
        bool same=last&&identity==change&&now>=stamp&&now-stamp<=112;
        if(same&&body.lens.ready){
            same=lens.w==body.lens.w&&lens.h==body.lens.h;
            float dot=0;
            for(int i=0;i<3;++i)dot+=lens.view.a[i][2]*body.lens.view.a[i][2];
            if(!(dot>.85f))same=false;
        }
        for(int i=0;i<3;++i)if(!(std::abs(body.lens.position[i]-lens.position[i])<75.f))same=false;
        if(!same){last.reset();return;}
        body.lighting=last;body.heldLight=true;
    }
};
inline bool validMatrix(const Matrix& m){
    for(auto& row:m.a)for(float v:row)if(!std::isfinite(v)||std::abs(v)>1000000)return false;
    for(int i=0;i<3;i++){
        auto a=m.a[i];float q=a[0]*a[0]+a[1]*a[1]+a[2]*a[2];
        if(q>400||std::abs(a[3])>.01f)return false; // a scaled-away helper may have zero scale
    }
    return std::abs(m.a[3][3]-1)<.01f;
}
struct Origin {
    Vec3 position;
    float x,z;
    bool init(){
        float n=std::hypot(x,z);
        if(!std::isfinite(n)||n<.1f||n>5.f)return false;
        x/=n;z/=n;return true;
    }
    // Take out the actor's travel and facing, retain the animation of the pelvis and every child.
    bool center(Matrix& m)const{
        if(!validMatrix(m))return false;
        for(unsigned i=0;i<3;i++)m.a[3][i]-=position[i];
        m.a[3][1]-=100;
        for(auto& r:m.a){
            float a=r[0],b=r[2];
            r[0]=a*x+b*z;r[2]=b*x-a*z;
        }
        for(int i=0;i<3;i++)if(!std::isfinite(m.a[3][i])||std::abs(m.a[3][i])>1200)return false;
        return true;
    }
};
}
