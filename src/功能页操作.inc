void suspend(){
    if(suspended)return;
    suspended=true;KillTimer(w,1);releaseView();touched=false;
}
void resume(){
    if(!suspended)return;
    suspended=false;refresh();SetTimer(w,1,100,nullptr);
}
void remember(Memory& mem){
    mem={value(Doc),value(GroupName),value(OptionName),value(Title),dirty};
}
void restore(const Memory& mem){
    if(!mem.text.empty()){
        set(Doc,mem.text);set(Title,mem.title);set(GroupName,mem.group);set(OptionName,mem.option);
        dirty=mem.dirty;
        syncHeader();
    }
}
S inputName()const{
    return page==Mocap?Capture::names().at(index(Signal)):sources.at(index(Signal));
}
U whole(int id,int low,int high){
    auto x=numeric(id);
    check(x>=low&&x<=high&&std::floor(x)==x,"integer out of range");return U(x);
}
S scope()const{
    constexpr const char* scopes[]={"local","peer","npc","cinema","all"};
    auto i=index(Scope);return scopes[i>=0&&i<5?i:0];
}
void syncHeader(){
    try{
        auto p=parse(draft());set(Title,wide(p.name));set(Priority,std::to_wstring(p.priority));
        int i=p.scope=="all"?4:p.scope=="cinema"?3:p.scope=="npc"?2:p.scope=="peer"?1:p.scope=="local"?0:-1;
        msg(Scope,CB_SETCURSEL,i);
        if(!p.groups.empty()){
            auto& g=p.groups.back();set(GroupName,wide(g.name));set(OptionName,wide(g.options.back().name));
        }
    }catch(...){}
}
S header(){
    auto k=selected();check(k,"select key");
    auto title=utf(value(Title));check(!title.empty()&&utf8(title),"preset name");
    check(index(Scope)>=0,"choose scope");
    return "WSK1 "+quote(title)+" "+scope()+" "+quote(k->path)+" "+std::to_string(whole(Priority,0,100))+"\n";
}
S groupStart(bool conditional=false){
    auto group=utf(value(GroupName)),option=utf(value(OptionName));
    check(!group.empty()&&!option.empty()&&utf8(group)&&utf8(option)&&option!="-","group name");
    return "group "+quote(group)+" "+(conditional?"-":quote(option))+" 1 180 180 1\noption "+quote(option)+"\n";
}
void appendAction(const S& action,bool capture=false){
    bool empty=value(Doc).empty();
    S prefix=empty?header()+groupStart():"";
    if(!empty){
        std::istringstream text(draft());S line,type;bool grouped=false;
        while(std::getline(text,line)){std::istringstream f(line);if(f>>type&&(type=="group"||type=="group+")){grouped=true;break;}}
        if(!grouped)prefix=groupStart();
    }
    if(capture)prefix+="capture\n";
    doc(prefix+action,true);status(L"已写入草稿，点击预览查看效果"_ui);
}
void makeCondition(bool extra){
    auto input=inputName();
    check(input!="base"&&numeric(Min)<=numeric(Max),"check input and bounds");
    S rule="when "+input+" "+number(numeric(Min))+" "+number(numeric(Max))+"\n";
    S text=draft();
    if(extra){
        auto p=parse(text);
        check(!p.groups.empty()&&!p.groups.back().options.back().when.empty(),"create a rule first");
        auto& g=p.groups.back();
        check(g.initial!=g.options.back().name,"default option is always active");
        check(!g.options.back().any||index(Combine)==1,"already uses any");
        doc((index(Combine)==1?S("any\n"):S{})+rule,true);
    }else{
        S prefix=text.empty()?header():"";
        int i=1;
        S stem=lang::english()?"Rule":"条件";
        if(!text.empty()){
            auto p=parse(text);while(named(p.groups,stem+std::to_string(i))!=p.groups.end())i++;
        }
        S name=stem+std::to_string(i);
        S rows="group "+quote(name)+" - 1 180 180 1\noption "+(lang::english()?"Trigger":"触发")+"\n";
        if(index(Combine)==1)rows+="any\n";
        rows+=rule+selectedKeyLine();
        parse(text+"\n"+prefix+rows);doc(prefix+rows,true);acceptDraftWeight();
    }
    status(L"规则已加入草稿。预览后满足条件才会生效"_ui);
}
void makeTrack(){
    auto k=selected();check(k,"select key");U duration=whole(Duration,2,3600000);
    bool loop=index(Loop)==1;
    float value=slider.original.limit(numeric(Precise),slider.available);
    bool extend=slider.available&&slider.original.outside(value);
    auto peak=number(value);
    auto line=[&](const S& address,float initial){
        auto text=(extend?"track+ ":"track ")+address+" "+std::to_string(loop?duration:0)+" "+std::to_string(index(Curve))+
            " 0 "+number(initial)+" "+std::to_string(loop?duration/2:duration)+" "+peak;
        if(loop)text+=" "+std::to_string(duration)+" "+number(initial);
        return text+"\n";
    };
    S rows=line(selector(),k->initial);
    // A loop must return to each mesh's own authored rest point.
    if(auto g=selectedGroup())for(auto m:g->members){
        auto& item=keys[m.key];
        if(item.initial!=k->initial)rows+=line(exactSelector(item),item.initial);
    }
    appendAction(rows);acceptDraftWeight();
}
void sampleAnimation(int id){
    if(index(Who)<0||actors.at(index(Who)).actor.kind>WSK_PREVIEW){
        status(L"动画示例供本机和选档角色预览"_ui);return;
    }
    std::vector<std::string_view> raw;
    for(auto& k:keys)if(!(k.flags&(WSK_SEPARATOR|WSK_ABSOLUTE)))raw.emplace_back(k.name);
    auto matches=catalog::matchNames(raw);
    int rig=catalog::suggested(matches);
    if(rig<0){status(L"未识别到角色方案，请导入适合该模型的动画文件"_ui);return;}
    auto dir=service().dir.parent_path()/L"builtin/animations"/catalog::templates[rig].id;
    auto path=dir/(id==Speech?L"Speak.wsk":L"CampMeals.wsk");
    if(!fs::is_regular_file(path)){status(L"此方案未安装对应示例，仍可导入 .wsk 动画"_ui);return;}
    auto sample=parse(loadText(path));
    check(sample.scope=="local"&&!sample.priority&&!sample.capture&&sample.groups.size()==1&&
        sample.groups[0].options.size()==1,"invalid sample");
    S text="WSK1 "+quote(sample.name)+" local * 0\n";
    text+=lang::english()?"group Animation Play 1 100 160 1\noption Play\n":"group 动画 播放 1 100 160 1\noption 播放\n";
    auto& tracks=sample.groups[0].options[0].keys;
    auto addresses=autoSelectors();
    std::set<S> mapped;
    for(auto& [name,slot]:matches[rig].keys){
        auto original=std::string_view(catalog::rules[slot].name);
        auto it=std::find_if(tracks.begin(),tracks.end(),[&](auto& t){return t.key==original;});
        if(it==tracks.end()||it->frames.empty())continue;
        for(auto& targetKey:addresses[name])if(mapped.insert(targetKey).second){
            text+="track "+targetKey+" 0 0";
            for(auto [ms,weight]:it->frames)text+=" "+std::to_string(ms)+" "+number(weight);
            text+="\n";
            check(text.size()<=1024*1024,"sample too large");
        }
    }
    if(mapped.empty()){status(L"当前模型没有示例中的动画键"_ui);return;}
    parse(text);doc(text);syncHeader();
    status(wide(sample.name)+L"  ·  "+std::to_wstring(mapped.size())+L" 条轨道已放入草稿，点预览播放"_ui);
}
void mapping(bool all){
    S rows,params=" "+number(numeric(Gain))+" "+number(numeric(Bias))+" "+number(numeric(Smooth))+"\n";
    if(all){
        if(index(Who)<0||actors.at(index(Who)).actor.kind>WSK_PREVIEW){
            status(L"手机面捕只连接本机或选档角色"_ui);return;
        }
        std::vector<std::string_view> raw;
        for(auto& k:keys)if(!(k.flags&(WSK_SEPARATOR|WSK_ABSOLUTE)))raw.emplace_back(k.name);
        auto matches=catalog::matchNames(raw);
        std::set<S> mapped;
        auto addresses=autoSelectors();
        auto mapKey=[&](const S& raw,const S& source){
            for(auto& addr:addresses[raw])if(mapped.insert(addr).second)rows+="map "+addr+" "+source+params;
        };
        const auto& channels=Capture::names();
        int ar=catalog::templateIndex("arkit");
        if(ar>=0)for(auto& [key,slot]:matches[ar].keys){
            S input="in."+S(catalog::rules[slot].name);
            if(std::find(channels.begin(),channels.end(),input)!=channels.end())mapKey(key,input);
        }
        int best=catalog::suggested(matches);
        if(best>=0){
            CameraPose valid(Capture::Weights{});
            for(auto& [key,slot]:matches[best].keys){
                if(valid.resolve(slot))mapKey(key,S("rig.")+catalog::templates[best].id);
            }
        }
        if(rows.empty()){status(L"未识别到可用的角色方案或面捕键，请逐项添加映射"_ui);return;}
        appendAction(rows,true);
        status(L"已匹配 "_ui+std::to_wstring(mapped.size())+L" 个面捕键，点预览连接本机面捕桥"_ui);
        return;
    }else{
        // A wider display preference alone must never opt mappings into extrapolation.
        bool extended=slider.available&&WeightRange::beyondUnit(slider.displayed);
        rows=(extended?"map+ ":"map ")+selector()+" "+inputName()+params;
    }
    appendAction(rows,page==Mocap);
}
void rebind(){
    auto text=draft();auto p=parse(text);
    size_t first=0;
    while(first<text.size()){
        auto end=text.find('\n',first);
        auto content=text.find_first_not_of(" \t",first);
        if(content<end&&text[content]!='#')break;
        if(end==S::npos)break;
        first=end+1;
    }
    auto line=text.find('\n',first);
    S replaced=text.substr(0,first)+header()+(line==S::npos?S{}:text.substr(line+1));
    parse(replaced);doc(replaced);status(L"已将草稿绑定到所选键的装备，保存后重扫生效"_ui);
}
void updateSignal(){
    if((page!=Drivers&&page!=Rules&&page!=Mocap)||index(Signal)<0)return;
    const S sig=inputName();int i=nativeIndex(sig);
    std::optional<float> sample;bool valid=false,local=false,capture=false;
    {
        auto& db=service();std::lock_guard guard(db.lock);
        if(auto a=db.lookup(target)){
            local=a->actor.kind<=WSK_PREVIEW;
            capture=a->loaded&&a->loaded->capture;
            if(i>=0&&a->available[i])sample=a->values[i];
            if(a->inputs.contains(sig))sample=a->inputs.at(sig);
            if(sig=="base"&&selected())sample=selected()->base;
            if(sig=="hp"&&a->actor.healthPercent>=0)sample=a->actor.healthPercent;
            if(sig=="preview")sample=float(a->actor.kind==WSK_PREVIEW);
            if(sig=="face")sample=float(a->actor.face!=0);
            if(a->hp>=0&&(sig=="hurt"||sig=="heal"))sample=float(a->lastTick<(sig=="hurt"?a->hurtUntil:a->healUntil));
            if(a->actor.motion!=UINT_MAX){
                if(sig=="motion")sample=float(a->actor.motion);
                if(sig=="frame")sample=a->actor.frame;
            }
            if(sig=="breath")sample=.5f-.5f*std::cos(float((a->lastTick-a->started)%4200)*.0014959965f);
            if(sig=="blink"){
                auto age=(a->lastTick-a->started+(target.id%13)*192)%4700;
                sample=age<190?std::sin(float(age)*.0165347f):0.f;
            }
            valid=std::all_of(Capture::names().begin(),Capture::names().end(),[&](auto& key){return a->inputs.contains(key);});
        }
    }
    set(Diagnostic,wide(sig)+L"   ·   "+(sample?wide(number(*sample)):L"暂无输入"_ui));
    if(page==Mocap)set(CaptureInfo,!local?L"面捕仅用于本机猎人和选档"_ui:!capture?L"添加映射并预览后启用面捕"_ui:valid?L"已接收 52 路系数"_ui:L"等待新的 52 路数据"_ui);
}
