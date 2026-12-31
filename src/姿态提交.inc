        auto begin=Clock::now();auto tick=GetTickCount64();
        check(deferred!=nullptr,"missing pose batch");
        auto& ops=*deferred;
        planCombos(actor,input,tick);
        if(!remote)localFrame={input,profile,revision,{}};
        for(unsigned i=0;i<parts.size();++i){
            auto& slot=parts[i];auto& p=slot.active;
            if(!slot.ready||p.rows.empty())continue;
            auto before=ops.size();
            try{
                if(!stillEquipped(i,p.id)){slot.changed();continue;}
                for(auto& row:p.rows){
                    auto& m=*row.mesh;RowId id{p.id.path,m.ordinal};
                    auto it=profile->rows.find(id);
                    auto edit=it==profile->rows.end()?nullptr:&it->second;
                    auto driven=resolvePose(input,edit,config,tongueWeight(input,edit,id),&m);
                    auto& fit=row.correction;
                    const bool automatic=input.mode=="auto"&&input.face&&m.relative&&edit;
                    if(automatic&&fit.revision!=revision)
                        fit.prepare(m,edit,config,revision,&fitCache,{p.model,&m});
                    bool corrected=false;
                    auto finish=[&](combo::Snapshot* snapshot){
                        corrected=mixAndFit(snapshot,i,tick,m,driven,edit,config,profile->blinkPercent()*.01f,
                                            automatic?&fit:nullptr);
                    };
                    if(actor.combination.id){
                        auto& db=combo::service();std::lock_guard guard(db.lock);
                        finish(db.lookup(actor.combination));
                    }else finish(nullptr);
                    if(corrected&&!remote)for(auto c:fit.changes)input.corrected[id][m.keys[c.key].name]=c.value;
                    if(corrected&&!row.correctionReported){
                        row.correctionReported=true;
                        auto& pfit=fit.plan();
                        std::string who=subject.nonPlayer()?(subject.character.cinematic()?"cinematic":"npc"):
                            subject.peer()?"peer":subject.preview()?"preview":"local";
                        if(subject.nonPlayer())who+=" id="+std::to_string(subject.character.number)+
                            " generation="+std::to_string(actor.encounter);
                        if(subject.peer())who+=" seat="+std::to_string((subject.record-subject.players-0x40)/0x740);
                        auto c=fit.changes.front();
                        log("adaptive expression active slot="+std::to_string(i)+" mesh="+std::to_string(m.ordinal)+
                            " actor="+who+" profile="+profile->blinkScope+
                            " geometry_users="+std::to_string(fit.geometry.use_count())+
                            " adjusted="+std::to_string(fit.changes.size())+" key="+std::to_string(c.key)+
                            " value="+std::to_string(c.value)+
                            " lids="+std::to_string(pfit.lids[0].size())+"/"+std::to_string(pfit.lids[1].size())+
                            " shared="+std::to_string(pfit.lids[2].size())+" lips="+std::to_string(pfit.seam.size())+
                            " teeth="+std::to_string(pfit.surface[0].samples.size())+
                            " brows="+std::to_string(pfit.surface[1].samples.size()+pfit.surface[2].samples.size()));
                    }
                    bool off=input.mode=="off"||(subject.nonPlayer()&&!input.face&&
                        !(actor.combination.id&&actor.mounted.noFaceInput&&row.equipmentChannel));
                    if(row.evaluated&&off==row.off&&(off||(m.relative?
                        row.previous==driven.weights&&row.enabled==driven.enabled&&row.extended==driven.extended:row.time==driven.time)))continue;
                    if(off)row.scratch=m.neutral;
                    else evaluateInto(row.scratch,m,driven.weights,driven.time,&driven.enabled,&row.vertexKeys,driven.extended);
                    row.previous=std::move(driven.weights);row.enabled=std::move(driven.enabled);row.extended=std::move(driven.extended);
                    row.time=driven.time;row.evaluated=true;row.off=off;
                    if(row.scratch==row.last)continue;
                    ops.push_back({&actor,i,&row,p.stream11?CopyOp{}:row.stage(p.vb.Get(),row.scratch),slot.epoch,revision});
                }
            }catch(const std::exception& ex){
                ops.resize(before);slot.failed(tick,ex.what(),i);
            }
        }
        if(!remote){
            std::lock_guard guard(panel.lock);
            panel.live=std::move(input);
            panel.localId=actor.combination.id;panel.localRevision=actor.combination.revision;
        }
        auto staged=Clock::now();
        cpuUs+=std::chrono::duration_cast<std::chrono::microseconds>(staged-begin).count();
    }
    void publish(){
        std::array<SlotView,modelSlots> worn{};
        unsigned errors=0,pendingSetup=0;
        std::wstring issue;
        for(unsigned i=0;i<parts.size();++i){
            auto& slot=parts[i];auto& p=slot.active;
            if(slot.retry.failures){
                if(errors++)issue+=L"  ";
                issue+=slotLabel(i);issue+=L" · ";issue+=describeFault(slot.fault);
            }
            if(slot.waiting)++pendingSetup;
            // A missing, unkeyed or retired face is not an extra armor piece.
            // Do not publish its stale rows while the controller is rebuilding.
            if(i==faceSlot&&(!slot.ready||p.rows.empty())){worn[i].resolved=true;continue;}
            worn[i]={p.id.path,p.model,slot.ready&&p.mounted()&&!gpu.broken,slot.epoch,(slot.ready||slot.absent)&&!gpu.broken};
        }
        if(worn!=panel.outfit->slots||panel.outfit->savePreview!=subject.preview()){
            auto next=std::make_shared<Outfit>(worn);next->savePreview=subject.preview();
            std::lock_guard guard(panel.lock);
            panel.outfit=std::move(next);panel.resolve();
        }
        std::lock_guard guard(panel.lock);
        panel.partIssue=std::move(issue);
        panel.health=gpu.broken?L"渲染重连":errors?L"部位重试":pendingSetup?L"绘制重试":L"";
    }
    void changeActor(const ActorRef& next){
        if(subject==next)return;
        instance::suspend();
        if(subject.samePreview(next)){
            // An unchanged actor can outlive one of the title UI registrations.
            // All resource/model and pose checks remain active after rebinding.
            for(auto& s:parts){
                if(s.active.id.owner==subject){
                    s.active.id.owner=next;
                    for(auto& route:s.active.routes)route.id.owner=next;
                }
                if(s.attempt.owner==subject)s.attempt.owner=next;
            }
            face.resetNeutral();faceWindow.clear();expected={};blinkMeter={};
            face.source=subject=next;return;
        }
        mirror::invalidate();reader.release();routes.clear();
        for(auto& v:visitors)v.reset();npcWatch.clear();
        isolate={};sharedUntil={};lastSelfRow=lastSelfToken=0;frameSeat={};expected={};localFrame={};faceWindow.clear();blinkMeter={};
        for(auto& s:parts){
            remember(s.active);auto n=s.epoch+1;s={};s.epoch=n;
        }
        subject=next;face={};face.source=subject;faceValid=false;
        lastMotion=UINT_MAX;lastMode.clear();nextSampleReport=0;
        {
            std::lock_guard guard(panel.lock);
            panel.live={};panel.previewStart=0;
        }
        log(next.preview()?"scene save-preview":next.actor?"scene local":"scene idle");
    }
    int reportedUi=-1;
    UINT reportedKey{};
    void step(){
        const int mode=panel.uiMode.load();
        const auto key=panel.standaloneKey.load();
        if(mode&&mode!=reportedUi){
            log(mode==101?"UI World Plugin Hub ABI 1 registered world.shapekeys":
                mode==102?"UI standalone (Hub not available)":
                mode==103?"UI Hub page creation failed; retiring native entry":
                mode==104?"UI retired Hub entry; standalone restored":
                mode==105?"UI Hub viewport class unavailable; standalone":
                "UI Hub result="+std::to_string(mode)+" (1/5 retry, 2/3/6 fallback, 200+ unregister retry)");
            reportedKey=0;
            reportedUi=mode;
        }
        if(mode!=101&&key&&key!=reportedKey){
            log("UI standalone "+labels::utf(platform::keyLabel(key))+(key==VK_NEXT?"":" (OptiScaler)"));
            reportedKey=key;
        }
        uint64_t now=GetTickCount64();
        if(!device(now)){
            if(!renderer.last.ok())instance::pollDrawPool(now);
            for(auto& s:parts)s.ready=false;
            mirror::invalidate();publish();status(L"渲染重连");diagnostics({},now,L"渲染重连");Sleep(80);return;
        }
        prepareRenderer(now,false);
        if(now>=lastCheck){
            settingsUpdate();lastCheck=now+250;
            std::lock_guard guard(panel.lock);
            if(lastReview!=panel.reviewRequest||lastReload!=panel.reloadRequest){
                lastReview=panel.reviewRequest;
                lastReload=panel.reloadRequest;
                npcWatch.review();
                for(auto& s:parts){s.next=0;s.retry.clear();}
                for(auto& v:visitors)if(v)for(auto& s:v->parts){s.next=0;s.retry.clear();}
            }
        }
        const bool scan=now>=nextSearch;
        if(scan)nextSearch=now+100;
        changeActor(primaryActor(subject,scan));
        if(!subject.actor){publish();status(L"等待猎人");diagnostics({},now,L"等待猎人");Sleep(30);return;}
        updateActors(now);
    }
#include "同场角色.inc"
    void run(){
        while(!FindWindowW(nullptr,L"MONSTER HUNTER: WORLD(421810)")){
            instance::pollDrawPool(GetTickCount64());
            Sleep(400);
        }
        for(;;){
            auto now=Clock::now();
            try{CombineSweep sweep;step();}
            catch(const std::exception& ex){
                instance::suspend();mirror::invalidate();log(std::string("recovering: ")+ex.what());status(L"驱动重试");
                for(auto& s:parts){s.ready=false;s.next=0;}
                Sleep(500);
            }
            auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-now).count();
            Sleep(DWORD(std::max<int64_t>(1,15-elapsed)));
        }
    }
};
