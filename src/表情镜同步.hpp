#pragma once
#include "全身镜姿态.hpp"
#include <atomic>
#include <memory>

namespace sks::mirror {
enum class Mode {Automatic,Manual,Paused,Motion,Waiting};
using Points=std::vector<Vec3>;
struct ShapePose {
    std::shared_ptr<const Points> points;
    uint64_t epoch{},verified{};
    std::shared_ptr<const std::vector<uint64_t>> shading;
};
struct Frame {
    uint64_t serial{},generation{},revision{},created{};
    Mode mode{};
    Body body;
    std::vector<ShapePose> shapes;
    float left{},right{},jaw{};
    bool eyeAndMouth=false;
    bool sameOutfit(const Frame& other)const{
        return body.outfit==other.body.outfit&&generation==other.generation&&
            std::ranges::equal(shapes,other.shapes,[](const auto& a,const auto& b){return a.epoch==b.epoch;});
    }
    bool audited()const{
        return std::any_of(shapes.begin(),shapes.end(),[](auto& s){return s.verified!=0;});
    }
};
struct Link {
    std::atomic<bool> stop=false,lightsWanted=true,suspended=false;
    std::atomic<HWND> window=nullptr;
    std::atomic<uint64_t> heartbeat=0;
    std::atomic<std::shared_ptr<const Frame>> latest;
    // A stalled producer cannot keep the last expression on screen indefinitely.
    std::shared_ptr<const Frame> read(uint64_t now) const {
        auto snapshot=latest.load();
        const auto tick=heartbeat.load();
        return now>tick+350 || stop.load()?nullptr:snapshot;
    }
};
inline std::atomic<std::shared_ptr<Link>> active;
inline std::atomic<bool> wanted=false;
inline bool showing(){return wanted.load();}
inline void invalidate() noexcept {
    if(wanted.load())if(auto link=active.load())link->latest.store({});
}
inline std::shared_ptr<const Points> positions(const Bytes& bytes,unsigned stride){
    check(stride>=12&&!bytes.empty()&&bytes.size()%stride==0&&bytes.size()/stride<=65535,"invalid position stream");
    auto out=std::make_shared<Points>(bytes.size()/stride);
    for(size_t i=0;i<out->size();++i)memcpy((*out)[i].data(),bytes.data()+i*stride,12);
    return out;
}
inline std::shared_ptr<const std::vector<uint64_t>> shadingStream(const Bytes& bytes,unsigned stride){
    check(stride>=20&&bytes.size()%stride==0&&bytes.size()/stride<=65535,"invalid normal stream");
    auto out=std::make_shared<std::vector<uint64_t>>(bytes.size()/stride);
    for(size_t i=0;i<out->size();++i)memcpy(&(*out)[i],bytes.data()+i*stride+12,8);
    return out;
}
inline uint32_t shadingCRC(const std::vector<uint64_t>& data){
    return crc32({reinterpret_cast<const uint8_t*>(data.data()),data.size()*sizeof(uint64_t)});
}
inline uint32_t positionsCRC(const Points& points){
    return crc32({reinterpret_cast<const uint8_t*>(points.data()),points.size()*sizeof(Vec3)});
}
struct Publisher {
    uint64_t serial{};
    // Positions and shading are immutable and shared across consecutive frames until the next
    // completed upload. Repeated skeleton/lighting updates never re-evaluate keys.
    void push(Link& link,std::vector<ShapePose> shapes,const std::array<float,3>* values,
              uint64_t generation,uint64_t revision,Mode mode,Body&& body) {
        if(link.stop.load()||!body.outfit||shapes.size()!=body.outfit->keyed.size()){
            link.latest.store({});return;
        }
        for(size_t i=0;i<shapes.size();i++){
            const auto& shape=shapes[i];
            const auto& k=body.outfit->keyed[i];
            if(k.slot>=slots||k.row>=body.outfit->pieces[k.slot].rows||!shape.points||
               shape.points->size()!=k.vertices||!k.vertices||
               (k.dynamicNormals&&(!shape.shading||shape.shading->size()!=k.vertices))){
                link.latest.store({});return;
            }
        }
        auto next=std::make_shared<Frame>();
        const auto now=GetTickCount64();
        next->serial=++serial;next->created=now;next->generation=generation;
        next->mode=mode;next->revision=revision;next->shapes=std::move(shapes);
        if(values){
            next->eyeAndMouth=true;
            next->left=(*values)[0];next->right=(*values)[1];next->jaw=(*values)[2];
        }
        next->body=std::move(body);
        link.latest.store(std::move(next));link.heartbeat.store(now);
    }
};
void toggle(HWND game,HWND panel,int dpi,const std::filesystem::path& folder);
}
