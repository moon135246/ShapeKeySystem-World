// Drawn controls keep the standard Win32 keyboard, IME, selection and slider semantics.
RECT logical(int x,int y,int w,int height){return {px(x),px(y),px(x+w),px(y+height)};}
RECT faceRect(){return embedded?logical(geometry.faceX,geometry.faceY,geometry.faceSize,geometry.faceSize):logical(32,225,154,154);}
void pickZone(int zone){
    int next=skin::categoryForZone[zone];
    select(Category,sel(Category)==next?0:next);fillKeys();
}
enum class Glyph {Shield,Book,Detect,SaveFile,Settings,Undo};
void glyph(HDC dc,Glyph kind,int x,int y,int size,COLORREF color){
    using namespace Gdiplus;
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(float(x),float(y));g.ScaleTransform(size/24.f,size/24.f);
    Pen p(Color(GetRValue(color),GetGValue(color),GetBValue(color)),1.6f);
    p.SetLineJoin(LineJoinRound);
    auto stroke=[&](std::initializer_list<Point> points){
        g.DrawLines(&p,points.begin(),int(points.size()));
    };
    switch(kind){
    case Glyph::Shield:
        stroke({{3,6},{12,3},{21,6},{18,17},{12,21},{6,17},{3,6}});
        stroke({{8,9},{12,11},{16,9}});g.DrawLine(&p,12,11,12,17);break;
    case Glyph::Book:
        stroke({{3,4},{9,4},{12,6},{15,4},{21,4},{21,19},{15,19},{12,21},{9,19},{3,19},{3,4}});
        g.DrawLine(&p,12,6,12,21);break;
    case Glyph::Detect:
        stroke({{3,8},{3,3},{8,3}});stroke({{16,3},{21,3},{21,8}});
        stroke({{3,16},{3,21},{8,21}});stroke({{16,21},{21,21},{21,16}});
        g.DrawEllipse(&p,8,8,8,8);break;
    case Glyph::SaveFile:
        stroke({{4,3},{16,3},{20,7},{20,21},{4,21},{4,3}});
        stroke({{8,3},{8,9},{16,9},{16,3}});stroke({{8,20},{8,13},{16,13},{16,20}});break;
    case Glyph::Settings:
        g.DrawLine(&p,4,8,20,8);g.DrawLine(&p,4,16,20,16);
        g.DrawLine(&p,9,4,9,12);g.DrawLine(&p,15,12,15,20);break;
    case Glyph::Undo:
        stroke({{9,3},{4,9},{9,14}});g.DrawLine(&p,5,9,13,9);
        g.DrawBezier(&p,13,9,22,9,21,20,13,20);break;
    }
}
void drawRose(Gdiplus::Graphics& g){
    using namespace Gdiplus;
    if(skin::appearance.panelLight()){skin::compass(g,37,35,19);return;}
    Pen gold(Color(236,200,135),.95f);
    g.DrawEllipse(&gold,25,23,24,24);
    g.DrawLine(&gold,22,23,51,47);g.DrawLine(&gold,22,47,51,23);
    SolidBrush star(Color(236,200,135));
    PointF rose[]={{37,18},{40,31},{50,35},{40,39},{37,52},{34,39},{23,35},{34,31}};
    g.FillPolygon(&star,rose,8);
}
void drawDial(Gdiplus::Graphics& g){
    using namespace Gdiplus;
    if(skin::appearance.panelLight()){skin::paperDial(g);return;}
    GraphicsPath arch;arch.AddArc(19,184,180,150,180,180);
    arch.AddLine(199,259,199,350);arch.AddLine(199,350,19,350);arch.CloseFigure();
    SolidBrush plate(Color(24,42,54));g.FillPath(&plate,&arch);
    Pen rim(Color(57,77,87),.65f);g.DrawPath(&rim,&arch);
    Pen scalePen(Color(96,95,76),.52f);
    g.DrawEllipse(&scalePen,39,197,140,140);
    for(int i=0;i<120;++i){
        float t=i*0.05235987756f,dx=std::cos(t),dy=std::sin(t),len=i%5?1.7f:3.5f;
        g.DrawLine(&scalePen,109+71*dx,267+71*dy,109+(71+len)*dx,267+(71+len)*dy);
    }
    for(int sign:{-1,1}){
        const float x=109+sign*76.f;
        PointF marker[]={{x-3,267},{x,265},{x+3,267},{x,269}};
        SolidBrush tick(Color(107,102,81));g.FillPolygon(&tick,marker,4);
    }
}
#include "平台绘制.inc"
void drawPanel(HDC target,RECT invalid){
    using namespace skin;
    const auto& tone=panelColors();
    if(IsRectEmpty(&invalid))return;
    auto dc=CreateCompatibleDC(target);
    auto bmp=CreateCompatibleBitmap(target,invalid.right-invalid.left,invalid.bottom-invalid.top);
    auto old=SelectObject(dc,bmp);
    SetViewportOrgEx(dc,-invalid.left,-invalid.top,nullptr);
    fill(dc,invalid,tone.bg);
    if(embedded)drawHubPanel(dc,invalid);
    else{
        auto textAt=[&](int x,int y,int width,int height,const wchar_t* text,HFONT f,COLORREF color){
            type(dc,logical(x,y,width,height),text,f,color);
        };
        auto rect=logical(0,0,panelWidth,contentHeight());border(dc,rect,tone.ochre);
        {
            using namespace Gdiplus;
            Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            const float scale=dpi/96.f;g.ScaleTransform(scale,scale);
            LinearGradientBrush head(Point(0,0),Point(500,0),appearance.panelLight()?Color(222,233,255):Color(26,44,57),rgb(tone.header));
            g.FillRectangle(&head,1,1,499,68);
            SolidBrush end(rgb(tone.header));g.FillRectangle(&end,500,1,159,68);
            drawRose(g);g.TranslateTransform(0.f,34.f);drawDial(g);
        }
        line(dc,px(5),px(4),px(655),px(4),tone.edge);
        line(dc,px(1),px(69),px(659),px(69),tone.ochre);
        textAt(65,13,190,14,pageEnglish?L"MONSTER HUNTER: WORLD":L"World ShapeKeys",brandFont,tone.brass);
        textAt(63,26,190,33,L"世界形态键"_ui,titleFont,tone.ink);
        textAt(482,22,19,25,L"✧",strongFont,live.mode=="auto"&&live.face?tone.jade:tone.soft);
        line(dc,px(560),px(28),px(560),px(42),tone.edge);
        // The standalone header stays fixed above the page tabs.
        OffsetViewportOrgEx(dc,0,px(34),nullptr);
        glyph(dc,Glyph::Shield,px(19),px(84),px(13),tone.muted);
        textAt(39,78,59,25,outfit&&outfit->savePreview?L"存档预览"_ui:L"当前装备"_ui,smallFont,tone.muted);
        glyph(dc,Glyph::Book,px(19),px(115),px(13),tone.muted);
        textAt(39,108,59,25,L"角色方案"_ui,smallFont,tone.muted);
        line(dc,px(19),px(148),px(641),px(148),tone.rule);
        line(dc,px(211),px(159),px(211),px(407),tone.rule);
        textAt(19,158,13,24,L"◆",smallFont,tone.brass);textAt(31,158,140,24,L"面部区域"_ui,headingFont,tone.ink);
        textAt(226,158,13,24,L"◆",smallFont,tone.brass);textAt(238,158,140,24,L"形态键"_ui,headingFont,tone.ink);
        auto face=faceRect();RECT intersect{};OffsetRect(&face,0,-px(34));
        if(portrait)portrait->draw(dc,face,zoneForCategory(sel(Category)),hoverZone);
        auto search=logical(226,187,305,25);fill(dc,search,tone.field);border(dc,search,tone.edge);
        textAt(234,187,65,25,L"⌕  搜索键名"_ui,smallFont,tone.muted);
        auto weight=logical(19,421,622,72);fill(dc,weight,tone.card);border(dc,weight,tone.edge);
        textAt(32,431,80,28,L"当前形态键"_ui,smallFont,tone.muted);
        if(expanded)line(dc,px(19),px(549),px(641),px(549),tone.rule);
        OffsetViewportOrgEx(dc,0,-px(34),nullptr);
        if(diagnostic&&invalid.bottom>=px(583))drawNetwork(dc);
    }
    if(expanded&&!diagnostic){
        const int x=embedded?15:19,y=embedded?geometry.advancedY+133:718;
        const int right=embedded?geometry.right():641;
        line(dc,px(x),px(y-6),px(right),px(y-6),tone.rule);
        type(dc,logical(x,y,49,25),L"主界面"_ui,font,tone.ink);
        type(dc,logical(x+166,y,49,25),L"表情镜"_ui,font,tone.ink);
        type(dc,logical(x+320,y,55,25),L"权重范围"_ui,font,tone.ink);
    }
    if(invalid.top<px(104))fill(dc,logical(1,70,(embedded?geometry.width:panelWidth)-2,34),tone.header);
    BitBlt(target,invalid.left,invalid.top,invalid.right-invalid.left,invalid.bottom-invalid.top,
           dc,invalid.left,invalid.top,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
}
std::wstring itemText(HWND box,UINT sizeMsg,UINT textMsg,int index){
    if(index<0)return {};
    int n=int(SendMessageW(box,sizeMsg,index,0));if(n<0)return {};
    std::wstring s(n+1,0);SendMessageW(box,textMsg,index,reinterpret_cast<LPARAM>(s.data()));s.resize(n);return s;
}
void focusBorder(HDC dc,RECT r){
    InflateRect(&r,-px(3),-px(3));DrawFocusRect(dc,&r);
}
void zoneIcon(HDC dc,RECT r,int zone,COLORREF color){
    using namespace Gdiplus;
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(float(r.left+px(pageEnglish?14:20)),float((r.top+r.bottom)/2-px(7)));
    g.ScaleTransform(px(14)/24.f,px(14)/24.f);
    Pen p(Color(GetRValue(color),GetGValue(color),GetBValue(color)),1.7f);
    if(zone==0){g.DrawBezier(&p,2,14,12,6,12,8,22,13);g.DrawLine(&p,4,16,10,13);}
    else if(zone==1){g.DrawBezier(&p,2,12,8,3,16,3,22,12);g.DrawBezier(&p,22,12,16,21,8,21,2,12);g.DrawEllipse(&p,9,9,6,6);}
    else if(zone==2){g.DrawBezier(&p,12,3,13,12,4,17,10,19);g.DrawBezier(&p,14,18,17,20,19,18,19,16);}
    else{g.DrawBezier(&p,2,12,11,7,13,8,22,12);g.DrawBezier(&p,22,12,15,23,9,21,2,12);g.DrawLine(&p,4,13,20,13);}
}
bool drawItem(const DRAWITEMSTRUCT& d){
    using namespace skin;
    const auto& tone=panelColors();
    auto dc=d.hDC;auto r=d.rcItem;
    const bool chosen=(d.itemState&ODS_SELECTED)!=0,focus=(d.itemState&ODS_FOCUS)!=0;
    const bool enabled=IsWindowEnabled(d.hwndItem)!=FALSE;
    const bool light=appearance.panelLight();
    if(d.CtlType==ODT_BUTTON){
        int id=int(d.CtlID);
        if(id==RangeAlert){drawRangeAlert(d);return true;}
        if(id==Language){
            fill(dc,r,tone.header);
            auto ink=chosen?tone.ink:tone.brass;
            int mid=(r.top+r.bottom)/2, cx=r.left+px(17), radius=px(7);
            {
                using namespace Gdiplus;
                Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
                int x=r.left+1,y=r.top+1,right=r.right-2,bottom=r.bottom-2,cut=px(6);
                Point edge[]={{x,y},{right,y},{right,bottom-cut},{right-cut,bottom},{x,bottom}};
                SolidBrush paper(rgb(chosen?tone.active:tone.field));
                Pen frame(rgb(chosen||focus?ink:tone.edge),float(std::max(1,px(1))));
                g.FillPolygon(&paper,edge,5);g.DrawPolygon(&frame,edge,5);
                Pen globe(rgb(ink),std::max(1.f,dpi/90.f));
                g.DrawEllipse(&globe,cx-radius,mid-radius,radius*2,radius*2);
                g.DrawEllipse(&globe,cx-radius/2,mid-radius,radius/2*2,radius*2);
                g.DrawLine(&globe,cx-radius,mid,cx+radius,mid);
            }
            RECT text=r;text.left+=px(24);text.right-=px(4);
            type(dc,text,lang::target(),buttonFont,ink,DT_CENTER);
            if(focus)focusBorder(dc,r);
            return true;
        }
        if(id>=TabFace&&id<=TabFiles){
            bool active=id==activeTab;
            fill(dc,r,chosen?tone.active:active?tone.bg:tone.header);
            type(dc,r,label(d.hwndItem),active?buttonFont:font,active?tone.brass:tone.muted,DT_CENTER);
            if(active)fill(dc,{r.left+px(8),r.bottom-px(3),r.right-px(8),r.bottom},tone.brass);
            if(focus)focusBorder(dc,r);
            return true;
        }
        bool region=id>=ZoneBrow&&id<=ZoneMouth;
        int z=region?id-ZoneBrow:-1;
        bool zoneOn=(region&&zoneForCategory(sel(Category))==z)||(id==MirrorButton&&mirror::showing())||(id==NetworkView&&diagnostic);
        bool choice=id>=PanelLight&&id<=MirrorDark;
        if(choice)zoneOn=id==(id<=PanelDark?(light?PanelLight:PanelDark):(appearance.mirrorLight()?MirrorLight:MirrorDark));
        bool primary=id==Save;
        bool plain=id==ClearSearch||id==ClosePanel;
        bool flag=light&&enabled&&(primary||(zoneOn&&!choice));
        bool solid=light&&choice&&zoneOn;
        COLORREF buttonInk=!enabled?tone.soft:flag||solid||primary?tone.field:zoneOn?tone.brass:tone.ink;
        if(flag)pennant(dc,r,px(5),id==MirrorButton&&embedded?tone.header:tone.bg,chosen);
        else{
            COLORREF bg=solid?(chosen?RGB(8,37,148):tone.brass):chosen?tone.active:primary?RGB(225,199,149):
                    zoneOn?tone.active:id==ClearSearch?tone.field:id==ClosePanel?tone.header:tone.raised;
            fill(dc,r,bg);if(!plain)border(dc,r,zoneOn||primary?tone.brass:tone.edge);
        }
        auto range=r;
        if(region){
            zoneIcon(dc,r,z,zoneOn?buttonInk:tone.soft);
            range.left+=px(17);
        }
        auto title=choice?std::wstring(id==PanelLight||id==MirrorLight?L"浅色"_ui:L"深色"_ui):label(d.hwndItem);
        if(choice&&zoneOn&&!light){
            auto bottom=r;bottom.top=r.bottom-std::max(1,px(2));fill(dc,bottom,tone.brass);
        }
        if(id==ClosePanel){
            const auto key=data->standaloneKey.load();
            const bool alternate=key&&key!=platform::popupKey;
            auto badge=r;badge.left+=px(3);badge.right=badge.left+px(alternate?62:39);
            badge.top+=px(4);badge.bottom-=px(4);border(dc,badge,tone.edge);
            type(dc,badge,platform::keyLabel(key),alternate?smallFont:keyFont,tone.ink,DT_CENTER);
            range.left=badge.right+px(4);title=L"收起"_ui;
        }else if(id==MirrorButton){
            glyph(dc,Glyph::Detect,r.left+px(10),(r.top+r.bottom-px(15))/2,px(15),flag?buttonInk:tone.brass);
            range.left+=px(18);
        }else if(id==Save||id==ApplyTemplate||id==Advanced||id==Release){
            auto icon=id==Save?Glyph::SaveFile:id==ApplyTemplate?Glyph::Detect:id==Advanced?Glyph::Settings:Glyph::Undo;
            int inset=id==Save?16:id==Advanced?8:9;
            glyph(dc,icon,r.left+px(inset),(r.top+r.bottom-px(13))/2,px(13),buttonInk);
            range.left+=px(17);
        }
        type(dc,range,title,(primary||flag||choice&&zoneOn)?buttonFont:font,buttonInk,DT_CENTER);
        if(focus)focusBorder(dc,r);return true;
    }
    if(d.CtlType==ODT_COMBOBOX){
        fill(dc,r,chosen?tone.active:tone.field);
        if(d.itemID!=UINT(-1)){
            r.left+=px(9);auto s=itemText(d.hwndItem,CB_GETLBTEXTLEN,CB_GETLBTEXT,int(d.itemID));
            type(dc,r,s,font,enabled?tone.ink:tone.soft);
        }
        return true;
    }
    if(d.CtlType!=ODT_LISTBOX||d.CtlID!=Keys)return false;
    if(chosen&&light)pennant(dc,r,px(6),tone.field);
    else if(chosen){
        using namespace Gdiplus;
        Graphics g(dc);LinearGradientBrush highlight(Point(r.left,r.top),Point(r.right,r.top),Color(85,79,63),Color(55,63,60));
        g.FillRectangle(&highlight,Rect(r.left,r.top,r.right-r.left,r.bottom-r.top));
    }else fill(dc,r,tone.field);
    if(d.itemID>=filtered.size())return true;
    auto ix=filtered[d.itemID];auto& row=outfit->rows[ix.row];auto& k=row.mesh->keys[ix.key];
    auto& title=titleAt(ix);
    if(ix.section||!title.divider.empty()){
        fill(dc,r,tone.card);
        type(dc,r,ix.section?lang::tr(title.section.c_str()):title.display(titleMode),smallFont,tone.brass,DT_CENTER);
        return true;
    }
    int channel=rowBinding(&row,k.name);
    if(channel==-2)channel=baseBinding(k.name);
    auto settings=settingsFor(&row);
    bool manual=ix.master()?current->masters.contains(ix.group->id):hasManual(*row.mesh,k,settings);
    const bool pin=ix.child&&pinned(row,k);
    const bool mixed=ix.master()&&mixedSources(*ix.group);
    COLORREF marker=manual?tone.brass:channel>=0?tone.jade:tone.soft;
    if(chosen&&light)marker=tone.field;
    line(dc,r.left,r.bottom-1,r.right,r.bottom-1,tone.rule);
    if(chosen&&!light){RECT bar=r;bar.right=bar.left+px(2);fill(dc,bar,tone.brass);}
    if(chosen){RECT mark=r;mark.left+=px(5);type(dc,mark,L"◆",smallFont,light?tone.field:tone.brass);}
    auto target=r;target.left+=px(17);target.right-=px(pageEnglish?76:62);
    auto name=entryText(ix);
    type(dc,target,name,keyFont,chosen?(light?tone.field:tone.brass):tone.ink);
    target=r;target.left=target.right-px(pageEnglish?76:62);target.right-=px(chosen&&light?14:8);
    type(dc,target,pin?L"独立"_ui:ix.child&&manual?L"跟随"_ui:manual?L"✎ 手动"_ui:mixed?L"混合"_ui:channel>=0?L"∞ 绑定"_ui:k.mute?L"− 静音"_ui:L"",smallFont,marker,DT_RIGHT);
    if(focus&&GetFocus()==d.hwndItem)focusBorder(dc,r);
    return true;
}
LRESULT CALLBACK paintControl(HWND control,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg!=WM_PAINT&&msg!=WM_PRINTCLIENT){
        auto ret=DefSubclassProc(control,msg,wp,lp);
        if(msg==WM_ENABLE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==CB_SETCURSEL||msg==CB_RESETCONTENT||msg==TBM_SETPOS)
            InvalidateRect(control,nullptr,FALSE);
        return ret;
    }
    using namespace skin;
    const auto& tone=panelColors();
    PAINTSTRUCT ps{};auto dc=msg==WM_PAINT?BeginPaint(control,&ps):reinterpret_cast<HDC>(wp);
    RECT r{};GetClientRect(control,&r);
    bool enabled=IsWindowEnabled(control)!=FALSE,focused=GetFocus()==control;
    int id=GetDlgCtrlID(control);
    if(id==Slider||id==BlinkScale||id==studio::Weight||id==studio::Inputs){
        fill(dc,r,id==Slider?tone.card:tone.bg);RECT thumb{};SendMessageW(control,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
        int cy=(r.top+r.bottom)/2,half=(thumb.right-thumb.left)/2,x=thumb.left+half;
        RECT track{std::max(px(3),half),cy-px(2),r.right-std::max(px(3),half),cy+px(2)};
        fill(dc,track,tone.edge);auto used=track;used.right=std::clamp(x,int(track.left),int(track.right));
        int ticks=int(SendMessageW(control,TBM_GETRANGEMAX,0,0));
        bool outside=false;
        const auto* bar=id==Slider?&weightSlider:!tools?nullptr:
            id==studio::Weight?&tools->slider:id==studio::Inputs?&tools->groupSlider:nullptr;
        if(bar&&ticks>1000){
            // Signed distance from neutral. Reference strokes mark 0 and 1.
            auto [lo,hi]=bar->range();
            int zero=int(std::lround(-lo*1000)),one=int(std::lround((1-lo)*1000));
            int pos=int(SendMessageW(control,TBM_GETPOS,0,0));
            outside=pos<zero||pos>one;
            auto tick=[&](int p){return track.left+MulDiv(track.right-track.left,p,ticks);};
            int a=tick(zero),b=tick(one);
            if(enabled){
                fill(dc,{track.left,track.top,a,track.bottom},outsideTrack());
                fill(dc,{b,track.top,track.right,track.bottom},outsideTrack());
            }
            used.left=a;
            if(used.left>used.right)std::swap(used.left,used.right);
            if(enabled){
                fill(dc,used,outside?outsideInk():tone.brass);
                if(pos>one)fill(dc,{a,track.top,b,track.bottom},tone.brass);
            }
            for(int tx:{a,b})line(dc,tx,cy-px(6),tx,cy+px(5),tone.muted);
        }else if(enabled)fill(dc,used,tone.brass);
        for(int i=0;i<=20;++i){int tx=track.left+MulDiv(track.right-track.left,i,20);line(dc,tx,cy+px(5),tx,cy+px(8),tone.edge);}
        Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        int radius=px(7);Gdiplus::Point pts[]={{x-radius,cy},{x,cy-radius},{x+radius,cy},{x,cy+radius}};
        Gdiplus::Pen outline(rgb(enabled?(outside?outsideInk():tone.brass):tone.soft),float(px(2)));
        Gdiplus::SolidBrush center(appearance.panelLight()?rgb(tone.field):Gdiplus::Color(26,42,52));g.FillPolygon(&center,pts,4);g.DrawPolygon(&outline,pts,4);
        if(focused)focusBorder(dc,r);
    }else{
        fill(dc,r,tone.field);border(dc,r,focused?tone.jade:tone.edge);
        int n=int(SendMessageW(control,CB_GETCURSEL,0,0));
        auto s=n<0?std::wstring(GetDlgCtrlID(control)==CharacterBox?L"未识别到角色"_ui:L""):itemText(control,CB_GETLBTEXTLEN,CB_GETLBTEXT,n);
        if(n<0&&id==studio::Who)s=L"请选择角色"_ui;
        if(n<0&&id==studio::Config)s=SendMessageW(control,CB_GETCOUNT,0,0)?L"选择预设"_ui:L"暂无预设"_ui;
        if(n<0&&id==studio::Groups)s=L"请先预览或切换预设"_ui;
        if(n<0&&id==studio::Options)s=L"选择选项"_ui;
        auto t=r;t.left+=px(id==ScaleRange?6:9);t.right-=px(id==Category||id==ScaleRange?21:27);
        if(GetDlgCtrlID(control)==CharacterBox&&n>=0){
            const auto split=s.rfind(L"   ");
            if(split!=std::wstring::npos){
                auto count=t;auto summary=L"✓ "+s.substr(split+3);
                int space=83;
                if(embedded){
                    auto old=SelectObject(dc,keyFont);SIZE box{};
                    GetTextExtentPoint32W(dc,summary.data(),int(summary.size()),&box);SelectObject(dc,old);
                    space=std::max(61,std::min(int(box.cx*96/dpi)+5,int((t.right-t.left)*96/dpi)-78));
                }
                count.left=std::max(count.left,count.right-px(space));
                type(dc,count,summary,keyFont,tone.jade,DT_RIGHT);
                t.right=count.left-px(6);s.resize(split);
            }
            HFONT selected=headingFont;
            if(embedded){
                auto old=SelectObject(dc,headingFont);SIZE box{};
                GetTextExtentPoint32W(dc,s.data(),int(s.size()),&box);SelectObject(dc,old);
                if(box.cx>t.right-t.left)selected=buttonFont;
            }
            type(dc,t,s,selected,enabled?tone.ink:tone.soft);
        }else if(id==studio::Who){
            auto view=reinterpret_cast<studio::View*>(GetWindowLongPtrW(GetParent(control),GWLP_USERDATA));
            if(view)view->drawActor(dc,t,UINT(n),false,false);
        }else type(dc,t,s,font,enabled?tone.ink:tone.soft);
        int x=r.right-px(14),y=(r.bottom+r.top)/2;
        line(dc,x-px(4),y-px(2),x,y+px(2),tone.muted);line(dc,x,y+px(2),x+px(5),y-px(3),tone.muted);
    }
    if(msg==WM_PAINT)EndPaint(control,&ps);
    return 0;
}
