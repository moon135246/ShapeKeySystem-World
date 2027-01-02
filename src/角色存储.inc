// Included in namespace sks. No directory enumeration: only known profile IDs
// can resolve to a path. Unrelated files and future profile IDs stay untouched.
namespace roles {
using Path=std::filesystem::path;
using Files=std::map<std::string,std::string>;
using Parts=std::map<std::string,Profile>;
inline constexpr auto shared="_shared";
inline constexpr size_t fileLimit=32*1024*1024,transactionLimit=128*1024*1024;
inline bool known(const std::string& id){
    return id==shared||id=="@mixed"||id=="@custom"||catalog::templateIndex(id)>=0;
}
inline Path file(const Path& dir,const std::string& id){
    check(known(id),"unknown profile id");return dir/(id+".txt");
}
inline uint32_t checksum(std::string_view s){
    return crc32({reinterpret_cast<const uint8_t*>(s.data()),s.size()});
}
inline std::string seal(std::string body){
    return body+"end "+std::to_string(checksum(body))+"\n";
}
inline std::string unseal(const std::string& data){
    auto end=data.rfind("\nend ");
    check(end!=data.npos&&seal(data.substr(0,end+1))==data,"damaged or incomplete profile");
    return data.substr(0,end+1);
}
inline std::string read(const Path& path,size_t limit=fileLimit){
    const auto attr=GetFileAttributesW(path.c_str());
    check(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)),
          "invalid profile file");
    auto n=std::filesystem::file_size(path);
    check(n&&n<=limit,"empty or oversized profile");
    std::ifstream in(path,std::ios::binary);
    std::string text(size_t(n),'\0');
    check(in.read(text.data(),std::streamsize(n))&&in.peek()==EOF&&!in.bad()&&text.find('\0')==text.npos,
          "profile read failed");
    return text;
}
inline std::string existing(const Path& path,size_t limit=fileLimit){
    return std::filesystem::exists(path)?read(path,limit):std::string{};
}
// Publish only complete, flushed and re-read bytes. Never truncate the user's
// destination, a preexisting temp file, or a concurrently installed profile.
inline void publish(const Path& path,const std::string& bytes,const std::string& before={}){
    auto tmp=path;
    tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
    check(!bytes.empty()&&bytes.size()<=transactionLimit,"invalid write length");
    auto handle=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(handle!=INVALID_HANDLE_VALUE,"profile staging failed");
    DWORD n{};
    bool written=WriteFile(handle,bytes.data(),DWORD(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(handle);
    written=CloseHandle(handle)&&written;
    try{
        check(written&&read(tmp,transactionLimit)==bytes,"profile staging verification failed");
        check(existing(path,transactionLimit)==before,"profile changed outside the panel");
        check(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(before.empty()?0:MOVEFILE_REPLACE_EXISTING)),
              "profile replacement failed");
    }catch(...){DeleteFileW(tmp.c_str());throw;}
    check(read(path,transactionLimit)==bytes,"profile verification failed");
}
inline bool owns(const RowSettings& row,const std::string& id){
    if(row.localOnly||row.character!=id||catalog::templateIndex(id)<0||row.signature.empty())return false;
    for(auto& [_,ch]:row.bindings)if(ch>=catalog::ruleBase&&
        (size_t(ch-catalog::ruleBase)>=std::size(catalog::rules)||catalog::rules[ch-catalog::ruleBase].profile!=id))return false;
    return true;
}
inline void placeRow(Profile& p,RowId id,const RowSettings& row){
    if(p.rows.contains(id)){
        id.second=65536;
        while(p.rows.contains(id))++id.second;
    }
    p.rows.emplace(id,row);
}
inline Parts split(const Profile& source){
    Parts parts;
    if(!source.mode.empty()||!source.masters.empty()||!source.selected.empty()||!source.totals.empty()){
        parts[shared].selected=source.selected;parts[shared].totals=source.totals;
        parts[shared].mode=source.mode;parts[shared].masters=source.masters;
    }
    for(auto& [id,values]:source.customGains)parts[id].customGains.emplace(id,values);
    // Place stable rows first, then park new collisions within their own file.
    for(bool stable:{true,false})for(auto& [key,row]:source.rows){
        if(row.fileOrdinal.has_value()!=stable)continue;
        auto& part=parts[owns(row,row.character)?row.character:shared];
        placeRow(part,{key.first,row.fileOrdinal.value_or(key.second)},row);
    }
    return parts;
}
struct Document {
    std::string id;
    bool full=false;
    Profile profile;
    bool role1=false;
};
// Keep the local-only file in its original format. A default Role 2 record
// carries no frozen numbers. Custom records and exports carry all six.
inline std::string encode(const std::string& id,const Profile& p,bool full,bool role1=false){
    check(known(id),"invalid profile scope");
    std::ostringstream out;
    out<<"WorldShapeKeys Role "<<(role1||id==shared?1:2)<<"\nscope "<<id<<" "<<(full?"full":"gains")<<"\n";
    if(id==shared){
        check(full&&p.customGains.empty(),"invalid local profile");
        out<<"choices "<<p.selected.size()<<"\n";
        for(auto& [key,name]:p.selected)
            out<<std::quoted(key.first)<<" "<<std::quoted(key.second)<<" "<<name<<"\n";
        out<<"targets "<<p.totals.size()<<"\n";
        for(auto& [entry,value]:p.totals){
            auto& [key,target]=entry;
            check(!key.first.empty()&&!key.second.empty()&&std::isfinite(value)&&known(target.scope)&&target.scope!=shared&&!target.meshes.empty(),"bad master target");
            out<<std::quoted(key.first)<<" "<<std::quoted(key.second)<<" "<<target.scope<<" "<<std::setprecision(9)<<value<<" "<<target.meshes.size()<<"\n";
            for(auto& [path,sig]:target.meshes)out<<std::quoted(path)<<" "<<std::quoted(sig)<<"\n";
        }
        out<<"mode "<<std::quoted(p.mode)<<"\n";
        writeProfile(out,p,false);
    }else{
        check(p.totals.empty()&&p.selected.empty()&&p.mode.empty()&&p.masters.empty()&&full==!p.rows.empty(),"invalid sharing scope");
        for(auto& [name,_]:p.customGains)check(name==id,"unexpected strength profile");
        for(auto& [_,row]:p.rows)check(owns(row,id),"foreign or unsigned mesh");
        bool custom=p.customGains.contains(id);
        if(!role1)out<<"strengths "<<(custom?"custom":"default")<<"\n";
        if(custom||role1){
            const auto& values=custom?p.customGains.at(id):legacyStrengths;
            for(int i=0;i<GainCount;++i){
                checkStrength(id,i,values[i]);
                out<<gainId[i]<<" "<<values[i]<<"\n";
            }
        }
        writeProfile(out,p,false);
    }
    check(bool(out),"profile serialization failed");
    return seal(out.str());
}
inline Document decode(const std::string& bytes){
    std::istringstream f(unseal(bytes));
    Document doc;std::string tag,field,type;
    check(bool(std::getline(f,tag)),"missing role header");
    doc.role1=tag=="WorldShapeKeys Role 1";
    check((doc.role1||tag=="WorldShapeKeys Role 2")&&f>>field>>doc.id>>type&&field=="scope"&&
          known(doc.id)&&(type=="full"||type=="gains"),"invalid role header");
    doc.full=type=="full";
    Profile gains;
    if(doc.id!=shared){
        std::string source="custom";
        if(!doc.role1)check(f>>tag>>source&&tag=="strengths"&&(source=="custom"||source=="default"),
                           "invalid strength source");
        if(source=="custom")for(int i=0;i<GainCount;++i){
            int v{};
            check(f>>tag>>v&&tag==gainId[i],"missing strength");
            gains.setPercent(doc.id,i,v);
        }
    }
    if(doc.id==shared){
        size_t count{};
        check(f>>tag>>count&&tag=="choices"&&count<=bytes.size()/6,"invalid profile choices");
        while(count--){
            std::string path,sig,name;
            check(f>>std::quoted(path)>>std::quoted(sig)>>name&&!path.empty()&&!sig.empty()&&
                  catalog::templateIndex(name)>=0,"invalid local choice");
            gains.selected[{path,sig}]=name;
        }
        check(f>>tag>>count&&tag=="targets"&&count<=bytes.size()/6,"invalid profile targets");
        while(count--){
            linked::Id key;std::string scope;size_t n{};float value{};
            check(f>>std::quoted(key.first)>>std::quoted(key.second)>>scope>>value>>n&&n&&n<=bytes.size()/6,"invalid master target");
            Profile::MasterTarget target{scope};
            while(n--){
                std::string path,sig;
                check(f>>std::quoted(path)>>std::quoted(sig)&&!path.empty()&&!sig.empty(),"invalid member identity");
                target.meshes.emplace(path,sig);
            }
            gains.totals[{key,target}]=value;
        }
    }
    std::ostringstream rows;rows<<"WorldShapeKeys 5\n"<<f.rdbuf();
    std::istringstream input(rows.str());
    doc.profile=parseProfile(input);
    check(doc.profile.customGains.empty(),"unexpected strength");
    if(doc.id!=shared)doc.profile.customGains=std::move(gains.customGains);
    else{doc.profile.selected=std::move(gains.selected);doc.profile.totals=std::move(gains.totals);}
    // Reject duplicate fields, extra records, unsupported syntax and lossy
    // conversions (including a retired rule silently skipped by the v1 reader).
    check(encode(doc.id,doc.profile,doc.full,doc.role1)==bytes,"noncanonical role file");
    return doc;
}
inline std::string packed(const std::string& id,const Profile& p){
    auto bytes=encode(id,p,id==shared||!p.rows.empty());
    check(bytes.size()<=fileLimit,"profile too large");
    return bytes;
}
inline Profile combine(const Files& files){
    Profile p;
    for(auto& [id,bytes]:files){
        auto doc=decode(bytes);
        check(id==doc.id,"profile filename does not match scope");
        if(id==shared){p.totals=std::move(doc.profile.totals);p.selected=doc.profile.selected;p.mode=doc.profile.mode;p.masters=doc.profile.masters;}
        // Only automatic loading of an old local file infers defaults.
        // A deliberate import must reproduce even an all-100 sharing file.
        else if(!doc.role1||doc.profile.strengths(id)!=legacyStrengths)
            p.customGains.merge(doc.profile.customGains);
        for(auto& [key,row]:doc.profile.rows){
            row.localOnly=id==shared;row.fileOrdinal=key.second;
            placeRow(p,key,row);
        }
    }
    return p;
}
inline Files scan(const Path& dir,std::string* issue=nullptr){
    Files files;
    if(!std::filesystem::exists(dir))return files;
    auto attr=GetFileAttributesW(dir.c_str());
    check(attr!=INVALID_FILE_ATTRIBUTES&&(attr&FILE_ATTRIBUTE_DIRECTORY)&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),
          "invalid profiles directory");
    auto add=[&](const std::string& id){
        try{
            auto bytes=existing(file(dir,id));
            if(bytes.empty())return;
            if(issue)check(decode(bytes).id==id,"scope mismatch");
            files.emplace(id,std::move(bytes));
        }catch(const std::exception& ex){
            if(!issue)throw;
            *issue+=id+".txt: "+ex.what()+" ";
        }
    };
    add(shared);add("@custom");add("@mixed");
    for(auto& t:catalog::templates)add(t.id);
    return files;
}
// A durable write-ahead record holds the exact old and new bytes for the
// changed files only. Replay accepts either image and rejects a third one.
// Publish the migration receipt last, after reading back every destination.
inline constexpr auto pending=L"_pending",receipt=L"_migration.log";
struct Change {std::string before,after;};
using Batch=std::map<std::string,Change>;
inline std::string journal(const Batch& batch,const std::string& report){
    std::ostringstream out;
    out<<"WorldShapeKeys Batch 1\n"<<batch.size()<<" "<<report.size()<<"\n"<<report;
    for(auto& [id,c]:batch)
        out<<id<<" "<<c.before.size()<<" "<<c.after.size()<<"\n"<<c.before<<c.after;
    check(bool(out),"profile journal failed");
    return seal(out.str());
}
inline void checkReport(const std::string& report,const std::string& source={}){
    auto head=std::string("WorldShapeKeys Migration 1\n");
    if(!source.empty())head+="source profiles.txt "+std::to_string(source.size())+" bytes CRC32 "+std::to_string(checksum(source))+"\n";
    check(unseal(report).starts_with(head),"invalid migration receipt or changed legacy source");
}
inline void recover(const Path& dir){
    auto bytes=existing(dir/pending,transactionLimit);
    if(bytes.empty())return;
    std::istringstream in(unseal(bytes));
    std::string tag;size_t count{},size{};
    check(std::getline(in,tag)&&tag=="WorldShapeKeys Batch 1"&&in>>count>>size&&in.get()=='\n'&&
          count<=std::size(catalog::templates)+3,"invalid profile transaction");
    auto take=[&](size_t n){
        check(n<=fileLimit,"invalid profile transaction size");
        std::string s(n,'\0');check(bool(in.read(s.data(),n)),"truncated transaction");return s;
    };
    auto report=take(size);
    if(!report.empty()){
        auto source=read(dir.parent_path()/L"profiles.txt");
        checkReport(report,source);
        check(read(dir.parent_path()/L"profiles.txt.before-split.bak")==source,"missing migration backup");
        auto current=existing(dir/receipt);
        check(current.empty()||current==report,"migration receipt changed");
    }
    Batch batch;
    for(size_t i=0;i<count;++i){
        std::string id;size_t a{},b{};
        check(in>>id>>a>>b&&in.get()=='\n'&&known(id)&&!batch.contains(id),"invalid transaction entry");
        auto& change=batch[id];change={take(a),take(b)};
        check((!a||decode(change.before).id==id)&&decode(change.after).id==id,"invalid transaction scope");
        auto current=existing(file(dir,id));
        check(current==change.before||current==change.after,"external profile change during recovery");
    }
    check(journal(batch,report)==bytes,"invalid transaction trailer");
    for(auto& [id,c]:batch){
        auto path=file(dir,id);
        if(existing(path)!=c.after)publish(path,c.after,c.before);
    }
    for(auto& [id,c]:batch)check(read(file(dir,id))==c.after,"profile batch verification failed");
    if(!report.empty()&&existing(dir/receipt)!=report)publish(dir/receipt,report);
    check(read(dir/pending,transactionLimit)==bytes&&DeleteFileW((dir/pending).c_str()),"pending journal retained");
}
inline void transact(const Path& dir,const Files& before,const Files& after,const std::string& report={}){
    Batch batch;
    for(auto& [id,bytes]:after){
        auto i=before.find(id);
        if(i==before.end()||i->second!=bytes)batch[id]={i==before.end()?std::string{}:i->second,bytes};
    }
    if(batch.empty()&&report.empty())return;
    std::filesystem::create_directories(dir);
    check(scan(dir)==before,"profiles changed before save");
    // Upgrade a Role 1 file only on its first real edit. Preserve the original
    // outside the transaction so rollback is possible even after completion.
    for(auto& [id,c]:batch)if(id!=shared&&c.before.starts_with("WorldShapeKeys Role 1\n")){
        auto backup=file(dir,id);
        backup+=L".role1-"+std::to_wstring(checksum(c.before))+L".bak";
        if(!std::filesystem::exists(backup))publish(backup,c.before);
        check(read(backup)==c.before,"old role backup mismatch");
    }
    publish(dir/pending,journal(batch,report));
    recover(dir);
    check(scan(dir)==after,"profiles changed during save");
}
inline std::string legacyText(const Profile& p){
    std::ostringstream s;writeProfile(s,p,true,true);return s.str();
}
inline void migrate(const Path& legacy,const std::string& raw,const Profile& original,Files& files){
    auto dir=legacy.parent_path()/L"profiles";
    auto backup=legacy;backup+=L".before-split.bak";
    if(!std::filesystem::exists(backup))publish(backup,raw);
    check(read(backup)==raw&&read(legacy)==raw,"legacy profile or backup changed");
    auto parts=split(original);
    Files next=files;
    std::ostringstream log;
    log<<"WorldShapeKeys Migration 1\nsource profiles.txt "<<raw.size()<<" bytes CRC32 "<<checksum(raw)<<"\n"
       <<"backup profiles.txt.before-split.bak\n";
    // Before applying the precedence policy, reconstruct ALL legacy settings
    // from the exact bytes to be installed, including offline and parked rows.
    Files converted;
    for(auto& [id,p]:parts)converted[id]=packed(id,p);
    check(legacyText(combine(converted))==legacyText(original),"legacy profile round-trip mismatch");
    Profile retained;
    if(files.contains(shared))retained=decode(files.at(shared)).profile;
    auto retain=[&](const RowId& key,const RowSettings& row){
        for(auto& [k,r]:retained.rows)if(k.first==key.first&&
            (r.signature.empty()||row.signature.empty()?k==key:r.signature==row.signature))return false;
        placeRow(retained,key,row);return true;
    };
    if(parts.contains(shared)){
        if(!files.contains(shared))retained=parts.at(shared);
        else{
            // A preinstalled local file owns its mode and conflicting records.
            retained.masters.insert(original.masters.begin(),original.masters.end());
            for(auto& [key,row]:parts.at(shared).rows)retain(key,row);
        }
    }
    for(auto& [id,bytes]:converted){
        if(!files.contains(id)){
            next[id]=bytes;log<<"created "<<id<<".txt\n";continue;
        }
        log<<"conflict "<<id<<".txt: existing file takes precedence, original retained in backup\n";
        if(id==shared)continue;
        // A separately installed gains file must not erase existing pins or
        // bindings. Keep non-overlapping old rows local, without rewriting it.
        auto installed=decode(files.at(id));
        for(auto& [key,row]:parts.at(id).rows){
            bool overridden=std::any_of(installed.profile.rows.begin(),installed.profile.rows.end(),[&](auto& kv){
                return key.first==kv.first.first&&row.signature==kv.second.signature;
            });
            if(!overridden&&retain(key,row)){
                log<<"retained local mesh "<<id<<" "<<key.second<<"\n";
            }
        }
    }
    if(parts.contains(shared)||!retained.rows.empty()){
        next[shared]=packed(shared,retained);
        if(files.contains(shared)&&files.at(shared)!=next.at(shared)){
            auto prior=dir/L"_shared.txt.before-split.bak";
            if(!std::filesystem::exists(prior))publish(prior,files.at(shared));
            check(read(prior)==files.at(shared),"local compatibility backup conflict");
            log<<"merged local records, backup _shared.txt.before-split.bak\n";
        }
    }
    auto expected=combine(next);
    check(read(legacy)==raw,"legacy profile changed before migration");
    transact(dir,files,next,seal(log.str()));
    check(legacyText(combine(scan(dir)))==legacyText(expected),"migration read-back mismatch");
    files=std::move(next);
}
inline void load(const Path& legacy,Files& files,Profile& result){
    auto dir=legacy.parent_path()/L"profiles";
    // A verified receipt makes the split files authoritative, including
    // resets. Never merge the dormant legacy source again on startup.
    std::string issue;
    files=scan(dir,&issue);
    result=combine(files); // Healthy roles remain usable if another file is broken.
    if(!issue.empty())throw std::runtime_error(issue);
    auto raw=existing(legacy);
    if(!std::filesystem::exists(dir/receipt)&&!raw.empty()){
        std::istringstream in(raw);
        result=parseProfile(in); // Preserve the legacy view on migration I/O failure.
    }
    if(std::filesystem::exists(dir/pending)){
        recover(dir);
        files=scan(dir);
    }
    if(auto report=existing(dir/receipt);!report.empty()){
        result=combine(files);
        checkReport(report,raw);
        if(!raw.empty()){
            auto backup=legacy;backup+=L".before-split.bak";
            check(raw==read(backup),"legacy profile changed after migration");
        }
        return;
    }
    if(!raw.empty())migrate(legacy,raw,result,files);
    result=combine(files);
}
inline void save(const Path& legacy,Files& files,const Profile& before,const Profile& after){
    auto dir=legacy.parent_path()/L"profiles";
    check(!std::filesystem::exists(dir/pending)&&scan(dir)==files,"profile files changed; restart to reload");
    if(std::filesystem::exists(legacy)){
        checkReport(read(dir/receipt),read(legacy));
        check(read(legacy)==read(legacy.wstring()+L".before-split.bak"),"legacy file modified");
    }
    auto old=split(before),now=split(after);
    Files next=files;
    // Write an explicit default for an existing, cleared scope. Never create
    // empty files for templates which have never had a saved adjustment.
    for(auto& [id,_]:old)now.try_emplace(id);
    for(auto& [id,part]:now){
        auto bytes=packed(id,part);
        if(!old.contains(id)||bytes!=packed(id,old.at(id)))next[id]=std::move(bytes);
    }
    combine(next);
    transact(dir,files,next);
    files=std::move(next);
}
// A default synthesized by outfitDefaults is not a selection when two
// installed profiles have records for the same mesh. Keep both parked
// until the player chooses, instead of saving a third, unreachable row.
struct ChoiceRequired : std::runtime_error {
    ChoiceRequired():std::runtime_error("select a profile for this mesh first"){}
};
inline bool needsChoice(const Profile& active,const EquippedRow& row){
    if(!row.mesh->relative)return false; // Absolute times follow the selected model.
    auto choice=active.selected.find({row.id.first,row.signature});
    if(choice!=active.selected.end()){
        auto live=active.rows.find(row.id);
        if(live==active.rows.end()||live->second.character!=choice->second)return true;
    }
    for(auto it=active.rows.lower_bound({row.id.first,65536});it!=active.rows.end()&&it->first.first==row.id.first;++it){
        if(it->second.signature==row.signature&&
           (choice==active.selected.end()||choice->second==it->second.character))return true;
    }
    return false;
}
inline bool needsChoice(const Profile& active,const Outfit& outfit){
    return std::any_of(outfit.rows.begin(),outfit.rows.end(),[&](auto& row){return needsChoice(active,row);});
}
// Switching templates on one mesh never converts the old role's manual pins
// into the new one's. Retain the old record for a later explicit switch back.
inline void selectRole(Profile& p,const EquippedRow& row,int next,const Control& control,bool automatic){
    const std::string id=catalog::templates[next].id;
    if(!p.rows.contains(row.id)){
        // Two independently installed files can both target this same mesh.
        // Resolve only an explicit choice and restore its exact record.
        auto match=p.rows.end();
        bool competing=p.selected.contains({row.id.first,row.signature});
        for(auto it=p.rows.begin();it!=p.rows.end();++it){
            if(it->first.first!=row.id.first||it->second.signature!=row.signature)continue;
            competing=true;
            if(it->second.character!=id)continue;
            if(match!=p.rows.end())return;
            match=it;
        }
        if(competing)p.selected[{row.id.first,row.signature}]=id;
        if(match!=p.rows.end()){
            auto node=p.rows.extract(match);node.key()=row.id;p.rows.insert(std::move(node));
            return;
        }
    }
    auto& r=p.rows[row.id];
    if(!r.character.empty()&&r.character!=id){
        p.selected[{row.id.first,row.signature}]=id;
        auto found=std::find_if(p.rows.begin(),p.rows.end(),[&](auto& kv){
            return kv.first.first==row.id.first&&kv.second.signature==row.signature&&kv.second.character==id;
        });
        if(found!=p.rows.end()){
            std::swap(found->second,r);
            return;
        }
        if(!r.fileOrdinal)r.fileOrdinal=row.id.second;
        placeRow(p,row.id,r);
        r={};
    }
    r.signature=row.signature;
    if(!automatic||assignedTemplate(&r,row.matches)!=next)applyCharacter(r,row.matches,next,control);
}
inline Document share(const Profile& active,const Outfit& outfit,bool full){
    auto& id=active.blinkScope;
    check(known(id)&&id!=shared&&!outfit.rows.empty(),"no active role");
    Document doc{id,full};
    doc.profile.customGains.emplace(id,active.strengths(id));
    if(full){
        check(catalog::templateIndex(id)>=0,"mixed and custom profiles share strengths only");
        if(needsChoice(active,outfit))throw ChoiceRequired{};
        std::set<Profile::Identity> identities;
        for(auto& row:outfit.rows){
            auto it=active.rows.find(row.id);
            if(it==active.rows.end()||!owns(it->second,id)||it->second.signature!=row.signature)continue;
            check(identities.emplace(row.id.first,row.signature).second,"ambiguous export mesh");
            check(keysFit(it->second,row),"stale key in active profile");
            doc.profile.rows.emplace(row.id,it->second);
        }
        check(!doc.profile.rows.empty(),"no verified role meshes");
    }
    return doc;
}
// Validate the entire file against one immutable view before presenting the
// confirmation. Do not remap by ordinal alone or accept partial matches.
inline Profile preview(const Profile& edits,const Profile& active,const Outfit& outfit,const Document& doc){
    check(doc.id==active.blinkScope&&doc.id!=shared&&known(doc.id)&&!outfit.rows.empty(),"wrong profile");
    auto result=edits;
    result.customGains[doc.id]=doc.profile.strengths(doc.id);
    if(!doc.full){check(doc.profile.rows.empty(),"unexpected mesh");return result;}
    check(catalog::templateIndex(doc.id)>=0&&!doc.profile.rows.empty(),"unowned role");
    if(needsChoice(active,outfit))throw ChoiceRequired{};
    alignRows(result,outfit);
    alignTimes(result,outfit,doc.id);
    std::set<RowId> matched;
    for(auto& [key,imported]:doc.profile.rows){
        check(owns(imported,doc.id),"foreign profile row");
        const EquippedRow* target=nullptr;
        for(auto& r:outfit.rows)if(r.id.first==key.first&&r.signature==imported.signature){
            check(!target,"ambiguous mesh");target=&r;
        }
        check(target&&matched.insert(target->id).second&&keysFit(imported,*target),"wrong model or key");
        auto live=active.rows.find(target->id);
        if(live==active.rows.end())check(!target->mesh->relative&&modelHasRole(active,outfit,*target),"unowned time");
        else check(owns(live->second,doc.id)&&live->second.signature==target->signature,
                   "different or unconfirmed mesh owner");
        auto& dest=result.rows[target->id];auto ordinal=dest.fileOrdinal;
        dest=imported;dest.fileOrdinal=ordinal;
    }
    return result;
}
} // namespace roles
