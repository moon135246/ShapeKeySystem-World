    // Only the worker installs the renderer. Preparation is shared by all slots.
    struct SetupControl {
        instance::SetupResult last{};
        uint64_t warmAt{},first{},readyAt{},due{},lastLog{},lastUs{},attempts{},held{},basisReads{},nextWrite{};
        uint64_t requested{},burst{};
        bool waiting()const{return attempts&&!last.ok();}
#ifdef SKS_INJECT_TEST
        unsigned injectFailures{};
        instance::SetupStage simulate=instance::SetupStage::CreateBegin;
#endif
    } renderer;
    bool prepareRenderer(uint64_t now,bool demand){
        auto& a=renderer;
        if(a.last.ok())return true;
        instance::pollDrawPool(now);
        if(!a.warmAt)a.warmAt=now+500;
        if(!demand&&now<a.warmAt)return false;
        if(demand&&!a.requested){
            a.requested=now;a.burst=0;
            // The first real request need not inherit a long preheat backoff.
            if(a.attempts&&a.due>now+40)a.due=now;
        }
        if(now<a.due||gpu.broken||(!swap11&&!gpu.state)||!queueCurrent())return false;
        const auto start=Clock::now();if(!a.attempts)a.first=now;
        const auto previous=a.last.stage;
        ++a.attempts;
        try{
#ifdef SKS_INJECT_TEST
            if(a.injectFailures){--a.injectFailures;a.last={a.simulate,777};}
            else
#endif
            a.last=swap11?instance::prepare11():instance::prepare();
        }catch(...){a.last={instance::SetupStage::CreateBegin,-1};}
        a.lastUs=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
        if(a.last.ok()){a.readyAt=now;a.due=0;}
        else {
            const auto stage=a.requested?a.burst++:a.attempts-1;
            a.due=now+std::min<uint64_t>(2000,40ull<<std::min<uint64_t>(stage,6));
        }
        if(a.last.ok()||previous!=a.last.stage||a.attempts<=4||now-a.lastLog>=10000){
            log("renderer prepare="+std::string(a.last.name())+" code="+std::to_string(a.last.detail)+
                " attempt="+std::to_string(a.attempts)+" demand="+std::to_string(demand)+
                " check_us="+std::to_string(a.last.checkUs)+" create_us="+std::to_string(a.last.createUs)+
                " enable_us="+std::to_string(a.last.enableUs)+" total_us="+std::to_string(a.lastUs)+
                " retry_ms="+std::to_string(a.due?a.due-now:0)+" elapsed_ms="+std::to_string(now-a.first)+
                " held="+std::to_string(a.held)+" basis_reads="+std::to_string(a.basisReads)+
                (swap11&&!a.last.nearPool?"":" near_pool="+std::to_string(a.last.nearPool)));
            a.lastLog=now;
        }
        return a.last.ok();
    }
    bool waitingForRenderer(Slot& s,Part& part,uint64_t now){
        if(prepareRenderer(now,true))return false;
        // A failed initialization never grants access to the previously shared stream.
        s.ready=false;s.waiting=std::make_unique<Part>(std::move(part));
        s.next=std::min<uint64_t>(now+100,renderer.due?renderer.due:now+50);++renderer.held;
        return true;
    }
