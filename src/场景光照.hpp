#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace sks::mirror {
// Numeric fields from CBLight, CBLightParameters, CBRenderFrame and CBMhMaterialGlobal.
// No game pointers or command-list objects go to the window thread.
struct Lamp {
    float position[4],direction[4];
    uint32_t fields[4];
    float color[4];
    float shadow[16],projection[16],params[4];
    uint32_t atlas[4];
    unsigned kind()const{return fields[0]&255;}
    unsigned channel()const{return (fields[0]>>8)&255;}
    bool valid()const{
        if(kind()<1||kind()>3)return false;
        for(float v:position)if(!std::isfinite(v)||std::abs(v)>2e6f)return false;
        for(float v:direction)if(!std::isfinite(v)||std::abs(v)>1e5f)return false;
        for(float v:color)if(!std::isfinite(v)||std::abs(v)>1.e11f)return false;
        float factors[3]{};memcpy(factors,fields+1,sizeof factors);
        for(float v:factors)if(!std::isfinite(v)||std::abs(v)>1.e10f)return false;
        if(kind()!=2){
            float n=direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2];
            if(n<.8f||n>1.2f)return false;
        }
        return kind()==1||position[3]>.001f;
    }
};
static_assert(sizeof(Lamp)==224);
// Estimate the balance between spotlights and diffuse fill at the hunter, in
// world space. This only steers the mirror's display curve and shadow budget.
// Never rewrite the shader's light colours or reorder the light buffer.
struct LightPlan {
    struct Candidate {unsigned index;float priority;};
    std::array<Candidate,256> candidates;
    unsigned count{};
    float direct{};
    static float luma(float r,float g,float b){
        return std::max(0.f,.2126f*r+.7152f*g+.0722f*b);
    }
    static float spot(const Lamp& lamp,const std::array<float,3>& root){
        // Approximate source radius, outer cone cosine and inverse penumbra
        // width. Sample the torso and head, independent of pose and crop.
        float p[3];memcpy(p,lamp.fields+1,sizeof p);
        float x=root[0]-lamp.position[0],z=root[2]-lamp.position[2];
        float range2=lamp.position[3]*lamp.position[3],sum=0;
        for(float height:{95.f,140.f,165.f}){
            float y=root[1]+height-lamp.position[1];
            float d2=x*x+y*y+z*z;
            if(d2>=range2||d2<.001f)continue;
            const auto& dir=lamp.direction;
            float cosine=(x*dir[0]+y*dir[1]+z*dir[2])/std::sqrt(d2);
            float cone=std::clamp((cosine-p[1])*p[2],0.f,1.f);
            float t=d2/range2,falloff=cone*(1.f-t*t);
            sum+=falloff*falloff/std::max(1.f,d2+p[0]*p[0]);
        }
        // The scene uses centimetres. Normalize inverse square distance to 1 m.
        return (10000.f/3.f)*sum*luma(lamp.color[0],lamp.color[1],lamp.color[2]);
    }
    void add(unsigned index,const Lamp& lamp,const std::array<float,3>& root){
        const float energy=lamp.kind()==3?spot(lamp,root):0;
        direct+=energy;
        if(!(lamp.fields[0]&0x01000000)||lamp.kind()==2)return;
        candidates[count++]={index,lamp.kind()==1?INFINITY:energy};
    }
    void prioritize(unsigned capacity){
        if(count<=capacity)return;
        std::sort(candidates.begin(),candidates.begin()+count,[](auto a,auto b){
            return a.priority==b.priority?a.index<b.index:a.priority>b.priority;
        });
    }
    float contrast(const float (&sh)[7][4])const{
        // Calibrated against the inventory, hub and high-contrast character
        // preview. Bound the ratio in unlit rooms and ease between responses.
        const float fill=std::max(.2f,luma(sh[0][3],sh[1][3],sh[2][3]));
        const float t=std::clamp(direct/(200.f*fill)-1.f,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
};
struct LightData {
    uint32_t offset{},count{},primary{},flags{};
    float controls[4]{};
    float sh[7][4]{};
    float matrices[32]{};
    uint32_t ranges[8]{};
};
static_assert(sizeof(LightData)==304);
struct SceneLight {
    LightData data{};
    uint32_t timing[20]{};
    float global[8]{};
    std::array<Lamp,256> params{};
    bool valid()const{
        if(!data.count||data.count>256||data.offset>256-data.count)return false;
        for(float v:global)if(!std::isfinite(v)||std::abs(v)>1.e5f)return false;
        for(float v:data.controls)if(!std::isfinite(v)||std::abs(v)>1.e5f)return false;
        for(auto& l:data.sh)for(float v:l)if(!std::isfinite(v)||std::abs(v)>1e4f)return false;
        for(unsigned i=0;i<data.count;++i)if(!params[i].valid())return false;
        return true;
    }
};
}
