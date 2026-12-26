    uint64_t nextDiagnostic{};
    static const wchar_t* slotLabel(size_t index){
        constexpr const wchar_t* names[]={L"头部",L"身体",L"腕部",L"腰部",L"腿部",L"脸部"};
        return index<std::size(names)?names[index]:L"装备";
    }
    static const wchar_t* describeFault(std::string_view why){
        auto found=[&](const char* word){return why.find(word)!=why.npos;};
        if(found("NPC alias"))return L"差分缓存已变化";
        if(found("memory limit"))return L"独立缓冲已达上限";
        if(found("basis")||found("neutral")||found("contents changed"))return L"中性顶点不符";
        if(found("readback heap"))return L"回读堆不能作顶点源";
        if(found("vertex heap query"))return L"顶点堆查询失败";
        if(found("vertex heap"))return L"顶点堆不兼容";
        if(found("vertex description")||found("vertex resource mismatch"))return L"顶点资源不符";
        if(found("unsafe vertex"))return L"顶点写入已拦截";
        if(found("renderer"))return L"等待独立绘制";
        if(found("readback"))return L"显卡读回异常";
        if(found("device")||found("queue"))return L"渲染设备变化";
        if(found("geometry"))return L"网格无法唯一匹配";
        if(found("vertex")||found("buffer"))return L"等待顶点资源";
        if(found("expired")||found("stale"))return L"装备已切换";
        if(found("model")||found("MOD3"))return L"模型校验未通过";
        return L"部位校验未通过";
    }
    HunterStatus describe(const Driver& d,unsigned slot,bool self,uint64_t now,uint64_t tick,const Profile* profile){
        HunterStatus row;row.slot=slot;row.local=self;
        const auto age=[&](uint64_t t){return t&&t<=tick?tick-t:0;};
        const auto& f=d.face;
        if(d.subject.nonPlayer()){
            row.npc=d.subject.character.number;row.joints=f.npcRig.count;row.cinematic=d.subject.character.cinematic();
            row.compatible=d.subject.character.face&&f.rig.face&&f.npcRig.compatible;
            row.feline=f.npcRig.feline;row.closedRest=f.npcScale.squintReference;row.integrated=d.subject.actor==d.subject.character.face;
        }
        row.automatic=d.lastMode=="auto";
        row.confidence=f.calibration.credible;row.warmup=f.calibration.valid;
        row.ageSample=age(f.lastSample);row.ageChange=age(f.lastChange);
        row.touched=f.hasConfirmed;row.probe=d.faceWindow.probed;
        row.shortHold=d.faceWindow.used&&!d.faceWindow.confirmed&&!row.probe;
        uint64_t last=0;
        bool waiting=false,loading=false,mixed=false;
        std::string first,primary;
        for(auto& s:d.parts){
            auto& p=s.active;
            if(s.retry.failures&&!row.retries){
                row.fault=std::wstring(slotLabel(&s-d.parts.data()))+L" · "+describeFault(s.fault);row.retries=s.retry.failures;
                row.wait=s.retry.due>now?s.retry.due-now:0;
            }
            if(s.ready&&p.stream11&&p.stream11->deferred.load()&&!row.retries){
                row.fault=std::wstring(slotLabel(&s-d.parts.data()))+L" · 独立缓冲已达上限";row.retries=1;
            }
            if(!s.ready){
                waiting|=bool(s.waiting);
                loading|=s.loading||!s.absent;
                if(!s.waiting)continue;
            }
            auto& visible=s.ready?p:*s.waiting;
            const auto& e=visible.id;
            if(!e.path[0])continue;
            auto set=armorLabel(e.path);
            if(set.id.empty())continue;
            auto title=set.name+"  "+set.id;
            if(first.empty())first=title;
            if(first!=title)mixed=true;
            if(visible.rows.empty()&&!(row.npc&&visible.model&&!visible.model->meshes.empty()))continue;
            row.keyed=true;
            if(primary.empty())primary=title;
            if(!s.ready)continue;
            for(auto& r:p.routes)if(r.bindings)last=std::max(last,r.bindings->lastDraw.load(std::memory_order_acquire));
        }
        row.suit=primary.empty()?first:primary;
        if(mixed)row.suit=primary.empty()?"混搭装备":"混搭 · "+row.suit;
        // Include legacy profiles that predate the explicit character row.
        if(row.keyed&&profile){
            const int choice=self?panel.outfit->defaultChoice(*profile):d.assignedScheme;
            if(choice>=0)row.scheme=catalog::templates[choice].label;
            else if(choice==-2)row.scheme="多方案";
        }
        if(waiting&&row.scheme.empty())row.scheme="待识别";
        row.independent=std::any_of(routes.begin(),routes.end(),[&](const auto& r){return r.id.owner==d.subject;});
        row.drawn=last!=0;row.ageDraw=age(last);
        const bool signal=self?localFrame.input.face:d.faceWindow.used;
        if(!presentActor(d.subject)||d.faceWindow.ambiguous)row.status=L"身份失效";
        else if(row.retries)row.status=L"部位重试";
        else if(waiting)row.status=L"等待初始化";
        else if(d.costume&&d.costume->collision)row.status=L"换装交接中";
        else if(d.costume&&d.costume->waiting&&!row.keyed)row.status=d.costume->missing?L"差分来源待核":L"核对差分";
        else if(!row.keyed)row.status=loading?L"正在装载":L"无形态键";
        else if(row.npc&&d.equipmentOnly)row.status=L"仅装备 · 无原脸输入";
        else if(row.npc&&!d.subject.character.face)row.status=L"未找到原脸";
        else if(row.npc&&!row.compatible)row.status=f.rig.face?L"骨架不适用":L"等待原生脸";
        else if(!row.automatic)row.status=d.lastMode=="off"?L"已暂停":L"本机控制";
        else if(!signal)row.status=L"缺少信号";
        else if(row.shortHold)row.status=L"短时缺帧";
        else if((row.independent&&(!last||row.ageDraw>=1500))||(!self&&!row.independent))row.status=L"等待绘制";
        else {row.status=row.ageChange>=350?L"正常保持":L"原生更新";row.healthy=true;}
        return row;
    }
    void diagnostics(const Roster& seen,uint64_t now,const wchar_t* paused=nullptr){
        if(!panel.wantNetwork.load(std::memory_order_relaxed)){nextDiagnostic=0;return;}
        if(now<nextDiagnostic)return;
        nextDiagnostic=now+250;
        auto info=std::make_shared<OnlineStatus>();auto tick=GetTickCount64();
        info->published=tick;info->invalid=seen.unanchored||paused;info->loading=seen.assembling;
        info->renderer=renderer.last.ok();info->setup=paused?paused:renderer.last.label();
        info->attempts=renderer.attempts;info->detail=renderer.last.detail;info->prepareUs=renderer.lastUs;
        info->retry=renderer.due>now?renderer.due-now:0;
        info->bytes=instance::Views::allocated.load();info->peak=instance::Views::high.load();
        info->budget=instance::Views::budget.limit.load();info->recycles=instance::Views::recycled.load();
        info->denials=instance::Views::budget.denied.load();
        if(swap11){
            info->bytes=instance::dx11::reserved.load();info->peak=instance::dx11::peak.load();
            info->budget=instance::dx11::budget.limit.load();info->denials=instance::dx11::budget.denied.load();
        }
        if(!paused&&subject.actor){
            info->people.push_back(describe(*this,seen.homeSlot,true,now,tick,localFrame.profile.get()));
            for(unsigned k=0;k<visitors.size();++k)if(auto* v=visitors[k].get())
                info->people.push_back(describe(*v,k+1,false,now,tick,v->bound.get()));
        }
        for(auto& r:info->people){info->keyed+=r.keyed;info->separate+=r.independent;info->npcs+=r.npc!=0;}
        std::lock_guard guard(panel.lock);
        if(panel.wantNetwork)panel.network=std::move(info);
    }
