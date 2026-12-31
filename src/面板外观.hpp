#pragma once
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include "界面语言.hpp"

namespace sks::skin {
// Day uses Hub's paper, ink, cobalt, caption and rule colours.
struct Palette {
    COLORREF bg,header,card,field,raised,edge,rule,ink,muted,soft,brass,ochre,jade,active;
};
inline constexpr Palette night{
    RGB(28,44,54),RGB(43,62,72),RGB(38,56,66),RGB(25,42,53),
    RGB(34,52,62),RGB(82,97,104),RGB(57,77,87),RGB(247,243,231),
    RGB(181,196,202),RGB(151,171,180),RGB(236,200,135),
    RGB(105,90,66),RGB(160,211,194),RGB(82,76,61)};
inline constexpr Palette day{
    RGB(246,248,253),RGB(236,242,252),RGB(236,242,252),RGB(255,255,255),
    RGB(255,255,255),RGB(171,191,221),RGB(201,211,229),RGB(11,19,33),
    RGB(82,98,122),RGB(91,110,140),RGB(16,61,214),
    RGB(152,175,223),RGB(0,107,102),RGB(220,231,255)};
inline const Palette& colors(bool light){return light?day:night;}
inline const Palette& panelColors(){return colors(appearance.panelLight());}
inline COLORREF outsideInk(){return appearance.panelLight()?RGB(175,73,9):RGB(255,176,97);}
inline COLORREF outsideTrack(){return appearance.panelLight()?RGB(245,193,149):RGB(139,85,51);}
inline Gdiplus::Color rgb(COLORREF color){return Gdiplus::Color(GetRValue(color),GetGValue(color),GetBValue(color));}
inline void fill(HDC dc,RECT area,COLORREF color){
    SetDCBrushColor(dc,color);FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void border(HDC dc,RECT r,COLORREF color){
    SetDCBrushColor(dc,color);FrameRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void line(HDC dc,int x1,int y1,int x2,int y2,COLORREF color){
    auto old=SelectObject(dc,GetStockObject(DC_PEN));SetDCPenColor(dc,color);
    MoveToEx(dc,x1,y1,nullptr);LineTo(dc,x2,y2);SelectObject(dc,old);
}
inline void type(HDC dc,RECT r,std::wstring_view text,HFONT font,COLORREF color,UINT align=DT_LEFT){
    auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    DrawTextW(dc,text.data(),int(text.size()),&r,align|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    SelectObject(dc,old);
}
inline void dot(HDC dc,int x,int y,int radius,COLORREF color){
    auto pen=SelectObject(dc,GetStockObject(NULL_PEN)),brush=SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,color);Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
    SelectObject(dc,brush);SelectObject(dc,pen);
}
constexpr int categoryForZone[]={3,2,7,4};
constexpr const wchar_t* zoneLabels[]={L"眉部",L"眼部",L"鼻颊",L"口部"};
inline int zoneForCategory(int category){
    for(int i=0;i<4;++i)if(categoryForZone[i]==category)return i;
    return -1;
}
// All coordinates refer to the 1254px square pl106 ink asset.
inline int hitZone(RECT r,int x,int y){
    if(!PtInRect(&r,{x,y}))return -1;
    float u=(x-r.left)*1254.f/(r.right-r.left),v=(y-r.top)*1254.f/(r.bottom-r.top);
    struct Area {int zone;float x,y,rx,ry;};
    constexpr Area zones[]={{0,497,796,83,29},{0,757,796,83,29},
        {1,494,865,95,42},{1,760,865,95,42},{3,627,1022,72,35},
        {2,496,945,66,39},{2,627,962,49,32},{2,758,945,66,39}};
    for(auto a:zones){float dx=(u-a.x)/a.rx,dy=(v-a.y)/a.ry;if(dx*dx+dy*dy<=1)return a.zone;}
    return -1;
}
struct Portrait {
    std::array<IStream*,2> streams{};
    std::array<std::unique_ptr<Gdiplus::Bitmap>,2> layers;
    // Tint the supplied transparent pl106 ink in memory once. Keep the
    // original bitmap and antialiasing for the classic palette.
    std::array<std::unique_ptr<Gdiplus::Bitmap>,2> paper;
    void preparePaper(int i){
        using namespace Gdiplus;
        auto& image=layers[i];
        if(!image||image->GetWidth()!=1254||image->GetHeight()!=1254)return;
        auto copy=std::make_unique<Bitmap>(1254,1254,PixelFormat32bppPARGB);
        BitmapData source{},target{};Rect bounds(0,0,1254,1254);
        if(image->LockBits(&bounds,ImageLockModeRead,PixelFormat32bppARGB,&source)!=Ok)return;
        if(copy->LockBits(&bounds,ImageLockModeWrite,PixelFormat32bppPARGB,&target)!=Ok){
            image->UnlockBits(&source);return;
        }
        for(int y=0;y<1254;y++){
            auto in=static_cast<BYTE*>(source.Scan0)+y*source.Stride;
            auto out=static_cast<BYTE*>(target.Scan0)+y*target.Stride;
            for(int x=0;x<1254;x++,in+=4,out+=4){
                const unsigned alpha=in[3];
                if(!alpha){memset(out,0,4);continue;}
                const bool eye=i==1&&in[2]>222&&in[2]>in[0]+90;
                const bool ornament=in[2]>in[0]+30;
                COLORREF c=eye?RGB(8,57,233):ornament?RGB(60,104,188):RGB(19,38,72);
                out[0]=BYTE((GetBValue(c)*alpha+127)/255);
                out[1]=BYTE((GetGValue(c)*alpha+127)/255);
                out[2]=BYTE((GetRValue(c)*alpha+127)/255);
                out[3]=BYTE(alpha);
            }
        }
        image->UnlockBits(&source);
        if(copy->UnlockBits(&target)==Ok)paper[i]=std::move(copy);
    }
    void load(HMODULE module){
        for(int i=0;i<int(layers.size());++i){
            auto r=FindResourceW(module,MAKEINTRESOURCEW(201+i),MAKEINTRESOURCEW(10) /* RT_RCDATA */);if(!r)continue;
            auto bytes=static_cast<const BYTE*>(LockResource(LoadResource(module,r)));
            if(!bytes)continue;
            streams[i]=SHCreateMemStream(bytes,SizeofResource(module,r));if(!streams[i])continue;
            layers[i].reset(Gdiplus::Bitmap::FromStream(streams[i],FALSE));
            preparePaper(i);
        }
    }
    ~Portrait(){for(auto& image:layers)image.reset();for(auto s:streams)if(s)s->Release();}
    void draw(HDC dc,RECT area,int selected,int hover) const{
        using namespace Gdiplus;
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        int zone=hover>=0?hover:selected;
        bool light=appearance.panelLight();
        auto index=zone==1&&layers[1]?1:0;
        const auto& face=light&&paper[index]?paper[index]:layers[index];
        if(face)g.DrawImage(face.get(),Rect(area.left,area.top,area.right-area.left,area.bottom-area.top));
        g.TranslateTransform(float(area.left),float(area.top));
        g.ScaleTransform((area.right-area.left)/1254.f,(area.bottom-area.top)/1254.f);
        Pen amber(light?Color(255,12,58,229):Color(255,255,201,101),light?12.f:9.f);
        amber.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        SolidBrush wash(light?Color(118,44,100,247):Color(78,244,166,65));
        if(zone==0){
            g.DrawBezier(&amber,435,784,471,781,529,799,555,811);
            g.DrawBezier(&amber,819,784,783,781,725,799,699,811);
        }else if(zone==2){
            g.FillEllipse(&wash,456,922,83,36);g.FillEllipse(&wash,715,922,83,36);
            g.DrawLine(&amber,628,957,628,973);
        }else if(zone==3){
            g.FillEllipse(&wash,597,1013,64,18);
            g.DrawBezier(&amber,600,1017,615,1029,643,1031,657,1017);
        }
    }
};
}

#include "浅色绘制.hpp"
