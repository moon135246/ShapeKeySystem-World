#pragma once
#include "形态模型.hpp"

namespace sks {
// Cached for the same lifetime as the mesh. The mirror is fed by final
// weights including manual edits, external overrides and authored rests.
struct MirrorMeter {
    struct Term {const Key* key{};float factor{};};
    std::array<Term,5> terms{};
    size_t support{};
    bool composite{},eye{};
    void add(size_t index,const Key& key,float factor){
        if(terms[index].key)return;
        for(auto& t:terms)if(t.key==&key)return;
        terms[index]={&key,factor};
        if(!index)++support; // Preserve the original fallback for a lone named key.
        else composite=true;
        // Eye highlights and shadows may carry the whole face dictionary
        // with empty or round-off-only deltas. Prefer the real moving mesh.
        for(const auto& d:key.rows)
            if(std::max({std::abs(d.v[0]),std::abs(d.v[1]),std::abs(d.v[2])})>1e-4f)++support;
    }
    float read(const Weights& weights,const std::set<std::string>& enabled,const ExtendedKeys& extended={})const{
        float result=0;
        for(auto& term:terms)if(term.key){
            auto v=effectiveWeight(*term.key,weights,&enabled,extended);
            // A composite sum saturates at full closure. If the primary
            // itself has gone beyond it, display its actual travel instead.
            if(eye && &term==&terms[0] && v>1)return v;
            result+=term.factor*v;
        }
        return composite?std::clamp(result,0.f,1.f):result;
    }
};
using MirrorMeters=std::array<MirrorMeter,3>;
}
