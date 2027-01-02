// Synthetic resources only. Use a fresh directory even on repeated test runs.
void roleTest(const fs::path& out){
    namespace r=roles;
    auto root=out/("roles-"+std::to_string(GetTickCount64()));
    check(fs::create_directories(root),"test profile root");
    auto legacy=[&](std::string name){
        auto home=root/name;fs::create_directories(home);return home/L"profiles.txt";
    };
    auto rejects=[](auto fn,const char* what){
        bool refused=false;try{fn();}catch(const std::exception&){refused=true;}
        check(refused,what);
    };
    auto outfit=[](std::string path,const std::string& id,unsigned ordinal=0,int vertices=12,bool absolute=false){
        auto m=std::make_shared<Model>();auto& mesh=m->meshes.emplace_back();
        mesh.relative=true;mesh.count=vertices;mesh.ordinal=ordinal;mesh.materialName="face";mesh.keys.resize(1);
        auto& t=catalog::templates[catalog::templateIndex(id)];
        for(int i=t.first;i<t.first+t.count;++i){
            auto& key=mesh.keys.emplace_back();key.high=1;key.name=catalog::rules[i].name;
        }
        if(absolute){
            auto& a=m->meshes.emplace_back();a.count=5;a.materialName="time";a.ordinal=ordinal+1;
            a.relative=false;a.keys.resize(2);a.keys[1].name="clock";
        }
        std::array<SlotView,modelSlots> slots{};slots[0]={path,m,true};
        return Outfit(slots);
    };
    const auto a=outfit("pl/test","shinano",0,12,true),b=outfit("pl/demo","mizuki");
    auto active=outfitDefaults({},a,{});
    auto other=outfitDefaults({},b,{});
    check(active.blinkScope=="shinano"&&other.blinkScope=="mizuki","test scopes");
    auto face=a.rows[0].id,clock=a.rows[1].id,second=b.rows[0].id;
    auto& first=active.rows.at(face);
    first.bindings["eye_close_L"]=-1;first.manual["eye_close_R"]=0;
    first.manual["mouth_a1"]=1.3125f;first.tongueCue=MotionCue{52,23.75f};
    auto& timed=active.rows[clock];timed.time=0.f;timed.character="shinano";timed.signature=a.rows[1].signature;
    active.rows[second]=other.rows.at(second);
    active.rows[{"pl/offline",4}].manual["custom"]=.25f;
    active.rows[{"pl/unknown",2}].time=7.f;
    active.mode="motion";active.masters[{"pl/test","alias"}]=.8f;
    for(int i=0;i<GainCount;++i)active.setPercent("shinano",i,125+i);
    active.setBlink("mizuki",209);active.setBlink("@mixed",130);active.setPercent("@custom",GainEye,0);
    auto path=legacy("migration"),dir=path.parent_path()/L"profiles";
    auto raw=r::legacyText(active);r::publish(path,raw);
    r::Files files;Profile saved;
    r::load(path,files,saved);
    check(r::legacyText(saved)==raw&&files.size()==5&&r::read(path)==raw&&
          r::read(path.wstring()+L".before-split.bak")==raw,"lossless split or backup");
    auto shinano=r::decode(files.at("shinano"));
    check(shinano.profile.rows.size()==2&&shinano.profile.rows.at(clock).time==0&&
          shinano.profile.rows.at(face).manual==first.manual&&shinano.profile.rows.at(face).bindings==first.bindings&&
          shinano.profile.rows.at(face).tongueCue->frame==23.75f&&shinano.profile.masters.empty()&&
          shinano.profile.mode.empty()&&shinano.profile.customGains.size()==1,"role file boundaries");
    auto local=r::decode(files.at(r::shared));
    check(local.profile.masters==active.masters&&local.profile.mode==active.mode&&local.profile.rows.size()==2&&
          local.profile.rows.contains({"pl/offline",4}),"compatibility records");
    auto before=files;
    auto report=r::read(dir/r::receipt);
    r::load(path,files,saved);
    check(files==before&&r::read(dir/r::receipt)==report,"duplicate migration");
    auto reset=saved;
    for(int i=0;i<GainCount;++i)reset.setPercent("shinano",i,100);
    r::save(path,files,saved,reset);
    r::load(path,files,saved);
    for(auto& [id,bytes]:before)if(id!="shinano")check(files.at(id)==bytes,"other role overwritten");
    for(int i=0;i<GainCount;++i)check(outfitDefaults(saved,a,{}).percent(i)==100,"legacy value resurrected");
    check(outfitDefaults(saved,b,{}).blinkPercent()==209&&outfitDefaults(saved,b,{},false).blinkPercent()==209,
          "shared role gain or remount");
    check(saved.customGains.at("shinano")==legacyStrengths&&files.at("shinano").find("strengths custom\n")!=std::string::npos,
          "explicit six 100s lost");
    auto follow=saved;follow.resetStrengths("shinano");
    r::save(path,files,saved,follow);r::load(path,files,saved);
    check(!saved.customGains.contains("shinano")&&saved.strengths("shinano")==Strengths{100,100,100,100,80,50}&&
          files.at("shinano").find("strengths default\n")!=std::string::npos,"all reset resurrected old values");
    check(saved.mode==active.mode&&saved.masters==active.masters&&saved.rows.at(face).bindings==first.bindings&&
          saved.rows.at(face).manual==first.manual&&saved.rows.at(face).tongueCue->frame==23.75f&&
          saved.rows.at(clock).time==0&&r::read(path)==raw,"reset touched mesh or global fields");
    for(auto& [id,bytes]:before)if(id!="shinano")check(files.at(id)==bytes,"reset touched another profile");
    auto remount=outfitDefaults(saved,outfit("pl/test","shinano",5),{});
    check(remount.rows.at({"pl/test",5}).manual==first.manual,"unique signature remount");
    auto mismatch=outfitDefaults(saved,outfit("pl/test","shinano",0,15),{});
    check(mismatch.rows.at(face).manual.empty(),"wrong mesh applied");
    std::cout<<"PASS split, six strengths, signed pins, time zero, tongue, offline rows, masters, remount, peer and reset\n";
    for(int v=1;v<=5;++v){
        auto old=legacy("v"+std::to_string(v));
        std::string text="WorldShapeKeys "+std::to_string(v)+"\r\nmode \"auto\"\r\nmesh \"pl/test\" 0\r\n"
                         "bind \"eye_close_L\" -1\r\nweight \"eye_close_R\" 0\r\n";
        if(v>=3)text+="blink \"shinano\" 165\r\n";
        if(v>=4)text+="linked \"a\" \"master\" 1.2\r\n";
        if(v>=5)text+="gain \"mizuki\" eye 20\r\n";
        r::publish(old,text);
        auto expected=r::legacyText(readProfile(old));
        for(int boot=0;boot<2;boot++){
            Profile p;r::Files disk;r::load(old,disk,p);
            check(r::legacyText(p)==expected&&r::read(old)==text,"legacy version or CRLF");
            const Strengths normal{100,100,100,100,80,50};
            check(p.strengths("shinano")==(v<3?normal:Strengths{165,100,100,100,100,100})&&
                  p.strengths("mizuki")==(v<5?normal:Strengths{100,100,20,100,100,100})&&
                  p.strengths("maya")==normal,"missing legacy values picked up new defaults");
            check(outfitDefaults(p,a,{}).rows.at(face).manual.at("eye_close_R")==0,"compatible unsigned row");
            check(outfitDefaults(p,outfit("pl/test","mizuki"),{}).rows.at(face).manual.empty(),"wrong unsigned row");
        }
        check(r::read(old.wstring()+L".before-split.bak")==text,"backup not byte exact");
    }
    auto clean=legacy("fresh");r::Files storage;Profile empty;
    r::load(clean,storage,empty);r::save(clean,storage,empty,empty);
    check(!fs::exists(clean.parent_path()/L"profiles"),"created empty files");
    Profile single;single.setPercent("shinano",GainBrow,45);
    r::save(clean,storage,empty,single);
    check(storage.size()==1&&storage.contains("shinano"),"created unnecessary scopes");
    r::save(clean,storage,single,empty);
    r::load(clean,storage,single);check(single.customGains.empty(),"gains-only reset");
    std::cout<<"PASS v1-v5 x two boots, exact CRLF backups, unsigned matching, fresh install and on-demand files\n";
    {
        constexpr Strengths normal{100,100,100,100,80,50};
        auto old=legacy("partial");
        const std::string input="WorldShapeKeys 5\nmode \"manual\"\n"
            "blink \"mizuki\" 150\ngain \"shinano\" corner 30\ngain \"maya\" mouth 0\n"
            "gain \"manuka\" mouth 85\ngain \"manuka\" corner 60\n"
            "gain \"airi\" mouth 100\ngain \"airi\" corner 100\n"
            "gain \"mmd\" brow 22\ngain \"mmd\" brow 100\n"
            "gain \"@custom\" gaze 190\ngain \"@mixed\" mouth 20\n";
        r::publish(old,input);
        Profile p;r::Files disk;
        for(int boot=0;boot<2;++boot){
            r::load(old,disk,p);
            check(p.customGains.size()==6&&p.strengths("mizuki")==Strengths{150,100,100,100,100,100}&&
                  p.strengths("shinano")==Strengths{100,100,100,100,100,30}&&
                  p.strengths("maya")==Strengths{100,100,100,100,0,100}&&
                  p.strengths("manuka")==Strengths{100,100,100,100,85,60},"partial legacy settings changed");
            check(p.strengths("mmd")==normal&&p.strengths("airi")==normal&&p.strengths("arkit")==normal&&
                  p.strengths("@mixed")[GainMouth]==20&&p.strengths("@custom")[GainGaze]==190&&
                  !disk.contains("airi")&&!disk.contains("mmd"),"legacy default or ambiguous scope misclassified");
            check(outfitDefaults(p,b,{},false).strengths("mizuki")==p.strengths("mizuki"),"peer strengths");
        }
        auto edited=p;edited.setPercent("mizuki",GainMouth,80);
        r::save(old,disk,p,edited);r::load(old,disk,p);
        check(p.strengths("mizuki")==Strengths{150,100,100,100,80,100},"single reset changed another part");
        edited=p;edited.resetStrengths("mizuki");r::save(old,disk,p,edited);r::load(old,disk,p);
        check(p.strengths("mizuki")==normal&&p.strengths("shinano")[GainCorner]==30&&
              disk.at("mizuki").find("strengths default\n")!=std::string::npos&&r::read(old)==input&&
              r::read(old.wstring()+L".before-split.bak")==input,"default record or legacy backup lost");
        std::cout<<"PASS partial v5 across two boots, blink-only, corner-only, zero, all-100, single and all resets\n";
    }
    {
        auto old=legacy("role1");auto splitDir=old.parent_path()/L"profiles";fs::create_directories(splitDir);
        // Independent wire fixtures, without the new encoder.
        auto literal=[](std::string id,int blink){
            return r::seal("WorldShapeKeys Role 1\nscope "+id+" gains\nblink "+std::to_string(blink)+
                           "\nbrow 100\neye 100\ngaze 100\nmouth 100\ncorner 100\n");
        };
        auto plain=literal("shinano",100),tuned=literal("mizuki",150);
        r::publish(splitDir/L"shinano.txt",plain);r::publish(splitDir/L"mizuki.txt",tuned);
        Profile p;r::Files disk;r::load(old,disk,p);r::save(old,disk,p,p);
        check(p.strengths("shinano")==Strengths{100,100,100,100,80,50}&&
              p.strengths("mizuki")==Strengths{150,100,100,100,100,100}&&
              disk.at("shinano")==plain&&disk.at("mizuki")==tuned,"Role 1 local load or gratuitous rewrite");
        auto resolved=outfitDefaults(p,a,{});
        for(bool full:{false,true}){
            auto exported=r::share(resolved,a,full);
            auto bytes=r::encode(exported.id,exported.profile,full);
            check(bytes.starts_with("WorldShapeKeys Role 2\n")&&bytes.find("strengths custom\n")!=std::string::npos&&
                  bytes.find("mouth 80\ncorner 50\n")!=std::string::npos,"export failed to freeze defaults");
            auto imported=r::preview(p,resolved,a,r::decode(bytes));
            check(imported.customGains.at("shinano")==resolved.strengths("shinano")&&
                  imported.customGains.at("mizuki")==p.customGains.at("mizuki"),"import did not retain exact strengths");
        }
        auto imported=r::preview(p,resolved,a,r::decode(plain));
        r::save(old,disk,p,imported);r::load(old,disk,p);
        auto backup=splitDir/("shinano.txt.role1-"+std::to_string(r::checksum(plain))+".bak");
        check(p.customGains.at("shinano")==legacyStrengths&&disk.at("mizuki")==tuned&&
              disk.at("shinano").find("strengths custom\n")!=std::string::npos&&r::read(backup)==plain,
              "Role 1 import of explicit 100s or backup");
        auto fresh=p;fresh.resetStrengths("shinano");
        r::save(old,disk,p,fresh);r::load(old,disk,p);
        check(!p.customGains.contains("shinano")&&p.strengths("shinano")[GainMouth]==80&&
              r::read(backup)==plain&&disk.at("mizuki")==tuned,"Role 2 reset or unrelated file changed");
        auto defaults=r::decode(disk.at("shinano"));
        check(r::preview(p,resolved,a,defaults).customGains.at("shinano")==p.strengths("shinano"),
              "explicit default import should pin resolved values");
        for(auto invalid:{"strengths mystery\n","strengths default\nmouth 80\n","strengths custom\nblink 99\n",
                          "strengths custom\nblink 100\nbrow 100\neye 100\ngaze 100\nmouth 201\ncorner 40\n"}){
            auto bad=r::seal(std::string("WorldShapeKeys Role 2\nscope shinano gains\n")+invalid);
            rejects([&]{r::decode(bad);},"accepted malformed Role 2");
        }
        std::cout<<"PASS Role 1 local vs explicit import, untouched files, verified backup, Role 2 custom 100s and sharing scopes\n";
    }
    {
        // Reproduce the previous development build's full two-role save,
        // including a completed migration and an interrupted Role 1 edit.
        auto old=legacy("full-role1"),folder=old.parent_path()/L"profiles";
        fs::create_directories(folder);
        auto legacySave=active;
        legacySave.customGains.at("shinano")=legacyStrengths;
        legacySave.customGains.at("mizuki")={209,100,100,100,100,100};
        r::Files prior;
        for(auto& [id,part]:r::split(legacySave)){
            prior[id]=r::encode(id,part,id==r::shared||!part.rows.empty(),true);
            r::publish(r::file(folder,id),prior[id]);
        }
        auto plain=prior.at("shinano"),tuned=prior.at("mizuki");
        auto source=legacySave;source.customGains.at("shinano")={125,126,127,128,129,130};
        auto input=r::legacyText(source);
        r::publish(old,input);r::publish(old.wstring()+L".before-split.bak",input);
        auto receipt=r::seal("WorldShapeKeys Migration 1\nsource profiles.txt "+std::to_string(input.size())+
                             " bytes CRC32 "+std::to_string(r::checksum(input))+"\nbackup profiles.txt.before-split.bak\n"
                             "created @custom.txt\ncreated @mixed.txt\ncreated _shared.txt\ncreated mizuki.txt\ncreated shinano.txt\n");
        r::publish(folder/r::receipt,receipt);
        r::publish(folder/r::pending,r::journal({{"shinano",{r::encode("shinano",r::split(source).at("shinano"),true,true),plain}}},{}));
        r::Files disk;Profile p;
        r::load(old,disk,p);r::save(old,disk,p,p);
        check(!fs::exists(folder/r::pending)&&disk==prior&&p.strengths("shinano")==Strengths{100,100,100,100,80,50}&&
              p.strengths("mizuki")==Strengths{209,100,100,100,100,100},"full Role 1 recovery or precedence");
        auto next=p;next.setPercent("shinano",GainMouth,88);
        auto backup=folder/("shinano.txt.role1-"+std::to_string(r::checksum(plain))+".bak");
        r::publish(backup,"unrelated backup");
        rejects([&]{r::save(old,disk,p,next);},"overwrote conflicting Role 1 backup");
        check(r::scan(folder)==prior&&r::read(backup)=="unrelated backup"&&!fs::exists(folder/r::pending),
              "failed backup changed live roles");
        fs::rename(backup,folder/"conflict.bak");
        r::save(old,disk,p,next);r::load(old,disk,p);
        check(r::read(backup)==plain&&disk.at("mizuki")==tuned&&r::read(old)==input&&r::read(folder/r::receipt)==receipt&&
              p.strengths("shinano")==Strengths{100,100,100,100,88,50}&&p.rows.at(face).manual==first.manual&&
              p.rows.at(face).bindings==first.bindings&&p.rows.at(face).tongueCue->frame==23.75f&&
              p.rows.at(clock).time==0&&p.masters==active.masters,"full Role 1 upgrade changed other settings");
        std::cout<<"PASS full Role 1 journal replay, precedence, backup collision, first edit, bindings, manual, time and tongue\n";
    }
    {
        // A saved default follows the current build. An explicit 70/50 from
        // the previous build stays literal, even if it matched that default.
        auto old=legacy("role2-default-change"),folder=old.parent_path()/L"profiles";
        fs::create_directories(folder);
        const auto followFile=r::seal("WorldShapeKeys Role 2\nscope shinano gains\nstrengths default\n");
        const auto pinnedFile=r::seal("WorldShapeKeys Role 2\nscope mizuki gains\nstrengths custom\n"
            "blink 100\nbrow 100\neye 100\ngaze 100\nmouth 70\ncorner 50\n");
        r::publish(folder/L"shinano.txt",followFile);r::publish(folder/L"mizuki.txt",pinnedFile);
        Profile p;r::Files disk;
        for(int boot=0;boot<2;++boot){
            r::load(old,disk,p);
            check(p.strengths("shinano")==Strengths{100,100,100,100,80,50}&&
                  p.customGains.at("mizuki")==Strengths{100,100,100,100,70,50},"old Role 2 strengths changed");
            r::save(old,disk,p,p);
            check(disk.at("shinano")==followFile&&disk.at("mizuki")==pinnedFile,"unnecessary Role 2 rewrite");
        }
        auto imported=r::preview({},outfitDefaults({},b,{}),b,r::decode(pinnedFile));
        check(imported.customGains==p.customGains,"explicit 70/50 import changed");
        imported.resetStrengths("mizuki");
        r::save(old,disk,p,imported);r::load(old,disk,p);
        check(p.customGains.empty()&&p.strengths("mizuki")==Strengths{100,100,100,100,80,50}&&
              disk.at("shinano")==followFile,"reset failed to follow 80/50 or changed another role");
        std::cout<<"PASS Role 2 defaults follow 80/50, saved and imported 70/50 preserved until reset\n";
    }
    auto same=outfit("pl/common","endfield");
    auto current=same.rows.front().id;
    int ar=catalog::templateIndex("arkit"),ef=catalog::templateIndex("endfield");
    check(same.combined[ar].score()&&same.combined[ef].score(),"two compatible templates");
    auto switches=legacy("switch");
    Profile arkit;r::Files installed;
    r::selectRole(arkit,same.rows.front(),ar,{},false);
    arkit.rows.at(current).manual["jawOpen"]=.4375f;
    const auto& group=same.channels.groups.at(same.channels.byName.at(linked::id("pl/common","jawOpen")));
    editTotal(arkit,same,group,"arkit",.4f);
    r::save(switches,installed,{},arkit);r::load(switches,installed,arkit);
    auto aBytes=installed.at("arkit");
    auto efProfile=arkit;
    r::selectRole(efProfile,same.rows.front(),ef,{},false);
    auto activeEf=outfitDefaults(efProfile,same,{});
    check(activeEf.blinkScope=="endfield"&&activeEf.rows.at(current).manual.empty()&&activeEf.masters.empty(),
          "previous pins or total leaked");
    efProfile.rows.at(current).manual["jawOpen"]=.95f;
    editTotal(efProfile,same,group,"endfield",.8f);
    r::save(switches,installed,arkit,efProfile);
    check(installed.at("arkit")==aBytes,"switch rewrote inactive file");
    r::load(switches,installed,efProfile);
    auto live=outfitDefaults(efProfile,same,{});
    check(live.blinkScope=="endfield"&&live.rows.at(current).manual.at("jawOpen")==.95f&&
          live.masters.at(group.id)==.8f,"role switch restart");
    auto back=efProfile;alignRows(back,same);r::selectRole(back,same.rows.front(),ar,{},false);
    r::save(switches,installed,efProfile,back);r::load(switches,installed,back);
    live=outfitDefaults(back,same,{});
    check(live.blinkScope=="arkit"&&live.rows.at(current).manual.at("jawOpen")==.4375f&&
          live.masters.at(group.id)==.4f,"switch back lost pins");
    {
        // Two full files installed without _shared have no local choice yet.
        auto paired=installed;paired.erase(r::shared);
        auto old=legacy("two-installed"),home=old.parent_path()/L"profiles";
        fs::create_directories(home);
        for(auto& [id,bytes]:paired)r::publish(r::file(home,id),bytes);
        Profile edits;r::Files disk;r::load(old,disk,edits);
        auto pose=outfitDefaults(edits,same,{});
        auto incoming=r::decode(paired.at("endfield"));
        incoming.profile.rows.at(current).manual["jawOpen"]=.6875f;
        check(pose.blinkScope=="endfield"&&r::needsChoice(pose,same.rows.front()),"missing ambiguity");
        rejects([&]{r::preview(edits,pose,same,incoming);},"ambiguous full import");
        rejects([&]{r::share(pose,same,true);},"exported a guessed mesh");
        auto duplicate=same;
        auto repeated=duplicate.rows.front();repeated.id.second=1;
        duplicate.rows.push_back(repeated);
        auto ambiguous=outfitDefaults({},duplicate,{});
        rejects([&]{r::share(ambiguous,duplicate,true);},"exported two indistinguishable meshes");
        auto gains=r::share(pose,same,false);
        gains.profile.setBlink("endfield",167);
        auto trial=r::preview(edits,pose,same,gains);
        check(trial.strengths("endfield")[GainBlink]==167&&trial.rows.size()==2&&trial.selected.empty()&&
              r::scan(home)==paired,"strengths changed mesh choices or disk");
        auto choose=[&](Profile& p,int index){
            alignRows(p,same);r::selectRole(p,same.rows.front(),index,{},false);
            return outfitDefaults(p,same,{});
        };
        trial=edits;pose=choose(trial,ef);
        check(!r::needsChoice(pose,same.rows.front())&&pose.rows.at(current).manual.at("jawOpen")==.95f,
              "explicit choice did not restore parked pin");
        trial=r::preview(trial,pose,same,incoming);
        check(outfitDefaults(trial,same,{}).rows.at(current).manual.at("jawOpen")==.6875f,"preview lost imported pin");
        r::save(old,disk,edits,trial);r::load(old,disk,edits);
        pose=outfitDefaults(edits,same,{});
        check(edits.rows.size()==2&&disk.at("arkit")==paired.at("arkit")&&
              r::decode(disk.at("endfield")).profile.rows.size()==1&&
              r::share(pose,same,true).profile.rows.at(current).manual.at("jawOpen")==.6875f,
              "duplicate row or lost pin after restart");
        check(choose(edits,ar).rows.at(current).manual.at("jawOpen")==.4375f&&
              choose(edits,ef).rows.at(current).manual.at("jawOpen")==.6875f,"switch lost a pin");
        // The player can also pick a profile absent from the remaining files.
        paired.erase("endfield");
        auto stale=r::combine(paired);
        stale.selected[{current.first,same.rows.front().signature}]="mizuki";
        pose=choose(stale,ef);
        check(stale.selected.begin()->second=="endfield"&&!r::needsChoice(pose,same.rows.front())&&
              choose(stale,ar).rows.at(current).manual.at("jawOpen")==.4375f,"stale choice blocked new role");
        std::cout<<"PASS two installed profiles, ambiguity guard, strengths, explicit choice, full import, restart and switch back\n";
    }
    auto altered=outfit("pl/common","endfield",0,99);
    check(outfitDefaults(back,altered,{}).masters.empty(),"foreign total leaked");
    std::cout<<"PASS same model, ARKit and Endfield, independent bindings, manual pins and linked totals across restarts\n";
    for(bool full:{false,true}){
        auto portion=r::share(active,a,full);
        auto data=r::encode(portion.id,portion.profile,full);
        r::publish(root/(full?"share-full.txt":"share-gains.txt"),data);
        check(data.find("mizuki")==data.npos&&data.find("linked")==data.npos&&data.find("mode ")==data.npos&&
              data.find("offline")==data.npos&&data.find("pl/demo")==data.npos,"share leaked other data");
        auto doc=r::decode(data);
        auto target=saved;target.rows.at(face).manual["mouth_a1"]=-.35f;target.rows.at(face).bindings["eye_close_L"]=Open;
        auto merged=r::preview(target,outfitDefaults(target,a,{}),a,doc);
        check(merged.mode==target.mode&&merged.masters==target.masters&&merged.customGains==active.customGains&&merged.rows.at(second).bindings==target.rows.at(second).bindings&&
              merged.rows.at(face).manual==(full?first.manual:target.rows.at(face).manual)&&
              merged.rows.at(face).bindings==(full?first.bindings:target.rows.at(face).bindings),"import boundaries");
        rejects([&]{r::preview(saved,other,b,doc);},"cross-role import");
        rejects([&]{r::decode(data.substr(0,data.size()-5));},"truncated import");
        rejects([&]{r::decode(r::seal(r::unseal(data)+"mode \"manual\"\n"));},"injected mode");
        rejects([&]{r::decode(r::seal(r::unseal(data)+"blink \"mizuki\" 155\n"));},"injected strengths");
        if(full){
            auto fresh=r::preview({},outfitDefaults({},a,{}),a,doc);
            check(fresh.rows.at(clock).time==0&&fresh.rows.at(face).manual==first.manual,"new install full import");
            for(auto& changed:{outfit("pl/wrong","shinano"),outfit("pl/test","shinano",0,22,true)})
                rejects([&]{r::preview(saved,outfitDefaults(saved,changed,{}),changed,doc);},"stale model import");
            doc.profile.rows.at(face).manual["unseen"]=1;
            rejects([&]{r::preview(saved,active,a,doc);},"unknown key import");
        }
    }
    for(auto id:{"@mixed","@custom"}){
        auto mixed=active;mixed.blinkScope=id;
        check(r::share(mixed,a,false).profile.rows.empty(),"mixed leak");
        rejects([&]{r::share(mixed,a,true);},"unowned full export");
    }
    auto conflict=legacy("conflict");
    r::publish(conflict,raw);
    auto folder=conflict.parent_path()/L"profiles";fs::create_directories(folder);
    Profile prefer;prefer.setBlink("shinano",432);auto existing=r::packed("shinano",prefer);
    r::publish(folder/L"shinano.txt",existing);
    r::load(conflict,storage,single);
    check(single.strengths("shinano")[GainBlink]==432&&single.strengths("mizuki")[GainBlink]==209&&single.rows.at(face).manual==first.manual&&
          storage.at("shinano")==existing&&r::read(folder/r::receipt).find("conflict shinano")!=std::string::npos,
          "preinstalled profile or legacy pin lost");
    auto coexist=legacy("coexist");
    r::publish(coexist,raw);auto multi=coexist.parent_path()/L"profiles";fs::create_directories(multi);
    Profile personal;personal.mode="off";personal.masters[{"old","x"}]=.3f;
    auto sharedData=r::packed(r::shared,personal);
    r::publish(multi/L"_shared.txt",sharedData);
    r::publish(multi/L"shinano.txt",existing);
    r::load(coexist,storage,single);
    check(single.mode=="off"&&single.masters.size()==2&&single.rows.at(face).manual==first.manual&&
          single.rows.contains({"pl/offline",4})&&storage.at("shinano")==existing&&
          r::read(multi/L"_shared.txt.before-split.bak")==sharedData,"existing shared or compatibility data lost");
    auto fullConflict=legacy("full-conflict");
    r::publish(fullConflict,raw);multi=fullConflict.parent_path()/L"profiles";fs::create_directories(multi);
    auto replacement=shinano.profile;replacement.rows.erase(clock);replacement.rows.at(face).manual["mouth_a1"]=0.f;
    r::publish(multi/L"shinano.txt",r::packed("shinano",replacement));
    r::load(fullConflict,storage,single);
    check(single.rows.at(face).manual.at("mouth_a1")==0&&single.rows.at(clock).time==0&&
          single.rows.at(second).bindings==other.rows.at(second).bindings,"full conflict or unrelated records lost");
    std::cout<<"PASS strengths and full import/export, existing independent gains win, foreign scope/model and damage rejected\n";
    // Simulate process exit after recording intent and committing just one file.
    auto crash=legacy("crash"),d=crash.parent_path()/L"profiles";
    fs::create_directories(d);
    r::publish(crash,raw);r::publish(crash.wstring()+L".before-split.bak",raw);
    r::Batch batch;
    for(auto& [id,data]:before)batch[id]={"",data};
    auto intent=r::journal(batch,report);
    r::publish(d/r::pending,intent);r::publish(d/L"mizuki.txt",before.at("mizuki"));
    r::load(crash,storage,single);
    check(!fs::exists(d/r::pending)&&storage==before&&r::legacyText(single)==raw&&r::read(d/r::receipt)==report,
          "interrupted migration retry");
    r::load(crash,storage,single);
    check(storage==before,"recovered state not stable");
    auto copy=legacy("rollback");r::publish(copy,r::read(crash.wstring()+L".before-split.bak"));
    check(r::legacyText(readProfile(copy))==raw,"rollback old reader");
    auto next=single;next.setBlink("shinano",115);next.setBlink("mizuki",241);
    auto block=CreateFileW((d/L"shinano.txt").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    check(block!=INVALID_HANDLE_VALUE,"hold profile");
    rejects([&]{r::save(crash,storage,single,next);},"locked destination not detected");
    CloseHandle(block);
    check(fs::exists(d/r::pending)&&r::read(d/L"shinano.txt")==before.at("shinano"),"no recovery intent");
    r::load(crash,storage,single);check(single.customGains==next.customGains&&!fs::exists(d/r::pending),"failed save recovery");
    auto foreign=d/L"mizuki.txt";
    r::publish(foreign,"foreign",r::read(foreign));
    rejects([&]{r::save(crash,storage,single,next);},"external edit overwritten");
    rejects([&]{r::load(crash,storage,single);},"corrupt role accepted");
    check(single.strengths("shinano")[GainBlink]==115&&single.mode=="motion","damage disabled unaffected profiles");
    check(r::read(foreign)=="foreign"&&r::read(crash)==raw,"corrupt role overwritten");
    auto bad=legacy("bad");
    for(auto text:{"WorldShapeKeys 9\n","WorldShapeKeys 5\nmesh \"broken\"","WorldShapeKeys 5\ngain \"shinano\" eye 209\n"}){
        r::publish(bad,text,r::existing(bad));
        rejects([&]{r::load(bad,storage,single);},"bad legacy accepted");
        check(r::read(bad)==text&&!fs::exists(bad.parent_path()/L"profiles"),"bad legacy overwritten");
    }
    auto blocked=legacy("blocked");r::publish(blocked,raw);
    r::publish(blocked.wstring()+L".before-split.bak","unrelated");
    rejects([&]{r::load(blocked,storage,single);},"backup overwritten");
    check(r::legacyText(single)==raw&&r::read(blocked.wstring()+L".before-split.bak")=="unrelated",
          "legacy fallback or backup protection");
    auto stale=legacy("stale-batch");auto sd=stale.parent_path()/L"profiles";fs::create_directories(sd);
    r::publish(stale,raw);r::publish(stale.wstring()+L".before-split.bak",raw);
    r::publish(sd/r::pending,intent);r::publish(sd/L"shinano.txt",existing);
    rejects([&]{r::load(stale,storage,single);},"third-party edit during recovery");
    check(r::read(sd/r::pending)==intent&&r::read(sd/L"shinano.txt")==existing&&!fs::exists(sd/L"mizuki.txt"),
          "recovery overwrote external change");
    r::publish(sd/r::pending,intent.substr(0,intent.size()-2),intent);
    rejects([&]{r::load(stale,storage,single);},"damaged journal");
    check(r::read(sd/L"shinano.txt")==existing&&!fs::exists(sd/r::receipt),"invalid journal committed");
    std::cout<<"PASS interrupted migration, locked destination retry, external edit, corrupt input, backup conflict and old-reader rollback\n";
}
