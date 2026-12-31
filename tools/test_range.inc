// A unit relative key may extrapolate on explicit edits. Neither an exported
// rest, a legacy preset, nor an automatic signal is such an edit.
void rangeTest(const fs::path& out){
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
        k.high=.5f;
        RowPose custom;custom.setManual("shape",-2);check(custom.weight(k)==0,"custom lower limit");
        custom.setManual("shape",3);check(custom.weight(k)==.5f,"custom upper limit");
        k.low=k.high;check(custom.weight(k)==.5f,"locked key");
    }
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
