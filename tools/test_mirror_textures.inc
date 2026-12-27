// Synthetic TEX v16 headers, no game data or graphics device.
void mirrorTextureTest(const fs::path& out){
    using namespace sks::mirror;
    auto header=[](unsigned size,unsigned levels,unsigned format,unsigned type=2,unsigned layers=1,unsigned depth=1){
        Bytes bytes(184+8*layers*levels);
        put(bytes,0,5784916u);put(bytes,4,16u);put(bytes,16,type);
        put(bytes,20,levels);put(bytes,24,size);put(bytes,28,size);
        put(bytes,32,layers);put(bytes,36,format);put(bytes,40,depth);
        return bytes;
    };
    const auto color=TexInfo::parse(header(4096,13,31),2);
    const auto fixed=TexInfo::parse(header(1024,1,2),2);
    const auto fp=TexInfo::parse(header(512,10,2),2);
    const auto volume=TexInfo::parse(header(4,3,2,3,1,128),3);
    check(color.cost(0,true)==2*color.cost(0,false)&&color.bytes(12)==16,"sRGB and BC tail");
    check(fp.cost(0,true)==fp.cost(0,false)+fp.cost(1,false)&&fp.cost(1,true)==fp.cost(1,false),"WARP float views");
    check(volume.cost(0,false)==8*(16*128+4*64+32),"volume mip bytes");
    check(TexInfo::parse(header(4,3,31,6,6),6).cost(0,true)==6*3*16,"cube face accounting");
    for(bool warp:{false,true}){
        TexturePlan plan;
        int reads=0;
        for(int i=0;i<163;i++){
            const auto path=std::to_string(i);
            auto inspect=[&]{++reads;return i>=155?fixed:color;};
            plan.add(path,2,i<48,i<20,i%5==0,warp,inspect);
            plan.add(path,2,false,false,false,warp,inspect);
        }
        plan.add("direction",3,false,false,true,warp,[&]{return volume;});
        check(reads==163&&plan.total>textureBudget,"unique texture requests");
        plan.fit(warp);
        uint64_t bytes=0;
        for(auto& [key,r]:plan.images){
            check(r.size==r.tex.cost(r.first,warp)&&r.size&&r.error.empty(),"complete material coverage");
            bytes+=r.size;
        }
        check(bytes==plan.total&&bytes<=textureBudget&&plan.reduced&&!plan.omitted,"bounded outfit");
        check(plan.images.at({"0",2}).first<plan.images.at({"21",2}).first,"visible morph priority");
        check(plan.images.at({"162",2}).first==0,"single-level data");
    }
    TexturePlan tiny;
    tiny.add("base",2,true,true,true,false,[&]{return color;});
    tiny.add("oversize",2,false,false,false,false,[&]{return TexInfo::parse(header(8192,1,2),2);});
    tiny.fit(false);
    check(tiny.total==color.cost(0,false)&&!tiny.reduced&&tiny.omitted==1,"isolate oversized map");
    const auto path=out/L"synthetic-mirror.tex";
    auto data=header(4,2,31);data.resize(232);
    auto loadTex=[&]{
        std::ofstream(path,std::ios::binary).write(reinterpret_cast<const char*>(data.data()),data.size());
        return TextureFile(path,2).info;
    };
    put(data,184,uint64_t{200});put(data,192,uint64_t{216});
    check(loadTex().cost(0,false)==32,"two valid mips");
    put(data,192,uint64_t{201});rejects(loadTex,"TEX mip range");
    put(data,192,UINT64_MAX);rejects(loadTex,"TEX mip range");
    put(data,192,uint64_t{216});data.pop_back();rejects(loadTex,"TEX mip range");
    std::cout<<"PASS mirror whole-outfit texture budget, WARP, duplicate references and mip bounds\n";
}
