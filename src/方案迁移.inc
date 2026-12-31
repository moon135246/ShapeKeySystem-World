// Included after the profile and matching types. Legacy rows lack a fingerprint:
// never guess a new mesh for them, and only recognize known historical defaults.
inline std::string meshSignature(const Mesh& m){
    std::vector<std::string_view> names;
    for(size_t i=1;i<m.keys.size();++i)names.push_back(m.keys[i].name);
    std::sort(names.begin(),names.end());
    uint64_t hash=14695981039346656037ull;
    for(auto name:names){for(unsigned char c:name)hash=(hash^c)*1099511628211ull;hash*=1099511628211ull;}
    return std::to_string(m.count)+"/"+std::to_string(m.relative)+"/"+std::to_string(names.size())+"/"+
           std::to_string(hash)+"/"+m.materialName;
}
inline void alignRows(Profile& p,const Outfit& outfit){
    using Signature=std::pair<std::string,std::string>;
    std::map<Signature,std::vector<RowId>> destinations;
    std::map<Signature,size_t> sources;
    std::set<RowId> live;
    for(auto& row:outfit.rows){
        live.insert(row.id);
        destinations[{row.id.first,row.signature}].push_back(row.id);
    }
    for(auto& [id,r]:p.rows)if(!r.signature.empty())++sources[{id.first,r.signature}];
    std::map<RowId,RowSettings> moved;
    for(auto i=p.rows.begin();i!=p.rows.end();){
        if(i->second.signature.empty()){++i;continue;}
        Signature k{i->first.first,i->second.signature};
        auto t=destinations.find(k);
        if(t==destinations.end()&&!live.contains(i->first)){++i;continue;}
        if(i->first.second>=65536&&(t==destinations.end()||t->second.size()!=1||sources[k]!=1)){++i;continue;}
        auto node=p.rows.extract(i++);moved.insert(std::move(node));
    }
    for(auto& [id,r]:moved){
        Signature k{id.first,r.signature};
        const auto& to=destinations[k];
        if(to.size()==1&&sources[k]==1&&!p.rows.contains(to.front()))p.rows.emplace(to.front(),std::move(r));
        else {
            // Park ambiguous or missing rows outside the uint16 MOD3 ordinal range.
            RowId parked{id.first,65536};
            if(r.manual.empty()&&!r.time&&!r.tongueCue&&std::any_of(p.rows.begin(),p.rows.end(),[&](const auto& kv){
                const auto& orig=kv.second;
                return kv.first.first==id.first&&kv.first.second>=65536&&orig.signature==r.signature&&
                    orig.character==r.character&&orig.bindings==r.bindings&&orig.manual.empty()&&!orig.time&&!orig.tongueCue;
            }))continue;
            while(p.rows.contains(parked))++parked.second;
            p.rows.emplace(parked,std::move(r));
        }
    }
}
inline bool upgradeLegacy(RowSettings& r,const catalog::Matches& matches){
    if(r.reviewed||(!r.character.empty()&&r.character!="shinano")||matches[0].count!=42)return false;
    static const char* names[]={"eye_close_L","eye_close_R","mouth_a1","eyebrow_up_L","eyebrow_up_R",
        "eyebrow_down_L","eyebrow_down_R","eyebrow_sad1_L","eyebrow_sad1_R","eye_look_up","eye_look_down",
        "eye_look_left","eye_look_right","mouth_smile_L","mouth_smile_R","mouth_sad_L","mouth_sad_R",
        "mouth_wide_L","mouth_wide_R","mouth_narrow_L","mouth_narrow_R","eyebrow_angry1_L","eyebrow_angry1_R"};
    size_t n=r.bindings.size();if(n!=3&&n!=std::size(names))return false;
    int exact=0;
    for(size_t i=0;i<n;++i){
        auto it=r.bindings.find(names[i]);if(it==r.bindings.end()||!matches[0].keys.contains(names[i]))return false;
        if(it->second==int(i))++exact;
    }
    if(exact<(n==3?3:21))return false;
    for(size_t i=0;i<n;++i)if(r.bindings.at(names[i])==int(i))
        r.bindings[names[i]]=catalog::source(matches[0].keys.at(names[i]));
    for(auto& [name,slot]:matches[0].keys)r.bindings.try_emplace(name,catalog::source(slot));
    r.reviewed=true;r.character="shinano";return true;
}
inline Profile outfitDefaults(const Profile& saved,const Outfit& outfit,const Control& control,bool local=true){
    Profile effective=saved;
    if(!local)effective.masters.clear();
    alignRows(effective,outfit);
    for(auto& [_,r]:effective.rows){if(local)r.following.clear();else r.releaseManual();}
    for(const auto& [id,value]:effective.masters){
        auto found=outfit.channels.byName.find(id);
        if(found==outfit.channels.byName.end())continue;
        const auto& group=outfit.channels.groups[found->second];
        const bool extend=WeightRange{group.low,group.high}.unit();
        for(auto [i,j]:group.members){
            const auto& row=outfit.rows[i];const auto& k=row.mesh->keys[j];
            auto& r=effective.rows[row.id];
            if(!r.manual.contains(k.name))r.following[k.name]=WeightRange{k.low,k.high}.limit(value,extend);
        }
    }
    for(auto& row:outfit.rows){
        auto i=effective.rows.find(row.id);
        if(i!=effective.rows.end()){
            i->second.signature=row.signature;
            i->second.suppressed.clear();
            for(const auto& [name,slot]:row.excluded){
                auto b=i->second.bindings.find(name);
                if(b!=i->second.bindings.end()&&b->second==catalog::source(slot))i->second.suppressed.insert(name);
            }
            upgradeLegacy(i->second,row.matches);
        }
    }
    int choice=outfit.defaultChoice(effective);
    effective.blinkScope=choice>=0?catalog::templates[choice].id:(choice==-2?"@mixed":"@custom");
    if(choice<0)return effective;
    for(const auto& row:outfit.rows){
        if(!row.matches[choice].score())continue;
        auto& r=effective.rows[row.id];r.signature=row.signature;
        if(assignedTemplate(&r,row.matches)>=0)continue;
        RowSettings defaults;
        applyCharacter(defaults,row.matches,choice,control);
        r.bindings.merge(defaults.bindings);
        r.character=std::move(defaults.character);r.reviewed=true;
    }
    return effective;
}
inline int drivenCount(const Outfit& outfit,const Profile& profile,int choice){
    if(choice<0)return 0;
    std::set<int> slots;
    for(auto& row:outfit.rows){
        auto i=profile.rows.find(row.id);if(i==profile.rows.end())continue;
        for(auto& [key,slot]:row.matches[choice].keys){
            auto b=i->second.bindings.find(key);
            if(b!=i->second.bindings.end()&&b->second>=0&&!i->second.suppressed.contains(key))slots.insert(slot);
        }
    }
    return int(slots.size());
}
