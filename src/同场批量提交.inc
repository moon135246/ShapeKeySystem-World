    // A late join may find a non-neutral pose from the *previous* solo frame.
    // Withdraw the verified old image in this tick, even if the new pose was
    // rejected. Never touch a detached resource or a third party's modification.
    void retireSolo(){
        instance::suspend();
        for(unsigned i=0;i<parts.size();++i){
            auto& s=parts[i];auto& p=s.active;sharedUntil[i]=frameTick+350;
            if(p.isolated||p.access!=VertexAccess::Default||!p.vb||p.rows.empty())continue;
            s.changed();
            if(gpu.broken||!valid(i,p))continue;
            try{
                std::vector<CopyOp> neutral;
                for(auto& r:p.rows)if(r.last!=r.mesh->neutral){
                    auto known=r.checkedRead(gpu,p.vb.Get(),[&]{return valid(i,p);});
                    if(known==r.mesh->neutral)continue;
                    check(known==r.last,"changed solo contents");
                    neutral.push_back(r.stage(p.vb.Get(),r.mesh->neutral));
                }
                if(!neutral.empty())gpu.batch(neutral,[&]{return valid(i,p);});
                for(auto& r:p.rows){r.last=r.mesh->neutral;r.evaluated=false;r.clearMirrorPose();}
                forget(p.poseTag);
                ++neutralized;
            }catch(const std::exception& ex){
                if(gpu.broken||valid(i,p))s.failed(GetTickCount64(),ex.what(),i);
            }
        }
    }
    // Every upload has a captured resource epoch. Readbacks run in a separate wave.
    // If a part disappears before Execute, discard it and re-record other valid rows.
    bool submitWave(PeerCopies& batch,bool audit){
        if(batch.empty())return false;
        for(unsigned attempt=0;attempt<2;++attempt){
            bool stale=false,withdraw=false;
            try{
                copies.clear();copies.reserve(batch.size());
                for(auto& t:batch){
                    const auto& p=t.slot().active;
                    check(audit?(t.op.from==p.vb&&t.op.to==t.row->readback):
                        (p.writable()&&t.op.to==p.vb&&t.op.from==t.row->upload),"unsafe vertex transfer");
                    copies.push_back(t.op);
                }
                const auto start=Clock::now();
                gpu.batch(copies,[&]{
#ifdef SKS_INJECT_TEST
                    if(!audit&&atCommit){auto fn=std::move(atCommit);atCommit={};fn();}
#endif
                    if(!queueCurrent())return false;
                    Slot* previous=nullptr;bool direct=false;
                    for(auto& t:batch){
                        auto& s=t.slot();auto& p=s.active;
                        if(&s==previous)continue;
                        previous=&s;
                        bool ok=s.ready&&t.epoch==s.epoch&&generation==p.generation&&
                            (p.isolated||t.driver==this)&&stillEquipped(t.index,p.id)&&
                            (t.driver!=this||frameSeat.current(subject));
                        if(!ok){s.changed();stale=true;++prunedUpdates;}
                        else if(!audit&&!t.driver->currentFace()){
                            // Re-evaluate on the next sample, without invalidating
                            // unrelated equipment, resources or external leases.
                            for(auto& op:batch)if(op.driver==t.driver)op.row->evaluated=false;
                            t.driver->reusable=false;stale=true;++prunedUpdates;
                        }
                        // Even a rejected frame may have a prior solo pose to withdraw.
                        if(!p.isolated&&t.driver==this)direct=true;
                    }
                    // A solo player can acquire a neighbour between scanning and staging.
                    // Re-read the roster at the final write boundary. A failed check cannot
                    // grant direct writes. Neither a preview nor a readback writes a pose.
                    if(direct&&!audit&&!subject.preview()){
                        Roster final;final.primary=subject;readPeers(final);
                        if(final.count||final.unanchored||final.assembling||(final.selfRow&&final.uncertain)||
                           (lastSelfRow&&(lastSelfRow!=final.selfRow||lastSelfToken!=final.selfToken))){
                            withdraw=true;
                            for(auto& t:batch)if(t.driver==this&&!t.slot().active.isolated){
                                t.slot().changed();++rejectedDirect;stale=true;
                            }
                        }
                    }
                    return !stale;
                });
                uint64_t us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
                if(audit){++auditBatches;++totalAuditBatches;auditUs+=us;}
                else {gpuUs+=us;peakWait=std::max(peakWait,us);++submits;++totalSubmits;}
                copies.clear();return true;
            }catch(const std::exception& ex){
                copies.clear();
                if(withdraw&&!gpu.broken)retireSolo();
                if(stale&&!gpu.broken&&!attempt){
                    std::erase_if(batch,[&](auto& t){return !t.slot().ready||(!audit&&!t.row->evaluated);});
                    if(batch.empty())return false;
                    continue;
                }
                auto now=GetTickCount64();
                for(auto& t:batch){
                    if(!audit)t.row->evaluated=false;
                    auto& s=t.slot();
                    if(gpu.broken&&s.ready)s.failed(now,ex.what(),t.index);
                }
                if(gpu.broken)status(L"渲染重连");
                return false;
            }
        }
        return false;
    }
    // Publish immutable CPU rows together with their actor/slot generation.
    // DX11 never maps or submits the immediate context from this worker.
    void commit11(){
        Driver* previous=nullptr;Slot* last=nullptr;bool validActor=false;
        for(auto& t:stagedCopies){
            auto& s=t.slot();auto& p=s.active;auto& row=*t.row;
            if(t.driver!=previous){
                previous=t.driver;last=nullptr;
                validActor=previous->currentFace()&&(previous!=this||frameSeat.current(subject));
            }
            if(last!=&s){
                last=&s;
                if(!s.ready||s.epoch!=t.epoch||!p.stream11||!p.writable()||!valid(t.index,p))s.changed();
            }
            if(!validActor||!s.ready){
                row.evaluated=false;t.driver->reusable=false;++prunedUpdates;continue;
            }
            auto& route=p.routes.at(size_t(&row-p.rows.data()));
            if(row.scratch==row.mesh->neutral)route.pose11.reset();
            else route.pose11=std::make_shared<const Bytes>(row.scratch);
            row.last.swap(row.scratch);row.clearMirrorPose();row.serial=++writes;
            route.serial11=route.pose11?row.serial:0;
            route.bindings->submitted.store(row.serial);
        }
    }
    void commitGroup(){
        if(swap11){commit11();return;}
        auto& updates=stagedCopies;
        if(!submitWave(updates,false))return;
        const auto tick=GetTickCount64();
        checks.clear();
        for(auto& t:updates){
            auto& r=*t.row;auto& s=t.slot();auto& p=s.active;
            r.last.swap(r.scratch);r.clearMirrorPose();r.serial=++writes;
            auto k=size_t(&r-p.rows.data());
            if(k<p.routes.size())p.routes[k].bindings->submitted.store(r.serial,std::memory_order_release);
            const bool edit=s.auditRevision!=t.revision;
            if(s.lastAudit&&tick-s.lastAudit<(edit?350:5000))continue;
            checks.push_back({t.driver,t.index,t.row,r.probe(p.vb.Get()),s.epoch,t.revision});
        }
        if(!submitWave(checks,true)){checks.clear();return;}
        unsigned verified=0;
        for(auto& t:checks){
            auto& s=t.slot();auto& r=*t.row;
            if(!s.ready||s.epoch!=t.epoch)continue;
            try{
                auto actual=r.mappedRead(gpu);++readbacks;
                check(actual==r.last,"GPU pose readback mismatch");
                const bool first=!s.lastAudit;
                s.lastAudit=tick;s.auditRevision=t.revision;
                r.auditSerial=r.serial;r.auditCRC=crc32(actual);r.auditAt=GetTickCount64();
                if(t.driver!=this){++verified;continue;}
                // Verify every scheduled readback. Log only the first success per mount.
                if(first)log("verified mode="+localFrame.input.mode+" slot="+std::to_string(t.index)+
                    " epoch="+std::to_string(s.epoch)+" row="+std::to_string(r.mesh->ordinal)+" crc="+std::to_string(r.auditCRC));
                if(mirror::showing()&&(r.mesh->lod&1u))localFrame.audited[t.index]=&r;
            }catch(const std::exception& ex){
                if(!gpu.broken&&!stillEquipped(t.index,s.active.id))s.changed();
                else s.failed(tick,ex.what(),t.index);
            }
        }
        checks.clear();
        if(verified&&tick>=lastAuditTrace){
            log("peer batch verified="+std::to_string(verified));lastAuditTrace=tick+30000;
        }
    }
    void finishGroup(){
        ++frames;
        if(!stagedCopies.empty())commitGroup();
        stagedCopies.clear();
        if(!gpu.broken&&localFrame.profile&&currentFace())reflect(localFrame.input,*localFrame.profile,localFrame.revision,localFrame.audited);
        else mirror::invalidate();
        auto tick=GetTickCount64();
        if(tick>=lastReport+30000&&frames){
            log("timing frames="+std::to_string(frames)+" cpu_us="+std::to_string(cpuUs/frames)+" submits="+std::to_string(submits)+
                " upload_wait_us="+std::to_string(gpuUs/std::max<uint64_t>(submits,1))+" audits="+std::to_string(readbacks)+
                " cache="+std::to_string(cache.total)+" peak_wait_us="+std::to_string(peakWait)+" read_batches="+std::to_string(auditBatches)+
                " read_wait_us="+std::to_string(auditUs/std::max<uint64_t>(auditBatches,1))+" protected="+std::to_string(rejectedDirect)+
                " neutralized="+std::to_string(neutralized)+" pruned="+std::to_string(prunedUpdates)+" file_reads="+std::to_string(fileReads)+" file_shared="+std::to_string(fileShares)+" sample_us="+std::to_string(sampleUs/std::max<uint64_t>(groupCount,1)));
            lastReport=tick;frames=cpuUs=gpuUs=readbacks=submits=auditBatches=auditUs=peakWait=sampleUs=groupCount=0;
        }
    }
