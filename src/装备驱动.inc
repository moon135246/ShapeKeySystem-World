// Only compared on the worker. No player identifiers or face data are logged.
struct PairStats {
    std::weak_ptr<instance::Bindings> local;
    FacePose::Identity self{},peer{};
    uint64_t next{},report{},localDraw{},peerDraw{};
    unsigned samples{},fresh{},moved{},different{},bothBound{},observed{},aliases{};
    std::array<float,3> last{};
    bool have{},announced{};
};
struct Part {
    Equipped id{};std::shared_ptr<Model> model;
    ComPtr<ID3D12Resource> vb,source;std::vector<Region> rows;
    std::shared_ptr<instance::dx11::Stream> stream11;
    bool mounted()const{return vb||stream11;}
    uint64_t poseTag{};
    instance::Routes routes;bool isolated{};
    EmptyQuad emptyQuad{};
    VertexAccess access=VertexAccess::Reject;
    bool privateOnly()const{return access==VertexAccess::SourceOnly;}
    bool writable()const{
        if(stream11)return isolated&&privateOnly()&&id.vertex11&&id.index11&&!vb&&!source;
        if(!vb||access==VertexAccess::Reject)return false;
        if(!isolated)return !privateOnly()&&vb.Get()==id.resource;
        return source&&source.Get()==id.resource&&source!=vb&&vb->GetGPUVirtualAddress()!=id.va;
    }
    std::vector<PairStats> pairs;
    FileStamp stamp{};uint64_t generation=0,reload=0;
};
struct Slot {
    Part active;
    std::unique_ptr<Part> waiting;
    Retry retry;Visibility visibility;std::string fault;
    bool ready=false,absent=false,loading=false;uint64_t epoch=0,next=0,lastAudit=0,lastError=0,auditRevision=0;
    Equipped attempt{};
    uint64_t heapLogDue{};
    // A refused request retains only a size hint, never a model or staging
    // allocation. The hint cannot authorize an allocation or a draw.
    size_t pressureBytes{};
    FileStamp pressureStamp{};
    uint64_t pressureReload{};
    const char* stage="scan";
    // Equipment changes are expected while hovering a different save or layered set.
    // Stop using this generation now and re-resolve on the next tick, without retry debt.
    void changed(){waiting.reset();ready=false;absent=false;next=0;pressureBytes=0;retry.clear();}
    void failed(uint64_t now,const char* why,unsigned index){
        if(!retry.failures||now-lastError>=10000){log("slot "+std::to_string(index)+" suspended: "+why+" step="+stage);lastError=now;}
        ready=false;fault=why;retry.fail(now);next=retry.due;
        if(pressureBytes){
            const bool local=!attempt.owner.remote();
            next=retry.due=now+(local?200:1000);
        }
    }
};
// World can keep the original posed allocation alive across title previews.
// Store only a cookie in the COM object. A reused address or GPU VA cannot
// identify a resource, and the recovery cache must not keep entire outfits alive.
struct __declspec(uuid("415daa59-a8d8-4a98-bcef-dc670d09c268")) PoseTag {
    static uint64_t read(ID3D12Resource* resource){
        uint64_t value{};UINT n=sizeof(value);
        return resource&&SUCCEEDED(resource->GetPrivateData(__uuidof(PoseTag),&n,&value))&&n==sizeof(value)?value:0;
    }
    static uint64_t mount(ID3D12Resource* resource){
        if(const auto id=read(resource))return id;
        static std::atomic<uint64_t> sequence{};
        const auto id=++sequence;
        return SUCCEEDED(resource->SetPrivateData(__uuidof(PoseTag),sizeof(id),&id))?id:0;
    }
};
struct Snapshot {
    uint64_t tag,offset;
    Bytes bytes,basis;
};
struct FaceWindow {
    RawFace data{};
    bool ready{},good{},retry{},ambiguous{},confirmed{},used{},probed{};
    FacePose::Identity owner{};
    void clear(){ready=good=retry=ambiguous=confirmed=used=probed=false;owner={};}
};
#include "组合装配.inc"
struct Driver {
    CombineMount mounted{};WSK_Target combination{};bool animateCombo{};
    FaceWindow faceWindow;
    ActorRef subject{};
    std::unique_ptr<npc::Found> costume;
    uint64_t encounter{},nextNpcReport{},layoutRetry{};
    bool npcPoseReady{},equipmentOnly{};
    std::array<Slot,modelSlots> parts;
    std::array<bool,modelSlots> isolate{};
    Clock::time_point started{};
    unsigned lastMotion=UINT_MAX;
    std::string lastMode;
    FacePose face;bool faceValid=false;
    uint64_t nextSampleReport=0;
    // A draw restore is evidence of recording, never a claim of visibility on screen.
    uint64_t observedDraw{},lastDrawAt{},lastChangeAt{},sampleDue{},probes{},reused{},watchSince{};
    uint64_t solved{},solvedRevision{},solvedGeneration{},lastSolveAt{};
    bool reusable{},hasCues{};
    FacePose::Identity expected{};
    bool currentFace() const{
        if(!expected.face)return true;
        if(!FacePose::currentOwner(subject,expected))return false;
        if(subject.nonPlayer())return true;
        return solvedGeneration==face.generation&&face.canPresentFace(face.liveIdentity());
    }
    bool idleCandidate(uint64_t now){
        if(!watchSince)watchSince=now;
        uint64_t draw=0;
        for(const auto& s:parts)if(s.ready)for(const auto& route:s.active.routes)
            if(route.bindings)draw+=route.bindings->restored.load(std::memory_order_acquire);
        const bool resumed=draw!=observedDraw&&(!lastDrawAt||now-lastDrawAt>=FaceCadence::idleMs);
        if(draw!=observedDraw){if(draw)lastDrawAt=now;observedDraw=draw;}
        return face.strength==1&&FaceCadence::probe(now,lastChangeAt,lastDrawAt,sampleDue,resumed);
    }
    bool behindCamera(uint64_t now)const{
        // Only ordinary NPCs. Keep live hunters, story actors and a camera
        // cut back to the actor on the normal update path.
        if(!subject.nonPlayer()||subject.character.cinematic()||face.busy())return false;
        const auto watched=lastDrawAt?lastDrawAt:watchSince;
        if(!watched||now<watched||now-watched<500)return false;
        __try{
            mirror::LensSample lens{};
            if(!mirror::PoseReader::mainView(lens,{})||!presentActor(subject))return false;
            auto p=field<Vec3>(subject.actor,0x160);
            p[1]+=150.f;
            float z=lens.view.a[3][2];
            for(unsigned i=0;i<3;++i)z+=p[i]*lens.view.a[i][2];
            return FaceCadence::defer(now,watched,lastSolveAt,-z);
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    std::array<SlotView,modelSlots> worn{};
    std::shared_ptr<const Profile> bound,committed;
    int assignedScheme=-1;
    uint64_t revision{},lastControl{};
    bool hasModelKeys()const{
        for(const auto& s:parts)if(s.ready&&s.active.model&&!s.active.model->meshes.empty())return true;
        return false;
    }
    bool hasKeys()const{
        for(const auto& slot:parts)if(slot.ready&&!slot.active.rows.empty())return true;
        return false;
    }
};
// A single worker owns these references for one tick, before the next roster refresh.
struct PeerCopy {
    Driver* driver;
    unsigned index;
    Region* row;
    CopyOp op;
    uint64_t epoch{},revision{};
    Slot& slot()const{return driver->parts[index];}
};
using PeerCopies=std::vector<PeerCopy>;
#include "组合驱动.inc"
struct Runtime : Driver {
    uint64_t nextSearch{},nextTrace{},controlVersion{};
    Transfer gpu;
    instance::AdapterBudget adapter;
    static constexpr unsigned hunterLanes=16;
    static constexpr unsigned lanes=hunterLanes+npc::capacity;
    std::array<std::unique_ptr<Driver>,lanes> visitors;
    npc::Watch npcWatch;
    uint64_t nextEncounter{},lastNpcStats{};
    uintptr_t lastSelfRow{},lastSelfToken{};
    LocalSeat frameSeat{};
    instance::Routes routes;
    bool testPrivate=false;
    uint64_t rejectedDirect{},prunedUpdates{},auditBatches{},auditUs{},lastSnapshot{},lastAuditTrace{};
    uint64_t totalSubmits{},totalAuditBatches{},peakWait{},sampleUs{},groupCount{};
    struct LocalFrame {
        InputPose input;
        std::shared_ptr<const Profile> profile;
        uint64_t revision{};
        std::array<Region*,modelSlots> audited{};
    } localFrame;
    PeerCopies stagedCopies,checks;
    std::vector<CopyOp> copies;
#ifdef SKS_INJECT_TEST
    std::function<void()> atCommit;
#endif
    unsigned visitorCount{},driverCount{},npcCount{};
    mirror::Publisher reflection;
    mirror::PoseReader reader;
    void reflect(const InputPose& input,const Profile& profile,uint64_t revision,const std::array<Region*,modelSlots>& audited) noexcept {
        if(!mirror::wanted.load()){
            if(reader.layout)for(auto& s:parts)for(auto& r:s.active.rows)r.clearMirrorPose();
            reader.release();return;
        }
        auto channel=mirror::active.load();if(!channel)return;
        if(channel->suspended.load())return;
        try{
            auto invalidate=[&]{channel->latest.store({});reader.lastGood=0;reader.lighting={};};
            if(gpu.broken){invalidate();return;}
            std::array<Equipped,modelSlots> all{};
            std::array<EmptyQuad,modelSlots> emptyQuads{};
            for(unsigned i=0;i<parts.size();i++){
                auto& s=parts[i];
                if(i==faceSlot&&(!s.ready||s.active.rows.empty()))continue;
                if(!s.ready){
                    Equipped e{};
                    if(equipped(subject,i,e)||!e.empty||i==1){invalidate();return;}
                    continue;
                }
                if(s.active.generation!=generation||!stillEquipped(i,s.active.id)){invalidate();return;}
                all[i]=s.active.id;
                if(!s.active.model)emptyQuads[i]=s.active.emptyQuad;
            }
            // Mirror the same LOD shown by the independent renderer, across all
            // equipped parts. No profile, path, material or vertex count is fixed.
            std::vector<mirror::KeyedMesh> layout;
            std::vector<mirror::ShapePose> shapes;
            std::array<float,3> values{};
            std::array<size_t,3> support{};
            bool manual=false;
            size_t vertices=0;
            for(unsigned i=0;i<parts.size();i++){
                auto& slot=parts[i];if(!slot.ready)continue;
                auto& p=slot.active;
                for(auto& r:p.rows){
                    auto& m=*r.mesh;
                    if(!(m.lod&1u)||m.count<4||m.indices<6)continue;
                    vertices+=m.count;
                    if(!r.evaluated||vertices>=1800000||m.ordinal>=mirror::rowLimit){invalidate();return;}
                    if(!r.points){
                        if(m.normalMode)r.shading=mirror::shadingStream(r.last,m.stride);
                        r.points=mirror::positions(r.last,m.stride);
                    }
                    layout.push_back({i,m.ordinal,m.count,m.stride,r.basisCRC,m.normalMode!=0});
                    shapes.push_back({r.points,slot.epoch,audited[i]==&r?r.serial:0,r.shading});
                    auto it=profile.rows.find({p.id.path,m.ordinal});
                    if(it!=profile.rows.end()&&(!it->second.manual.empty()||!it->second.following.empty()||it->second.time))manual=true;
                    if(m.relative){
                        if(r.meterRevision!=revision){
                            r.meters=mirrorMeters(m,it==profile.rows.end()?nullptr:&it->second,config);
                            r.meterRevision=revision;
                        }
                        for(size_t j=0;j<values.size();++j)if(r.meters[j].support>support[j]){
                            support[j]=r.meters[j].support;
                            values[j]=r.off?0.f:r.meters[j].read(r.previous,r.enabled,r.extended);
                        }
                    }
                }
            }
            mirror::Body body;
            if(!reader.collect(all.data(),body,generation,lastReload,layout,channel->lightsWanted.load(),emptyQuads)){
                if(!reader.lastGood||GetTickCount64()-reader.lastGood>85)invalidate();
                return;
            }
            using M=mirror::Mode;
            auto mode=shapes.empty()?M::Waiting:input.mode=="off"?M::Paused:(manual||input.mode=="manual")?M::Manual:
                input.mode!="auto"?M::Motion:input.face?M::Automatic:M::Waiting;
            const bool metered=std::ranges::all_of(support,[](size_t n){return n!=0;});
            reflection.push(*channel,std::move(shapes),metered?&values:nullptr,generation,revision,mode,std::move(body));
        }catch(...){channel->latest.store({});}
    }
    std::list<Snapshot> recent;
    // Only deduplicate immutable file work within one roster scan. Never carry
    // a result across frames, queue changes or explicit reloads. Every owner
    // still validates its own live attachment and the actual GPU bytes.
    struct ScanFile {
        Equipped id;
        fs::path file;
        FileStamp stamp;
        std::shared_ptr<Model> model;
        EmptyQuad emptyQuad{};
        bool read{};
        bool matches(const Equipped& e) const{
            return id.attachment.digest==e.attachment.digest&&!strcmp(id.rendered(),e.rendered())&&id.model==e.model&&id.backing==e.backing&&id.resource==e.resource&&id.va==e.va&&
                id.vertex11==e.vertex11&&id.index11==e.index11&&
                id.size==e.size&&id.rows==e.rows&&id.indices==e.indices&&!strcmp(id.path,e.path);
        }
    };
    std::vector<ScanFile> scanFiles;
    bool inRosterScan{};
    uint64_t fileReads{},fileShares{};
    struct ScanScope {
        Runtime& r;
        explicit ScanScope(Runtime& value):r(value){r.scanFiles.clear();r.inRosterScan=true;}
        ~ScanScope(){r.inRosterScan=false;r.scanFiles.clear();}
    };
    ModelCache cache;uint64_t generation=0,lastReview=0,lastReload=0,lastCheck=0,lastReport=0;
    fit::PlanCache fitCache;
    Retry deviceRetry;
    uint64_t writes=0,frames=0,submits=0,readbacks=0,cpuUs=0,gpuUs=0;

    IDXGISwapChain* swap11{};
    bool queueCurrent(){
        if(swap11)return swapIdentity11()==swap11;
        return gpu.queue&&queueIdentity()==gpu.queue.Get()&&gpu.device&&SUCCEEDED(gpu.device->GetDeviceRemovedReason());
    }
    bool valid(unsigned i,const Part& p){
        return generation==p.generation&&stillEquipped(i,p.id)&&queueCurrent();
    }
    // Keep only bounded, exact plugin-written bytes for a reused COM allocation.
    // Never submit a "restore" to an object that was already detached by World.
    void forget(uint64_t tag){
        if(tag)recent.remove_if([&](const auto& x){return x.tag==tag;});
    }
    void remember(Part& p){
        if(p.isolated||!p.vb||!p.poseTag||p.poseTag!=PoseTag::read(p.vb.Get()))return;
        forget(p.poseTag);
        size_t used=0;
        for(auto& x:recent)used+=x.bytes.capacity()+x.basis.capacity();
        for(auto& r:p.rows){
            if(r.last==r.mesh->neutral||r.last.size()!=r.mesh->neutral.size())continue;
            recent.push_front({p.poseTag,r.mesh->vertexOffset,std::move(r.last),r.mesh->neutral});
            used+=recent.front().bytes.capacity()+recent.front().basis.capacity();
            while(recent.size()>256||used>(64ull<<20)){
                used-=recent.back().bytes.capacity()+recent.back().basis.capacity();
                recent.pop_back();
            }
        }
    }
    bool known(const Part& p,const Part& old,const Region& row){
        auto offset=row.mesh->vertexOffset;
        if(p.vb==old.vb)for(auto& r:old.rows)
            if(r.mesh->vertexOffset==offset&&r.mesh->neutral==row.mesh->neutral&&
               (r.last==row.last||r.scratch==row.last))return true;
        const auto tag=PoseTag::read(p.vb.Get());
        if(tag)for(const auto& x:recent)
            if(x.tag==tag&&x.offset==offset&&x.basis==row.mesh->neutral&&x.bytes==row.last)return true;
        return false;
    }
    void status(const std::wstring& s){
        std::lock_guard guard(panel.lock);panel.health=s;
    }
    bool device(uint64_t now){
        if((swap11||gpu.state)&&!gpu.broken&&queueCurrent())return true;
        if(!deviceRetry.ready(now))return false;
        instance::suspend();for(auto& v:visitors)v.reset();npcWatch.clear();
        status(L"渲染重连");
        for(auto& slot:parts){slot.waiting.reset();slot.ready=false;slot.next=0;}
        if(!renderer.last.ok())renderer.warmAt=now+500;
        if(!gpu.reset()){deviceRetry.fail(now);return false;}
        adapter={};routes.clear();
        if(swap11){
            for(auto& slot:parts)slot.active={};
        }
        try{
            auto next=swapIdentity11();
            if(bool(next)!=bool(swap11))renderer={};
            swap11=next;
            if(swap11){
                ++generation;deviceRetry.clear();
                log("connected to World 421810 DX11 game swap generation="+std::to_string(generation));
                return true;
            }
            gpu.queue.Attach(renderQueue());check(bool(gpu.queue),"queue not ready");
            gpu.open();++generation;deviceRetry.clear();
            adapter.open(gpu.device.Get());
            log(vertexArchitecture(gpu.device.Get()));
            log("connected to World 421810 DX12 game queue generation="+std::to_string(generation)+
                " deviceSplit="+std::to_string(!DeviceOwners::same(gpu.device.Get(),gpu.owners->childDevice.Get()))+
                " mhwss_queue="+std::to_string(gpu.owners->wrapped(gpu.queue.Get()))+
                " mhwss_device="+std::to_string(gpu.owners->wrapped(gpu.device.Get()))+
                " mhwss_copy_list="+std::to_string(gpu.owners->wrapped(gpu.state->commands.Get())));
            return true;
        }catch(const std::exception& ex){
            if(!deviceRetry.failures)log(ex.what());
            deviceRetry.fail(now);return false;
        }
    }
#include "绘制准备.inc"
    void refresh(unsigned index,uint64_t now){refresh(*this,index,now);}
    void refresh(Driver& actor,unsigned index,uint64_t now){
        const auto& subject=actor.subject;auto& parts=actor.parts;
        auto& slot=parts[index];auto& old=slot.active;Equipped e{};
        slot.stage="equipment";
        if(!equipped(subject,index,e,actor.costume&&index<armorSlots?&actor.costume->wear[index]:nullptr)){
            slot.loading=e.loading;
            slot.waiting.reset();slot.ready=false;slot.absent=false;slot.next=now+50;
            if((e.actor&&old.id.actor&&e.actor!=old.id.actor)||slot.visibility.missing(now,e.empty)){
                remember(old);old={};slot.retry.clear();slot.attempt={};slot.absent=e.empty;
            }
            return;
        }
        // Never deform the shared face resource in place, even for a solo hunter.
        const bool isolate=swap11||index==faceSlot||actor.isolate[index]||e.placeholder!=0;
        slot.loading=false;slot.absent=false;slot.visibility.seen();
        if(!sameResource(e,slot.attempt)){
            slot.waiting.reset();slot.retry.clear();slot.pressureBytes=0;slot.attempt=e;
            if(old.id.model&&!sameResource(old.id,e)){remember(old);old={};slot.ready=false;}
        }
        if(!slot.retry.ready(now))return;
        if(slot.ready&&old.stream11){
            if(auto fault=old.stream11->error.load()){
                slot.stage="DX11 validation";old={};slot.failed(now,fault,index);
                slot.next=std::max(slot.next,now+2000);return;
            }
        }
        slot.next=now+250;slot.stage="file";
        ScanFile standalone{};ScanFile* shared=nullptr;
        if(inRosterScan)for(auto& f:scanFiles)if(f.matches(e)){shared=&f;break;}
        if(!shared){
            std::string path=e.rendered();
            check((path.starts_with("pl\\")||(subject.nonPlayer()&&npc::privatePath(path)))&&path.find("..")==std::string::npos&&path.find(':')==std::string::npos,"unsupported path");
            auto file=root/L"nativePC"/(path+".mod3");
            standalone.id=e;standalone.file=file;standalone.stamp=stampOf(file);
            if(inRosterScan){scanFiles.push_back(std::move(standalone));shared=&scanFiles.back();}
            else shared=&standalone;
        }
        const auto& file=shared->file;
        auto stamp=shared->stamp;
        auto getView=[&](ID3D12Resource* source,size_t bytes,std::shared_ptr<instance::DrawUse>* lease=nullptr){
            std::shared_ptr<instance::DrawUse> unused;
            slot.stage=lease?"private-view":"private-budget";
            try{return instance::Views::acquire(gpu,source,subject,index,bytes,generation,lease?*lease:unused,!lease);}
            catch(const instance::PoolFull&){
                slot.pressureBytes=bytes;slot.pressureStamp=stamp;slot.pressureReload=lastReload;
                throw;
            }
        };
        if(slot.pressureBytes){
            if(!swap11&&isolate&&slot.retry.failures&&slot.pressureStamp==stamp&&slot.pressureReload==lastReload){
                ComPtr<ID3D12Resource> source;source.Attach(retainBuffer(index,e));
                check(bool(source),"vertex resource disappeared");
                getView(source.Get(),slot.pressureBytes);
            }
            slot.pressureBytes=0;
        }
        if(slot.ready&&(!old.model||(isolate||old.privateOnly())==old.isolated)&&sameResource(old.id,e)&&old.generation==generation&&old.stamp==stamp&&
            (old.reload==lastReload||e.masked())){
            // Masked paths are content-addressed. Their independent background
            // review will revoke the link on any discrepancy. No reread here
            // may substitute unverified bytes for the still-mounted model.
            old.reload=lastReload;return;
        }
        if(auto* q=slot.waiting.get();q&&((!isolate&&!q->privateOnly())||q->generation!=generation||q->reload!=lastReload||
                !sameResource(q->id,e)||q->stamp!=stamp))slot.waiting.reset();
        bool resume=bool(slot.waiting);
        if(resume&&!prepareRenderer(now,true)){
            slot.next=std::min<uint64_t>(now+100,renderer.due?renderer.due:now+50);
            return;
        }
        Part candidate;candidate.id=e;candidate.generation=generation;candidate.stamp=stamp;candidate.reload=lastReload;
        size_t originalBytes=0,privateBytes=0;
        candidate.isolated=isolate;
        if(resume){candidate=std::move(*slot.waiting);slot.waiting.reset();}
        else if(stamp.size){
            if(shared->read){candidate.emptyQuad=shared->emptyQuad;candidate.model=shared->model;++fileShares;}
            else{
                ++fileReads;
                if(e.masked()){
                    auto bytes=readModelFile(file);
                    check(e.attachment.digest==npc::hash(bytes.data(),bytes.size()),"NPC alias changed before decode");
                    candidate.model=cache.loadBytes(true,std::move(bytes));
                }else{
                    auto bytes=readModelFile(file);
                    candidate.emptyQuad=shared->emptyQuad=emptyQuadLayout(bytes);
                    candidate.model=cache.loadBytes(false,std::move(bytes));
                }
                shared->model=candidate.model;shared->read=true;
            }
        }
        else check(stamp.modified==FileStamp{}.modified,"model is still being written");
        check(stamp==stampOf(file),"model changing");
        if(slot.ready&&(isolate||old.privateOnly())==old.isolated&&old.generation==generation&&sameResource(old.id,e)&&old.model==candidate.model&&old.emptyQuad==candidate.emptyQuad){
            old.reload=lastReload;old.stamp=stamp;return;
        }
        // Only a proven equipment channel warrants preparing a faceless NPC.
        // It must pass the same basis, isolated view and geometry checks.
        const bool keyed=candidate.model&&(!subject.nonPlayer()||actor.npcPoseReady||
            (isolate&&std::any_of(candidate.model->meshes.begin(),candidate.model->meshes.end(),combo::hasEquipment)));
        if(keyed&&swap11){
            slot.stage="DX11 renderer";
            candidate.access=VertexAccess::SourceOnly;
            if(waitingForRenderer(slot,candidate,now))return;
            slot.stage="DX11 geometry";
            check(e.vertex11&&e.index11&&e.size&&e.indexBytes11,"waiting for DX11 vertex buffer");
            auto stream=std::make_shared<instance::dx11::Stream>();
            stream->model=candidate.model;
            for(auto& mesh:candidate.model->meshes){
                instance::Route r;
                check(instance::identify(r,e,index,mesh,0),"ambiguous DX11 instance geometry");
                r.swap11=swap11;r.bindings=std::make_shared<instance::Bindings>();
                r.bindings->stream11=stream;r.bindings->offset11=stream->add(mesh);
                Region row;row.mesh=&mesh;row.last=mesh.neutral;row.basisCRC=crc32(mesh.neutral);
                row.eyeAndMouth=std::ranges::all_of(legacyMeters(mesh),[](const Key* k){return k!=nullptr;});
                if(subject.peer())candidate.pairs.emplace_back();
                candidate.rows.push_back(std::move(row));candidate.routes.push_back(std::move(r));
            }
            privateBytes=stream->width;candidate.stream11=std::move(stream);
        }else if(keyed){
            slot.stage="retain";
            check(e.resource&&e.va,"waiting for keyed vertex buffer");
            auto& vb=candidate.vb;
            if(!resume)vb.Attach(retainBuffer(index,e));
            check(bool(vb),"vertex resource disappeared");
            slot.stage="heap";
            const auto desc=vb->GetDesc();
            D3D12_HEAP_PROPERTIES heap{};D3D12_HEAP_FLAGS flags{};
            const auto hr=vb->GetHeapProperties(&heap,&flags);
            const auto owner=gpu.owners->match(vb.Get());
            const auto node=gpu.queue->GetDesc().NodeMask;
            const auto policy=vertexPolicy(heap,flags,desc,node);
            const bool validLayout=desc.Dimension==D3D12_RESOURCE_DIMENSION_BUFFER&&
                vb->GetGPUVirtualAddress()==e.va&&desc.Width>=e.size;
            const char* reject=FAILED(hr)?"vertex heap query failed":
                owner==DeviceOwners::Match::None?"different render device":
                !validLayout?"vertex resource mismatch":policy.reason;
            if((reject||policy.access==VertexAccess::SourceOnly||owner==DeviceOwners::Match::Child)&&now>=slot.heapLogDue){
                slot.heapLogDue=now+10000;
                std::ostringstream line;
                line<<"vertex-heap slot="<<index<<" path="<<e.path<<" generation="<<generation
                    <<" type="<<unsigned(heap.Type)<<"("<<heapLabel(heap.Type)<<") cpu="<<heap.CPUPageProperty
                    <<" pool="<<heap.MemoryPoolPreference<<" flags="<<unsigned(flags)
                    <<" nodes="<<heap.CreationNodeMask<<"/"<<heap.VisibleNodeMask<<" queueNode="<<node
                    <<" dim="<<desc.Dimension<<" layout="<<desc.Layout
                    <<" resourceFlags="<<unsigned(desc.Flags)<<" bytes="<<desc.Width<<" needed="<<e.size
                    <<" hr="<<std::hex<<unsigned(hr)<<std::dec
                    <<" device="<<(owner==DeviceOwners::Match::Child?"readback":owner==DeviceOwners::Match::None?"foreign":"queue")
                    <<" mhwss_vb="<<gpu.owners->wrapped(vb.Get())
                    <<" route="<<(reject?"reject":isolate||policy.access==VertexAccess::SourceOnly?"private":"direct");
                if(reject)line<<" reason="<<reject;
                log(line.str());
            }
            dx(hr,"vertex heap query failed");
            if(reject)throw std::runtime_error(reject);
            if(resume)check(candidate.access==policy.access,"vertex heap changed during preparation");
            candidate.access=policy.access;
            candidate.isolated=isolate||candidate.privateOnly();
            instance::PrivateLayout layout;
            if(candidate.isolated){
                layout.build(*candidate.model,e.size);
                originalBytes=layout.original;privateBytes=layout.extent;
                if(!slot.ready&&old.isolated)old={};
                // A direct-to-private transition must still withdraw our own
                // previous pose, even when no new private allocation will fit.
                auto tag=PoseTag::read(vb.Get());
                bool restore=!candidate.privateOnly()&&(old.vb==vb||
                    (tag&&std::any_of(recent.begin(),recent.end(),[&](auto& x){return x.tag==tag;})));
                if(!restore)getView(vb.Get(),layout.extent);
            }
            slot.stage="basis-read";
            if(!resume)for(auto& mesh:candidate.model->meshes){
                size_t n=mesh.neutral.size();
                check(mesh.vertexOffset<=e.size&&n<=e.size-mesh.vertexOffset,"vertex window exceeds resource");
                Region row;row.mesh=&mesh;
                row.basisCRC=crc32(mesh.neutral);
                row.eyeAndMouth=std::ranges::all_of(legacyMeters(mesh),[](const Key* k){return k!=nullptr;});
                row.upload=gpu.buffer(n,D3D12_HEAP_TYPE_UPLOAD);row.readback=gpu.buffer(n,D3D12_HEAP_TYPE_READBACK);
                candidate.rows.push_back(std::move(row));
            }
            // Each row still gets its own bounded readback and exact comparison.
            // Only one submission/fence per part, including on renderer resume.
            std::vector<CopyOp> reads;
            for(auto& row:candidate.rows)reads.push_back(row.probe(vb.Get()));
            renderer.basisReads+=reads.size();
            gpu.batch(reads,[&]{return valid(index,candidate);});
            for(auto& row:candidate.rows){
                row.last=row.mappedRead(gpu);
                if(resume)check(row.last==row.mesh->neutral,"shared vertex contents changed during preparation");
                else check(row.last==row.mesh->neutral||(!candidate.privateOnly()&&known(candidate,old,row)),"GPU basis differs from installed MOD3");
            }
            if(candidate.isolated){
                slot.stage="neutral";
                // Clear only a verified, previously plugin-written pose. All
                // subsequent poses live on actor-specific GPU allocations.
                std::vector<CopyOp> restore;
                for(auto& row:candidate.rows)if(row.last!=row.mesh->neutral){
                    check(candidate.access==VertexAccess::Default,"read-only vertex restore forbidden");
                    restore.push_back(row.stage(vb.Get(),row.mesh->neutral));
                }
                if(!restore.empty()){
                    gpu.batch(restore,[&]{return valid(index,candidate);});
                    for(auto& row:candidate.rows)row.last=row.mesh->neutral;
                    if(old.vb==vb)for(auto& r:old.rows){r.last=r.mesh->neutral;r.clearMirrorPose();r.evaluated=false;}
                    forget(PoseTag::read(vb.Get()));
                }
                slot.stage="renderer";
                if(waitingForRenderer(slot,candidate,now))return;
                candidate.source=vb;
                std::shared_ptr<instance::DrawUse> lease;
                auto owned=getView(vb.Get(),layout.extent,&lease);
                check(owned&&owned!=vb&&owned->GetGPUVirtualAddress()!=e.va,"aliased private vertex buffer");
                slot.stage="geometry";
                std::vector<CopyOp> init;
                for(auto& row:candidate.rows){
                    instance::Route route;
                    check(instance::identify(route,e,index,*row.mesh,owned->GetGPUVirtualAddress()),"ambiguous instance geometry");
                    const auto start=layout.starts.at(candidate.routes.size());
                    const auto prefix=row.mesh->vertexOffset-route.stream;
                    check(start>=prefix&&start-prefix+route.bytes<=layout.extent,"private vertex bounds");
                    row.privateOffset=start;
                    route.outputStream=unsigned(start-prefix);route.outputSize=unsigned(layout.extent);
                    route.queue=gpu.queue.Get();route.devices=gpu.owners;
                    route.bindings=std::make_shared<instance::Bindings>();route.bindings->use=lease;
                    if(subject.peer())candidate.pairs.emplace_back();
                    candidate.routes.push_back(route);
                    init.push_back(row.stage(owned.Get(),row.mesh->neutral));
                }
                slot.stage="private-init";
                gpu.batch(init,[&]{return valid(index,candidate);});
                vb=std::move(owned);
            }
        }
        slot.stage="publish";
        check(valid(index,candidate),"candidate expired");
        if(candidate.mounted()){
            check(candidate.writable(),"unsafe vertex destination");
            size_t keys=0;
            for(const auto& row:candidate.rows)keys+=row.mesh->keys.size()-1;
            log("vertex-ready slot="+std::to_string(index)+" path="+e.path+
                " epoch="+std::to_string(slot.epoch+1)+" generation="+std::to_string(generation)+
                " route="+(candidate.isolated?"private":"direct")+" rows="+
                std::to_string(candidate.rows.size())+" keys="+std::to_string(keys)+
                " source_only="+std::to_string(candidate.privateOnly())+" local="+std::to_string(!subject.remote())+
                " private_bytes="+std::to_string(privateBytes)+" original_extent="+std::to_string(originalBytes));
        }
        if(!candidate.isolated&&candidate.vb)candidate.poseTag=PoseTag::mount(candidate.vb.Get());
        if(index==faceSlot&&candidate.model)
            log(std::string("independent face slot=5 source=7 ")+e.path+" rows="+std::to_string(candidate.rows.size())+
                " bones="+std::to_string(e.mountCount)+" isolated=1");
        if(e.placeholder&&candidate.model)
            log(std::string("face-mounted helmet slot=0 source=7 ")+e.path+" rows="+std::to_string(candidate.rows.size())+
                " bones="+std::to_string(e.mountCount)+" face="+(e.mountType==npc::storyFace?"uPlFace":"uFacialModel"));
        slot.stage="active";
        if(slot.retry.failures)log("slot "+std::to_string(index)+" recovered");
        if(old.vb!=candidate.vb&&old.vb!=candidate.source)remember(old);
        old=std::move(candidate);++slot.epoch;slot.ready=true;slot.retry.clear();slot.lastAudit=0;
    }
