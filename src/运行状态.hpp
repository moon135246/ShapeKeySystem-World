#pragma once
#include "形态模型.hpp"
#include <list>
#include <memory>
namespace sks {
struct Retry {
    uint64_t due=0;unsigned failures=0;
    void fail(uint64_t now){due=now+std::min<uint64_t>(2000,50ull<<std::min(failures,6u));if(failures<30)++failures;}
    bool ready(uint64_t now)const{return now>=due;}
    void clear(){*this={};}
};
struct Visibility {
    uint64_t lost=0;
    bool missing(uint64_t now,bool definite){
        if(!lost)lost=now;
        return now-lost>=(definite?100:500);
    }
    void seen(){lost=0;}
};
struct FileStamp {
    uintmax_t size=0;std::filesystem::file_time_type modified{};
    bool operator==(const FileStamp&) const=default;
};
inline FileStamp stampOf(const std::filesystem::path& path){
    if(!std::filesystem::is_regular_file(path))return {};
    return {std::filesystem::file_size(path),std::filesystem::last_write_time(path)};
}
struct ModelCache {
    struct Item {Bytes source;std::shared_ptr<Model> model;size_t cost;bool masked{};};
    std::list<Item> items;
    size_t total=0,limit=96ull<<20,capacity=6;
    std::shared_ptr<Model> reload(const std::filesystem::path& file,bool maskedNpc=false){
        // Re-read even for identical name, size and timestamp on resource change or explicit refresh.
        return loadBytes(maskedNpc,readModelFile(file));
    }
    std::shared_ptr<Model> loadBytes(bool maskedNpc,Bytes bytes){
        // The caller owns each path's stamp and NPC authentication. Only
        // identical decoder inputs share an immutable model and one LRU slot.
        for(auto i=items.begin();i!=items.end();++i)if(i->masked==maskedNpc&&i->source==bytes){
            items.splice(items.begin(),items,i);
            return items.front().model;
        }
        auto model=std::make_shared<Model>(decodeModel(bytes,maskedNpc));
        if(model->meshes.empty())return {};
        size_t cost=bytes.capacity()+model->meshes.capacity()*sizeof(Mesh);
        for(const auto& m:model->meshes){
            cost+=m.triangles.capacity()*sizeof(uint16_t)+m.neutral.capacity()+m.keys.capacity()*sizeof(Key)+m.masks.capacity()*sizeof(std::vector<float>);
            for(auto& k:m.keys)cost+=k.rows.capacity()*sizeof(Delta)+k.normals.capacity()*sizeof(NormalTarget)+k.name.capacity();
            for(auto& v:m.masks)cost+=v.capacity()*sizeof(float);
        }
        if(cost<=limit&&capacity){
            while(!items.empty()&&(total+cost>limit||items.size()>=capacity)){total-=items.back().cost;items.pop_back();}
            items.push_front({std::move(bytes),model,cost,maskedNpc});total+=cost;
        }
        return model;
    }
};
inline float holdStrength(bool same,int64_t ageMs){
    // Only a dropout is faded. Valid samples, including fast blinks, pass unfiltered.
    if(!same||ageMs<0)return 0;
    return std::clamp((240.f-float(ageMs))/140.f,0.f,1.f);
}
}
