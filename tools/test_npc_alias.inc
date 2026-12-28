// SPDX-License-Identifier: GPL-3.0-only
// World Makeover masks only the index count in each hidden MOD3 row.
void npcAliasTest(const fs::path& out){
    auto root=out/"npc-cache";
    auto write=[](const fs::path& file,const Bytes& data){
        fs::create_directories(file.parent_path());
        std::ofstream f(file,std::ios::binary);
        if(!data.empty())f.write(reinterpret_cast<const char*>(data.data()),data.size());
        check(bool(f),"write private NPC fixture");
    };
    Bytes raw(288);
    put(raw,0,0x444f4du);put(raw,4,uint16_t(237));put(raw,8,uint16_t(2));
    put(raw,72,uint64_t(112));put(raw,80,uint64_t(272));
    put(raw,144,12u);put(raw,224,6u);
    auto copy=raw;put(copy,144,0u);
    const auto digest=npc::hash(copy.data(),copy.size());
    for(bool loose:{false,true}){
        auto native=root/(loose?"loose":"packed");
        auto path=npc::pathOf(loose?'f':'m',"pl128_0000",loose?0:2);
        auto material=native/(path+".mrl3");
        write(native/(path+".mod3"),raw);
        write(native/(npc::pathOf('f',"pl001_0000",2)+".mod3"),raw);
        Bytes bytes;
        if(loose){
            bytes.assign(16385,0x80);bytes.back()=3;
            write(material,bytes);
        }
        auto stamp=stampOf(material);
        auto publish=[&](uint64_t h,const Bytes& model){
            std::ostringstream key;key<<npc::prefix<<std::hex<<std::setfill('0')<<std::setw(16)
                <<npc::hash(path.data(),path.size(),h);
            write(native/(key.str()+".mod3"),model);
            return key.str();
        };
        int64_t ticks=stamp.modified.time_since_epoch().count();
        auto legacy=publish(npc::hash(&ticks,sizeof ticks,digest),copy);
        auto current=publish(npc::hash(bytes.data(),bytes.size(),digest),copy);
        for(auto& alias:{legacy,current}){
            auto file=npc::resolveFile(native,alias);
            check(file.path==path&&file.alias==alias&&file.digest==digest&&file.current(native),"NPC cache identity");
        }
        auto bad=copy;bad.back()^=1;
        auto wrong=publish(npc::hash(bytes.data(),bytes.size(),npc::hash(bad.data(),bad.size())),bad);
        check(npc::resolveFile(native,wrong).path.empty(),"non-mask changes must fail even with matching name");
        if(loose){
            fs::last_write_time(material,stamp.modified+std::chrono::seconds(5));
            check(npc::resolveFile(native,current).path==path&&npc::resolveFile(native,legacy).path.empty(),
                  "content alias survives timestamp-only change");
            bytes.back()^=1;write(material,bytes);fs::last_write_time(material,stamp.modified);
            check(npc::resolveFile(native,current).path.empty(),"same size and time with changed material");
            auto next=publish(npc::hash(bytes.data(),bytes.size(),digest),copy);
            check(npc::resolveFile(native,next).path==path,"updated material alias");
            write(material,{});
            check(npc::resolveFile(native,next).path.empty(),"truncated material");
            auto packed=publish(digest,copy);
            check(npc::resolveFile(native,packed).path.empty(),"empty loose material must not pass as packed");
        }
    }
    std::cout<<"PASS NPC masked MOD3, legacy and content names, packed and loose MRL3, stale material and non-mask rejection\n";
}
