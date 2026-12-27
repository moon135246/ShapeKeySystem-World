// One roster transaction. Failed frames cannot leave an old target addressable.
struct CombineSweep {
    combo::Registry& registry=combo::service();
    int exceptions=std::uncaught_exceptions();
    CombineSweep(){
        if(registry.rescan.exchange(false)){
            registry.reload();
            std::lock_guard guard(panel.lock);++panel.reloadRequest;
        }
        ++registry.frame;
    }
    ~CombineSweep(){
        if(std::uncaught_exceptions()>exceptions)++registry.frame;
        registry.sweep();
    }
};
static float actorHealth(const ActorRef& ref){
    if(ref.preview()||ref.nonPlayer()||!presentActor(ref))return -1;
    __try {
        auto stats=field<uintptr_t>(ref.actor,0x7630);
        if(!stats)return -1;
        auto hp=field<float>(stats,0x64),max=field<float>(stats,0x60);
        if(std::isfinite(hp)&&hp>=0&&max>0&&max<100000&&stats==field<uintptr_t>(ref.actor,0x7630)&&presentActor(ref))
            return std::clamp(hp/max*100.f,0.f,100.f);
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return -1;
}
static void bindCombos(Driver& d,uint64_t scan,uintptr_t anchor,uintptr_t token){
    auto& db=combo::service();
    d.combination={};d.animateCombo=false;d.equipmentOnly=false;
    if(!db.requested||!d.hasKeys())return;
    try{
        auto& who=d.subject;
        CombineMount m{who,d.encounter,anchor,token,scan,d.mounted.id};
        if(who.nonPlayer()){
            auto& f=d.faceWindow;
            if(!d.costume||d.costume->owner!=who||f.ambiguous||!presentActor(who))return;
            m.noFaceInput=!(f.ready&&f.good&&f.owner.face&&d.face.npcRig.compatible&&f.data.valid.any());
            m.npcSkeleton=d.face.rig.skeleton;m.npcJointCount=d.face.rig.count;
        }
        for(unsigned i=0;i<modelSlots;i++)m.pieces[i]=CombinePiece::describe(d.parts[i],who.nonPlayer()||i==faceSlot);
        std::lock_guard guard(db.lock);
        auto it=db.actors.find(m.id);
        if(it==db.actors.end()||m!=d.mounted){
            if(it!=db.actors.end())db.actors.erase(it);
            combo::Snapshot fresh;auto& a=fresh.actor;
            a.actor=who.actor;a.record=who.peer()?who.record:anchor;a.token=who.peer()?who.token:token;
            a.face=who.nonPlayer()?who.character.face:d.face.rig.face;
            a.slot=who.peer()?unsigned((who.record-who.players-0x40)/0x740):UINT_MAX;
            a.npc=who.nonPlayer()?who.character.number:0;
            a.kind=who.nonPlayer()?(who.character.cinematic()?WSK_CINEMATIC:WSK_NPC):
                who.peer()?WSK_PEER:who.preview()?WSK_PREVIEW:WSK_LOCAL;
            a.status=WSK_PENDING;a.healthPercent=-1;a.motion=UINT_MAX;
            for(unsigned i=0;i<modelSlots;i++)if(d.parts[i].ready){
                auto& p=d.parts[i].active;
                for(auto& row:p.rows)fresh.add(*row.mesh,i,p.id.path,p.id.part,p.id.model);
            }
            fresh.initialize(db.library,m.noFaceInput);
            if(who.nonPlayer()){
                size_t ix=0;
                for(auto& s:d.parts)if(s.ready)for(auto& row:s.active.rows){
                    const auto& range=fresh.rows.at(ix++);
                    row.equipmentChannel=std::any_of(fresh.keys.begin()+range.first,fresh.keys.begin()+range.end,
                        [](const auto& k){return (k.flags&WSK_EQUIPMENT)!=0;});
                }
            }
            m.id=++db.sequence;a.target={m.id,++db.revision};
            it=db.actors.emplace(m.id,std::move(fresh)).first;
            d.mounted=m;d.reusable=false;
        }
        auto& node=it->second;
        d.combination=node.actor.target;
        node.actor.face=who.nonPlayer()?who.character.face:d.face.rig.face;
        node.seen=db.frame;
        d.animateCombo=node.dirty||node.active||!node.leases.empty()||node.automatic||node.audition;
        if(d.animateCombo&&who.remote()&&d.reusable&&node.steadyValues(GetTickCount64()))
            d.animateCombo=false;
    }catch(...){d.combination={};}
}
static void planCombos(Driver& d,InputPose& input,uint64_t now){
    if(!d.combination.id)return;
    auto& db=combo::service();
    static combo::Capture camera; // pose worker only
    bool health=false,motion=false,capture=false;
    {
        std::lock_guard guard(db.lock);
        auto a=db.lookup(d.combination);if(!a)return;
        if(a->auditionPending)++db.revision;
        a->begin(now);health=a->needsHealth;motion=a->needsMotion;
        capture=!d.subject.remote()&&a->loaded&&a->loaded->capture;
    }
    if(capture)camera.poll(d.combination.id,now,db.dir.parent_path()/L"mocap/live.json");
    else if(!d.subject.remote())camera={};
    float hp=health?actorHealth(d.subject):-1;
    if(motion&&input.motion==UINT_MAX&&!d.subject.nonPlayer()&&!d.subject.preview()){
        unsigned id{};float frame{};
        if(nativeMotion(d.subject,id,frame)&&(!d.subject.peer()||(id&&id!=65535))){input.motion=id;input.frame=frame;}
    }
    std::lock_guard guard(db.lock);
    if(auto a=db.lookup(d.combination)){
        auto old=combo::S(a->actor.preset);
        a->planFrame(input,now,hp,capture?&camera:nullptr);
        if(old!=a->actor.preset)++db.revision;
    }
}
static void acceptCombos(Driver& d,bool ok){
    if(!d.combination.id)return;
    if(d.subject.nonPlayer()){
        const bool usable=d.faceWindow.used&&d.face.npcRig.compatible&&d.expected.face&&d.faceWindow.data.valid.any();
        if(d.mounted.noFaceInput==usable||d.faceWindow.ambiguous||!presentActor(d.subject)||!d.currentFace())ok=false;
        for(unsigned i=0;i<5&&ok;++i){
            auto& s=d.parts[i];auto& p=s.active;
            if(!s.ready||p.rows.empty())continue;
            if(!p.isolated||!p.writable()||p.rows.size()!=p.routes.size()||
               !d.costume||d.costume->wear[i]!=p.id.attachment||(d.costume->collision&(1u<<i))||
               !stillEquipped(i,p.id))ok=false;
        }
    }
    const bool changedFace=!d.subject.nonPlayer()&&d.expected.face&&!d.currentFace();
    auto& db=combo::service();std::lock_guard guard(db.lock);
    auto n=db.lookup(d.combination);if(!n)return;
    for(unsigned i=0;i<modelSlots;i++){
        auto& s=d.parts[i];
        if(CombinePiece::describe(s,d.subject.nonPlayer()||i==faceSlot)!=d.mounted.pieces[i])ok=false;
        if(s.ready&&!changedFace)for(auto& row:s.active.rows)if(!row.evaluated)ok=false;
    }
    if(!ok){db.actors.erase(d.combination.id);++db.revision;}
    else if(!changedFace){
        n->actor.status=n->readyStatus();
        d.equipmentOnly=n->noFaceInput&&n->actor.status==WSK_PARTIAL;
    }
}
