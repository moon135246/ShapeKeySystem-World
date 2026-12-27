    // Slots 0..15 remain the hunter roster, 16..63 belong only to NPC instances.
    // Match by the live body/data/face tuple. A shared WDP, NPC number or role
    // is intentionally insufficient, even within a single scan.
    unsigned updateNPCs(uint64_t now,std::array<bool,lanes>& used){
        try{npcWatch.poll(subject,root,now);}
        catch(...){npcWatch.clear();++npcWatch.misses;npcWatch.due=now+250;}
        std::array<const npc::Found*,npc::capacity> fresh{};
        unsigned count=0;
        for(auto& next:npcWatch.scene){
            if(!presentActor(next.owner)){npcWatch.wake(now);continue;}
            auto it=std::find_if(visitors.begin()+hunterLanes,visitors.end(),
                [&](const auto& v){return v&&v->subject==next.owner;});
            if(it==visitors.end()){
                if(count<fresh.size())fresh[count++]=&next;
                continue;
            }
            auto lane=unsigned(it-visitors.begin());
            if(used[lane])continue;
            used[lane]=true;
            auto& state=**it;
            for(unsigned slot=0;slot<5;slot++){
                auto& s=state.parts[slot];
                if(state.costume->wear[slot]!=next.wear[slot]){
                    if(s.ready&&s.active.mounted())instance::suspend();
                    s.changed();s.absent=!next.wear[slot].part;npcWatch.wake(now);
                }else if(s.ready&&s.active.id.part&&!stillEquipped(slot,s.active.id)){
                    s.changed();npcWatch.wake(now);
                }
            }
            *state.costume=next;
        }
        bool retired=false;
        for(unsigned lane=hunterLanes;lane<lanes;lane++){
            auto& v=visitors[lane];if(used[lane]||!v)continue;
            if(!retired){instance::suspend();retired=true;npcWatch.wake(now);}
            log("npc exit id="+std::to_string(v->subject.character.number)+" generation="+std::to_string(v->encounter));
            v.reset();
        }
        if(count)npcWatch.wake(now);
        unsigned first=hunterLanes;
        for(unsigned i=0;i<count;i++){
            while(first<lanes&&used[first])++first;
            if(first>=lanes)break;
            auto& found=*fresh[i];
            auto v=std::make_unique<Driver>();v->costume=std::make_unique<npc::Found>(found);
            v->subject=v->face.source=found.owner;v->isolate.fill(true);v->encounter=++nextEncounter;
            const auto& id=found.owner.character;
            log("npc enter id="+std::to_string(id.number)+" generation="+std::to_string(v->encounter)+
                " face="+(id.face?(id.face==found.owner.actor?"integrated":id.cinematic()?"cinematic":id.faceTag==npc::storyFace?"story":"native"):"none"));
            visitors[first]=std::move(v);used[first]=true;
        }
        return unsigned(std::count(used.begin()+hunterLanes,used.end(),true));
    }
    void prepareNpcFace(Driver& v,uint64_t now){
        auto& f=v.face;
        auto id=f.liveIdentity();
        if(!id.sameRig(f.rig)||(!f.npcRig.compatible&&id.pose&&now>=v.layoutRetry)){
            v.layoutRetry=now+(now<npcWatch.recovery.burstUntil?32:1000);
            if(id.face&&id.pose){f.rig={};f.prime();}
            else if(!id.face){f.rig={};f.npcRig={};f.resetNeutral();}
        }
        bool ok=id.face&&id.sameRig(f.rig)&&f.npcRig.compatible;
        if(ok!=v.npcPoseReady){
            v.npcPoseReady=ok;v.reusable=false;v.faceWindow.clear();
            v.nextNpcReport=v.lastChangeAt=v.lastDrawAt=v.observedDraw=v.sampleDue=v.watchSince=v.lastSolveAt=0;
            if(!ok)instance::suspend();
            for(auto& s:v.parts)s.changed();
        }
    }
    void reportNPC(const Driver& v,uint64_t now){
        // Rate limited. One line per NPC every 30 seconds when its keyed model
        // is active, or a single reason when there is no usable source.
        // These are restored draw records, not visibility claims.
        const auto& f=v.face;
        uint64_t draws=0,uploaded=0,bound=0;unsigned bindings=0,keys=0;
        for(auto& s:v.parts)if(s.ready){
            auto& p=s.active;
            if(p.model)for(auto& m:p.model->meshes)keys+=unsigned(m.keys.size()-1);
            for(auto& r:p.routes)if(r.bindings){
                draws+=r.bindings->restored.load();
                uploaded=std::max(uploaded,r.bindings->submitted.load());
                bound=std::max(bound,r.bindings->drawSerial.load());
            }
        }
        if(!keys)return;
        auto state=!v.subject.character.face?"no-face":!f.rig.face?"waiting":!v.npcPoseReady?"unsupported":
            !v.bound?"pending":v.bound->mode=="off"?"off":!v.faceWindow.used?"no-signal":draws?"drawn":"ready";
        if(v.bound)for(const auto& [id,row]:v.bound->rows)bindings+=unsigned(row.bindings.size());
        log("npc status id="+std::to_string(v.subject.character.number)+" generation="+std::to_string(v.encounter)+
            " equipmentOnly="+std::to_string(v.equipmentOnly)+" joints="+std::to_string(f.npcRig.count)+" compatible="+std::to_string(v.npcPoseReady)+
            " keys="+std::to_string(keys)+" bindings="+std::to_string(bindings)+" signals="+std::to_string(f.accepted.valid.count())+
            " changed="+std::to_string(f.changes)+" restored="+std::to_string(draws)+" uploaded="+std::to_string(uploaded)+
            " drawn="+std::to_string(bound)+" age_ms="+std::to_string(v.lastDrawAt?now-v.lastDrawAt:0)+" state="+state+
            (v.subject.character.cinematic()?" actor=cinematic":" actor=regular"));
    }
