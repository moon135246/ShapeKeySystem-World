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
    float missingSun{},dimSun{};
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
    static float ease(float t){
        t=std::clamp(t,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    void observePrimary(const Lamp& src,float scale){
        // Use the original key, before limiting it for the private atlas.
        // Local lights and ambient fill can stay fixed as daylight fades.
        // Ease out before full daylight. The observed primary luminance
        // is ~38 at night and ~115 by day, but at dawn the local preview
        // already looks daylit. Keep the correction bounded at both ends.
        const float key=luma(src.color[0],src.color[1],src.color[2]);
        missingSun=1.f-scale;
        dimSun=missingSun*.65f*ease((70.f-key)/38.f);
    }
    float contrast(const float (&sh)[7][4])const{
        // With a bright outdoor key behind a world shadow, the ambient term
        // still includes sky light. Waiting for the studio spot/fill ratio
        // would leave even a strong local key on the soft display curve.
        const float fill=std::max(.2f,luma(sh[0][3],sh[1][3],sh[2][3]));
        const float ratio=direct/fill;
        return std::max(ease((ratio-200.f)/200.f),missingSun*ease((ratio-80.f)/120.f));
    }
};
struct LightData {
    uint32_t offset{},count{},primary{},flags{};
    float controls[4]{};
    float sh[7][4]{};
    float matrices[32]{};
    uint32_t ranges[8]{};
    // The private atlas only contains the hunter. A primary directional
    // can require world occlusion even without a per-lamp projected mask
    // (shadowed sun + frame flag 4 in the gathering hub). Use the original
    // table index before filtering and repacking the light buffer.
    float primaryScale(unsigned index,const Lamp& lamp)const{
        if(lamp.kind()!=1||(primary!=index&&primary!=offset+index))return 1;
        const auto bits=lamp.fields[0];
        if(!(bits&0x04000000)&&!((flags&4)&&(bits&0x01000000)))return 1;
        const float ambient=std::max({sh[0][3],sh[1][3],sh[2][3]});
        const float peak=std::max({.001f,lamp.color[0],lamp.color[1],lamp.color[2]});
        return std::clamp(3.14159265f*ambient/peak,.05f,1.f);
    }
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
