void preferredRangeTest(const fs::path& out){
    static_assert(WSK_WEIGHT_RANGE==1024&&offsetof(WSK_API,signals)==128&&
                  offsetof(WSK_API,weightRange)==136&&sizeof(WSK_API)==144);
    auto api=combo::table(WSK_ABI,136);
    check(api&&api->signals&&api->size==144&&(api->features&WSK_WEIGHT_RANGE)&&api->weightRange&&
          combo::table(WSK_ABI,144)==api&&!combo::table(WSK_ABI,137)&&!combo::table(WSK_ABI,143)&&
          !combo::table(WSK_ABI,145)&&!combo::table(0,136),"range API prefix");
    auto range=api->weightRange;
    check(range(-1)==WSK_UNAVAILABLE&&range(0)==WSK_UNAVAILABLE&&range(-2)==WSK_INVALID,"early range call");
    auto home=out/L"range-preferences",file=home/L"ui.ini";
    fs::create_directories(home);
    auto original=std::string("[Appearance]\nPanel=Light\nMirror=Dark\nWeightRange=Extended\n");
    std::ofstream(file,std::ios::binary)<<original;
    auto contents=[&]{std::ifstream in(file,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
    auto& ui=skin::appearance;
    ui.load(home);
    check(range(2)==WSK_UNAVAILABLE,"range write without worker");
    ui.enableRangeApi(true);
    check(range(-1)==1&&range(3)==WSK_INVALID&&range(INT_MIN)==WSK_INVALID&&range(INT_MAX)==WSK_INVALID&&
          range(-1)==1,"range startup or invalid mode");
    ui.process();check(contents()==original,"read-only poll saved preferences");
    for(int mode:{2,0,1}){
        check(range(mode)==mode&&ui.weightRange()==mode,"SDK to panel");
        ui.chooseWeightRange((mode+1)%3);
        check(range(-1)==(mode+1)%3,"panel to SDK");
    }
    check(contents()==original,"caller performed disk I/O");
    // Start each pair together and inspect the result before the next pair.
    std::barrier gate(2);
    constexpr int rounds=12001;
    bool clientOk=true,panelOk=true;
    std::thread client([&]{
        for(int i=1;i<=rounds;++i){
            gate.arrive_and_wait();
            if(range(i%3)!=i%3)clientOk=false;
            gate.arrive_and_wait();
        }
    });
    for(int i=1;i<=rounds;++i){
        gate.arrive_and_wait();
        ui.choose(false,i%2==0);ui.choose(true,i%2!=0);ui.switchLanguage();ui.cycleNames();
        if(i%3000==0)ui.process();
        gate.arrive_and_wait();
        if(range(-1)!=i%3||ui.panelLight()!=(i%2==0)||ui.mirrorLight()!=(i%2!=0)||
           ui.localEnglish()!=(i%2!=0)||ui.keyNames()!=i%3)panelOk=false;
    }
    client.join();
    check(clientOk&&panelOk,"concurrent preference overwrite");
    ui.process();
    skin::Appearance saved;saved.load(home);
    check(!ui.unsaved()&&saved.weightRange()==1&&!saved.panelLight()&&saved.mirrorLight()&&
          saved.localEnglish()&&saved.keyNames()==1,"concurrent save round trip");
    auto previous=contents();
    std::ofstream(file,std::ios::binary)<<"external edit";
    check(range(2)==2,"in-memory choice");
    ui.process();
    check(ui.unsaved()&&range(-1)==2&&contents()=="external edit","foreign file protection");
    std::ofstream(file,std::ios::binary)<<previous;
    ui.process();check(ui.unsaved()&&contents()==previous,"poll retried failed save");
    check(range(2)==2,"explicit retry");
    ui.enableRangeApi(false);
    check(range(-1)==WSK_UNAVAILABLE&&range(0)==WSK_UNAVAILABLE,"worker shutdown");
    ui.process();saved.load(home);
    check(!ui.unsaved()&&saved.weightRange()==2,"last accepted update not flushed");
    std::ofstream(file,std::ios::binary)<<"[Appearance]\nPanel=Light\nMirror=Light\n";
    auto light=contents();ui.load(home);ui.enableRangeApi(true);
    check(range(0)==0,"default scale repeat");
    ui.process();check(contents()==light,"unchanged all-light preferences rewritten");
    ui.enableRangeApi(false);
    std::ofstream(file,std::ios::binary)<<"malformed";
    ui.load(home);ui.enableRangeApi(true);
    check(range(-1)==0&&range(2)==2,"malformed preferences session");
    ui.enableRangeApi(false);ui.process();
    check(ui.unsaved()&&contents()=="malformed","overwrote malformed preferences");
    ui.load(home/L"empty"); // Restore defaults for the independent Chinese picker test.
    std::cout<<"PASS ABI 1 preferred range, old prefix, deferred save, 12001 races, external edit, retry and shutdown\n";
}

// Use the ABI table, including the public submit path (no panel privileges).
void extendedLeaseTest(){
    static_assert(WSK_ABI==0x00010000u&&WSK_EXTENDED_VALUE==512&&WSK_VALUE_EXT==5);
    static_assert(WSK_VALUE==1&&WSK_GROUP==2&&WSK_PRESET==3&&WSK_INPUT==4);
    auto api=combo::table(WSK_ABI,sizeof(WSK_API));
    check(api&&(api->features&WSK_EXTENDED_VALUE),"missing extended value feature");
    Mesh m{};m.relative=true;m.count=1;m.stride=12;m.neutral.resize(12);
    m.keys.resize(5);
    for(unsigned i=1;i<m.keys.size();++i){
        auto& k=m.keys[i];k.name="shape"+std::to_string(i);k.high=1;k.mask=-1;
    }
    m.keys[1].rows.push_back({0,{2,0,0}});
    m.keys[3].low=-.25f;m.keys[3].high=1.25f;
    m.keys[4].low=m.keys[4].high=.5f;
    Mesh time=m;time.relative=false;time.ordinal=1;time.keys.back().frame=1;
    EquippedRow row{};row.part=2;row.mesh=&m;row.id={"pl/test",0};row.signature=meshSignature(m);
    auto& actors=combo::service().actors;
    WSK_Target t{71,11};
    auto [it,created]=actors.try_emplace(t.id);check(created,"lease fixture id");
    auto& a=it->second;a.actor.target=t;a.actor.kind=WSK_LOCAL;a.actor.status=WSK_OK;
    a.add(m,2,row.id.first,1,2);a.add(time,2,row.id.first,1,2);a.initialize({});
    auto edit=[](unsigned key,float value,unsigned op=WSK_VALUE_EXT){
        WSK_Edit e{};e.op=op;e.key=key;e.value=value;e.ttlMs=60000;e.priority=25;return e;
    };
    WSK_Edit batch[]{edit(1,-20),edit(2,2,WSK_VALUE),edit(3,2),edit(4,-1),edit(5,3),
                     edit(2,2,6),edit(1,std::numeric_limits<float>::infinity()),edit(0,2)};
    WSK_Result results[std::size(batch)]{};
    check(api->submit("AVM",t,batch,unsigned(std::size(batch)),results)==WSK_PARTIAL,"mixed edits");
    const float bounds[]{-10,1,1.25f,.5f,1};
    for(int i=0;i<5;++i)check(results[i].status==WSK_PENDING&&results[i].matched==1&&
                              results[i].value==bounds[i],"extended admission or batch leak");
    check(results[5].status==WSK_INVALID&&results[6].status==WSK_INVALID&&
          results[7].status==WSK_NOT_FOUND&&api->claims(t,nullptr,0)==5,"invalid edit accepted");
    check(api->release("AVM",t)==WSK_OK,"batch release");
    auto send=[&](WSK_Edit e,int status,float value,const char* owner="AVM"){
        WSK_Result r{};
        check(api->submit(owner,t,&e,1,&r)==(status==WSK_CONFLICT?WSK_PARTIAL:WSK_OK)&&
              r.status==status&&r.value==value,"single lease feedback");
    };
    auto claim=[&](float value,int status){
        WSK_Claim c{};
        check(api->claims(t,&c,1)==1&&c.op==WSK_VALUE&&c.key==1&&c.value==value&&
              c.status==status&&!strcmp(c.owner,"AVM"),"extended claim address or status");
    };
    InputPose input;input.mode="auto";RowSettings panel;auto now=combo::tick();
    auto frame=[&](float expected,unsigned dt=0){
        now+=dt;a.begin(now);a.planFrame(input,now,-1);
        auto p=resolvePose(input,&panel,{},0,&m);a.mix(2,0,p,&panel,now);
        WSK_Key k{};check(api->get(t,1,&k)==WSK_OK&&k.low==0&&k.high==1&&k.current==expected,
                          "extended key publication");
        Bytes vb;evaluateInto(vb,m,p.weights,p.time,&p.enabled,nullptr,p.extended);
        check(p.weight(m.keys[1])==expected&&at<float>(vb,0)==2*expected,"extended vertex");
    };
    auto e=edit(1,1.5f);e.enterMs=e.exitMs=100;
    send(e,WSK_PENDING,1.5f);claim(1.5f,WSK_PENDING);frame(0);frame(.75f,50);
    check(api->renew("AVM",t,60000)==WSK_OK,"extended renewal");
    send(e,WSK_PENDING,1.5f);frame(1.5f,50);claim(1.5f,WSK_OK);
    auto weak=edit(1,2,WSK_VALUE);weak.priority=1;
    send(weak,WSK_CONFLICT,1,"Other");frame(1.5f);
    check(api->release("Other",t)==WSK_OK,"release losing lease");
    panel.manual["shape1"]=.25f;a.panelEdit(row,1,false);frame(.25f);
    send(e,WSK_CONFLICT,1.5f);claim(1.5f,WSK_CONFLICT);
    check(api->renew("AVM",t,60000)==WSK_OK,"held renewal");frame(.25f);
    panel.manual.clear();frame(.25f);frame(1.5f,100);
    send(edit(1,20),WSK_PENDING,10);frame(10);
    send(edit(1,2,WSK_VALUE),WSK_PENDING,1);frame(1);claim(1,WSK_OK);
    e=edit(1,-.5f);e.exitMs=100;send(e,WSK_PENDING,-.5f);frame(-.5f);claim(-.5f,WSK_OK);
    auto drop=edit(1,0,WSK_VALUE);drop.release=1;send(drop,WSK_OK,0);
    check(api->claims(t,nullptr,0)==0,"ordinary release missed extended write");
    frame(-.5f);frame(-.25f,50);frame(0,50);
    send(edit(1,-1,WSK_VALUE),WSK_PENDING,0);drop.op=WSK_VALUE_EXT;send(drop,WSK_OK,0);
    check(api->claims(t,nullptr,0)==0,"extended release missed ordinary write");
    actors.erase(it);
    std::cout<<"PASS ABI 1 extended direct edit, mixed batch, bounds, claims, takeover, renewal, fade and release\n";
}

// Relative rests and explicit edits may extrapolate. Regular signal and
// legacy preset endpoints keep their old limits.
void rangeTest(const fs::path& out){
    preferredRangeTest(out);
    extendedLeaseTest();
    InputPose input;input.mode="manual";
    for(int version:{0,1,2}){
        auto m=decodeModel(triangle(true,"shape",10.f,uint8_t(version))).meshes.front();
        auto parent=m.keys[1];parent.name="parent";parent.rows[0].v[0]=2;parent.normals.clear();
        m.keys.push_back(parent);m.keys[1].parent=2;
        m.keys.resize(130);
        for(size_t i=3;i<m.keys.size();++i)m.keys[i].name="unused"+std::to_string(i);
        auto& k=m.keys[1];
        auto reference=m;reference.keys[1].low=-10;reference.keys[1].high=10;
        VertexKeys index;MirrorMeter meter;meter.add(0,k,1);
        for(float v:{-.5f,1.5f,0.f,1.f,10.f,-10.f,11.f,-11.f,.5f}){
            RowSettings edit;edit.manual["shape"]=v;
            auto p=resolvePose(input,&edit,{},0,&m);
            auto expected=evaluate(reference,p.weights,0,&p.enabled);
            float w=std::clamp(v,-10.f,10.f);
            check(p.weight(k)==w&&meter.read(p.weights,p.enabled,p.extended)==w&&at<float>(expected,0)==w,
                  "signed parent delta, mask, mirror or cap");
            for(auto cache:{&index,static_cast<VertexKeys*>(nullptr)}){
                Bytes actual;evaluateInto(actual,m,p.weights,0,&p.enabled,cache,p.extended);
                check(actual==expected,"signed sparse/full evaluation or normal mismatch");
                evaluateInto(actual,m,p.weights,0,&p.enabled,cache);
                check(at<float>(actual,0)==std::clamp(v,0.f,1.f),"extended flag leaked across frames");
                evaluateInto(actual,m,p.weights,0,nullptr,cache,p.extended);
                check(actual==m.neutral,"extension unmuted an inactive key");
            }
        }
        for(float v:{-.75f,1.75f,-3.25f,3.25f,-12.f,12.f}){
            k.value=v;k.mute=0;
            float expected=std::clamp(v,-10.f,10.f);
            auto rest=resolvePose(input,nullptr,{},0,&m);
            check(initialWeight(k)==expected&&rest.weight(k)==expected&&
                  meter.read(rest.weights,rest.enabled,rest.extended)==expected,"signed MOD3 rest or mirror");
            VertexKeys cached;
            for(auto cache:{&cached,static_cast<VertexKeys*>(nullptr)}){
                Bytes vb;evaluateInto(vb,m,{},0,nullptr,cache);
                check(at<float>(vb,0)==expected,"signed MOD3 vertex or sparse index");
                k.mute=1;evaluateInto(vb,m,{},0,nullptr,cache);
                check(vb==m.neutral&&initialWeight(k)==0,"muted rest became active");
                k.mute=0;
            }
            InputPose autoPose;autoPose.mode="auto";autoPose.base[k.name]=0;autoPose.automatic[k.name]=SmileL;
            auto neutral=resolvePose(autoPose,nullptr,{},0,&m);
            check(neutral.weight(k)==expected,"automatic neutral clipped rest");
            autoPose.base[k.name]=.5f;
            auto mid=resolvePose(autoPose,nullptr,{},0,&m);
            check(mid.weight(k)==(expected>1?expected:std::lerp(expected,1.f,.5f)),"automatic rest displacement");
            RowSettings manual;manual.manual[k.name]=0;
            check(resolvePose(input,&manual,{},0,&m).weight(k)==0&&resolvePose(input,nullptr,{},0,&m).weight(k)==expected,
                  "manual zero and follow over signed rest");
        }
        k.high=.5f;
        check(initialWeight(k)==.5f,"custom initial limit");
        k.value=-2;check(initialWeight(k)==0,"custom initial lower limit");
        k.value=0;
        RowPose custom;custom.setManual("shape",-2);check(custom.weight(k)==0,"custom lower limit");
        custom.setManual("shape",3);check(custom.weight(k)==.5f,"custom upper limit");
        k.low=k.high;check(custom.weight(k)==.5f,"locked key");
    }
    std::cout<<"PASS signed MOD3 rest, cache, mirror, auto composition, follow and custom bounds\n";
    auto model=std::make_shared<Model>();
    for(int i=0;i<3;i++){
        auto& m=model->meshes.emplace_back(decodeModel(triangle(true,"shape")).meshes.front());
        m.ordinal=i;m.materialName="part"+std::to_string(i);m.keys[1].mute=0;
        if(i==2)m.keys[1].high=.4f;
    }
    std::array<SlotView,modelSlots> slots{};slots[0]={"pl/demo",model,true};
    Outfit outfit(slots);Profile saved;
    saved.masters[linked::id("pl/demo","shape")]=1.5f;
    saved.rows[{"pl/demo",1}].manual["shape"]=-.5f;
    auto file=out/L"extended-profile.txt";saveProfile(saved,file);
    auto profile=outfitDefaults(readProfile(file),outfit,{});
    auto sample=[&](int i){
        auto& m=model->meshes[i];auto& row=profile.rows[{"pl/demo",unsigned(i)}];
        return resolvePose(input,&row,{},0,&m).weight(m.keys[1]);
    };
    check(sample(0)==1.5f&&sample(1)==-.5f&&sample(2)==.4f,"linked, pinned and custom profile");
    profile=outfitDefaults(profile,outfit,{},false);
    check(sample(0)==0&&sample(1)==0,"extended value leaked to remote");
    auto& mesh=model->meshes[0];auto& key=mesh.keys[1];
    for(float v:{-.5f,0.f,1.f,1.5f}){
        auto live=input;live.mode="auto";live.base["shape"]=v;
        Control control;control.extended=true;
        RowSettings manual;manual.manual["shape"]=v;
        check(resolvePose(live,&manual,control,0,&mesh).weight(key)==v,"manual override in auto mode");
        auto released=resolvePose(live,nullptr,control,0,&mesh);
        check(!released.extended&&released.weight(key)==std::clamp(v,0.f,1.f),"automatic signal inherited manual range");
        auto authored=key;authored.low=-1;authored.high=2;authored.value=v;
        check(expression::compose(authored,0,0,1)==v,"authored rest lost");
    }
    for(int extended:{0,1}){
        std::istringstream text("extended_range "+std::to_string(extended)+"\nweight -0.5 shape\n");
        auto config=parseControl(text);auto ctl=input;ctl.base=config.manual;
        auto pose=resolvePose(ctl,nullptr,config,0,&mesh);
        check(pose.weight(key)==(extended?-.5f:0.f),"control range opt-in");
    }
    auto make=[&]{
        combo::Snapshot a;a.actor.kind=WSK_LOCAL;a.actor.status=WSK_OK;
        a.add(mesh,0,"pl/demo",1,2);a.initialize({});return a;
    };
    for(auto [rule,expected]:std::initializer_list<std::pair<std::string,float>>{
        {"key -1 * * shape 1.5",1.f},{"key+ -1 * * shape 1.5",1.5f},
        {"key+ -1 pl/demo @set shape -0.5",-.5f},{"key+ -1 * * shape -200",-10.f},
        {"track -1 * * shape 0 0 0 0 100 2",1.f},{"track+ -1 * * shape 0 0 0 0 100 2",2.f},
        {"map -1 * * shape base 1 -1 0",0.f},{"map+ -1 * * shape base 1 -1 0",-1.f}}){
        auto a=make();
        a.audition=std::make_shared<combo::Preset>(combo::parse("WSK1 tmp local * 0\ngroup g a 1 0 0 0\noption a\n"+rule+"\n"));
        for(auto t:{1,101}){
            a.begin(t);a.planFrame(input,t,-1);RowPose pose;a.mix(0,0,pose,nullptr,t);
            if(t==101)check(pose.weight(key)==expected&&a.keys[0].current==expected,"preset range");
        }
    }
    {
        for(auto [strength,expected]:std::initializer_list<std::pair<float,float>>{
                {-.5f,-.125f},{0.f,.25f},{1.f,1.f},{1.5f,1.375f}}){
            auto a=make();
            a.audition=std::make_shared<combo::Preset>(combo::parse("WSK1 tmp local * 0\ngroup+ g - "+
                std::to_string(strength)+" 0 0 0\noption a\nwhen preview 0 0\nkey -1 * * shape 1\n"));
            a.begin(1);a.planFrame(input,1,-1);RowPose pose;pose.setManual("shape",.25f);
            a.mix(0,0,pose,nullptr,1);
            check(pose.weight(key)==expected&&a.keys[0].current==expected,"signed conditional group from nonzero base");
            WSK_Edit e{};e.op=WSK_GROUP;e.value=strength;combo::put(e.name,"g");combo::put(e.option,"a");
            WSK_Result result{};
            int rc=combo::applyEdit(a,"test",e,result,2);
            check(rc==(WeightRange::beyondUnit(strength)?WSK_INVALID:WSK_PENDING),"public group contract");
            check(combo::applyEdit(a,"test",e,result,2,true)==WSK_PENDING&&result.value==strength,"panel group contract");
            e.value=11;
            check(combo::applyEdit(a,"test",e,result,2,true)==WSK_INVALID,"out-of-bounds group accepted");
        }
        auto a=make();
        a.audition=std::make_shared<combo::Preset>(combo::parse(
            "WSK1 tmp local * 0\ngroup+ g - 2 0 0 0\noption a\nwhen preview 0 0\ntrack+ -1 * * shape 0 0 0 -0.5 100 1.5 200 8\n"));
        for(auto [t,expected]:std::initializer_list<std::pair<unsigned,float>>{{1u,-1.f},{51u,1.f},{101u,3.f},{201u,10.f}}){
            a.begin(t);a.planFrame(input,t,-1);RowPose pose;a.mix(0,0,pose,nullptr,t);
            check(pose.weight(key)==expected,"conditional track interpolation or strength cap");
        }
        std::cout<<"PASS automatic limits, authored rest, conditional groups, signed track interpolation, UI and SDK limits\n";
    }
    {
        auto a=make();auto& published=a.keys[0];
        combo::Channel legacy;
        combo::Target target{"legacy",&legacy,0,0,{},1};
        a.blends[0].apply(published,1.5f,&target,1);
        check(published.current==1.5f,"zero group strength clipped manual base");
        target.scale=.5f;a.blends[0].apply(published,1.5f,&target,2);
        check(published.current==.75f,"partial group strength");
    }
    for(bool extended:{false,true}){
        auto a=make();WSK_Edit e{};e.op=WSK_VALUE;e.key=1;e.value=2;e.exitMs=100;e.ttlMs=500;
        WSK_Result r{};
        check(combo::applyEdit(a,"editor",e,r,1,extended)>=0&&r.value==(extended?2.f:1.f),"lease admission");
        for(auto t:{1,501,526,601}){
            RowPose pose;pose.setManual("shape",-.5f);
            a.begin(t);a.planFrame(input,t,-1);a.mix(0,0,pose,nullptr,t);
            float expected=std::lerp(r.value,-.5f,t<501?0.f:float(t-501)/100);
            check(a.keys[0].current==expected&&pose.weight(key)==expected,"fade back to signed base");
        }
    }
    std::cout<<"PASS relative extension, v1/v2, cached vertices, mirror, linked profile, control, presets and leases\n";
}
