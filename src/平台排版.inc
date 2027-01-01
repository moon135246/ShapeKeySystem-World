// Shared native controls keep their HWND, edit selection and IME context
// while the Hub is resized. Only the outer scroll viewport may overflow.
using FontSet=std::array<HFONT,9>;
FontSet fonts(){return {font,titleFont,smallFont,monoFont,strongFont,brandFont,headingFont,keyFont,buttonFont};}
void useFonts(FontSet a){
    font=a[0];titleFont=a[1];smallFont=a[2];monoFont=a[3];strongFont=a[4];
    brandFont=a[5];headingFont=a[6];keyFont=a[7];buttonFont=a[8];
}
void dropFonts(FontSet a){for(auto f:a)if(f)DeleteObject(f);}
bool updateFonts(int scale){
    static bool lastDay=false;
    bool day=skin::appearance.panelLight();
    if(font&&dpi==scale&&lastDay==day)return true;
    auto family=[&](const wchar_t* name,int size,int weight){
        return CreateFontW(-MulDiv(size,scale,96),0,0,0,weight,0,0,0,DEFAULT_CHARSET,
                           0,0,CLEARTYPE_QUALITY,0,name);
    };
    auto ui=[&](int size,int weight=FW_NORMAL){return family(L"Microsoft YaHei UI",size,weight);};
    FontSet next{ui(12),family(day?L"Noto Serif SC":L"SimSun",day?24:25,day?FW_EXTRABOLD:FW_BOLD),ui(11),family(L"Consolas",27,FW_MEDIUM),
        family(L"Consolas",17,FW_BOLD),family(L"Georgia",11,FW_NORMAL),family(day?L"Noto Serif SC":L"SimSun",day?16:17,day?FW_EXTRABOLD:FW_BOLD),
        family(L"Consolas",14,FW_NORMAL),ui(12,FW_BOLD)};
    if(std::find(next.begin(),next.end(),nullptr)!=next.end()){dropFonts(next);return false;}
    auto old=fonts();useFonts(next);dpi=scale;lastDay=day;
    if(wnd){
        for(int id=Slot;id<=LastControl;++id)if(auto control=h(id))
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(id==Value?monoFont:id==KeyTitle?strongFont:font),FALSE);
    }
    dropFonts(old);
    return true;
}

void arrangeControls(){
    const auto& a=geometry;
    int x=a.keyX(),right=a.right(),cut=a.cut;
    auto place=[](int id,int x,int y,int w,int ht){
        auto r=logical(x,y,w,ht);
        SetWindowPos(h(id),nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
    };
    auto combo=[&](int id,int x,int y,int w){
        auto c=h(id);
        if(SendMessageW(c,CB_GETDROPPEDSTATE,0,0))SendMessageW(c,CB_SHOWDROPDOWN,FALSE,0);
        SendMessageW(c,CB_SETITEMHEIGHT,(WPARAM)-1,std::max(8,px(25)-6));
        SendMessageW(c,CB_SETITEMHEIGHT,0,px(24));
        SendMessageW(c,CB_SETDROPPEDWIDTH,px(std::max(w,id==CharacterBox?385:id==Category?135:195)),0);
        place(id,x,y,w,295);
    };
    const int nameX=a.nameX(),buttonX=right-111;
    SendMessageW(h(Slot),WM_SETFONT,reinterpret_cast<WPARAM>(a.narrowHeader()?smallFont:font),FALSE);
    place(Slot,nameX,7,buttonX-nameX-5,25);
    combo(CharacterBox,nameX,37,buttonX-nameX-8);
    place(Language,(cut-203)/2+58,5,93,24);
    place(MirrorButton,buttonX,7,111,25);
    place(ApplyTemplate,buttonX,37,111,25);
    arrangeTabs(a.width);
    place(LiveMode,cut-80,109,74,21);
    place(NameMode,x+85,108,82,22);
    place(Description,right-120,109,120,21);
    place(Search,x+72,137,right-156-x-72,19);
    SendMessageW(h(Search),EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(4),px(3)));
    place(ClearSearch,right-155,136,37,21);
    combo(Category,right-109,134,109);
    int half=(cut-34)/2;
    for(int i=0;i<4;++i)place(ZoneBrow+i,15+(i%2)*(half+6),a.bodyEnd-49+(i/2)*26,half,23);
    place(Keys,x,165,right-x,a.bodyEnd-165);
    SendMessageW(h(Keys),LB_SETITEMHEIGHT,0,px(24));
    int y=a.weightY;
    place(KeyTitle,100,y+4,right-240,24);place(Value,right-134,y+1,122,28);
    place(Slider,22,y+29,right-128,24);place(Release,right-97,y+29,85,23);
    y=a.footerY;
    place(Advanced,15,y+6,115,26);
    place(Status,139,y+6,right-278,26);
    place(SaveState,right-124,y+6,124,26);
    if(!expanded)return;
    y=a.advancedY;
    int modeX=MulDiv(a.width,59,100);
    place(SourceLabel,15,y+4,modeX-24,21);
    place(ModeLabel,modeX,y+4,right-modeX,21);
    combo(Source,15,y+27,modeX-25);combo(Mode,modeX,y+27,right-modeX);
    place(Stats,15,y+61,right-330,26);
    place(Calibrate,right-99,y+61,99,26);place(MarkTongue,right-99,y+61,99,26);
    place(PreviewTongue,right-204,y+61,98,26);
    place(NetworkView,diagnostic?right-99:right-309,y+61,99,26);
    place(PrevHunter,right-146,y+5,69,24);place(NextHunter,right-69,y+5,69,24);
    if(!diagnostic){
        combo(GainBox,15,y+95,117);place(BlinkLabel,139,y+96,47,26);
        place(BlinkScale,188,y+96,right-512,25);
        place(BlinkPeak,right-317,y+96,128,26);
        place(BlinkDefault,right-182,y+95,74,27);place(ResetGains,right-101,y+95,101,27);
        place(PanelLight,67,y+133,46,25);place(PanelDark,113,y+133,46,25);
        place(MirrorLight,233,y+133,46,25);place(MirrorDark,279,y+133,46,25);
        combo(ScaleRange,391,y+132,std::min(149,right-502));
        place(RoleFile,15,y+168,right-390,27);
        place(RoleExport,right-364,y+168,121,27);place(RoleImport,right-233,y+168,122,27);
        place(Save,right-101,y+168,101,27);
    }
}
void moveCanvas(int newX,int newY){
    if(!viewport||!wnd)return;
    SetScrollPos(viewport,SB_HORZ,newX,TRUE);SetScrollPos(viewport,SB_VERT,newY,TRUE);
    scrollX=GetScrollPos(viewport,SB_HORZ);scrollY=GetScrollPos(viewport,SB_VERT);
    SetWindowPos(wnd,nullptr,-scrollX,-scrollY,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    positionRangeAlert();
}
void revealControl(HWND item){
    if(!viewport||!item||!IsChild(wnd,item))return;
    RECT r{},view{};GetWindowRect(item,&r);
    MapWindowPoints(nullptr,viewport,reinterpret_cast<POINT*>(&r),2);GetClientRect(viewport,&view);
    auto delta=[](int low,int high,int limit){return low<0?low-3:high>limit?high-limit+3:0;};
    int dx=delta(r.left,r.right,view.right),dy=delta(r.top,r.bottom,view.bottom);
    if(dx||dy)moveCanvas(scrollX+dx,scrollY+dy);
}
void layoutHub(bool jump){
    if(!viewport||!wnd||arranging||!embedded)return;
    RECT outer{};GetWindowRect(viewport,&outer);
    int width=outer.right-outer.left,height=outer.bottom-outer.top;
    if(width<2||height<2)return;
    arranging=true;
    if(GetCapture()==h(Slider)){
        cancelDrag=true;SendMessageW(h(Slider),WM_CANCELMODE,0,0);
        if(GetCapture()==h(Slider))ReleaseCapture();
        PostMessageW(wnd,WM_APP+8,0,0);
    }
    int d=GetDpiForWindow(viewport);
    int cw=width,ch=height;
    for(int i=0;i<3;++i){
        geometry=platform::Geometry::measure(cw,ch,expanded,diagnostic);
        int nw=width-(geometry.pixels(geometry.height)>ch?GetSystemMetricsForDpi(SM_CXVSCROLL,d):0);
        int nh=height-(geometry.pixels(geometry.width)>cw?GetSystemMetricsForDpi(SM_CYHSCROLL,d):0);
        if(cw==nw&&ch==nh)break;
        cw=std::max(1,nw);ch=std::max(1,nh);
    }
    auto bar=[&](int axis,int extent,int page,int& pos){
        SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,extent-1,UINT(page),pos};
        pos=SetScrollInfo(viewport,axis,&info,TRUE);
    };
    const int w=std::max(cw,geometry.pixels(geometry.width)),ht=std::max(ch,geometry.pixels(geometry.height));
    if(jump)scrollY=ht-ch;
    bar(SB_HORZ,w,cw,scrollX);bar(SB_VERT,ht,ch,scrollY);
    updateFonts(geometry.scale);
    SetWindowPos(wnd,nullptr,-scrollX,-scrollY,w,ht,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
    arrangeControls();layoutTools();
    arranging=false;
    RedrawWindow(viewport,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
}
