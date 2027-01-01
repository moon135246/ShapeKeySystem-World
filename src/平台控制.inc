// The window class is shared by the Hub child and the standalone fallback. Never
// install the shortcut on the Hub thread or run both interfaces at once.
LRESULT CALLBACK canvasProcedure(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    try{return proc(w,msg,wp,lp);}
    catch(...){return DefWindowProcW(w,msg,wp,lp);}
}
bool setupPanel(skin::Portrait& art){
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(game,MONITOR_DEFAULTTONEAREST),&monitor);
    auto work=monitor.rcWork;
    int winDpi=GetDpiForWindow(game);
    popupDpi=std::min({MulDiv(winDpi?winDpi:96,4,3),std::max(60,int((work.bottom-work.top-24)*96/advancedHeight)),
                  std::max(60,int((work.right-work.left-24)*96/panelWidth))});
    popupDpi=mirror::layout::initialDpi(popupDpi,mirror::layout::client(game),monitor.rcMonitor,panelWidth,advancedHeight);
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_BAR_CLASSES|ICC_WIN95_CLASSES};
    if(!InitCommonControlsEx(&init))return false;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&canvasProcedure),&module))return false;
    skin::appearance.load(data->file.parent_path());
    labels::moduleHandle=module;
    labels::loadTables(data->file.parent_path());
    for(int i=0;i<2;++i){
        const auto& c=skin::colors(i!=0);
        surfaces[i]={CreateSolidBrush(c.header),CreateSolidBrush(c.bg),CreateSolidBrush(c.card),CreateSolidBrush(c.field)};
    }
    art.load(module);portrait=&art;
    WNDCLASSW cls{};cls.lpfnWndProc=canvasProcedure;cls.lpszClassName=platform::panelClass;
    cls.hInstance=module;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hbrBackground=nullptr;
    if(!RegisterClassW(&cls))return false;
    cls.lpfnWndProc=pageProcedure;cls.lpszClassName=platform::rootClass;
    if(!RegisterClassW(&cls)){
        registration.final=true;registration.status=platform::classFailed;
        data->uiMode=platform::classFailed;
    }
    cls.lpfnWndProc=studio::handle;cls.lpszClassName=toolClass;
    if(!RegisterClassW(&cls)){UnregisterClassW(platform::rootClass,module);UnregisterClassW(platform::panelClass,module);return false;}
    return true;
}
void cleanupPanel(){
    UnregisterClassW(toolClass,module);
    UnregisterClassW(platform::rootClass,module);UnregisterClassW(platform::panelClass,module);
    dropFonts(fonts());useFonts({});
    for(auto& s:surfaces){
        for(auto b:{s.header,s.back,s.card,s.field})if(b)DeleteObject(b);
        s={};
    }
    portrait=nullptr;
}
struct PanelWorker {
    HWND popup{};
    UINT shortcut{};
    platform::Shortcuts choices;
    uint64_t nextCheck{};
    void key(bool enable,uint64_t now=0){
        if(enable&&now>=nextCheck&&(!popup||!IsWindowVisible(popup))){
            nextCheck=now+2000;
            try{
                const auto root=data->file.parent_path().parent_path().parent_path().parent_path();
                choices=platform::standaloneShortcuts(root,platform::optiActive(root));
            }catch(...){ /* A failed probe must not disable the panel. */ }
        }
        if(shortcut&&(!enable||!choices.contains(shortcut))){
            if(!UnregisterHotKey(nullptr,platform::popupKeyId))return;
            shortcut=0;
        }
        if(enable&&!shortcut){
            shortcut=choices.bind([](UINT key){
                return RegisterHotKey(nullptr,platform::popupKeyId,MOD_NOREPEAT|platform::modifiers(key),key)!=FALSE;
            });
            if(shortcut&&data->standaloneKey.exchange(shortcut)!=shortcut&&popup)
                caption(ClosePanel,std::wstring(platform::keyLabel(shortcut))+L"   收起"_ui);
        }
    }
    void tick(uint64_t now){
        skin::appearance.process();saves.process();
        if(labels::reload.exchange(false))labels::loadTables(data->file.parent_path());
        if(popup&&!IsWindow(popup))popup=nullptr;
        if(registration.needsPoll(now)&&(!popup||!IsWindowVisible(popup))){
            auto api=WphFindApiV1();
            if(api){
                key(false);
                if(popup){DestroyWindow(popup);popup=nullptr;}
            }
            registration.poll(now,api,createHubPage,data,api?WphFindLanguageApiV1():nullptr);
            data->uiMode=registration.status;
        }
        const bool standalone=registration.allowShortcut();
        key(standalone&&inGame(),now);
        if(!standalone)data->standaloneKey=0;
    }
    void open(){
        if(!registration.allowShortcut()||!inGame())return;
        try{
            if(!popup){
                if(!openCanvas(nullptr)){if(wnd)DestroyWindow(wnd);return;}
                popup=wnd;
            }
            toggle();
        }catch(...){if(!popup&&wnd)DestroyWindow(wnd);}
    }
    void close(){
        key(false);
        if(popup){DestroyWindow(popup);popup=nullptr;}
        registration.stop();
        while(registration.handle){
            registration.poll(GetTickCount64(),WphFindApiV1(),createHubPage,data);
            if(registration.handle)Sleep(100);
        }
        skin::appearance.process();saves.process();
    }
};
void panelLoop(){
    HRESULT apt=RoInitialize(RO_INIT_SINGLETHREADED);
    struct Apartment {HRESULT hr;~Apartment(){if(SUCCEEDED(hr))RoUninitialize();}} apartment{apt};
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    while(!game){
        HWND found=FindWindowW(nullptr,L"MONSTER HUNTER: WORLD(421810)");
        DWORD pid=0;GetWindowThreadProcessId(found,&pid);
        if(found&&pid==GetCurrentProcessId())game=found;else Sleep(350);
    }
    ULONG_PTR token{};Gdiplus::GdiplusStartupInput gi;
    if(Gdiplus::GdiplusStartup(&token,&gi,nullptr)!=Gdiplus::Ok)return;
    struct ImagingSession{ULONG_PTR token;~ImagingSession(){Gdiplus::GdiplusShutdown(token);}} imaging{token};
    skin::Portrait art;
    if(!setupPanel(art))return;
    auto timer=SetTimer(nullptr,0,125,nullptr);
    if(!timer){cleanupPanel();return;}
    skin::appearance.enableRangeApi(true);
    PanelWorker worker;worker.tick(GetTickCount64());
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){
        if(!msg.hwnd&&msg.message==WM_TIMER&&msg.wParam==timer){worker.tick(GetTickCount64());continue;}
        if(platform::popupKeyMessage(msg,worker.shortcut)){worker.open();continue;}
        if(worker.popup&&IsWindowVisible(worker.popup)){
            if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){hide();continue;}
            if(IsDialogMessageW(worker.popup,&msg))continue;
        }
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    skin::appearance.enableRangeApi(false);
    KillTimer(nullptr,timer);
    worker.close();cleanupPanel();
}
