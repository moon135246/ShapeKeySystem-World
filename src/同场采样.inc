    // Resolve everyone first, then take up to two shared consistency windows.
    // No buffer wait, mesh evaluation or mirror work can split either window.
    void sampleGroup(uint64_t now){
        faceWindow.clear();
        std::array<Driver*,lanes+1> people{};people[0]=this;unsigned count=1;
        for(auto& v:visitors)if(v){
            v->faceWindow.clear();
            if(v->bound&&v->bound->mode=="auto")people[count++]=v.get();
        }
        if(count==1)return; // Keep the single-hunter path and its existing timing.
        {
            std::lock_guard guard(panel.lock);
            faceWindow.retry=(panel.effective->mode.empty()?config.mode:panel.effective->mode)=="auto";
            if(faceWindow.retry&&lastNeutralRequest!=panel.neutralRequest){
                face.resetNeutral();lastNeutralRequest=panel.neutralRequest;
            }
        }
        for(unsigned i=0;i<count;i++){
            auto& a=*people[i];auto& f=a.faceWindow;
            if(i)f.retry=true;
            f.ready=f.retry;
            if(!f.ready)f.owner=a.face.liveIdentity();
            if(i&&a.idleCandidate(now)&&a.face.unchanged(f.owner)){
                f.probed=f.good=true;f.retry=false;f.data=a.face.accepted;++a.probes;
            }
        }
        for(unsigned pass=0;pass<2;pass++){
            bool any=false;
            for(unsigned i=0;i<count;i++){
                auto& a=*people[i];
                if(!a.faceWindow.retry)continue;
                any=true;
                a.face.prime();a.faceWindow.owner=a.face.pending;
                if(!a.faceWindow.owner.face)a.faceWindow.owner=a.face.liveIdentity();
            }
            if(!any&&pass)break;
            // During load, skeleton/model addresses can legitimately match, but
            // an overlapping live pose or face instance cannot prove ownership.
            for(unsigned i=1;i<count;i++){
                auto& remote=people[i]->faceWindow;
                for(unsigned k=0;k<i;k++){
                    auto& other=people[k]->faceWindow;
                    auto& left=remote.owner;auto& right=other.owner;
                    if((left.face&&left.face==right.face)||(left.pose&&left.pose==right.pose)){
                        remote.ambiguous=true;
                        if(k)other.ambiguous=true;
                    }
                }
            }
            if(any)Sleep(2);
            for(unsigned i=0;i<count;i++){
                auto& a=*people[i];auto& f=a.faceWindow;
                if(f.ambiguous){
                    f.good=f.retry=f.confirmed=f.probed=false;a.reusable=false;a.lastChangeAt=a.sampleDue=0;
                    a.face.resetNeutral();a.face.rig={};
                    continue;
                }
                if(!f.retry)continue;
                f.retry=false;f.data={};
                auto previous=a.face.commits;auto changes=a.face.changes;
                f.good=a.face.finish(f.data,pass?nullptr:&f.retry);
                if(f.good){
                    f.confirmed=a.face.commits!=previous;
                    if(f.confirmed){
                        f.owner=a.face.pending;
                        if(changes!=a.face.changes||!a.lastChangeAt)a.lastChangeAt=now;
                        a.sampleDue=now+FaceCadence::idleMs;
                    }
                    else {f.owner=a.face.rig;a.sampleDue=0;}
                }else a.sampleDue=0;
            }
        }
    }
