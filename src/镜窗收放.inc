// Session-local chrome. The mirror and the GPU viewport keep the same physical
// pixels. In the folded window only the two 1 px hairlines surround the scene.
static constexpr int foldAction=11;
static_assert(std::size(buttons)==foldAction);
bool compact=false, tabDown=false, showHint=false;
DWORD unfoldedAt=0;
POINT releaseScreen{};
bool repeatedReveal(POINT point) const {
    if(compact||!unfoldedAt||DWORD(GetMessageTime())-unfoldedAt>GetDoubleClickTime())return false;
    if(!ClientToScreen(hwnd,&point))return false;
    return std::abs(point.x-releaseScreen.x)<=GetSystemMetrics(SM_CXDOUBLECLK)&&
           std::abs(point.y-releaseScreen.y)<=GetSystemMetrics(SM_CYDOUBLECLK);
}
bool overTab() const { return hot==foldAction&&!moving; }
int inset() const {return compact?1:px(top);}
int sceneHeight() const {return px(end)-px(top);}
int height() const {return compact?sceneHeight()+2:px(H);}
RECT viewport() const {return {px(1),inset(),px(W-1),inset()+sceneHeight()};}
RECT tabRect() const {
    if(!compact)return rect(348,8,32,34);
    // When the small pin unfolds its caption, the entire visible extension
    // can be pressed or dragged. The unpainted area stays part of the scene.
    return showHint&&overTab()?rect(240,0,147,29):rect(341,0,46,29);
}
bool inPicture(POINT p) const {
    auto r=viewport(),t=tabRect();
    return PtInRect(&r,p)&&!PtInRect(&t,p);
}
static int bounded(int v,int low,int upperEdge,int size) {
    return std::clamp(v,low,std::max(low,upperEdge-size));
}
static RECT workFor(HWND w){
    MONITORINFO m{sizeof(m)};
    if(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&m))return m.rcWork;
    RECT r{};SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0);return r;
}
void fold(){
    RECT win{};
    if(!GetWindowRect(hwnd,&win)||moving||drag||tabDown)return;
    const RECT work=workFor(hwnd);
    const int sceneY=win.top+inset();
    compact=!compact;
    int x=bounded(win.left,work.left,work.right,px(W));
    int y=bounded(sceneY-inset(),work.top,work.bottom,height());
    hot=-1;showHint=false;
    if(!SetWindowPos(hwnd,nullptr,x,y,px(W),height(),
                     SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOCOPYBITS))
        compact=!compact;
    redraw();
}
void beginMove(bool fromTab) {
    if(!GetWindowRect(hwnd,&startRect)||!GetCursorPos(&pointer))return;
    workArea=workFor(hwnd);
    tabDown=fromTab;moving=!fromTab;
    if(!fromTab)showHint=false;
    SetCapture(hwnd);
    if(GetCapture()!=hwnd)moving=tabDown=false;
    InvalidateRect(hwnd,nullptr,FALSE);
}
void moveWindow(POINT screen){
    int dx=screen.x-pointer.x,dy=screen.y-pointer.y;
    if(tabDown){
        if(std::abs(dx)<std::max(4,px(4))&&std::abs(dy)<std::max(4,px(4)))return;
        // A pull on the tab replaces the missing title bar. Releasing it must
        // not activate the button, even if the cursor comes back to its origin.
        tabDown=false;moving=true;hot=-1;showHint=false;
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    int x=bounded(startRect.left+dx,workArea.left,workArea.right,px(W));
    int y=bounded(startRect.top+dy,workArea.top,workArea.bottom,height());
    SetWindowPos(hwnd,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER);
}
void endDrag(){
    tabDown=moving=drag=pan=false;
    if(GetCapture()==hwnd)ReleaseCapture();
}
void drawFold(HDC dc){
    using namespace Gdiplus;
    const auto& tone=skin::colors(light);
    const bool hover=overTab()||tabDown, hint=overTab()&&showHint;
    const REAL s=REAL(dpi)/96.f;
    const REAL mid=364.f;
    // Pin the chevron to the same horizontal axis in both states. A short
    // clipped lip follows the palette and leaves the centre of the dial clear.
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.ScaleTransform(s,s);
        auto glass=[](BYTE a,COLORREF c){return Color(a,GetRValue(c),GetGValue(c),GetBValue(c));};
        auto tag=[&](REAL x1,REAL x2,REAL y,REAL bottom,bool active){
            const PointF path[]={{x1,y},{x1+4.f,bottom-4.f},{x1+8.f,bottom},
                                 {x2-8.f,bottom},{x2-4.f,bottom-4.f},{x2,y}};
            SolidBrush fill(glass(active?246:192,active?(light?tone.field:tone.header):tone.bg));
            Pen edge(glass(active?225:150,light?(active?tone.brass:tone.ochre):tone.brass),1.0f);
            g.FillPolygon(&fill,path,6);
            g.DrawLines(&edge,path,6);
        };
        if(compact){
            tag(hint?240.f:343.f,385.f,0.f,23.f,hover);
        }else{
            if(hover){
                SolidBrush lightUp(skin::rgb(light?tone.active:tone.card));
                Pen edge(skin::rgb(light?tone.ochre:tone.edge),1.f);
                g.FillRectangle(&lightUp,349.f,11.f,30.f,28.f);
                g.DrawRectangle(&edge,349.f,11.f,30.f,28.f);
            }
            if(hint)tag(324.f,404.f,REAL(top),REAL(top+24),true);
        }
        const auto color=hover||compact?tone.brass:tone.ink;
        const REAL cy=compact?10.8f:25.5f;
        Pen glyph(glass(hover?255:228,color),std::max(1.45f,1.25f/s));
        glyph.SetLineCap(LineCapRound,LineCapRound,DashCapFlat);
        glyph.SetLineJoin(LineJoinRound);
        const REAL sign=compact?1.f:-1.f;
        const PointF v[]={{mid-5.5f,cy-2.3f*sign},{mid,cy+2.0f*sign},{mid+5.5f,cy-2.3f*sign}};
        g.DrawLines(&glyph,v,3);
        if(!compact)g.DrawLine(&glyph,mid-5.5f,cy-5.8f,mid+5.5f,cy-5.8f);
        else{
            SolidBrush mark(glass(190,color));
            for(REAL x:{mid-11.8f,mid+11.8f}){
                PointF diamond[]={{x,cy-1.25f},{x+1.25f,cy},{x,cy+1.25f},{x-1.25f,cy}};
                g.FillPolygon(&mark,diamond,4);
            }
        }
    }
    if(hint){
        if(compact)skin::type(dc,rect(247,0,102,22),L"点击展开 · 拖动移窗"_ui,smallFont,tone.ink,DT_CENTER);
        else skin::type(dc,rect(329,top,70,23),L"收起界面"_ui,smallFont,tone.ink,DT_CENTER);
    }
}
