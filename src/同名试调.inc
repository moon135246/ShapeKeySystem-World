// All indexes and temporary exceptions belong to this exact WSK_Target.
linked::Index channels;
std::vector<size_t> channelOf;
std::vector<bool> children;
std::set<linked::Id> opened;
std::map<linked::Id,float> masters;
std::set<U> pins;
std::set<linked::Id> initialGroups;
bool joined=true;
void rebuildChannels(){
    channels={};channelOf.resize(keys.size());
    for(size_t i=0;i<keys.size();++i){
        auto& k=keys[i];
        channels.add({0,i},k.path,k.name,k.low,k.high,!(k.flags&(WSK_ABSOLUTE|WSK_SEPARATOR)));
    }
    for(size_t i=0;i<channels.groups.size();++i)
        for(auto a:channels.groups[i].members)channelOf[a.key]=i;
}
const linked::Group& channel(size_t i)const{return channels.groups[channelOf[i]];}
bool master(size_t i)const{
    return i<visible.size()&&joined&&!children[i]&&channel(visible[i]).merged();
}
const linked::Group* selectedGroup(){
    auto i=size_t(msg(List,LB_GETCURSEL));
    return master(i)?&channel(visible[i]):nullptr;
}
static S groupSelector(const WSK_Key& k){
    return "-1 "+quote(k.path)+" @set "+quote(linked::name(k.name));
}
static S exactSelector(const WSK_Key& k){
    check(!(k.flags&WSK_AMBIGUOUS),"duplicate mesh signature");
    return std::to_string(k.part)+" "+quote(k.path)+" "+quote(k.signature)+" "+quote(k.name);
}
linked::Summary summary(const linked::Group& g)const{
    linked::Summary result;
    for(auto m:g.members){
        auto& k=keys[m.key];
        if(!blocked(k))result.add(k.current,pins.contains(k.id));
    }
    return result;
}
static S keyLine(const S& address,WeightRange range,float v,bool relative=true){
    bool extend=relative&&range.unit()&&range.outside(v);
    return (extend?"key+ ":"key ")+address+" "+number(range.limit(v,extend))+"\n";
}
S selectedKeyLine(){
    auto k=selected();check(k,"select key");
    return keyLine(selector(),slider.original,numeric(Precise),!(k->flags&WSK_ABSOLUTE));
}
void clearTrials(){masters.clear();pins.clear();initialGroups.clear();}
void acceptDraftWeight(){
    auto k=selected();if(!k)return;
    bool relative=!(k->flags&WSK_ABSOLUTE);
    float weight=slider.original.limit(numeric(Precise),relative);
    slider.select(slider.original,relative,weight);
    slider.show(h(Weight));
    if(relative)warnIfExtended(weight);
}
void applyKeys(float value,bool release=false,bool initial=false,bool commit=true){
    auto k=selected();if(!k)return;
    auto g=selectedGroup();
    auto& parent=channel(visible.at(size_t(msg(List,LB_GETCURSEL))));
    WeightRange range{g?g->low:k->low,g?g->high:k->high};
    bool relative=!(k->flags&WSK_ABSOLUTE);
    value=range.limit(value,relative);
    bool manual=commit&&relative&&!initial&&!release;
    if(initial&&g&&std::all_of(g->members.begin(),g->members.end(),[&](auto m){return keys[m.key].initial==value;}))initial=false;
    std::vector<WSK_Edit> edits;
    auto append=[&](const WSK_Key& item){
        WSK_Edit e{};e.op=WSK_VALUE;e.key=item.id;e.exitMs=100;e.curve=1;e.priority=100;e.ttlMs=2000;
        WeightRange bounds{item.low,item.high};
        e.value=initial?item.initial:bounds.limit(value,relative&&range.unit());e.release=release;
        if(!g&&release&&masters.contains(parent.id)){
            e.value=bounds.limit(masters.at(parent.id),WeightRange{parent.low,parent.high}.unit());e.release=0;
        }
        if(!g&&release&&initialGroups.contains(parent.id)){
            e.value=item.initial;e.release=0;
        }
        edits.push_back(e);
    };
    if(g){
        for(auto a:g->members){
            auto& item=keys[a.key];
            if(!blocked(item)&&!pins.contains(item.id))append(item);
        }
    }else append(*k);
    if(edits.empty()&&!release){status(L"没有可联动的网格，请展开后恢复跟随"_ui);return;}
    if(edits.size()>2048){status(L"超出单批限制，请分网格调整"_ui);return;}
    std::vector<WSK_Result> results(edits.size());
    int rc=locked([&](Registry& db)->int{
        auto actor=db.lookup(target);
        if(!actor)return WSK_STALE;
        if(actor->paused&&!release)return WSK_DISABLED;
        auto now=tick();actor->expire(now);
        for(size_t i=0;i<edits.size();++i)
            results[i].status=applyEdit(*actor,player,edits[i],results[i],now,true);
        return WSK_OK;
    });
    if(rc==WSK_DISABLED){status(L"当前驱动已暂停"_ui);return;}
    if(rc<0){status(L"角色或装备已变化，请刷新"_ui);return;}
    size_t failed=0,conflicts=0;
    for(auto& r:results){
        if(r.status<0)++failed;
        if(r.status==WSK_CONFLICT)++conflicts;
    }
    if(failed&&failed==results.size()){status(L"当前通道不可用或已暂停"_ui);return;}
    if(manual)for(auto& r:results)if(r.status==WSK_PENDING&&WeightRange::beyondUnit(r.value)){
        warnIfExtended(r.value);break;
    }
    if(g){
        if(release||initial)masters.erase(g->id);else masters[g->id]=value;
        if(initial)initialGroups.insert(g->id);else initialGroups.erase(g->id);
    }else if(release)pins.erase(k->id);else pins.insert(k->id);
    if(!release){
        set(Precise,wide(number(value)));
        slider.select(range,relative,value,commit);slider.show(h(Weight));
    }
    InvalidateRect(h(List),nullptr,FALSE);
    status(failed?L"部分键不可用"_ui:conflicts?L"部分键已由其他来源控制"_ui:release?L"已恢复跟随"_ui:
        initial&&g?L"已应用各网格的初始值"_ui:g?L"总值已应用，独立网格保留"_ui:L"已单独试调，恢复跟随可归还"_ui);
}
std::map<S,std::vector<S>> autoSelectors()const{
    std::map<S,std::vector<S>> out;
    for(auto& k:keys){
        if(k.flags&(WSK_SEPARATOR|WSK_ABSOLUTE))continue;
        if(joined)out[k.name].push_back(groupSelector(k));
        else if(!(k.flags&WSK_AMBIGUOUS))out[k.name].push_back(exactSelector(k));
    }
    return out;
}
S captureTrials(){
    S rows;
    // Capture the winning edits, even between a slider event and the next worker frame.
    std::map<U,float> edits;
    int rc=locked([&](Registry& db){
        auto a=db.lookup(target);if(!a)return WSK_STALE;
        auto now=tick();
        for(auto& [address,owners]:a->leases)if(address.op==WSK_VALUE){
            auto lease=winner(owners,now);
            if(lease&&lease->owner==player)edits.emplace(address.key,lease->value);
        }
        return WSK_OK;
    });
    check(rc==WSK_OK,"target changed");
    for(auto& g:channels.groups){
        auto it=masters.find(g.id);
        bool shared=it!=masters.end()&&std::all_of(g.members.begin(),g.members.end(),[&](auto m){
            return edits.contains(keys[m.key].id);
        })&&std::any_of(g.members.begin(),g.members.end(),[&](auto m){return !pins.contains(keys[m.key].id);});
        if(shared)rows+=keyLine(groupSelector(keys[g.members.front().key]),{g.low,g.high},it->second);
        for(auto m:g.members){
            auto& k=keys[m.key];if(!edits.contains(k.id)||(shared&&!pins.contains(k.id)))continue;
            rows+=keyLine(exactSelector(k),{k.low,k.high},edits.at(k.id),!(k.flags&WSK_ABSOLUTE));
        }
    }
    return rows;
}
void refreshKeyReadings(){
    auto k=selected();if(!k)return;
    auto g=selectedGroup();
    if(!g){
        if(getKey(target,k->id,k)<0)return;
        W who=*k->owner?wide(k->owner):(k->flags&WSK_MANUAL)?L"手动"_ui:L"跟随"_ui;
        auto range=slider.range();
        wchar_t buf[300]{};swprintf_s(buf,L"%.3f → %.3f    [%.2f, %.2f]    %s",k->current,k->target,range.low,range.high,who.c_str());set(Live,buf);
        return;
    }
    // Read a coherent set once per timer tick. Keep translation and UI work outside the lock.
    if(locked([&](Registry& db){
        auto a=db.lookup(target);if(!a||a->keys.size()!=keys.size())return WSK_STALE;
        for(auto m:g->members){
            auto& item=keys[m.key];auto& now=a->keys[m.key];
            item.current=now.current;item.target=now.target;
        }
        return WSK_OK;
    })<0)return;
    auto v=summary(*g);
    if(!v.count){set(Live,L"没有可用的装备通道"_ui);return;}
    wchar_t buf[160]{};
    swprintf_s(buf,L"%s  %.3f  ·  %zu 跟随  %zu 独立"_ui,v.mixed?L"各网格不同"_ui:L"当前值"_ui,v.value,v.count-v.pins,v.pins);
    set(Live,buf);
}
