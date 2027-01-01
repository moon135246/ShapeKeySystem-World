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
// An unsigned historical row has no evidence for ordinal relocation. Even
// at its exact resource/ordinal, require compatible keys and mesh type.
inline bool keysFit(const RowSettings& r,const EquippedRow& row){
    auto& m=*row.mesh;
    if((r.time&&m.relative)||(!m.relative&&!r.manual.empty()))return false;
    auto exists=[&](auto& kv){
        return std::any_of(m.keys.begin()+1,m.keys.end(),[&](auto& key){return key.name==kv.first;});
    };
    return std::all_of(r.manual.begin(),r.manual.end(),exists)&&std::all_of(r.bindings.begin(),r.bindings.end(),exists);
}
inline bool legacyFits(const RowSettings& r,const EquippedRow& row){
    if(!keysFit(r,row))return false;
    int t=catalog::templateIndex(r.character);
    return t<0||!row.mesh->relative||row.matches[t].score()>0;
}
inline void alignRows(Profile& p,const Outfit& outfit){
    using Signature=std::pair<std::string,std::string>;
    std::map<Signature,std::vector<RowId>> destinations;
    std::map<Signature,size_t> sources;
    std::map<RowId,const EquippedRow*> live;
    auto selected=[&](const RowId& id,const RowSettings& r){
        auto it=p.selected.find({id.first,r.signature});
        return it==p.selected.end()||it->second==r.character;
    };
    for(auto& row:outfit.rows){
        live.emplace(row.id,&row);
        destinations[{row.id.first,row.signature}].push_back(row.id);
    }
    // Revisit unsigned rows parked during an earlier outfit change. The
    // original ordinal is the only location a legacy row may ever claim.
    for(auto it=p.rows.begin();it!=p.rows.end();){
        auto& r=it->second;
        if(it->first.second<65536||!r.signature.empty()||!r.fileOrdinal){++it;continue;}
        RowId id{it->first.first,*r.fileOrdinal};
        if(!live.contains(id)||p.rows.contains(id)||!legacyFits(r,*live.at(id))){++it;continue;}
        auto node=p.rows.extract(it++);node.key()=id;p.rows.insert(std::move(node));
    }
    for(auto& [id,r]:p.rows)if(!r.signature.empty()&&selected(id,r))++sources[{id.first,r.signature}];
    std::map<RowId,RowSettings> moved;
    for(auto i=p.rows.begin();i!=p.rows.end();){
        if(i->second.signature.empty()){
            auto target=live.find(i->first);
            if(target==live.end()||legacyFits(i->second,*target->second)){++i;continue;}
            // A temporary parking slot must never become a new legacy identity.
            i->second.fileOrdinal=i->first.second;
            moved.insert(p.rows.extract(i++));continue;
        }
        Signature k{i->first.first,i->second.signature};
        auto t=destinations.find(k);
        if(t==destinations.end()&&!live.contains(i->first)){++i;continue;}
        if(i->first.second>=65536&&(t==destinations.end()||t->second.size()!=1||sources[k]!=1)){++i;continue;}
        if(!i->second.fileOrdinal)i->second.fileOrdinal=i->first.second;
        auto node=p.rows.extract(i++);moved.insert(std::move(node));
    }
    for(auto& [id,r]:moved){
        Signature k{id.first,r.signature};
        const auto& to=destinations[k];
        if(to.size()==1&&sources[k]==1&&selected(id,r)&&!p.rows.contains(to.front()))p.rows.emplace(to.front(),std::move(r));
        else {
            // Park ambiguous or missing rows outside the uint16 MOD3 ordinal range.
            RowId parked{id.first,65536};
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
inline Profile::MasterTarget masterTarget(const Outfit& outfit,const linked::Group& group,const std::string& scope){
    Profile::MasterTarget result{scope};
    for(auto [i,_]:group.members){
        const auto& row=outfit.rows[i];
        result.meshes.emplace(row.id.first,row.signature);
    }
    return result;
}
inline void editTotal(Profile& p,const Outfit& outfit,const linked::Group& group,const std::string& scope,
                      std::optional<float> value={}){
    Profile::Total key{group.id,masterTarget(outfit,group,scope)};
    p.masters.erase(group.id); // Explicit edit/release of the legacy total.
    if(value)p.totals[key]=*value;
    else p.totals.erase(key);
}
inline std::string gainScope(int choice){
    return choice>=0?catalog::templates[choice].id:(choice==-2?"@mixed":"@custom");
}
// Absolute meshes have no template matches of their own. Only a relative
// mesh in the very same model can establish ownership for a new time edit.
inline bool modelHasRole(const Profile& active,const Outfit& outfit,const EquippedRow& target){
    if(catalog::templateIndex(active.blinkScope)<0)return false;
    for(auto& row:outfit.rows)if(row.id.first==target.id.first&&row.mesh->relative){
        auto it=active.rows.find(row.id);
        if(it!=active.rows.end()&&it->second.character==active.blinkScope&&it->second.signature==row.signature)return true;
    }
    return false;
}
inline void alignTimes(Profile& p,const Outfit& outfit,const std::string& scope){
    for(auto& row:outfit.rows)if(!row.mesh->relative){
        auto current=p.rows.find(row.id);
        if(current!=p.rows.end()&&current->second.character.empty())continue; // Unattributed legacy time.
        auto match=p.rows.end();
        for(auto it=p.rows.begin();it!=p.rows.end();++it){
            if(it->first.first!=row.id.first||it->second.signature!=row.signature||it->second.character!=scope)continue;
            if(match!=p.rows.end()){match=p.rows.end();break;}
            match=it;
        }
        if(match==current)continue;
        if(current!=p.rows.end()){
            RowId parked{row.id.first,65536};while(p.rows.contains(parked))++parked.second;
            auto node=p.rows.extract(current);
            if(!node.mapped().fileOrdinal)node.mapped().fileOrdinal=row.id.second;
            node.key()=parked;p.rows.insert(std::move(node));
        }
        if(match!=p.rows.end()&&std::count_if(outfit.rows.begin(),outfit.rows.end(),[&](auto& other){
            return other.id.first==row.id.first&&other.signature==row.signature;
        })==1){
            auto node=p.rows.extract(match);node.key()=row.id;p.rows.insert(std::move(node));
        }
    }
}
inline Profile outfitDefaults(const Profile& saved,const Outfit& outfit,const Control& control,bool local=true){
    Profile effective=saved;
    if(!local)effective.masters.clear();
    alignRows(effective,outfit);
    for(auto& [_,r]:effective.rows){if(local)r.following.clear();else r.releaseManual();}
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
    effective.blinkScope=gainScope(choice);
    alignTimes(effective,outfit,effective.blinkScope);
    // Old totals still use their exact equipment scope + raw linked name.
    // New ones additionally require the same role and verified mesh members.
    if(local)for(auto& [key,value]:saved.totals){
        const auto& [id,target]=key;
        auto g=outfit.channels.byName.find(id);
        if(g==outfit.channels.byName.end()||target.scope!=effective.blinkScope)continue;
        if(masterTarget(outfit,outfit.channels.groups[g->second],effective.blinkScope)==target)
            effective.masters[id]=value;
    }
    for(const auto& [id,value]:effective.masters){
        auto found=outfit.channels.byName.find(id);
        if(found==outfit.channels.byName.end())continue;
        const auto& group=outfit.channels.groups[found->second];
        const bool extend=WeightRange{group.low,group.high}.unit();
        for(auto [i,j]:group.members){
            const auto& row=outfit.rows[i];const auto& k=row.mesh->keys[j];
            auto& r=effective.rows[row.id];r.signature=row.signature;
            if(!r.manual.contains(k.name))r.following[k.name]=WeightRange{k.low,k.high}.limit(value,extend);
        }
    }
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
