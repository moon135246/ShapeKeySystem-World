// Each page reuses the same actor, key picker and draft. Only visible controls
// participate in tab navigation. Minimum client area is 622 x 337 logical units.
int page=0;
bool light=true,suspended=false,sampleFiles=false;
HFONT heading{};
int channelMode=-1;
std::shared_ptr<const labels::Bank> channelBank;
int savedSignal[8]{0,0,0,9,0,2,0,0};
enum Page {Sculpt=1,GroupPage,Rules,Animation,Drivers,Mocap,Files};
void freeUi(){
    if(heading)DeleteObject(heading);
    if(font)DeleteObject(font);
    if(bg)DeleteObject(bg);
    heading=font=nullptr;bg=nullptr;
}
~View(){freeUi();}
void style(int scale){
    if(font&&scale==dpi&&light==skin::appearance.panelLight())return;
    freeUi();dpi=scale;light=skin::appearance.panelLight();
    auto create=[&](int size,int weight){return CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");};
    font=create(12,FW_NORMAL);heading=create(14,FW_BOLD);
    auto& colors=skin::panelColors();
    bg=CreateSolidBrush(colors.bg);
    for(int id=Who;id<=EndId;id++)if(auto item=h(id)){
        SendMessageW(item,WM_SETFONT,(WPARAM)(id==PageTitle||id==FileTitle?heading:font),0);
        if(isBox(id)){
            msg(id,CB_SETITEMHEIGHT,WPARAM(-1),std::max(8,px(24)-6));
            msg(id,CB_SETITEMHEIGHT,0,px(id==Who?27:22));
            msg(id,CB_SETDROPPEDWIDTH,px(id==Who?410:id==Signal?310:265));
        }
    }
    SetWindowTheme(h(List),light?L"Explorer":L"DarkMode_Explorer",nullptr);
    msg(List,LB_SETITEMHEIGHT,0,px(23));
}
static bool isBox(int i){return i==Who||i==Config||i==Groups||i==Options||i==Signal||i==Curve||i==Scope||i==Loop||i==Combine;}
void layout(int next,int scale,bool relabeling=false){
    using namespace skin;
    auto mode=appearance.keyNames();auto table=labels::shared.load();
    if(page!=next||channelMode!=mode||channelBank!=table){
        channelMode=mode;channelBank=table;
        if(touched&&!relabeling)touch(false);
        if(index(Signal)>=0)savedSignal[page]=index(Signal);
        page=next;
        if(page==Mocap||page==Drivers||page==Rules){
            msg(Signal,CB_RESETCONTENT);
            if(page==Mocap){
                for(auto& n:Capture::names())add(Signal,table->describe(n.substr(3)).display(mode));
            }else{
                const wchar_t* names[]={L"底层权重"_ui,L"周期眨眼"_ui,L"呼吸"_ui,L"血量百分比"_ui,L"受伤"_ui,L"治疗"_ui,L"动作编号"_ui,L"动作帧"_ui,L"战斗状态"_ui,L"按住互动"_ui,L"外部面捕"_ui,L"原生脸可用"_ui,L"选档预览"_ui};
                for(auto label:names)add(Signal,label);
                for(auto& spec:signalSpecs)add(Signal,lang::tr(spec.label));
                for(auto& n:Capture::names())add(Signal,L"面捕 · "_ui+table->describe(n.substr(3)).display(mode));
            }
            msg(Signal,CB_SETCURSEL,savedSignal[page]);
            set(Diagnostic,L"等待输入…"_ui);
        }
    }
    style(scale);
    RECT rc{};GetClientRect(w,&rc);
    int width=std::max(622,MulDiv(rc.right,96,dpi)),height=std::max(337,MulDiv(rc.bottom,96,dpi));
    int left=13,right=width-13,mid=width*42/100,x=mid+13,n=right-x,l=mid-left-13;
    int bottom=height-36;
    bool show[EndId+1]{};
    auto place=[&](int id,int xx,int y,int ww,int hh=24){
        show[id]=true;
        int ey=isBox(id)?y+236:y+hh;
        SetWindowPos(h(id),nullptr,px(xx),px(y),px(xx+ww)-px(xx),px(ey)-px(y),SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOREDRAW);
    };
    auto title=[&](int id,const wchar_t* caption,int a,int b,int c){
        set(id,caption);place(id,a,b,c);
    };
    auto row=[&](int a,int y,int width,std::initializer_list<int> ids){
        int i=0,count=int(ids.size());
        for(int id:ids){int xx=a+(width+6)*i/count;place(id,xx,y,a+(width+6)*(i+1)/count-6-xx);i++;}
    };
    int gap=width/2;
    int actorWidth=lang::english()?41:57;
    title(ActorLabel,L"编辑角色"_ui,left,9,actorWidth-2);
    place(Who,left+actorWidth,9,gap-left-actorWidth-60);place(Refresh,gap-55,9,55);
    title(PresetLabel,L"预设"_ui,gap+10,9,40);place(Config,gap+54,9,right-gap-166);
    place(Select,right-106,9,56);place(Scan,right-44,9,44);
    if(page!=Files){
        title(FilterLabel,L"找键"_ui,left,49,31);place(Filter,left+34,49,l-109);place(NameMode,left+l-69,49,69);
        place(List,left,80,l,height-242);
        place(Detail,left,height-161,l-85,22);place(ScaleRange,left+l-80,height-162,80,22);place(Live,left,height-138,l);
        place(Weight,left,height-111,l-73);place(Precise,left+l-67,height-111,67);
        row(left,height-77,l,{Apply,Initial,Follow});
        static const wchar_t* headers[]={L"",L"捏脸与试调",L"键组与选项",L"条件规则",L"动画轨道",L"信号驱动",L"面捕映射"};
        title(PageTitle,lang::tr(headers[page]),x,48,n-100);place(All,right-92,48,92);
        auto labelRow=[&](int id,const wchar_t* text,int y,int control){
            title(id,text,x,y,64);place(control,x+66,y,n-66);
        };
        if(page==Sculpt){
            labelRow(Text1,L"显示别名"_ui,82,Alias);
            labelRow(Text2,L"备注"_ui,113,Note);
            labelRow(Text3,L"分组名称"_ui,144,GroupName);
            place(Label,x,178,n-152);place(Merge,right-146,178,146);
            row(x,213,n,{AddKey,CaptureAll});
            title(Hint,L"点箭头展开，单独试调后可恢复跟随。"_ui,x,249,n);
        }else if(page==GroupPage){
            row(x,79,n,{Groups,Options});
            place(Inputs,x,108,n-162);place(Scale,right-156,108,67);place(GroupRange,right-83,108,83);
            row(x,137,n,{Choose,Off,Return});
            title(Text1,L"编辑草稿"_ui,x,170,75);place(Title,x+77,170,n-149);place(New,right-66,170,66);
            place(GroupName,x,201,n/2-3);place(OptionName,x+n/2+3,201,n-n/2-3);
            row(x,232,n,{AddGroup,AddOption,AddKey});
            title(Hint,L"新建和追加键组会使用上方的强度。"_ui,x,261,n);
        }else if(page==Rules){
            labelRow(Text1,L"触发信号"_ui,80,Signal);
            place(Diagnostic,x,108,n);
            title(Text2,L"触发区间"_ui,x,138,65);row(x+66,138,n-66,{Min,Max});
            labelRow(Text3,L"组合方式"_ui,169,Combine);
            row(x,201,n,{Rule,ExtraRule,Poke});
            title(Hint,L"新规则使用左侧键与数值。预览后可按住测试互动。"_ui,x,239,n);
        }else if(page==Animation){
            labelRow(Text1,L"时长 ms"_ui,80,Duration);
            labelRow(Text2,L"变化曲线"_ui,111,Curve);
            labelRow(Text3,L"播放方式"_ui,142,Loop);
            row(x,177,n,{Track,StartRec,Import});
            if(sampleFiles)row(x,209,n,{Speech,Meal});
            else title(Hint,L"可导入 .wsk 动画，或拖动滑块录制选中键。"_ui,x,212,n);
            place(RecordInfo,x,243,n);
        }else{
            labelRow(Text1,page==Mocap?L"面捕通道"_ui:L"输入信号"_ui,80,Signal);place(Diagnostic,x,108,n);
            title(Text2,L"增益"_ui,x,137,n/3-5);title(Text3,L"偏移"_ui,x+n/3+2,137,n/3-6);title(Text4,L"平滑 ms"_ui,x+2*n/3+4,137,n/3-5);
            row(x,163,n,{Gain,Bias,Smooth});
            if(page==Drivers)row(x,199,n,{Map,Poke});
            else row(x,199,n,{Map,AutoMap});
            title(Hint,page==Drivers?L"映射到左侧键。按住互动会向 in.touch 发送 1。"_ui:L"自动匹配同名键与角色方案。预览需面捕桥。"_ui,x,233,n);
            if(page==Mocap)place(CaptureInfo,x,259,n);
        }
    }else{
        title(FileTitle,L"组合预设"_ui,left,49,90);
        place(Import,right-285,49,90);place(Load,right-188,49,88);place(Export,right-93,49,93);
        title(Text1,L"生效对象"_ui,left,82,60);place(Scope,left+64,82,136);
        title(Text2,L"优先级"_ui,left+208,82,48);place(Priority,left+260,82,51);
        place(Rebind,left+319,82,right-left-439);place(Save,right-114,82,114);
        place(Doc,left,114,right-left,height-202);
        place(Take,right-120,height-80,120);
        title(Hint,L"预设按装备载入，优先级 0 仅手动启用。保存后点重扫。"_ui,left,height-80,right-left-128);
    }
    place(Info,left,bottom,right-left-246);
    place(Undo,right-240,bottom,45);place(Redo,right-190,bottom,45);
    place(Preview,right-140,bottom,80);place(Stop,right-55,bottom,55);
    for(int id=Who;id<=EndId;id++)if(auto c=h(id)){
        if(bool(GetWindowLongW(c,GWL_STYLE)&WS_VISIBLE)!=show[id])ShowWindow(c,show[id]?SW_SHOWNA:SW_HIDE);
    }
    if(!relabeling)resume();
    RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
// The focused edit remains native for caret movement, IME and selection.
static LRESULT CALLBACK editPaint(HWND edit,UINT msg,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR){
    if(msg==WM_PRINTCLIENT||(msg==WM_PAINT&&GetFocus()!=edit)){
        auto v=(View*)GetWindowLongPtrW(GetParent(edit),GWLP_USERDATA);
        if(v)try{
            auto text=v->value(GetDlgCtrlID(edit));
            if(text.empty()){
                wchar_t cue[96]{};
                if(SendMessageW(edit,EM_GETCUEBANNER,(WPARAM)cue,96))text=cue;
            }
            PAINTSTRUCT ps{};auto dc=msg==WM_PRINTCLIENT?HDC(a):BeginPaint(edit,&ps);
            RECT r{};GetClientRect(edit,&r);
            auto& c=skin::panelColors();
            skin::fill(dc,r,c.field);skin::border(dc,r,c.edge);
            r.left+=v->px(5);r.right-=v->px(3);
            skin::type(dc,r,text,v->font,v->outsideValue(GetDlgCtrlID(edit))?skin::outsideInk():GetWindowTextLengthW(edit)?c.ink:c.muted);
            if(msg==WM_PAINT)EndPaint(edit,&ps);
            return 0;
        }catch(...){}
    }
    auto result=DefSubclassProc(edit,msg,a,b);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_SETTEXT)InvalidateRect(edit,nullptr,FALSE);
    return result;
}
void paint(HDC dc){
    auto& tone=skin::panelColors();
    RECT rc{};GetClientRect(w,&rc);
    skin::fill(dc,rc,tone.bg);
    skin::fill(dc,{0,0,rc.right,px(41)},tone.card);
    skin::fill(dc,{0,rc.bottom-px(43),rc.right,rc.bottom},tone.card);
    if(page!=Files)skin::line(dc,rc.right*42/100,px(51),rc.right*42/100,rc.bottom-px(54),tone.rule);
}
void drawActor(HDC dc,RECT r,U i,bool open,bool selected){
    using namespace skin;
    const auto& c=panelColors();
    if(open){
        fill(dc,r,selected?c.active:c.field);
        if(selected)fill(dc,{r.left,r.top,r.left+px(3),r.bottom},c.brass);
        r.left+=px(10);r.right-=px(10);
    }
    if(i>=actors.size()){type(dc,r,L"请选择角色"_ui,font,c.muted);return;}
    const auto& entry=actors[i];
    auto ink=selected?c.brass:c.ink;
    if(!open){
        auto old=SelectObject(dc,font);SIZE a{},b{};
        GetTextExtentPoint32W(dc,entry.name.data(),int(entry.name.size()),&a);
        GetTextExtentPoint32W(dc,entry.outfit.data(),int(entry.outfit.size()),&b);
        SelectObject(dc,old);
        type(dc,r,entry.name,font,c.ink);
        if(a.cx+b.cx+px(18)<=r.right-r.left)type(dc,r,entry.outfit,font,c.muted,DT_RIGHT);
        return;
    }
    auto count=r;count.left=r.right-px(77);
    auto outfit=r;outfit.left=r.left+px(184);outfit.right=count.left-px(7);
    r.right=outfit.left-px(8);
    type(dc,r,entry.name,font,ink);
    type(dc,outfit,entry.outfit,font,selected?c.ink:c.muted);
    type(dc,count,entry.count,font,selected?c.brass:c.muted,DT_RIGHT);
}
void draw(const DRAWITEMSTRUCT& d){
    using namespace skin;
    auto& c=panelColors();int id=d.CtlID;auto r=d.rcItem;
    if(id==Who){
        drawActor(d.hDC,r,d.itemID,!(d.itemState&ODS_COMBOBOXEDIT),d.itemState&ODS_SELECTED);
        return;
    }
    if(id==List){
        bool chosen=d.itemState&ODS_SELECTED;
        fill(d.hDC,r,chosen?c.active:c.field);
        if(d.itemID>=visible.size())return;
        auto& k=keys.at(visible[d.itemID]);
        auto& title=titles.at(visible[d.itemID]);
        if(!title.divider.empty()){
            fill(d.hDC,r,c.card);type(d.hDC,r,title.display(displayMode),font,c.brass,DT_CENTER);return;
        }
        if(chosen)fill(d.hDC,{r.left,r.top,r.left+px(3),r.bottom},c.brass);
        RECT name=r;name.left+=px(8);name.right-=px(55);
        auto& g=channel(visible[d.itemID]);
        bool total=master(d.itemID);
        W text=children[d.itemID]?L"    └ "+wide(k.material)+(k.flags&WSK_NO_DELTA?L" · 无位移"_ui:L"")+L" · "+wide(k.name):
            (title.section.empty()?L"":W(lang::tr(title.section.c_str()))+L" · ")+title.display(displayMode);
        if(total)text=(opened.contains(g.id)?L"▼  ":L"▶  ")+text;
        type(d.hDC,name,text,font,chosen?c.brass:c.ink);
        RECT tag=r;tag.left=tag.right-px(54);tag.right-=px(6);
        W info=total?L"× "+std::to_wstring(g.members.size()):pins.contains(k.id)&&g.merged()?L"独立"_ui:part(k.part)+L" "+std::to_wstring(k.mesh);
        type(d.hDC,tag,info,font,c.muted,DT_RIGHT);
        line(d.hDC,r.left,r.bottom-1,r.right,r.bottom-1,c.rule);
        return;
    }
    bool primary=id==Preview||id==Save||id==Choose||id==Map||id==Track||id==Rule||id==AddKey;
    bool down=(d.itemState&ODS_SELECTED)!=0;
    fill(d.hDC,r,down?c.active:primary?c.brass:c.raised);
    border(d.hDC,r,primary?c.brass:c.edge);
    type(d.hDC,r,value(id),font,primary&&!down?c.field:c.ink,DT_CENTER);
    if(d.itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(d.hDC,&r);}
}
