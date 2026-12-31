// One child inside the existing Hub canvas or the PgDn popup. The main
// controls keep their selection, search and IME state while a tool is open.
namespace studio=combo::studio;
constexpr const wchar_t* tabTitles[]={L"表情",L"捏脸",L"键组",L"条件规则",L"动画",L"驱动",L"面捕",L"预设管理"};
int activeTab=TabFace;
bool wasExpanded{},wasDiagnostic{};
std::shared_ptr<studio::View> tools;
studio::Memory draftMemory;
constexpr auto toolClass=L"WorldShapeKeys.Pages.1";

void arrangeTabs(int width){
    constexpr int n=TabFiles-TabFace+1;
    for(int i=0;i<n;i++){
        int left=px(10+(width-20)*i/n),right=px(10+(width-20)*(i+1)/n);
        SetWindowPos(h(TabFace+i),nullptr,left,px(70),right-left,px(104)-px(70),SWP_NOZORDER|SWP_NOACTIVATE);
    }
}
void layoutTools(){
    if(!tools||activeTab==TabFace)return;
    RECT rc{};GetClientRect(wnd,&rc);
    SetWindowPos(tools->w,HWND_TOP,px(1),px(104),rc.right-2*px(1),rc.bottom-px(104)-px(1),SWP_NOACTIVATE);
    tools->layout(activeTab-TabFace,dpi);
}
void dropTools(){
    if(tools){
        if(IsWindow(tools->w)){
            try{tools->remember(draftMemory);}catch(...){}
            DestroyWindow(tools->w);
        }
        tools.reset();
    }
    activeTab=TabFace;
}
LRESULT CALLBACK paintControl(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
void showTab(int id){
    if(id==activeTab||id<TabFace||id>TabFiles)return;
    dismissRangeAlert();
    if(id!=TabFace&&!tools){
        auto next=std::make_shared<studio::View>();
        if(auto row=selectedRow();row&&key()){
            next->preferredKey=key()->name;next->preferredMesh=row->signature;next->preferredPart=row->part;
            next->preferredChild=selection()->child;
        }
        next->dpi=dpi;
        auto child=CreateWindowExW(WS_EX_CONTROLPARENT,toolClass,L"",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,
            0,0,0,0,wnd,nullptr,module,next.get());
        if(!child){tell(L"功能页打开失败，请重试"_ui);return;}
        tools=std::move(next);
        for(int i=studio::Who;i<=studio::EndId;i++){
            auto c=tools->h(i);
            if(studio::View::isBox(i)||i==studio::Weight||i==studio::Inputs)SetWindowSubclass(c,paintControl,1,0);
            else if(i!=studio::Doc){
                wchar_t klass[32]{};GetClassNameW(c,klass,32);
                if(_wcsicmp(klass,L"Edit")==0)SetWindowSubclass(c,studio::View::editPaint,1,0);
            }
        }
        tools->restore(draftMemory);
    }
    auto homeControls=[](bool visible){
        for(int i=Slot;i<=LastControl;i++){
            if(i>=TabFace&&i<=TabFiles)continue;
            if(i==Language||i==MirrorButton||i==ClosePanel||i==MeshBox||!h(i))continue;
            if(i==LiveMode&&!embedded)continue;
            if(i==Slot&&embedded)continue;
            if(!additionalControl(i))ShowWindow(h(i),visible?SW_SHOWNA:SW_HIDE);
        }
    };
    if(activeTab==TabFace){
        wasExpanded=expanded;wasDiagnostic=diagnostic;
        if(expanded)advancedLayout(false);
        homeControls(false);
    }
    activeTab=id;
    if(id==TabFace){
        tools->suspend();ShowWindow(tools->w,SW_HIDE);
        homeControls(true);fillKeys();diagnostic=wasDiagnostic;advancedLayout(wasExpanded);
        showKey(true);refreshStatus();
    }else{
        layoutTools();ShowWindow(tools->w,SW_SHOWNA);
        if(embedded)moveCanvas(0,0);
    }
    RedrawWindow(wnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
