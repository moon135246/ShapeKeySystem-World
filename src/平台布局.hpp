#pragma once
#include <algorithm>

namespace sks::platform {
// Sizes are relative to the Hub's actual child rectangle. Hub Compact,
// sidebar search, user resizing and per-monitor scaling all change this
// rectangle independently of the game's client and its DPI.
struct Geometry {
    static constexpr int minimumDpi=82, minWidth=624, minHeight=442, advancedSpace=166;
    int scale=96,width=minWidth,height=minHeight,cut=211,bodyEnd=303;
    int faceSize=150,faceX=31,faceY=101,weightY=310,footerY=370,advancedY=408;
    int right() const {return width-15;}
    int keyX() const {return cut+14;}
    bool narrowHeader() const {return right()-keyX()<448;}
    int nameX() const {return keyX()+(narrowHeader()?54:78);}
    int pixels(int v) const {return MulDiv(v,scale,96);}
    static Geometry measure(int w,int h,bool open,bool diagnostics=false) {
        Geometry a;
        const int extra=open?(diagnostics?98:advancedSpace):0;
        const int needed=minHeight+extra;
        a.scale=std::clamp(std::min(w*96/minWidth,h*96/needed),minimumDpi,336);
        a.width=std::max(minWidth,w*96/a.scale);
        a.height=std::max(needed,h*96/a.scale);
        a.advancedY=a.height-extra;
        a.footerY=a.advancedY-38;
        a.weightY=a.footerY-60;
        a.bodyEnd=a.weightY-8;
        const int zoneBottom=a.bodyEnd-51;
        const int zoneHeight=zoneBottom-132;
        a.cut=std::clamp(std::min(a.width*31/100,zoneHeight*118/100+31),203,338);
        a.faceSize=std::min(zoneHeight*92/100,(a.cut-28)*85/100);
        a.faceX=(a.cut-a.faceSize+2)/2;
        a.faceY=132+(zoneHeight-a.faceSize)/2;
        return a;
    }
};
}
