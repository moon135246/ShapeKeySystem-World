    // Passive evidence from normal play. No extra readback, hooks or network activity.
    // A binding means IASetVertexBuffers ran, not that the GPU presented a frame.
    void observePairs(Driver& guest,uint64_t now){
        for(unsigned i=0;i<parts.size();++i){
            auto& local=parts[i];auto& peer=guest.parts[i];
            if(!local.ready||!peer.ready)continue;
            auto& a=local.active;auto& b=peer.active;
            const bool privatePair=a.stream11&&b.stream11?a.stream11!=b.stream11&&a.id.vertex11==b.id.vertex11:
                a.source&&a.source==b.source&&a.vb!=b.vb;
            if(!a.isolated||!b.isolated||!privatePair||
               !shares(a.id,b.id)||strcmp(a.id.path,b.id.path)||a.rows.size()!=b.rows.size()||
               a.rows.size()!=a.routes.size()||b.rows.size()!=b.routes.size()||b.rows.size()!=b.pairs.size())continue;
            for(size_t k=0;k<b.pairs.size();++k){
                auto& proof=b.pairs[k];
                auto& ar=a.rows[k];auto& br=b.rows[k];
                if(!br.eyeAndMouth||!ar.evaluated||!br.evaluated||ar.mesh->ordinal!=br.mesh->ordinal||
                   ar.basisCRC!=br.basisCRC||ar.last.size()!=br.last.size())continue;
                auto& left=a.routes[k].bindings;auto& right=b.routes[k].bindings;
                if(!left||!right||left==right)continue;
                auto& x=faceWindow;auto& y=guest.faceWindow;
                const bool fresh=x.used&&y.used&&x.confirmed&&y.confirmed&&!x.ambiguous&&!y.ambiguous&&
                    x.owner.actor==subject.actor&&y.owner.actor==guest.subject.actor&&
                    x.owner.face&&y.owner.face&&x.owner.face!=y.owner.face&&
                    x.owner.pose&&y.owner.pose&&x.owner.pose!=y.owner.pose;
                if(proof.local.lock()!=left||(fresh&&proof.self.face&&
                   (!proof.self.sameRig(x.owner)||!proof.peer.sameRig(y.owner)))){
                    proof={};proof.local=left;
                    proof.localDraw=left->count.load(std::memory_order_relaxed);
                    proof.peerDraw=right->count.load(std::memory_order_relaxed);
                }
                if(now<proof.next)continue;
                proof.next=now+100;++proof.samples;
                const auto l=left->count.load(std::memory_order_relaxed),r=right->count.load(std::memory_order_relaxed);
                bool both=l!=proof.localDraw&&r!=proof.peerDraw;
                proof.localDraw=l;proof.peerDraw=r;
                if(both)++proof.bothBound;
                if(y.ambiguous)++proof.aliases;
                if(fresh){
                    ++proof.fresh;proof.self=x.owner;proof.peer=y.owner;
                    // Use three raw distances, independent of automatic neutral calibration.
                    bool complete=true,changed=false,apart=false;
                    std::array<float,3> signals{};
                    for(unsigned j=0;j<3;++j){
                        const unsigned channel=j==0?BlinkL:j==1?BlinkR:Open;
                        if(!x.data.valid[channel]||!y.data.valid[channel]){complete=false;break;}
                        signals[j]=y.data.value[channel];
                        changed|=proof.have&&std::abs(proof.last[j]-signals[j])>.005f;
                        apart|=std::abs(x.data.value[channel]-signals[j])>.005f;
                    }
                    if(complete){
                        if(changed)++proof.moved;
                        if(apart&&ar.last!=br.last){
                            ++proof.different;
                            if(changed&&both)++proof.observed;
                        }
                        proof.last=signals;proof.have=true;
                    }else proof.have=false;
                }else proof.have=false;
                bool evidence=proof.observed>=2;
                if(now>=proof.report||(!proof.announced&&evidence)){
                    proof.report=now+30000;proof.announced|=evidence;
                    std::ostringstream out;
                    out<<"shared-face bath="<<(std::strstr(a.id.path,"\\pl106_0000\\arm\\")!=nullptr)
                       <<" keys="<<ar.mesh->keys.size()-1<<" samples="<<proof.samples<<" fresh="<<proof.fresh
                       <<" peerMoved="<<proof.moved<<" different="<<proof.different<<" bothBound="<<proof.bothBound
                       <<" observed="<<proof.observed<<" aliases="<<proof.aliases;
                    log(out.str());
                }
            }
        }
    }
