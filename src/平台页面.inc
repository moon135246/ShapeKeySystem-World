#include "平台排版.inc"

// This history deliberately contains no HWND, live game pointer or model.
// Edits are already published to PanelData; switching plugins only replaces
// the controls. Restore selection by mesh identity & key, never by row index.
struct ViewHistory {
    std::wstring query,message;
    KeyChoice key;
    int category{},top{},x{},y{};
    DWORD cursor{},end{};
    bool advanced{},diagnostics{},english{};
    unsigned actor{};
} history;

void releaseCanvas(HWND w) noexcept {
    if(w!=wnd)return;
    KillTimer(w,1);
    if(activeTab!=TabFace){expanded=wasExpanded;diagnostic=wasDiagnostic;}
    dropTools();
    if(ready){
        ready=false;
        try{
            ViewHistory next;
            next.english=pageEnglish;next.query=label(h(Search));next.message=label(h(Status));next.key=selectedKey();
            SendMessageW(h(Search),EM_GETSEL,WPARAM(&next.cursor),LPARAM(&next.end));
            next.category=sel(Category);next.top=int(SendMessageW(h(Keys),LB_GETTOPINDEX,0,0));
            next.advanced=expanded;next.diagnostics=diagnostic;next.actor=inspected;
            next.x=scrollX;next.y=scrollY;
            history=std::move(next);
        }catch(...){}
    }
    if(GetCapture()&&IsChild(w,GetCapture()))ReleaseCapture();
    if(tip){if(IsWindow(tip))DestroyWindow(tip);tip=nullptr;}
    if(data){
        std::lock_guard guard(data->lock);
        data->wantNetwork=false;data->network.reset();
    }
    network.reset();filtered.clear();outfit.reset();legacy.reset();current.reset();
    shownInHub=false;hoverZone=-1;cancelDrag=false;character=-1;inspected=0;
    expanded=diagnostic=false;scrollX=scrollY=0;
    wnd=nullptr;
}
void refreshHubVisibility(){
    auto top=GetAncestor(wnd,GA_ROOT);
    bool shown=IsWindowVisible(wnd)&&!IsIconic(top);
    if(shown==shownInHub)return;
    shownInHub=shown;
    if(!shown)dismissRangeAlert();
    {
        std::lock_guard guard(data->lock);
        data->wantNetwork=shown&&diagnostic;
        if(shown)++data->reviewRequest;
        else data->network.reset();
    }
    if(!shown){network.reset();if(tools)tools->suspend();return;}
    if(tools&&activeTab!=TabFace)tools->resume();
    sampleState();reloadSlots();syncMode();showKey(true);refreshStatus();
}
int mirrorDpi(){
    if(!embedded)return dpi;
    RECT panel{};GetWindowRect(GetAncestor(wnd,GA_ROOT),&panel);
    auto g=mirror::layout::client(game);
    int gap=std::max(panel.left-g.left,g.right-panel.right);
    // Prefer the larger clear side. Never shrink the controls below 75%.
    return std::min(popupDpi,std::max(72,std::min(gap*96/452,int(g.bottom-g.top-16)*96/550)));
}
LRESULT CALLBACK focusScroll(HWND item,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_SETFOCUS&&viewport)PostMessageW(viewport,WM_APP+9,0,0);
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(item,focusScroll,id);
    return DefSubclassProc(item,msg,wp,lp);
}
bool openCanvas(HWND parent){
    embedded=parent!=nullptr;
    ready=false;shownOnce=false;
    expanded=history.advanced;diagnostic=expanded&&history.diagnostics;inspected=history.actor;
    scrollX=history.x;scrollY=history.y;
    RECT r{0,0,px(panelWidth),px(compactHeight)};
    if(embedded){
        GetClientRect(parent,&r);
        geometry=platform::Geometry::measure(r.right,r.bottom,expanded,diagnostic);
    }
    if(!updateFonts(embedded?geometry.scale:popupDpi))return false;
    const DWORD flags=WS_CLIPCHILDREN|(embedded?WS_CHILD|WS_CLIPSIBLINGS:WS_POPUP);
    const DWORD extended=embedded?WS_EX_CONTROLPARENT:WS_EX_TOOLWINDOW;
    if(!embedded){
        r={0,0,px(panelWidth),px(compactHeight)};
        AdjustWindowRectExForDpi(&r,flags,FALSE,extended,dpi);
    }
    wnd=CreateWindowExW(extended,platform::panelClass,L"世界形态键"_ui,flags,0,0,r.right-r.left,r.bottom-r.top,
                        embedded?parent:game,nullptr,module,nullptr);
    if(!wnd)return false;
    pageEnglish=lang::english();pageManaged=lang::bound.load();
    sampleState();widgets();
    for(int id=Slot;id<=LastControl;++id){
        if(id==MeshBox||(id==ClosePanel&&embedded))continue;
        if(embedded&&!expanded&&additionalControl(id))continue;
        if(!h(id))return false;
    }
    select(Category,history.category);
    SetWindowTextW(h(Search),history.query.c_str());
    SendMessageW(h(Search),EM_SETSEL,history.cursor,history.end);
    caption(MirrorButton,mirror::showing()?L"关闭表情镜"_ui:L"打开表情镜"_ui);
    {std::lock_guard guard(data->lock);outfit=data->outfit;current=data->effective;legacy=data->control;}
    refreshCharacters();fillKeys(history.key);syncMode();
    advancedLayout(expanded);
    if(auto k=key();k&&k->name==history.key.name&&rowId()==history.key.row){
        SendMessageW(h(Keys),LB_SETTOPINDEX,std::max(0,history.top),0);
        if(embedded)moveCanvas(history.x,history.y);
        if(history.english==pageEnglish)tell(history.message);
    }
    refreshStatus();saves.display();
    if(!SetTimer(wnd,1,125,nullptr))return false;
    ready=true;
    if(embedded){
        for(int id=Slot;id<=LastControl;id++)if(!additionalControl(id)&&h(id)&&!(id==Language&&pageManaged))ShowWindow(h(id),SW_SHOWNA);
        ShowWindow(wnd,SW_SHOWNA);
    }
    return true;
}
LRESULT CALLBACK pageProcedure(HWND page,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    try{
        switch(msg){
        case platform::languageChanged:if(page==viewport)updateLanguage();return 0;
        case WM_SIZE:if(page==viewport&&wnd&&ready)layoutHub();return 0;
        case WM_ERASEBKGND:{RECT r{};GetClientRect(page,&r);FillRect(HDC(wp),&r,brushes().back);return 1;}
        case WM_APP+9:if(page==viewport&&wnd&&ready)revealControl(GetFocus());return 0;
        case WM_VSCROLL:case WM_HSCROLL:case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:{
            if(page!=viewport||!wnd||!ready||((msg==WM_VSCROLL||msg==WM_HSCROLL)&&lp))break;
            bool horizontal=msg==WM_HSCROLL||msg==WM_MOUSEHWHEEL||
                (msg==WM_MOUSEWHEEL&&((LOWORD(wp)&MK_SHIFT)||!(GetWindowLongW(page,GWL_STYLE)&WS_VSCROLL)));
            SCROLLINFO s{sizeof(s),SIF_ALL};
            if(!GetScrollInfo(page,horizontal?SB_HORZ:SB_VERT,&s)||s.nMax<int(s.nPage))break;
            int target=s.nPos;
            if(msg==WM_MOUSEWHEEL||msg==WM_MOUSEHWHEEL){
                target+=MulDiv(GET_WHEEL_DELTA_WPARAM(wp),px(msg==WM_MOUSEWHEEL?-44:44),WHEEL_DELTA);
            }else switch(LOWORD(wp)){
                case SB_LINEUP:target-=px(18);break;
                case SB_LINEDOWN:target+=px(18);break;
                case SB_PAGEUP:target-=int(s.nPage);break;
                case SB_PAGEDOWN:target+=int(s.nPage);break;
                case SB_TOP:target=0;break;
                case SB_BOTTOM:target=s.nMax;break;
                case SB_THUMBPOSITION:case SB_THUMBTRACK:target=s.nTrackPos;break;
            }
            moveCanvas(horizontal?target:scrollX,horizontal?scrollY:target);
            return 0;}
        case WM_NCDESTROY:if(page==viewport){viewport=nullptr;embedded=false;}break;
        }
    }catch(...){return 0;}
    return DefWindowProcW(page,msg,wp,lp);
}
HWND WINAPI createHubPage(HWND parent,void* context) noexcept {
    if(!registration.accepting.load()||!parent||context!=data||wnd||viewport||
       GetWindowThreadProcessId(parent,nullptr)!=GetCurrentThreadId())return nullptr;
    try{
        RECT r{};GetClientRect(parent,&r);
        viewport=CreateWindowExW(WS_EX_CONTROLPARENT,platform::rootClass,lang::english()?L"Shape Key System":platform::displayName,
            WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,r.right,r.bottom,parent,nullptr,module,nullptr);
        if(viewport&&openCanvas(viewport))return viewport;
    }catch(...){}
    if(viewport)DestroyWindow(viewport);
    data->uiMode=platform::pageFailed;
    registration.recover(); // unregister on the worker after the callback returns
    return nullptr;
}
#include "平台控制.inc"
