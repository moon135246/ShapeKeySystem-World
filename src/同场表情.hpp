// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "自适应表情.hpp"
#include "分人组合.hpp"

namespace sks {
// Visitors inherit calibration and correction switches, never local pins,
// timelines or an in-progress panel preview.
inline Control visitorControl(const Control& local){
    Control c;
    c.signals=local.signals;
    c.fitBlink=local.fitBlink;c.fitContact=local.fitContact;
    return c;
}
inline Profile visitorProfile(const Profile& saved,const Outfit& outfit,const Control& control,
                              bool npc,bool off){
    auto profile=outfitDefaults(saved,outfit,control,false);
    profile.mode=off?"off":"auto";
    std::erase_if(profile.rows,[&](const auto& item){
        return std::none_of(outfit.rows.begin(),outfit.rows.end(),[&](const auto& r){return r.id==item.first;});
    });
    if(npc)for(auto& [id,row]:profile.rows)row.tongueCue.reset();
    return profile;
}

// Called under the snapshot lock (if present). The mesh and the fitted
// weights must belong to the same actor, including in the passive fast path.
inline bool mixAndFit(combo::Snapshot* snapshot,uint32_t part,uint64_t tick,const Mesh& m,
                      RowPose& pose,const RowSettings* row,const Control& control,float gain,
                      fit::State* state){
    auto mixed=snapshot?snapshot->mix(part,m.ordinal,pose,row,tick):nullptr;
    if(!state||!row||state->plan().terms.empty()||(snapshot&&snapshot->noFaceInput))return false;
    auto held=[&](uint32_t key){
        return mixed&&!snapshot->blends[mixed->first+key-1].owner.empty();
    };
    auto sculpt=[&](uint32_t key){
        return mixed&&!mixed->passive&&snapshot->blends[mixed->first+key-1].sculpt;
    };
    state->adjust(m,pose,*row,control,gain,held,sculpt);
    if(mixed)for(auto c:state->changes){
        auto& k=snapshot->keys[mixed->first+c.key-1];
        k.base=k.current=k.target=c.value;
    }
    return !state->changes.empty();
}
}
