    static bool shares(const Equipped& a,const Equipped& b){
        return a.actor!=b.actor&&a.model&&b.model&&(a.model==b.model||
            (a.vertex11&&a.vertex11==b.vertex11)||(a.resource&&a.resource==b.resource)||(a.va&&a.va==b.va));
    }
    // A peer uses committed automatic bindings, never the panel's in-progress edit,
    // timeline cursor, manual weight or transient preview. The actor's own motion
    // still drives any saved motion cue.
    void resolvePeer(Driver& v,const std::shared_ptr<const Profile>& saved){
        std::array<SlotView,modelSlots> worn{};
        for(unsigned i=0;i<v.parts.size();i++){
            auto& s=v.parts[i];auto& p=s.active;
            if(s.ready&&p.mounted())worn[i]={p.id.path,p.model,true,s.epoch};
        }
        if(v.bound&&v.worn==worn&&v.committed==saved&&v.lastControl==controlVersion)return;
        const auto mode=saved->mode.empty()?config.mode:saved->mode;
        const Outfit outfit(worn);
        auto result=outfitDefaults(*saved,outfit,remoteControl,false);
        result.mode=mode=="off"?"off":"auto";
        for(auto i=result.rows.begin();i!=result.rows.end();){
            auto& row=i->second;
            if(std::none_of(outfit.rows.begin(),outfit.rows.end(),[&](const auto& r){return r.id==i->first;})){
                i=result.rows.erase(i);continue;
            }
            if(v.subject.nonPlayer())row.tongueCue.reset();
            ++i;
        }
        v.assignedScheme=outfit.defaultChoice(result);
        v.hasCues=!v.subject.nonPlayer()&&std::any_of(result.rows.begin(),result.rows.end(),[](auto& e){return e.second.tongueCue.has_value();});
        v.reusable=false;
        v.bound=std::make_shared<const Profile>(std::move(result));v.committed=saved;
        v.lastControl=controlVersion;v.worn=std::move(worn);++v.revision;
    }
    void scan(Driver& a,uint64_t now){
        for(unsigned i=0;i<a.parts.size()&&!gpu.broken;++i){
            auto& s=a.parts[i];
            if(now<s.next&&!(s.waiting&&(renderer.last.ok()||now>=renderer.due)))continue;
            try{refresh(a,i,now);}
            catch(const std::exception& ex){
                if(!gpu.broken&&s.attempt.actor&&!stillEquipped(i,s.attempt))s.changed();
                else s.failed(now,ex.what(),i);
            }
        }
    }
    void appendRoutes(const Driver& a){
        if(!a.currentFace())return;
        if(a.subject.nonPlayer()&&!a.equipmentOnly&&(!a.faceWindow.used||!a.face.npcRig.compatible||!a.expected.face))return;
        for(auto& s:a.parts)if(s.ready&&s.active.isolated&&s.active.generation==generation&&
                std::all_of(s.active.rows.begin(),s.active.rows.end(),[](auto& r){return r.evaluated;}))
            for(size_t i=0;i<s.active.routes.size();++i){
                if(a.equipmentOnly&&(i>=s.active.rows.size()||!s.active.rows[i].equipmentChannel))continue;
                routes.push_back(s.active.routes[i]);routes.back().face=a.expected;
                if(&a==this)routes.back().seat=frameSeat;
            }
    }
#include "NPC同场.inc"
#include "同场批量提交.inc"
#include "同场采样.inc"
#include "同装观察.inc"
#include "联机状态.inc"
    std::array<uint64_t,modelSlots> sharedUntil{};
    uint64_t frameTick{},neutralized{},lastDenials{},lastLocalEpoch{};
    std::string poolReport()const{
        const auto& b=swap11?instance::dx11::budget:instance::Views::budget;
        uint64_t uploaded=0,drawn=0,restored=0,waiting=0;
        unsigned count=0,keys=0;
        for(auto& s:parts)if(s.ready)for(auto& row:s.active.rows)keys+=unsigned(row.mesh->keys.size()-1);
        for(auto& r:routes)if(!r.id.owner.remote()&&r.bindings){
            ++count;uploaded=std::max(uploaded,r.bindings->submitted.load());
            drawn=std::max(drawn,r.bindings->drawSerial.load());restored+=r.bindings->restored.load();
        }
        if(swap11)waiting=instance::dx11::waiting.load();
        else{
            auto pending=[](const Driver& d){
                return std::count_if(d.parts.begin(),d.parts.end(),[](auto& s){return s.pressureBytes&&s.retry.failures;});
            };
            waiting=pending(*this);
            for(auto& v:visitors)if(v)waiting+=pending(*v);
        }
        const auto cap=b.limit.load();
        return " budget="+std::to_string(cap)+" local_reserve="+std::to_string(b.headroom(cap))+
            " local_denied="+std::to_string(b.localDenied.load())+" pool_failed="+std::to_string(b.failures.load())+
            " pool_waiting="+std::to_string(waiting)+" trimmed="+std::to_string(instance::Views::trimmed.load())+
            " discrete="+std::to_string(b.discrete.load())+" video_budget="+std::to_string(b.video.load())+
            " video_usage="+std::to_string(b.usage.load())+" system_free="+std::to_string(b.system.load())+
            " local_keys="+std::to_string(keys)+" local_routes="+std::to_string(count)+
            " local_uploaded="+std::to_string(uploaded)+" local_drawn="+std::to_string(drawn)+
            " local_restored="+std::to_string(restored);
    }
    void updateActors(uint64_t now){
        frameTick=now;
        if(!swap11&&now>=adapter.due){
            adapter.refresh(instance::Views::budget,now);
            instance::Views::collect(gpu,generation,now);
        }
        Roster seen;seen.primary=subject;readPeers(seen);
        frameSeat={seen.selfRow,seen.selfToken};
        if(seen.selfRow){
            if(lastSelfRow&&(seen.selfToken!=lastSelfToken||seen.selfRow!=lastSelfRow)){
                instance::suspend();face.resetNeutral();face.rig={};expected={};faceValid=false;
                for(auto& s:parts)if(s.active.model)s.changed();
            }
            lastSelfRow=seen.selfRow;lastSelfToken=seen.selfToken;
        }
        std::array<bool,lanes> used{};
        // Keep the original stream neutral in every multiplayer scene. An
        // appearance replacement may happen while a different part is evaluated.
        for(unsigned i=0;i<seen.count;i++){
            auto& other=seen.others[i];
            const auto lane=(other.record-other.players-0x40)/0x740;
            if(lane>=hunterLanes||used[lane])continue;
            auto& state=visitors[lane];used[lane]=true;
            if(!state||state->subject!=other){
                state=std::make_unique<Driver>();
                state->subject=state->face.source=other;state->isolate.fill(true);
            }
            for(unsigned j=0;j<modelSlots;j++){
                Equipped e{};bool ok=equipped(other,j,e);
                if(!ok&&!e.empty&&isolate[j])sharedUntil[j]=now+350;
                auto& s=state->parts[j];
                // The same part can return inside the 50 ms missing-model grace
                // period. Recheck now, without bypassing real GPU failure backoff.
                if(!ok&&s.ready)s.next=0;
                if(ok&&(!sameResource(s.attempt,e)||(!s.ready&&!s.retry.failures&&!s.waiting)))s.next=0;
            }
        }
        for(unsigned i=0;i<hunterLanes;i++)if(!used[i])visitors[i].reset();
        const unsigned extras=updateNPCs(now,used);
        for(unsigned i=0;i<modelSlots;i++){
            // Lost roster evidence is not equivalent to a verified departure.
            // Suppress direct writes even past the normal transition grace.
            if(seen.count||seen.assembling||seen.unanchored||(seen.uncertain&&(isolate[i]||lastSelfRow)))sharedUntil[i]=now+350;
            // A mounted NPC can acquire the hunter stream between two scans.
            // With World Makeover loaded keep the game stream neutral even in a private hub.
            const bool needed=testPrivate||npcWatch.protects(subject)||now<sharedUntil[i];
            if(isolate[i]!=needed){
                instance::suspend();isolate[i]=needed;
                auto& s=parts[i];s.waiting.reset();s.next=0;s.retry.clear();
                if(s.active.model)s.ready=false;
            }
        }
        // Always make the shared source neutral before admitting another owner.
        ScanScope scope(*this);
        scan(*this,now);publish();
        std::shared_ptr<const Profile> saved;
        if(seen.count||extras){std::lock_guard guard(panel.lock);saved=panel.saved;}
        unsigned ready=0;
        for(auto& v:visitors)if(v&&!gpu.broken){
            if(v->subject.nonPlayer())prepareNpcFace(*v,now);
            scan(*v,now);
            if(v->hasKeys()){resolvePeer(*v,saved);++ready;}
            else{
                v->worn={};v->bound.reset();v->assignedScheme=-1;v->reusable=false;v->sampleDue=0;
                if(v->face.rig.face&&!v->face.rig.sameRig(v->face.liveIdentity())){
                    v->face.resetNeutral();v->face.rig={};v->lastChangeAt=0;
                }
            }
        }
        auto& updates=stagedCopies;
        updates.clear();updates.reserve(ready+1);localFrame={};
        if(!gpu.broken){
            auto start=Clock::now();sampleGroup(now);++groupCount;
            sampleUs+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
            bindCombos(*this,lastReload,seen.selfRow,seen.selfToken);
            pose(*this,&updates);
        }else mirror::invalidate();
        for(auto& v:visitors)if(v&&v->bound&&!gpu.broken){
            auto before=updates.size();
            try{bindCombos(*v,lastReload,0,0);pose(*v,&updates);}
            catch(const std::exception& ex){
                updates.resize(before);
                for(auto& s:v->parts)if(s.ready&&!s.active.rows.empty())s.failed(now,ex.what(),unsigned(&s-v->parts.data()));
            }
        }
        if(!gpu.broken)finishGroup();else updates.clear();
        routes.clear();
        acceptCombos(*this,!gpu.broken);
        for(auto& v:visitors)if(v&&v->bound)acceptCombos(*v,!gpu.broken);
        if(!gpu.broken)appendRoutes(*this);
        for(auto& v:visitors)if(v&&v->bound&&!gpu.broken)appendRoutes(*v);
        if(gpu.broken||routes.empty())instance::suspend();
        else {
            instance::publish(routes);
            if(ready)for(auto& v:visitors)if(v&&v->bound&&v->subject.peer())observePairs(*v,now);
        }
        if(extras)for(unsigned k=hunterLanes;k<lanes;++k)if(auto* v=visitors[k].get();v&&now>=v->nextNpcReport&&(v->bound||v->hasModelKeys())){
            reportNPC(*v,now);
            v->nextNpcReport=(!v->npcPoseReady&&v->face.rig.face)?UINT64_MAX:now+(v->nextNpcReport?30000:2500);
        }
        diagnostics(seen,now,gpu.broken?L"渲染重连":nullptr);
        const auto& pool=swap11?instance::dx11::budget:instance::Views::budget;
        uint64_t localEpoch=0;
        for(auto& s:parts)localEpoch+=s.epoch;
        if(visitorCount!=seen.count||driverCount!=ready||npcCount!=extras||lastLocalEpoch!=localEpoch||
           (!lastDenials&&pool.denied.load())||((seen.count||extras||testPrivate||swap11||!routes.empty()||pool.denied.load())&&now>=nextTrace)){
            lastLocalEpoch=localEpoch;lastDenials=pool.denied.load();
            visitorCount=seen.count;driverCount=ready;npcCount=extras;nextTrace=now+(testPrivate?3000:extras||(swap11&&now<renderer.readyAt+90000)?5000:30000);
            log("peers="+std::to_string(visitorCount)+" keyed="+std::to_string(driverCount)+" routes="+
                std::to_string(routes.size())+" reserved="+std::to_string(swap11?instance::dx11::reserved.load():instance::Views::allocated.load())+
                " peak="+std::to_string(swap11?instance::dx11::peak.load():instance::Views::high.load())+" reuse="+std::to_string(instance::Views::recycled.load())+
                " fenced="+std::to_string(instance::DrawUse::completed.load())+" tracked="+std::to_string(instance::DrawUse::written.load())+
                " pinned="+std::to_string(instance::DrawUse::blocked.load())+" denied="+std::to_string(lastDenials)+poolReport()+
                " npcs="+std::to_string(extras)+" npc_wakes="+std::to_string(npcWatch.triggered)+" npc_scans="+std::to_string(npcWatch.scans)+" npc_scan_us="+std::to_string(npcWatch.scanUs)+" npc_max_us="+std::to_string(npcWatch.maxUs)+" npc_misses="+std::to_string(npcWatch.misses)+" npc_limit="+std::to_string(npcWatch.overflow)+" stamps="+std::to_string(instance::StampPage::footprint.load())+" "+instance::report());
        }
    }
