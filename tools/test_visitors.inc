// Exercise actual template matching, binding, evaluation, per-actor snapshot
// mixing and fitting. Geometry is synthetic, not character-specific.
void visitorFitTest(){
    auto makeEyes=[](){
        Mesh m{};m.count=64;m.relative=true;m.stride=12;m.neutral.resize(m.count*m.stride);
        for(uint32_t i=0;i<m.count;i++)
            put(m.neutral,i*m.stride,Vec3{float(i%16)*.2f+5*(i/32),i%32<16?1.f:0.f,0});
        return m;
    };
    auto key=[](Mesh& m,std::string name,int side,float up,float down){
        auto& k=m.keys.emplace_back();k.name=name;k.mask=-1;k.high=1;
        for(uint32_t i=0;i<m.count;i++){
            if(side>=0&&i/32!=unsigned(side))continue;
            float y=i%32<16?up:down;
            if(y)k.rows.push_back({i,{0,y,0}});
        }
    };
    auto approx=[](float a,float b){return std::abs(a-b)<.0001f;};
    InputPose input;input.face=true;input.mode="auto";input.available.set();
    input.signals[BlinkL]=input.signals[BlinkR]=input.signals[ShutL]=input.signals[ShutR]=1;
    auto freeKey=[](uint32_t){return false;};
    for(const auto& t:catalog::templates){
        Mesh m=makeEyes();key(m,"Basis",-1,0,0);
        for(int i=t.first;i<t.first+t.count;i++){
            int ch=catalog::source(i);
            auto reacts=[&](int side){
                if(ch<catalog::ruleBase)return ch==BlinkL+side||ch==ShutL+side;
                FaceValues probe{};probe[BlinkL+side]=1;
                return catalog::formulaValue(catalog::rules[i].formula,probe)>0;
            };
            bool l=reacts(0),r=reacts(1);
            key(m,catalog::rules[i].name,l==r?-1:r?1:0,l||r?-.8f:0,l||r?.2f:0);
        }
        key(m,"fixed",-1,-.2f,0);m.keys.back().value=1;
        RowSettings row;auto matches=catalog::matchMesh(m);
        applyCharacter(row,matches,catalog::templateIndex(t.id),{});
        auto first=std::make_shared<Mesh>(m),second=std::make_shared<Mesh>(m);
        second->keys.back().value=.25f;
        fit::PlanCache pool;
        fit::State a,b;
        a.prepare(*first,&row,{},1,&pool,first);
        b.prepare(*second,&row,{},1,&pool,second);
        check(a.geometry&&a.geometry==b.geometry,"cross-outfit template plan");
        auto solve=[&](const Mesh& face,fit::State& state){
            auto pose=resolvePose(input,&row,{},0,&face);
            state.adjust(face,pose,row,{},1,freeKey);
            auto vb=evaluate(face,pose.weights,0,&pose.enabled);
            for(unsigned side:{0u,32u})
                check(approx(at<float>(vb,side*12+4),at<float>(vb,(side+16)*12+4)),"template final eyelids");
            return pose.weights;
        };
        auto w1=solve(*first,a),w2=solve(*second,b);
        fit::State independent;independent.prepare(*second,&row,{},1);
        check(w1!=w2&&w2==solve(*second,independent)&&w1==solve(*first,a),
              "shared plan, independent authored strokes");
    }
    Mesh m=makeEyes();
    key(m,"Basis",-1,0,0);key(m,"a",0,-.8f,.2f);key(m,"b",1,-.8f,.2f);
    key(m,"both",-1,0,.2f);key(m,"sculpt",0,-.2f,0);key(m,"cheek",0,0,.2f);
    key(m,"empty",-1,0,0);key(m,"open",0,.2f,0);key(m,"corner",0,0,0);
    m.keys.back().rows.push_back({19,{0,.6f,0}});
    RowSettings row;row.bindings={{"a",BlinkL},{"b",BlinkR},{"empty",BlinkL},
        {"both",catalog::ruleBase+catalog::lookup("nitco","eye_zitome")},
        {"cheek",CheekLiftL},{"open",CheekLiftL},{"corner",LidLiftL}};
    input.signals[SquintL]=input.signals[SquintR]=1;
    fit::State state;
    auto fitPose=[&](unsigned rev){
        auto p=resolvePose(input,&row,{},0,&m);
        state.prepare(m,&row,{},rev);state.adjust(m,p,row,{},1,freeKey);
        return p.weights;
    };
    auto w=fitPose(1);
    check(approx(w.at("a"),1.01f/1.2f)&&approx(w.at("b"),w.at("a"))&&approx(w.at("both"),w.at("a")),
          "bilateral detail with separate blink keys");
    input.signals[BlinkR]=0;
    w=fitPose(1);
    check(approx(w.at("a"),.81f)&&w.at("b")==0&&w.at("both")==1,"wink preserves the other eye's share");
    input.signals[BlinkR]=1;
    row.manual["sculpt"]=1;
    w=fitPose(2);
    check(approx(w.at("a")+.2f*w.at("both"),.8f)&&approx(w.at("b")+.2f*w.at("both"),1.01f),
          "shared lid has a single weight, separate left and right limits");
    row.manual.clear();
    // A shared formula moving just one side is unsafe. A missing opposite
    // side must not be interpreted as a second successful measurement.
    row.bindings.erase("b");
    w=fitPose(3);
    check(w.at("both")==1&&w.at("a")==1,"missing right eyelid reference");
    row.bindings["b"]=BlinkR;
    input.signals[SquintL]=input.signals[SquintR]=0;input.signals[CheekLiftL]=1;
    row.bindings.erase("open");
    w=fitPose(4);
    check(w.at("cheek")<1&&approx(w.at("a"),w.at("cheek")),"cheek raises lower lid");
    row.bindings["cheek"]=catalog::ruleBase+catalog::lookup("maya","ウィンク");
    row.bindings["open"]=CheekLiftL;
    fitPose(5);
    auto layer=[&](uint32_t i){
        return std::any_of(state.plan().terms.begin(),state.plan().terms.end(),[&](auto& t){return t.key==i&&t.layerStroke>0;});
    };
    check(layer(5)&&!layer(7)&&!layer(8),"gated lower lid, opening and isolated corner");
    // A local edit on the same outfit must never change remote geometry.
    const std::string path="pl/f_equip/pl106_0000/arm/mod/f_arm106_0000";
    auto model=std::make_shared<Model>();model->meshes.push_back(m);
    std::array<SlotView,modelSlots> slots{};slots[2]={path,model,true,1,true};
    Outfit outfit(slots);RowId id{path,0};Profile saved;
    auto& entry=saved.rows[id];entry.bindings={{"a",BlinkL},{"b",BlinkR}};entry.tongueCue=MotionCue{1,0};
    entry.manual["a"]=.17f;entry.following["b"]=.23f;saved.masters[linked::id(path,"sculpt")]=.8f;
    saved.rows[{"stale",0}].manual["a"]=1;
    Control local;local.manual["a"]=.5f;local.fitContact=false;
    auto control=visitorControl(local);
    check(control.manual.empty()&&control.fitBlink&&!control.fitContact,"visitor switches");
    combo::Library lib;
    lib.add("WSK1 Guest npc708 * 1\ngroup Fit On 1 0 0 0\noption On\nkey 2 * * sculpt 1\n");
    lib.add("WSK1 Friend peer * 1\ngroup Fit On 1 0 0 0\noption On\nkey 2 * * sculpt 0.5\n");
    for(auto kind:{WSK_PEER,WSK_NPC,WSK_CINEMATIC}){
        bool npc=kind!=WSK_PEER;
        auto profile=visitorProfile(saved,outfit,control,npc,false);
        auto& r=profile.rows.at(id);
        check(profile.mode=="auto"&&profile.rows.size()==1&&profile.masters.empty()&&r.manual.empty()&&
              r.following.empty()&&r.tongueCue.has_value()==!npc,"visitor profile ownership");
        combo::Snapshot snap;snap.actor.kind=kind;snap.actor.npc=npc?708:0;
        snap.add(m,2,path,1,2);snap.initialize(lib);
        fit::State owned;owned.prepare(m,&r,control,1);
        input.signals[BlinkR]=1;
        for(unsigned tick:{100u,110u}){
            snap.begin(tick);snap.planFrame(input,tick,-1);
            auto p=resolvePose(input,&r,control,0,&m);
            check(mixAndFit(&snap,2,tick,m,p,&r,control,1,&owned),"per-person automatic correction");
            check(approx(p.weights.at("a"),npc?.8f:.9f)&&p.weights.at("b")==1&&
                  approx(snap.keys[0].current,p.weights.at("a"))&&snap.keys[3].owner[0],"fitted actor feedback");
        }
        auto raw=resolvePose(input,&r,control,0,&m);
        check(!mixAndFit(nullptr,2,120,m,raw,&r,control,1,&owned)&&raw.weights.at("a")==1,
              "released actor preset restores full closure");
        if(npc){
            snap.noFaceInput=true;
            check(!mixAndFit(&snap,2,130,m,raw,&r,control,1,&owned),"no fabricated NPC face");
        }
    }
    check(visitorProfile(saved,outfit,control,true,true).mode=="off"&&entry.manual.at("a")==.17f,
          "global off, untouched saved settings");
    std::cout<<"PASS "<<std::size(catalog::templates)<<" cross-outfit template vertex fits, bilateral layers, peer, NPC, cinematic presets\n";
}
