#pragma once
#include <windows.h>
#include <cwchar>

namespace sks::mirror {
// Hub 0.4 puts a non-activating, nearly transparent pointer window between
// itself and MHW after reopening. The independent mirror is also owned by
// MHW. Restore only our relative position, never disable the Hub's barrier.
struct MirrorOrder {
    static constexpr auto panelName=L"WorldPluginHub.Panel.v1";
    ULONGLONG next=0;
    static bool matches(HWND h,const wchar_t* expected) noexcept {
        wchar_t name[96]{};
        DWORD pid{};
        return h&&GetWindowThreadProcessId(h,&pid)&&pid==GetCurrentProcessId()&&
            IsWindowVisible(h)&&!IsIconic(h)&&GetClassNameW(h,name,96)>0&&!wcscmp(name,expected);
    }
    static bool restore(HWND self,HWND game) noexcept {
        HWND front=GetForegroundWindow();
        if(front!=game&&!matches(front,panelName))return false;
        if(!self||!game||GetWindow(self,GW_OWNER)!=game)return false;
        HWND w=self;
        // Inspect only siblings directly ahead of the mirror. A visible app,
        // a menu, or the Hub panel itself must never be raised or lowered.
        for(int n=0;n<32&&w;++n){
            w=GetWindow(w,GW_HWNDPREV);
            if(!w||w==front||w==game)break;
            if(GetWindow(w,GW_OWNER)!=game||!matches(w,L"WorldPluginHub.Pointer.v1"))continue;
            HWND panel=front==game?GetWindow(w,GW_HWNDPREV):front;
            if(!matches(panel,panelName)||GetWindowThreadProcessId(panel,nullptr)!=GetWindowThreadProcessId(w,nullptr))return false;
            RECT a{},b{},overlap{};
            if(!GetWindowRect(w,&a)||!GetWindowRect(self,&b)||!IntersectRect(&overlap,&a,&b))return false;
            if(GetForegroundWindow()!=front)return false;
            // While MHW has focus Hub requires its panel and pointer window
            // to be adjacent. Do not start a z-order contest with its timer.
            HWND after=front==game?HWND_TOP:panel;
            return SetWindowPos(self,after,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER)!=FALSE;
        }
        return false;
    }
    void tick(HWND self,HWND game,ULONGLONG now) noexcept {
        if(now<next)return;
        next=now+60;
        restore(self,game);
    }
};

// World leaves exclusive mode while the panel has focus. A second visible
// popup can immediately undo the game's own fullscreen restore, even with
// WS_EX_NOACTIVATE. Read the requested mode, not the temporary window rect.
struct FullscreenMirror {
    bool exclusive=false;
    ULONGLONG nextRead=0;
    void refresh(const wchar_t* options,ULONGLONG now) noexcept {
        if(now<nextRead)return;
        nextRead=now+1000;
        wchar_t mode[48]{};
        if(GetPrivateProfileStringW(L"GraphicsOption",L"ScreenMode",L"",mode,48,options))
            exclusive=!_wcsicmp(mode,L"FullScreen");
    }
    bool canShow(HWND front) const noexcept {
        return !exclusive||MirrorOrder::matches(front,MirrorOrder::panelName)||
               MirrorOrder::matches(front,L"WorldShapeKeysPanel");
    }
};
}
