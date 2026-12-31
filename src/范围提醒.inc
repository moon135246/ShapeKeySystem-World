// Shared by every tab and both panel hosts for the lifetime of the DLL.
// A child notice keeps the game's message loop and slider capture intact.
bool rangeAlertShown{};
void dismissRangeAlert(){
    if(wnd)if(auto alert=h(RangeAlert))DestroyWindow(alert);
}
void positionRangeAlert(){
    auto alert=h(RangeAlert);if(!alert)return;
    RECT r{};GetClientRect(embedded?viewport:wnd,&r);
    if(embedded)MapWindowPoints(viewport,wnd,reinterpret_cast<POINT*>(&r),2);
    int width=std::min(px(424),int(r.right-r.left)-px(12)),height=px(140);
    SetWindowPos(alert,HWND_TOP,(r.left+r.right-width)/2,(r.top+r.bottom-height)/2,
        width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
}
void showRangeAlert(){
    if(rangeAlertShown)return;
    if(!CreateWindowExW(0,L"BUTTON",L"形态键已超出常规范围"_ui,
        WS_CHILD|WS_CLIPSIBLINGS|BS_OWNERDRAW|WS_TABSTOP,0,0,0,0,wnd,
        HMENU(INT_PTR(RangeAlert)),module,nullptr))return;
    rangeAlertShown=true;
    positionRangeAlert();
}
void drawRangeAlert(const DRAWITEMSTRUCT& d){
    auto dc=d.hDC;auto r=d.rcItem;
    const auto& c=skin::panelColors();
    skin::fill(dc,r,c.field);skin::border(dc,r,skin::outsideInk());
    skin::fill(dc,{0,0,r.right,px(3)},skin::outsideInk());
    auto row=[&](int y,int height){return RECT{px(6),px(y),r.right-px(6),px(y+height)};};
    skin::type(dc,row(11,26),L"形态键已超出常规范围"_ui,strongFont,skin::outsideInk(),DT_CENTER);
    skin::type(dc,row(41,22),L"权重超出 0～1，可能出现穿模或表情异常。"_ui,font,c.ink,DT_CENTER);
    skin::type(dc,row(64,22),L"建议用表情镜检查效果。本次启动仅提醒一次。"_ui,smallFont,c.muted,DT_CENTER);
    RECT ok{r.right/2-px(57),px(96),r.right/2+px(57),px(126)};
    skin::fill(dc,ok,d.itemState&ODS_SELECTED?c.card:c.active);
    skin::border(dc,ok,d.itemState&ODS_FOCUS?c.jade:c.brass);
    skin::type(dc,ok,L"我知道了"_ui,buttonFont,c.brass,DT_CENTER);
}
