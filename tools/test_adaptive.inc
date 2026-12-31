// A small calibration mesh with no character, material or catalogue names.
void adaptiveTest(){
    Mesh m{};m.count=32;m.stride=12;m.relative=true;m.neutral.resize(m.count*m.stride);
    m.keys.resize(5);
    for(auto& key:m.keys){key.high=1;key.mask=-1;}
    m.keys[1].name="closure";m.keys[2].name="sculpt";m.keys[3].name="parent";m.keys[4].name="other";
    m.keys[2].parent=3;m.keys[2].mask=0;
    m.masks.emplace_back(m.count,.5f);
    for(uint32_t i=0;i<16;i++){
        const float x=float(i)*.2f;
        put(m.neutral,12*i,Vec3{x,1,0});put(m.neutral,12*(16+i),Vec3{x,0,0});
        m.keys[1].rows.push_back({i,{0,-.8f,0}});
        m.keys[2].rows.push_back({i,{0,-1,0}});
        m.keys[3].rows.push_back({i,{0,-.2f,0}});
        m.keys[4].rows.push_back({i,{0,-.1f,0}});
    }
    for(uint32_t i=16;i<32;i++)m.keys[1].rows.push_back({i,{0,.2f,0}});
    m.keys[2].value=.75f;
    RowSettings row;row.bindings["closure"]=BlinkL;
    Control cfg;fit::State local,peer;InputPose in;
    in.mode="auto";in.face=true;in.available.set();
    auto run=[&](fit::State& state,float input,uint64_t rev,bool owned=false,float gain=1.f){
        in.signals[BlinkL]=input;
        RowPose result=resolvePose(in,&row,cfg,0,&m);
        state.prepare(m,&row,cfg,rev);
        state.adjust(m,result,row,cfg,gain,[&](uint32_t k){return owned&&k==1;});
        return result;
    };
    auto value=[](const RowPose& p){return p.weights.at("closure");};
    auto close=[](float a,float b){return std::abs(a-b)<.0001f;};
    auto full=run(local,1,1);
    check(close(value(full),.7f)&&local.plan().lids[0].size()>=5,"sculpted blink, parent and mask");
    {
        fit::State extended;
        row.manual["sculpt"]=1.5f;
        check(close(value(run(extended,1,1)),.4f),"extended sculpt did not shorten blink");
        row.manual["sculpt"]=-.5f;
        check(close(value(run(extended,1,2)),1.2f),"negative sculpt retained stale blink limit");
        row.manual["closure"]=1.5f;
        check(close(value(run(extended,1,3)),1.5f),"manual closure was auto-corrected");
        row.manual.clear();
    }
    auto v=evaluate(m,full.weights,0,&full.enabled);
    check(close(at<float>(v,4),at<float>(v,16*12+4)),"actual closed seam");
    {
        fit::State wide;
        row.manual["sculpt"]=-.75f;
        float last=0;
        for(int i=0;i<=100;i++){
            float w=i*.01f;auto p=run(wide,w,1);float actual=p.weight(m.keys[1]);
            check(actual>=last&&actual<=1.3001f&&(i>70||close(w,actual)),"late smooth blink");
            last=actual;
        }
        auto peak=run(wide,1,1);
        auto hud=mirrorMeters(m,&row,cfg);hud[0].add(1,m.keys[4],.2f);
        check(close(last,1.3f)&&close(hud[0].read(peak.weights,peak.enabled,peak.extended),1.3f),"extended mirror blink");
        VertexKeys cache;Bytes vertices;
        evaluateInto(vertices,m,peak.weights,0,&peak.enabled,&cache,peak.extended);
        check(close(at<float>(vertices,4),at<float>(vertices,16*12+4)),"cached rendered seam");
        check(close(value(run(wide,.9f,1,false,.9f)),.9f)&&close(value(run(wide,1,1,true)),1.f)&&
              close(value(run(wide,1,1)),1.3f),"reduced gain, lease and follow");
        row.manual["sculpt"]=-2;
        check(close(value(run(wide,1,2)),1.5f),"automatic hard ceiling");
        row.manual["closure"]=1.8f;check(close(value(run(wide,1,3)),1.8f),"manual above automatic ceiling");
        row.manual.erase("closure");
        m.keys[1].high=1.12f;check(close(value(run(wide,1,4)),1.12f),"custom maximum");
        m.keys[1].high=1;
        cfg.fitBlink=false;check(close(value(run(wide,1,5)),1),"disabled upward correction");
        cfg.fitBlink=true;
        row.manual["sculpt"]=0;check(close(value(run(wide,1,6)),1),"normal after widening");
        row.manual.clear();
        auto authored=m;authored.keys[2].low=-1;authored.keys[2].value=-.5f;
        auto sample=[&](Mesh& mesh){
            fit::State local;local.prepare(mesh,&row,cfg,1);
            auto p=resolvePose(in,&row,cfg,0,&mesh);
            local.adjust(mesh,p,row,cfg,1,[](uint32_t){return false;});
            return p.weight(mesh.keys[1]);
        };
        check(close(sample(authored),1.2f),"exported widened eye");
        for(auto& d:authored.keys[2].rows)d.v[2]=3;
        check(close(sample(authored),1),"unreliable depth match");
        std::cout<<"PASS bidirectional blink, initial sculpt, gain, cap, follow, render seam and mirror peak\n";
    }
    {
        fit::PlanCache pool;
        auto source=std::make_shared<Mesh>(m);
        source->keys[2].mute=true;
        auto original=row,pinned=row;
        pinned.manual["sculpt"]=1;
        fit::State a,b,c;
        a.prepare(*source,&original,cfg,1,&pool,source);
        b.prepare(*source,&pinned,cfg,1,&pool,source);
        check(a.geometry&&a.geometry==b.geometry&&!a.shortened[0]&&b.shortened[0],
              "share geometry but measure sculpt for each owner");
        auto sample=[&](fit::State& st,const RowSettings& settings,const char* extra,bool enabled){
            auto p=resolvePose(in,&settings,cfg,0,source.get());
            if(extra)p.weights[extra]=1;
            if(enabled)p.enabled.insert("sculpt");
            st.adjust(*source,p,settings,cfg,1,[](uint32_t){return false;});
            return value(p);
        };
        check(close(sample(b,pinned,nullptr,false),.6f)&&sample(a,original,nullptr,false)==1,
              "separate sculpt and output");
        check(close(sample(b,pinned,"other",false),.5f)&&close(sample(b,pinned,"unknown",false),.6f)&&
              close(sample(b,pinned,nullptr,false),.6f),"same-size substitution and key removal");
        auto different=std::make_shared<Mesh>(*source);
        different->keys[4].mute=true;
        different->keys[2].value=.1f;
        different->materialName="another outfit";
        different->ordinal=17;
        c.prepare(*different,&pinned,cfg,1,&pool,different);
        check(c.geometry==a.geometry,"distinct meshes with identical builder inputs");
        RowPose q;q.weights={{"closure",1.f},{"sculpt",1.f},{"other",1.f}};q.enabled.insert("sculpt");
        for(bool enabled:{false,true,false}){
            auto p=q;if(enabled)p.enabled.insert("other");
            c.adjust(*different,p,pinned,cfg,1,[](uint32_t){return false;});
            check(close(value(p),enabled?.5f:.6f),"enabled changes independently of weights");
        }
        original.bindings["closure"]=BlinkR;
        a.prepare(*source,&original,cfg,2,&pool,source);
        check(a.geometry&&a.geometry!=b.geometry,"same mesh different layout");
        original.bindings["closure"]=BlinkL;
        a.prepare(*source,&original,cfg,3,&pool,source);
        check(a.geometry==b.geometry,"return to shared layout");
        // Matching names, counts and bindings alone must never be sufficient.
        auto reject=[&](auto change){
            auto other=std::make_shared<Mesh>(*source);
            change(*other);
            check(pool.get(other,a.layout)!=a.geometry,"different geometry must remain independent");
        };
        reject([](Mesh& x){put(x.neutral,4,std::nextafter(1.f,2.f));});
        reject([](Mesh& x){x.triangles={0,1,2};});
        reject([](Mesh& x){x.keys.back().name+="X";});
        reject([](Mesh& x){x.keys[2].parent=0;});
        reject([](Mesh& x){x.keys[2].mask=-1;});
        reject([](Mesh& x){x.masks[0].back()=.4f;});
        reject([](Mesh& x){x.keys[4].rows.back().index=16;});
        reject([](Mesh& x){x.keys[4].rows.back().v[1]=std::nextafter(-.1f,0.f);});
        auto padded=std::make_shared<Mesh>(*source);
        padded->stride=16;padded->neutral.assign(padded->count*16,0x66);
        for(size_t j=0;j<padded->count;j++)
            memcpy(padded->neutral.data()+j*16,source->neutral.data()+j*12,12);
        check(pool.get(padded,a.layout)==a.geometry,"attributes outside XYZ are not fitting inputs");
        padded.reset();
        std::weak_ptr<const fit::Plan> weak=a.geometry;
        std::weak_ptr<const Mesh> first=source;
        a={};b={};source.reset();
        check(first.expired()&&!weak.expired(),"aliases must not pin the original mesh");
        auto copy=std::make_shared<Mesh>(*different);
        a.prepare(*copy,&pinned,cfg,1,&pool,copy);
        check(a.geometry==c.geometry&&pool.entries.size()==1,"reuse through surviving source");
        a={};c={};check(weak.expired(),"pool must not retain unused geometry");
        different.reset();
        a.prepare(*copy,&pinned,cfg,2,&pool,copy);
        check(a.geometry&&pool.entries.size()==1,"expired source and plan eviction");
    }
    check(value(run(local,.1f,1))==.1f&&value(run(local,.55f,1,false,.55f))==.55f,"weak gain");
    float last=0;
    for(int i=0;i<=100;i++){
        float a=i/100.f,b=value(run(local,a,1));
        check(b>=last&&b<=a+.00001f&&b<=.70001f,"blink monotonicity");last=b;
    }
    check(value(run(local,1,1,true))==1&&close(value(run(local,1,1)),.7f),"lease and release");
    row.manual["sculpt"]=0;check(value(run(peer,1,2))==1,"independent actor");
    row.manual.clear();row.following["other"]=1;
    check(close(value(run(local,1,2)),.6f),"manual geometry");
    row.following["closure"]=1;check(value(run(local,1,3))==1,"master");
    row.following.clear();row.manual["closure"]=0;check(value(run(local,1,4))==0,"manual zero");
    row.manual.clear();m.keys[1].value=.25f;
    check(close(value(run(local,0,5)),.25f)&&close(value(run(local,1,5)),.7f),"blink rest");
    cfg.manual["closure"]=1;check(value(run(local,1,6))==1,"control override");
    cfg.manual.clear();cfg.signals.push_back({BlinkL,0,1,"closure"});check(value(run(local,1,7))==1,"explicit range");
    cfg.signals.clear();row.bindings["closure"]=catalog::ruleBase+catalog::lookup("arkit","eyeBlinkLeft");
    check(close(value(run(local,1,8)),.7f),"formula");
    std::istringstream flags("blink_correction 0\ncontact_correction 1\n");
    cfg=parseControl(flags);check(cfg.fitContact&&value(run(local,1,9))==1,"independent switches");
    row.suppressed.insert("closure");cfg={};check(run(local,1,10).weights.empty(),"suppressed");
    row.suppressed.clear();row.bindings["closure"]=-1;check(run(local,1,11).weights.empty(),"unbound");
    // The separator can follow the driven keys and is not itself bound.
    {
        row.bindings["closure"]=BlinkL;
        row.bindings["other"]=BrowDownL;
        auto& marker=m.keys.emplace_back();
        marker.name="---Avatar Blink Fix---";
        check(value(run(local,1,12))==1&&local.layout.driven==std::vector<fit::Binding>{{4,fit::BrowL}},
              "authored blink preserves formula and brow fitting");
        row.bindings["closure"]=BlinkR;
        row.bindings["sculpt"]=catalog::ruleBase+catalog::lookup("arkit","eyeBlinkLeft");
        check(fit::identify(m,row,cfg).driven==local.layout.driven,"both authored lids");
        row.bindings.erase("sculpt");row.bindings.erase("other");row.bindings["closure"]=BlinkL;
        marker.name+=" copy";
        check(close(value(run(local,1,13)),.7f),"similar key is not an export marker");
        marker.name="---Avatar Blink Fix---";marker.rows.push_back({0,{0,.1f,0}});
        check(close(value(run(local,1,14)),.7f),"active morph is not a separator");
        m.keys.pop_back();
        check(close(value(run(peer,1,15)),.7f),"unmarked mesh keeps correction");
    }
    // A unilateral binding moving both eyes cannot be scaled independently.
    // Keep that detail intact and still fit the primary to a manual sculpt.
    {
        Mesh eyes{};eyes.relative=true;eyes.count=64;eyes.stride=12;
        eyes.neutral.resize(eyes.count*eyes.stride);
        for(auto name:{"basis","left","right","detail","pinL","pinR","trim","translate"}){
            auto& k=eyes.keys.emplace_back();k.name=name;k.mask=-1;k.high=1;
        }
        eyes.keys[4].low=-1;
        for(uint32_t i=0;i<64;i++){
            auto s=i/32;auto upper=i%32<16;
            put(eyes.neutral,12*i,Vec3{float(i%16)*.2f+5*s,upper?1.f:0.f,0});
            eyes.keys[1+s].rows.push_back({i,{0,upper?-.8f:.2f,0}});
            if(upper){
                eyes.keys[3].rows.push_back({i,{0,-.25f,0}});
                eyes.keys[4+s].rows.push_back({i,{0,-.2f,0}});
            }
            eyes.keys[6].rows.push_back({i,{.5f,0,-.1f}});
            eyes.keys[7].rows.push_back({i,{0,.1f,0}});
        }
        RowSettings settings;settings.bindings={{"left",BlinkL},{"right",BlinkR},{"detail",HalfL}};
        Control control;InputPose live;live.face=true;live.available.set();live.mode="auto";
        live.signals[BlinkL]=live.signals[BlinkR]=.75f;live.signals[HalfL]=1;
        fit::State actor,otherActor;
        auto verify=[&](fit::State& state,uint64_t rev,bool l,bool r){
            live.base=control.manual;
            auto p=resolvePose(live,&settings,control,0,&eyes);
            state.prepare(eyes,&settings,control,rev);
            state.adjust(eyes,p,settings,control,1,[](uint32_t){return false;});
            auto expected=[](float x,bool shortened){return shortened?x>0&&x<=.5501f:x==.75f;};
            check(expected(p.weights.at("left"),l)&&expected(p.weights.at("right"),r)
                  &&p.weights.at("detail")==1,"independent sculpted lid strokes");
        };
        verify(actor,1,false,false);
        {
            fit::State wider;
            live.signals[BlinkL]=live.signals[BlinkR]=1;live.signals[HalfL]=0;
            settings.manual["pinL"]=-1;
            auto p=resolvePose(live,&settings,control,0,&eyes);
            wider.prepare(eyes,&settings,control,10);wider.adjust(eyes,p,settings,control,1,[](uint32_t){return false;});
            check(close(p.weight(eyes.keys[1]),1.2f)&&close(p.weight(eyes.keys[2]),1),"independent wider left lid");
            live.signals[HalfL]=1;
            p=resolvePose(live,&settings,control,0,&eyes);
            wider.adjust(eyes,p,settings,control,1,[](uint32_t){return false;});
            check(p.weight(eyes.keys[1])<=1&&p.weight(eyes.keys[3])<=1,"no stacked overshoot");
            settings.manual.clear();live.signals[BlinkL]=live.signals[BlinkR]=.75f;
        }
        settings.manual={{"trim",1.f},{"translate",1.f},{"pinL",-1.f},{"pinR",.001f}};
        verify(actor,2,false,false);
        settings.manual={{"pinL",1.f}};
        verify(actor,3,true,false);
        settings.manual.clear();settings.following["pinR"]=1;
        verify(otherActor,3,false,true);
        verify(actor,4,false,true);
        settings.following.clear();verify(actor,5,false,false);
        control.manual["pinL"]=1;verify(actor,6,true,false);
        settings.manual["pinL"]=0;verify(actor,7,false,false);
        // Same rendered weights, different provenance. Pinning the detail
        // counts as a sculpt, releasing it restores the automatic expression.
        control.manual.clear();settings.manual={{"detail",1.f}};
        auto detail=[&](uint64_t rev){
            live.base.clear();actor.prepare(eyes,&settings,control,rev);
            auto p=resolvePose(live,&settings,control,0,&eyes);
            actor.adjust(eyes,p,settings,control,1,[](uint32_t){return false;});
            return p.weights.at("left");
        };
        check(detail(8)<.75f,"pinned detail");
        settings.manual.clear();check(detail(9)==.75f,"released detail cache");
        // Change the source while keeping exactly the same final weights.
        combo::Blend blend;
        WSK_Key key{};key.high=1;
        auto preview=[&](const combo::Target* aim,uint64_t tick){
            blend.apply(key,1,aim,tick);
            auto p=resolvePose(live,&settings,control,0,&eyes);
            p.weights["detail"]=key.current;
            actor.adjust(eyes,p,settings,control,1,
                [&](uint32_t k){return k==3&&!blend.owner.empty();},
                [&](uint32_t k){return k==3&&blend.sculpt;});
            return p.weights.at("left");
        };
        combo::Target slider{combo::studio::player,nullptr,1,1,{0,100,0},1};
        check(preview(&slider,10)<.75f&&preview(nullptr,20)<.75f&&preview(nullptr,120)==.75f,"editor fade and release");
        combo::Channel fixed,track,signal;
        track.frames={{0u,1.f},{10u,0.f}};signal.signal="blink";
        combo::Target preset{"preset",&fixed,1};
        check(preview(&preset,130)<.75f,"fixed preset sculpt");
        preset.channel=&track;
        check(preview(&preset,140)==.75f,"animation is not a sculpt");
        preset.channel=&signal;
        check(preview(&preset,150)==.75f,"driver is not a sculpt");
        preset.channel=nullptr;
        check(preview(&preset,160)==.75f,"external value is not an editor slider");
        // A single key for both eyes has just one available stroke.
        auto& both=eyes.keys[1].rows;
        both.insert(both.end(),eyes.keys[2].rows.begin(),eyes.keys[2].rows.end());
        settings.bindings.erase("right");
        settings.bindings["left"]=catalog::ruleBase+catalog::lookup("mmd","まばたき");
        check(detail(10)==.75f&&!actor.plan().lids[2].empty(),"shared blink on original face");
        settings.manual={{"pinL",1.f},{"pinR",1.f}};
        check(detail(11)<.75f,"shared blink on sculpted face");
        live.signals[BlinkL]=live.signals[BlinkR]=1;live.signals[HalfL]=0;
        settings.manual={{"pinL",-1.f},{"pinR",0.f}};
        check(close(detail(12),1),"shared blink protects normal side");
        settings.manual["pinR"]=-.5f;
        check(close(detail(13),1.1f),"shared blink stops at earlier contact");
    }
    // Shape names are arbitrary. The smile can close the eye by itself,
    // the half layer contributes a quarter stroke and the fourth key opens it.
    {
        Mesh eye=m;eye.keys[1].value=eye.keys[2].value=0;
        eye.keys[4].rows=eye.keys[1].rows;
        eye.keys[3].rows.clear();
        for(uint32_t i=0;i<16;i++)eye.keys[3].rows.push_back({i,{0,.2f,0}});
        eye.keys[2].parent=0;eye.keys[2].mask=-1;
        for(auto& d:eye.keys[2].rows)d.v[1]=-.25f;
        auto& pin=eye.keys.emplace_back();pin.name="pin";pin.mask=-1;pin.high=1;
        for(uint32_t i=0;i<16;i++)pin.rows.push_back({i,{0,-.2f,0}});
        RowSettings settings;
        settings.bindings={{"closure",BlinkL},{"other",JoyL},{"sculpt",HalfL},{"parent",SquintL}};
        fit::State state;Control control;uint64_t rev=1;
        auto mix=[&](float blink,float joy,float half=0,bool held=false){
            InputPose src;src.face=true;src.mode="auto";src.available.set();
            src.signals[BlinkL]=blink;src.signals[JoyL]=joy;src.signals[HalfL]=half;
            auto p=resolvePose(src,&settings,control,0,&eye);
            state.prepare(eye,&settings,control,rev);
            state.adjust(eye,p,settings,control,1,[&](uint32_t id){return held&&id==4;});
            return p.weights;
        };
        auto safe=mix(.45f,.3f,1);
        check(safe.at("closure")==.45f&&safe.at("other")==.3f&&safe.at("sculpt")==1,"compensated stack");
        auto excess=mix(.6f,.4f,1);
        float scale=excess.at("sculpt");
        check(scale<1&&close(scale*1.25f,1.01f)&&close(excess.at("closure"),.6f*scale)&&
              close(excess.at("other"),.4f*scale),"original stack limits only excess");
        check(mix(0,1).at("other")==1&&mix(1,0).at("closure")==1,"original solo strokes");
        settings.manual["pin"]=1;++rev;
        for(int j=0;j<=100;j++){
            float smile=j*.01f;
            auto w=mix(1-smile,smile);
            check(close(w.at("closure"),.8f*(1-smile))&&close(w.at("other"),.8f*smile)&&w.at("pin")==1,
                  "joint closure across smile transition");
        }
        auto held=mix(.7f,.3f,0,true);
        check(held.at("other")==.3f&&held.at("closure")<=.5f&&mix(.7f,.3f).at("other")<.3f,"joint lease cache");
        settings.manual["other"]=.3f;++rev;
        check(mix(.7f,.3f).at("other")==.3f,"pinned smile");
        settings.manual.erase("other");control.signals.push_back({JoyL,0,1,"other"});++rev;
        check(mix(.7f,.3f).at("other")==.3f,"calibrated smile");
        control.signals.clear();control.fitBlink=false;++rev;
        check(mix(.7f,.3f).at("closure")==.7f,"joint disabled");
        control.fitBlink=true;++rev;
        auto& marker=eye.keys.emplace_back();marker.name="---Avatar Blink Fix---";
        check(mix(.7f,.3f).at("closure")==.7f&&state.layout.driven.empty(),"authored smile");
    }
    // Direct depth fixture. Face at z=0, a tooth behind it and an eyebrow in front.
    auto fixture=std::make_shared<fit::Plan>();fixture->unit=1;
    fit::State s;s.geometry=fixture;
    s.pose={{0,-.1f,0},{0,.1f,0},{-1,-1,0},{1,-1,0},{0,1,0},{0,0,.1f},{0,0,-.1f}};
    s.delta.resize(s.pose.size());s.trial.resize(s.pose.size());
    fixture->seam.push_back({0,1,1});
    s.delta[0][1]=-.3f;s.delta[1][1]=.1f;
    check(close(s.contact(fit::Seal),.5f),"lip crossing");
    s.pose[0][0]=1;check(s.contact(fit::Seal)==1,"separate lips");
    auto& teeth=fixture->surface[0];teeth.samples={5};teeth.faces={{2,3,4}};
    auto& brow=fixture->surface[1];brow.samples={6};brow.faces=teeth.faces;
    s.delta[5][2]=.3f;s.delta[6][2]=-.3f;
    for(auto g:{fit::Seal,fit::BrowL}){
        float scale=s.contact(g);check(scale>.59f&&scale<.67f,"depth contact");
    }
    s.delta[5][2]=.099f;check(s.contact(fit::Seal)<.01f,"near-flush tooth stays within tolerance");
    s.delta[5][2]=.05f;check(s.contact(fit::Seal)==1,"preexisting contact");
    teeth.vertices={0,1,2,3,4,5};
    check(s.cachedContact(fit::Seal)==1,"cached preexisting contact");
    s.delta[5][2]=.3f;
    check(s.cachedContact(fit::Seal)<.67f,"changed motion invalidates cached contact");
    s.pose[2][2]=1;
    check(s.cachedContact(fit::Seal)==1,"moving skin invalidates cached contact");
    s.pose[2][2]=0;
    // The second triangle is clear at both endpoints but covers the brow
    // during the search. Culling just the endpoint faces would lose it.
    for(auto pt:{Vec3{1,-1,.3f},Vec3{3,-1,.3f},Vec3{2,1,.3f}}){
        s.pose.push_back(pt);s.delta.push_back({4,0,0});s.trial.push_back({});
    }
    brow.faces.push_back({7,8,9});
    check(s.contact(fit::BrowL)<.5f,"moving occluder inside the swept interval");
    s.pose[5][0]=2;s.delta[5][2]=.3f;check(s.contact(fit::Seal)==1,"visible teeth");
    check(s.contact(fit::BrowR)==1,"independent brows");
    // Build a connected strip that opens into a mouth and a detached arch.
    // Both tests use the same production binding/packing/solver pipeline.
    Mesh face{};face.relative=true;face.count=40;face.stride=12;
    face.neutral.resize(face.count*12);face.keys.resize(5);
    for(auto& k:face.keys){k.mask=-1;k.high=1;}
    face.keys[1].name="Open";face.keys[2].name="Press";
    face.keys[3].name="tooth_upper_back";face.keys[4].name="Roll";
    for(uint32_t i=0;i<8;i++){
        float x=(float(i)-3.5f)*.25f;
        for(uint32_t y=0;y<4;y++)put(face.neutral,12*(8*y+i),Vec3{x,std::array{-.6f,-.02f,.02f,.6f}[y],0});
        put(face.neutral,12*(32+i),Vec3{x*.75f,.22f,-.1f});
        face.keys[1].rows.push_back({8+i,{0,-.5f,0}});
        face.keys[2].rows.push_back({8+i,{0,.10f,0}});
        face.keys[3].rows.push_back({32+i,{0,0,-.2f}});
        face.keys[4].rows.push_back({32+i,{0,0,.2f}});
    }
    for(uint32_t i=0;i<8;i++)face.keys[1].rows.push_back({16+i,{0,.5f,0}});
    for(uint16_t y=0;y<3;y++)for(uint16_t i=0;i<7;i++){
        uint16_t a=uint16_t(8*y+i),b=uint16_t(a+1),c=uint16_t(a+8),d=uint16_t(c+1);
        if(y!=1||!i)face.triangles.insert(face.triangles.end(),{a,b,c,c,b,d});
    }
    RowSettings faceRow;faceRow.bindings={{"Open",Open},{"Press",PressL},{"Roll",RollTopR}};
    fit::State tracked;
    auto contactTest=[&](float jaw,float press,float roll){
        in.signals[Open]=jaw;in.signals[PressL]=press;in.signals[RollTopR]=roll;
        auto pose=resolvePose(in,&faceRow,cfg,0,&face);
        tracked.prepare(face,&faceRow,cfg,1);
        tracked.adjust(face,pose,faceRow,cfg,1,[](uint32_t){return false;});
        check(pose.weights.at("Open")==jaw,"do not reduce jaw");
        return pose.weights;
    };
    check(close(contactTest(0,1,0).at("Press"),.4f),"fitted lip");
    check(contactTest(.4f,1,0).at("Press")==1,"keep safe talking");
    float tooth=contactTest(0,0,1).at("Roll");
    check(tooth>.40f&&tooth<=.50f,"fitted arch");
    faceRow.manual["Roll"]=1;
    check(contactTest(0,0,1).at("Roll")==1,"manual arch");
    // Probe every shipped profile using the same real binding functions.
    size_t closures=0,jaws=0,brows=0,seals=0;
    for(auto& t:catalog::templates){
        Mesh probe{};probe.relative=true;probe.keys.resize(t.count+1);RowSettings profile;
        for(int i=0;i<t.count;i++){
            auto& key=probe.keys[i+1];key.name=catalog::rules[t.first+i].name;
            key.rows.push_back({0,{0,1,0}});profile.bindings[key.name]=catalog::source(t.first+i);
        }
        auto layout=fit::identify(probe,profile,{});
        bool blink=false,seal=false,browActive=false;
        for(auto binding:layout.driven){
            blink|=binding.group<=fit::Shared&&!binding.layer;seal|=binding.group==fit::Seal;
            browActive|=binding.group==fit::BrowL||binding.group==fit::BrowR;
        }
        closures+=blink;seals+=seal;jaws+=layout.jaw!=0;brows+=browActive;
    }
    std::cout<<"Binding candidates from "<<std::size(catalog::templates)<<" profiles: blink="<<closures
             <<" open="<<jaws<<" seal="<<seals<<" brow="<<brows<<"\n";
    check(closures==std::size(catalog::templates)&&jaws==std::size(catalog::templates)&&brows==std::size(catalog::templates)&&seals>=8,"profile binding coverage");
    std::cout<<"PASS adaptive expression geometry, ownership, 101 blink steps, lips, teeth and brows\n";
}
