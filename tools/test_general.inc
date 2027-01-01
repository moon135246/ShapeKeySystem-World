void strengthDefaultsTest(){
    constexpr Strengths normal{100,100,100,100,80,50};
    for(auto& t:catalog::templates){
        Profile p;p.blinkScope=t.id;
        check(p.strengths(t.id)==normal&&p.customGains.empty(),"incorrect named defaults");
        InputPose x;x.mode="auto";x.face=true;x.available.set();Weights w;
        for(int ch=0;ch<SignalCount;++ch)x.signals[ch]=.2f;
        x.automatic={{"mouth",Open},{"corner",SmileR}};
        w={{"mouth",.8f},{"corner",.6f},{"manual",1.3f}};
        regionalSignals(p.strengths(p.blinkScope),x,{},w);
        for(int ch=0;ch<SignalCount;++ch){
            int part=signalRegion(ch);
            float expected=part==GainMouth?.16f:part==GainCorner?.1f:.2f;
            check(std::abs(x.signals[ch]-expected)<1.e-6f,"wrong regional default multiplier");
        }
        check(std::abs(w.at("mouth")-.64f)<1.e-6f&&std::abs(w.at("corner")-.3f)<1.e-6f&&w.at("manual")==1.3f,
              "inherited auto or manual changed");
        RawFace raw;raw.set(Open,1.3f);raw.set(SmileL,.4f);raw.set(BlinkR,.5f);
        auto reference=raw;Profile old;old.blinkScope=t.id;old.customGains.emplace(t.id,legacyStrengths);
        InputPose plain,scaled;Weights unused;
        automaticSignals(raw,nullptr,p,{},scaled,unused);automaticSignals(reference,nullptr,old,{},plain,unused);
        check(plain.signals[Open]>0&&plain.signals[SmileL]>0&&scaled.signals[BlinkR]==plain.signals[BlinkR]&&
              std::abs(scaled.signals[Open]-.8f*plain.signals[Open])<1.e-6f&&
              std::abs(scaled.signals[SmileL]-.5f*plain.signals[SmileL])<1.e-6f,"automatic gains must apply once");
        p.setBlink(t.id,140);
        check(p.customGains.at(t.id)==Strengths{140,100,100,100,80,50},"first edit used obsolete defaults");
        p.resetStrengths(t.id);check(p.strengths(t.id)==normal&&p.customGains.empty(),"reset failed");
    }
    for(auto id:{"@mixed","@custom",""})check(defaultStrengths(id)==legacyStrengths,"unnamed defaults changed");
    std::cout<<"PASS 19 named defaults, automatic mouth 80%, corners 50%, first edit, inherited signals, mixed/custom and manual isolation\n";
}
void regionalTest(const fs::path& out){
    strengthDefaultsTest();
    Profile p;p.blinkScope="shinano";p.setBlink("shinano",150);
    for(int i=GainBrow;i<GainCount;++i)p.setPercent("shinano",i,50);
    p.setPercent("mizuki",GainGaze,200);
    p.masters[{"demo","linked"}]=0.f;
    auto path=out/"regional.txt";saveProfile(p,path);
    auto saved=readProfile(path);check(saved.masters==p.masters&&saved.customGains==p.customGains,"gain save");
    saved.blinkScope="mizuki";check(saved.percent(GainBrow)==100&&saved.percent(GainGaze)==200,"role isolation");
    auto bad=[&](int i,int x){try{p.setPercent("shinano",i,x);return false;}catch(...){return true;}};
    check(bad(GainCount,50)&&bad(GainGaze,-1)&&bad(GainCorner,201),"gain bounds");
    InputPose x;x.mode="auto";x.face=true;x.available.set();Weights w;
    auto& v=x.signals;
    v[BlinkL]=.6f;v[ShutL]=.33f;v[JoyL]=.3f;
    v[BrowUpL]=v[EyeWideR]=v[SmileL]=v[Open]=.8f;
    v[GazeUp]=v[EyePitchPosL]=.4f;v[PuffR]=.8f;
    regionalSignals(p.strengths(p.blinkScope),x,{},w);
    check(v[BlinkL]==.6f&&v[BlinkR]==0&&v[JoyL]==.15f&&std::abs(v[ShutL]-.465f)<.0001f,"gain closure");
    check(v[BrowUpL]==.4f&&v[EyeWideR]==.4f&&v[SmileL]==.4f&&v[Open]==.4f&&v[PuffR]==.8f,"regions");
    check(v[GazeUp]==.2f&&v[EyePitchPosL]==.2f,"paired gaze");
    v[GazeUp]=v[EyePitchPosL]=.4f;regionalSignals(saved.strengths(saved.blinkScope),x,{},w);
    check(v[GazeUp]==gazeLimit&&v[EyePitchPosL]==gazeLimit,"gain cap");
    RowSettings row;row.bindings["open"]=Open;row.manual["open"]=0;
    check(resolvePose(x,&row,{}).weights.at("open")==0,"manual priority");
    for(int i=GainBrow;i<GainCount;i++)p.setPercent("shinano",i,100);
    check(p.strengths("shinano")==Strengths{150,100,100,100,100,100}&&
          p.strengths("mizuki")[GainGaze]==200,"reset independent");
    for(auto& t:catalog::templates){
        Profile a;a.blinkScope=t.id;
        RawFace raw;raw.set(BlinkL,.45f);raw.set(Open,1.3f);raw.set(BrowUpL,.55f);raw.set(SmileL,.4f);
        InputPose original;automaticSignals(raw,nullptr,a,{},original,w);
        for(int part=GainBrow;part<GainCount;part++)a.setPercent(t.id,part,0);
        InputPose zero;automaticSignals(raw,nullptr,a,{},zero,w);
        check(zero.signals[BlinkL]==original.signals[BlinkL]&&zero.signals[Open]==0&&
              zero.signals[BrowUpL]==0&&zero.signals[SmileL]==0,"role gain zero");
    }
    std::cout<<"PASS regional controls, 19 scopes, shared closure, cap, manual zero, reset and v5 round trip\n";
}
void extensionTest(){
    namespace c=catalog;
    int ef=c::templateIndex("endfield"),ar=c::templateIndex("arkit"),miz=c::templateIndex("mizuki");
    auto mixed=c::matchNames({"face.Anger_____怒__L_LOD1","face.anger_____怒__L_LOD1","eyEBlinkLEFT"});
    check(mixed[miz].score()==1&&mixed[miz].keys.contains("face.Anger_____怒__L_LOD1")&&mixed[ar].score()==1,"per-rule exact");
    std::vector<std::string_view> names;
    for(int k=c::templates[ar].first;k<c::templates[ar].first+c::templates[ar].count;k++)names.push_back(c::rules[k].name);
    names.push_back("ef_U");check(c::suggested(c::matchNames(names))==ar,"ordinary ARKit");
    names.insert(names.end(),{"node.ef_E_LOD0","ef_I","ef_O","ef_EyeHappyLeft"});
    auto matches=c::matchNames(names);
    check(c::suggested(matches)==ef&&matches[ef].score()==44,"extension on mixed head");
    RowSettings r;applyCharacter(r,matches,ef,{});
    check(!r.bindings.contains("ef_O")&&!r.bindings.contains("ef_EyeHappyLeft")&&!r.bindings.contains("mouthStretchRight"),"disabled extension");
    InputPose x;x.mode="auto";x.face=true;x.available.set();auto& v=x.signals;
    v[Open]=.5f;v[WideL]=v[WideR]=.5f;v[FunnelL]=v[FunnelR]=.4f;
    v[SmileL]=.2f;v[FrownR]=1;v[BlinkR]=1;v[EyeWideL]=v[EyeWideR]=1;
    auto w=resolvePose(x,&r,{}).weights;
    check(w.at("jawOpen")==.25f&&w.at("node.ef_E_LOD0")==.25f&&w.at("ef_I")==.25f&&
          std::abs(w.at("ef_U")-.18f)<1e-6f&&std::abs(w.at("mouthSmileLeft")-.07f)<1e-6f&&
          w.at("mouthFrownRight")==0&&w.at("eyeWideLeft")==1&&w.at("eyeWideRight")==0,"vowels and eyelids");
    for(int k=0;k<=100;k++){
        v[Open]=k/100.f;v[WideL]=1-v[Open];v[WideR]=.87f;v[FunnelL]=1;
        auto p=resolvePose(x,&r,{}).weights;
        float sum=p.at("jawOpen")+p.at("node.ef_E_LOD0")+p.at("ef_I")+p.at("ef_U")+p.at("mouthSmileLeft")+p.at("mouthFrownRight");
        check(sum<=1.00001f,"mouth overlap");
    }
    std::cout<<"PASS Endfield 44, ARKit fallback, exact and LOD, 101 angles of vowel budget\n";
}
void cadenceTest(){
    using C=FaceCadence;
    check(!C::probe(2000,1750,2000,2125,false)&&C::probe(2000,1650,2000,2125,false),"settle before probe");
    check(!C::probe(2000,1000,2000,2077,false)&&C::probe(2000,400,500,2001,false),"drawn and idle deadlines");
    check(!C::probe(2000,400,0,2000,false)&&!C::probe(2000,400,2000,2125,true),"force confirmation");
    check(C::defer(2000,1500,1950,-300)&&!C::defer(2000,1501,1950,-300),"draw grace");
    check(!C::defer(2000,1000,1936,-300)&&!C::defer(2000,1000,1950,1)&&
          !C::defer(2000,1000,1950,NAN)&&!C::defer(2000,1000,1950,-100),"refresh deadline and view");
    combo::Snapshot s;s.actor.kind=WSK_NPC;
    Mesh m{};m.relative=true;m.keys.resize(3);
    m.keys[1].name="x";m.keys[2].name="y";m.keys[1].high=m.keys[2].high=1;
    s.add(m,2,"pl/test",12,13);s.initialize(combo::Library{});
    combo::Address x{WSK_VALUE,1},y{WSK_VALUE,2};
    auto tick=[&](uint64_t now){
        InputPose p;p.mode="auto";RowPose pose{};
        s.begin(now);s.planFrame(p,now,-1);s.mix(2,0,pose,nullptr,now);
        return s.steadyValues(now);
    };
    s.leases[x]["owner"]={"owner","",++s.serial,500,1,.5f,{50,50,0}};
    check(!tick(100)&&tick(151)&&!s.steadyValues(500),"do not reuse a blend or expired lease");
    s.leases[x]["owner"].until=900;
    check(s.steadyValues(501),"heartbeat keeps settled values");
    s.leases[y]["owner"]={"owner","",++s.serial,900,1,.7f,{}};
    check(!s.steadyValues(502)&&tick(503),"new value must reach mesh");
    s.leases.erase(x);
    check(!s.steadyValues(504)&&!tick(505)&&tick(560),"release fade while another value remains");
    s.leases[y]["owner"].order=++s.serial;
    check(!s.steadyValues(561)&&tick(562),"changed direct value");
    s.dirty=true;check(!s.steadyValues(563),"preset reload");
    std::cout<<"PASS face cadence, off-camera limits, direct lease expiry, renewal and exit fade\n";
}
void passiveTest(){
    for(auto kind:{WSK_LOCAL,WSK_PEER,WSK_NPC,WSK_CINEMATIC,WSK_PREVIEW}){
        combo::Snapshot normal;normal.actor.kind=kind;
        Mesh m{};m.relative=true;m.keys.resize(66);
        for(int j=1;j<66;j++){
            auto& k=m.keys[j];k.name="k"+std::to_string(j);k.high=1;k.value=.35f;k.mute=(j==2);
        }
        for(int row=0;row<2;row++){m.ordinal=row;normal.add(m,2,"pl/test",12,13);}
        combo::Library lib;normal.initialize(lib);auto fast=normal;
        for(auto& row:normal.rows)row.byName.clear();
        for(int tick=1;tick<=80;++tick){
            RowSettings edit;
            if(tick==9)edit.manual["k1"]=0;
            if(tick==25)edit.following["k2"]=.4f;
            auto step=[&](combo::Snapshot& snap){
                snap.paused=tick==40;snap.plan.clear();
                if(tick>=13&&tick<=16)snap.plan[1]={"WorldDiff",nullptr,0.f,1.f,{0,100,0},1};
                snap.active=!snap.plan.empty()||!snap.blends[0].owner.empty();
                for(int j=0;j<2;j++){
                    RowPose p{};
                    if(tick%3)p.weights["k1"]=j?.91f:.1f;
                    if(tick%2)p.weights["k2"]=.75f;
                    if(tick%4)p.enabled.insert("k2");
                    if(tick%5)p.weights["k"+std::to_string(3+tick%61)]=1.5f;
                    snap.mix(2,j,p,&edit,16*tick);
                }
            };
            step(normal);step(fast);
            check(!std::memcmp(fast.keys.data(),normal.keys.data(),normal.keys.size()*sizeof(WSK_Key)),"passive key mismatch");
        }
        check(fast.rows.front().passive&&fast.rows.back().passive,"fast path skipped");
        fast.noFaceInput=true;RowPose p;fast.mix(2,0,p,nullptr,2000);check(!fast.rows[0].passive,"partial bypass");
    }
    std::cout<<"PASS passive vs full, 5 actor types x 2 meshes x 80 ticks, mute, lease exit, pause, partial\n";
}
// Two representative catalog layouts, with intentionally repeated names across
// equipment rows and distinct rest values on each actor. No asset data needed.
void passiveRosterTest(){
    auto build=[](int seat,bool split){
        combo::Snapshot s;s.actor.kind=seat?WSK_PEER:WSK_LOCAL;
        auto row=[&](unsigned ordinal,int n){
            Mesh m{};m.relative=true;m.ordinal=ordinal;m.keys.resize(1+n);
            for(int i=1;i<=n;++i){
                auto& k=m.keys[i];k.name="control"+std::to_string(i);k.high=1;
                k.value=float(seat+1)*.025f;k.mute=i%17==0;
            }
            s.add(m,2,"pl/shared",100+seat,split?2:1);
        };
        if(split){
            unsigned i=0;
            for(int n:{526,1,2,3,3,2,47,2,8,2,6,8,1,1,3,5,2,2,2})row(i++,n);
        }else row(0,501);
        s.initialize(combo::Library{});
        check(s.keys.size()==(split?626u:501u),"roster layout");
        return s;
    };
    for(int count:{1,2,5,16})for(bool mixed:{false,true}){
        std::vector<combo::Snapshot> normal(count),fast(count);
        for(int tick=0;tick<48;++tick)for(int seat=0;seat<count;++seat){
            auto& a=normal[seat];auto& b=fast[seat];
            if(!tick||tick==seat+8){
                b=build(seat,(tick==0)!=(mixed&&seat%2!=0));
                a=b;for(auto& row:a.rows)row.byName.clear();
            }
            for(auto& r:a.rows){
                RowPose x;
                if((tick+seat)%4){
                    x.weights["control1"]=float((tick+seat+r.ordinal)%13)/12;
                    x.weights["control17"]=.75f;
                    if(tick%3)x.enabled.insert("control17");
                }
                auto y=x;
                a.mix(r.part,r.ordinal,x,nullptr,tick*16);
                b.mix(r.part,r.ordinal,y,nullptr,tick*16);
            }
            check(!std::memcmp(a.keys.data(),b.keys.data(),a.keys.size()*sizeof(WSK_Key)),"passive roster mismatch");
        }
    }
    std::cout<<"PASS passive 1/2/5/16, shared and mixed 501/626, staggered remounts\n";
}
void wakeTest(){
    npc::SceneHeads a{123456,34,{true,true,true,false}};npc::Recovery w;
    check(w.observe(a,100)&&w.interval(101)==16&&!w.observe(a,255)&&w.interval(360)==100,"bounded burst");
    a.occupied[3]=true;check(w.observe(a,900)&&w.interval(901)==16,"actor child change");
    a.occupied[3]=false;check(!w.observe(a,930),"bounded churn");
    a.units++;check(w.observe(a,940)&&!w.observe(a,999),"scene generation");
    w.wake(1000);check(w.interval(1001)==16&&w.interval(1256)==100,"retire and settle");
    std::cout<<"PASS scene manager, cinematic child, bounded rescan, fallback\n";
}
