#pragma once
#include <dxgi1_4.h>
#include <cstdint>
#include <memory>
#include <vector>

namespace sks::overlay {
inline bool supported(DXGI_FORMAT fmt){
    return fmt==DXGI_FORMAT_R8G8B8A8_UNORM||fmt==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||
        fmt==DXGI_FORMAT_B8G8R8A8_UNORM||fmt==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||
        fmt==DXGI_FORMAT_R10G10B10A2_UNORM;
}
inline bool fits(UINT w,UINT h,UINT x,UINT y,UINT screenW,UINT screenH){
    return w&&h&&w<=2048&&h<=2048&&w<=screenW&&h<=screenH&&x<=screenW-w&&y<=screenH-h;
}
// Immutable snapshots. Convert the opaque GDI canvas on the producer threads.
struct Tile {
    UINT w,h,x,y;
    DXGI_FORMAT format;
    std::vector<uint32_t> data;
    Tile(const void* src,UINT width,UINT height,UINT left,UINT top,DXGI_FORMAT fmt):
        w(width),h(height),x(left),y(top),format(fmt),data(size_t(w)*h){
        auto from=static_cast<const uint32_t*>(src);
        for(auto& out:data){
            auto argb=*from++;
            if(fmt==DXGI_FORMAT_R10G10B10A2_UNORM){
                auto expand=[](UINT n){return ((n&255)<<2)|((n&255)>>6);};
                out=0xc0000000u|expand(argb>>16)|(expand(argb>>8)<<10)|(expand(argb)<<20);
            }else if(fmt==DXGI_FORMAT_R8G8B8A8_UNORM||fmt==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
                out=0xff000000u|((argb&255)<<16)|(argb&0xff00)|((argb>>16)&255);
            else out=argb|0xff000000u;
        }
    }
    UINT pitch()const{return (4*w+255)&~255u;}
    UINT bytes()const{return (pitch()*h+511)&~511u;}
};
}
