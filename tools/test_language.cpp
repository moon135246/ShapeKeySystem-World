// Hidden Win32 controls, no game, input simulation or foreground windows.
#include "中文面板.cpp"
#include <iostream>
namespace sks::mirror {void toggle(HWND,HWND,int,const std::filesystem::path&){}}
namespace sks {
namespace {
namespace fs=std::filesystem;
fs::path output;
void snapshot(const wchar_t* name){
    RECT rc{};GetClientRect(wnd,&rc);
    Gdiplus::Bitmap picture(rc.right,rc.bottom,PixelFormat32bppRGB);
    {
        Gdiplus::Graphics g(&picture);
        auto dc=g.GetHDC();
        SendMessageW(wnd,WM_PRINT,WPARAM(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
        g.ReleaseHDC(dc);
    }
    CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    check(picture.Save((output/name).c_str(),&png)==Gdiplus::Ok,"save preview");
}
void clickButton(int id){
    SendMessageW(wnd,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),LPARAM(h(id)));
}
bool visible(int id){return (GetWindowLongW(h(id),GWL_STYLE)&WS_VISIBLE)!=0;}
WphLanguageChanged notify{};
int binds{},registers{},removes{};
WphApiV1 hub{sizeof(WphApiV1),WPH_ABI_V1,
    [](const WphPluginV1* entry,WphHandle* out)->WphResult{
        ++registers;*out=12;return entry->create_page==createHubPage?WPH_OK:WPH_INVALID;
    },
    [](WphHandle)->WphResult{
        if(!removes++)return WPH_BUSY;
        notify=nullptr;return WPH_OK;
    }};
WphLanguageApiV1 languageApi{sizeof(WphLanguageApiV1),WPH_LANGUAGE_ABI_V1,
    []()->uint32_t{return WPH_LANG_ZH;},
    [](WphHandle id,const WphLocalizationV1* l)->WphResult{
        if(!binds++)return WPH_BUSY;
        if(id!=12||!l||!l->on_change||wcscmp(l->name_en,L"Shape Key System")||!l->description_en)return WPH_INVALID;
        notify=l->on_change;
        notify(id,WPH_LANG_ZH,viewport,data);
        check(!lang::bound,"ownership before successful bind");
        return WPH_OK;
    }};
void notifyPage(unsigned language){
    notify(12,language,viewport,data);
    MSG msg{};
    while(viewport&&PeekMessageW(&msg,viewport,platform::languageChanged,platform::languageChanged,PM_REMOVE))
        DispatchMessageW(&msg);
}
void run(){
    PanelData state;data=&state;
    auto home=output/L"fixture";
    fs::create_directories(home);
    state.file=home/L"profiles.txt";state.health.clear();state.live.mode="auto";
    std::ofstream(home/L"ui.ini",std::ios::binary)<<"[Appearance]\r\nPanel=Light\r\nMirror=Dark\r\n";
    auto model=std::make_shared<Model>();
    auto& mesh=model->meshes.emplace_back();
    mesh.materialName="Face_Base";mesh.relative=true;
    for(auto name:{"Basis","eyeBlinkLeft","eyeBlinkRight","eyeWideLeft","eyeWideRight","jawOpen","mouthSmileLeft","mouthSmileRight","cheekPuff","browInnerUp"}){
        auto& k=mesh.keys.emplace_back();k.name=name;k.high=1.f;k.mask=-1;
    }
    std::array<SlotView,modelSlots> slots{};
    slots[2]={"pl\\f_equip\\pl105_0000\\arm\\mod\\f_arm105_0000",model,true,1,true};
    state.outfit=std::make_shared<Outfit>(slots);state.resolve();
    for(auto& e:lang::dictionary)check(lang::lookup(e.key)==e.text,"duplicate or missing dictionary key");
    for(auto& signal:signalSpecs)check(lang::lookup(signal.label)!=nullptr,"missing native signal");
    for(auto& npc:picker::names)check(lang::lookup(npc.title)!=nullptr,"missing NPC");
    for(int mode=0;mode<3;mode++){
        auto dir=home/std::to_string(mode);fs::create_directories(dir);
        std::ofstream(dir/L"ui.ini",std::ios::binary)<<"[Appearance]\nPanel=Dark\nMirror=Light\n"
            <<(mode==0?"":mode==1?"KeyNames=Raw\n":"KeyNames=Both\n");
        skin::Appearance local;local.load(dir);
        check(local.keyNames()==mode&&!local.localEnglish()&&local.mirrorLight()&&!local.panelLight(),"legacy settings");
        local.switchLanguage();local.process();local.load(dir);
        check(local.localEnglish()&&local.keyNames()==mode&&local.mirrorLight()&&!local.panelLight(),"English persistence");
        local.choose(true,false);local.cycleNames();local.process();local.load(dir);
        check(local.localEnglish()&&local.keyNames()==(mode+1)%3&&!local.mirrorLight(),"independent flags");
        local.switchLanguage();local.process();local.load(dir);
        check(!local.localEnglish(),"Chinese persistence");
    }
    std::cout<<"PASS dictionary, native signals, NPCs and preference round trips\n";
    game=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,0,0,940,730,nullptr,nullptr,nullptr,nullptr);
    skin::Portrait art;
    check(game&&setupPanel(art),"init");
    popupDpi=144;
    registration.poll(0,nullptr,createHubPage,data);
    check(registration.allowShortcut()&&openCanvas(nullptr),"standalone");
    check(visible(Language)&&label(h(Language))==L"English","switch target");
    clickButton(Advanced);select(GainBox,3);
    check(!filtered.empty(),"keys");
    snapshot(L"standalone-zh.png");
    auto rangeKey=key()->name;
    auto moveSlider=[&](int pos,float v){
        SendMessageW(h(Slider),TBM_SETPOS,TRUE,pos);
        SendMessageW(wnd,WM_HSCROLL,TB_THUMBTRACK,LPARAM(h(Slider)));
        check(edited()&&edited()->manual.at(rangeKey)==v,"range slider position");
    };
    auto beforeRange=state.revision;
    clickButton(ScaleRange);
    check(weightSlider.scale()==1&&state.revision==beforeRange&&
          SendMessageW(h(Slider),TBM_GETRANGEMAX,0,0)==3000,"range switch changed a pose");
    moveSlider(500,-.5f);check(label(h(Value))==L"-0.500","negative reading");
    snapshot(L"extended-negative.png");
    moveSlider(1000,0);moveSlider(2000,1);moveSlider(2500,1.5f);
    check(label(h(Value))==L"1.500","positive reading");
    snapshot(L"extended-positive.png");
    clickButton(ScaleRange);moveSlider(0,-10);moveSlider(20000,10);
    clickButton(ScaleRange);check(weightSlider.scale()==0&&edited()->manual.at(rangeKey)==10,"range switch clamped weight");
    clickButton(Release);check(!edited()||!edited()->manual.contains(rangeKey),"restore follow");
    std::cout<<"PASS expression slider 0..1, -1..2, -10..10, zero, unity, follow and view-only switching\n";
    state.standaloneKey=VK_F11;
    caption(ClosePanel,std::wstring(platform::keyLabel(state.standaloneKey))+L"   收起"_ui);
    snapshot(L"standalone-opti-zh.png");
    caption(Search,L"Direwolf");check(filtered.size()==9,"bilingual gear search");
    caption(Search,L"eye");select(Category,2);fillKeys();
    check(key()!=nullptr,"eye filter");
    auto name=key()->name;auto revision=state.revision;
    clickButton(Language);
    check(lang::english()&&label(h(Language))==L"中文"&&label(h(TabSculpt))==L"Sculpt","switch");
    check(key()&&key()->name==name&&sel(Category)==2&&label(h(Search))==L"eye"&&sel(GainBox)==3&&revision==state.revision,"state");
    check(itemText(h(Source),CB_GETLBTEXTLEN,CB_GETLBTEXT,2)==L"Blink (L)","signals");
    snapshot(L"standalone-opti-en.png");
    check(label(h(ClosePanel)).find(L"Ctrl+F11")==0,"alternate binding after language change");
    state.standaloneKey=VK_NEXT;
    caption(ClosePanel,std::wstring(platform::keyLabel(state.standaloneKey))+L"   收起"_ui);
    snapshot(L"standalone-en.png");
    clickButton(PanelDark);
    snapshot(L"standalone-dark.png");
    clickButton(PanelLight);
    skin::appearance.process();
    skin::Appearance saved;saved.load(home);check(saved.localEnglish(),"local persistence");
    auto& db=combo::service();db.running=true;
    auto& actor=db.actors[1];actor.actor.kind=WSK_LOCAL;actor.actor.status=WSK_OK;
    actor.actor.target={1,1};actor.add(mesh,2,slots[2].path,1,2);actor.initialize({});
    actor.actor.keyCount=unsigned(actor.keys.size());
    for(int i=TabSculpt;i<=TabFiles;++i){
        clickButton(i);check(tools&&tools->page==i-TabFace,"tab");
        check(!visible(ScaleRange),"expression range overlaps tool tabs");
        if(i==TabSculpt){
            auto& t=*tools;
            check(t.selected()&&t.slider.available,"test actor selection");
            t.set(studio::Precise,L"-0.5");t.command(studio::Apply,BN_CLICKED);
            auto captured=t.captureTrials();
            check(t.slider.scale()==1&&captured.starts_with("key+ ")&&captured.ends_with(" -0.5\n"),"extended trial capture");
            t.command(studio::AddKey,BN_CLICKED);
            auto preset=combo::parse(t.draft());
            auto& c=preset.groups.at(0).options.at(0).keys.at(0);
            check(c.extended&&c.amount==-.5f,"extended trial draft");
            t.msg(studio::Weight,TBM_SETPOS,TRUE,2500);
            SendMessageW(t.w,WM_HSCROLL,TB_THUMBTRACK,LPARAM(t.h(studio::Weight)));
            check(t.numeric(studio::Precise)==1.5f&&t.captureTrials().ends_with(" 1.5\n"),"extended trial slider");
            t.command(studio::Track,BN_CLICKED);
            check(t.draft().find("track+ ")!=std::string::npos,"extended trial track");
            snapshot(L"sculpt-extended.png");
            t.command(studio::Follow,BN_CLICKED);check(t.captureTrials().empty(),"trial release");
            std::cout<<"PASS sculpt precise entry, slider, trial capture, draft, animation and release\n";
        }
        tools->msg(studio::Doc,EM_SETSEL,0,-1);
        tools->msg(studio::Doc,EM_REPLACESEL,TRUE,LPARAM(L"草稿 / unsaved"));
        check(tools->dirty,"dirty on edit");
        tools->set(studio::Alias,L"关闭");tools->set(studio::Note,L"表情");
        tools->set(studio::Filter,L"");
        auto doc=tools->h(studio::Doc);
        clickButton(Language);clickButton(Language);
        check(doc==tools->h(studio::Doc)&&tools->value(studio::Doc)==L"草稿 / unsaved"&&tools->dirty&&
              tools->value(studio::Alias)==L"关闭"&&tools->value(studio::Note)==L"表情"&&activeTab==i,"draft");
        snapshot((L"tab-"+std::to_wstring(i-TabFace)+L".png").c_str());
    }
    clickButton(TabFace);check(visible(ScaleRange),"restore range button");clickButton(Advanced);
    db.running=false;db.actors.clear();
    DestroyWindow(wnd);
    std::cout<<"PASS standalone startup, translation, search, selection, gains, drafts, 8 tabs\n";
    platform::Registration old;
    old.poll(0,&hub,createHubPage,data);
    check(old.handle&&!lang::bound&&old.languageDone,"old Hub");
    old.stop();old.poll(1000,&hub,createHubPage,data);old.poll(1400,&hub,createHubPage,data);
    auto denied=languageApi;
    denied.bind=[](WphHandle,const WphLocalizationV1*)->WphResult{return WPH_INVALID;};
    platform::Registration failed;
    failed.poll(0,&hub,createHubPage,data,&denied);
    check(!lang::bound&&failed.handle&&failed.languageDone&&lang::english(),"failed bind retains local language");
    failed.stop();failed.poll(1000,&hub,createHubPage,data);
    registers=removes=0;
    registration.poll(1000,&hub,createHubPage,data,&languageApi);
    check(!lang::bound&&lang::english()&&binds==1&&registration.handle,"busy");
    check(createHubPage(game,data)!=nullptr,"create page");layoutHub();
    check(visible(Language)&&label(h(Language))==L"中文","local fallback");
    snapshot(L"hub-fallback.png");
    registration.poll(2000,&hub,createHubPage,data,&languageApi);
    SendMessageW(wnd,WM_TIMER,1,0);
    check(registers==1&&binds==2&&lang::bound&&!visible(Language)&&!lang::english(),"Hub takeover");
    snapshot(L"hub-zh.png");
    clickButton(Language);check(!lang::english()&&skin::appearance.localEnglish(),"managed guard");
    notifyPage(WPH_LANG_EN);check(label(h(TabFiles))==L"Presets"&&!visible(Language),"live Hub English");
    snapshot(L"hub-en.png");
    SetWindowPos(game,nullptr,0,0,540,398,SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(viewport,nullptr,0,0,540,398,SWP_NOZORDER|SWP_NOACTIVATE);
    layoutHub();snapshot(L"hub-small.png");
    SetWindowPos(game,nullptr,0,0,940,730,SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(viewport,nullptr,0,0,940,730,SWP_NOZORDER|SWP_NOACTIVATE);
    layoutHub();
    clickButton(TabRules);tools->set(studio::Doc,L"编辑中");tools->msg(studio::Signal,CB_SETCURSEL,6);
    notifyPage(WPH_LANG_ZH);
    check(activeTab==TabRules&&tools->value(studio::Doc)==L"编辑中"&&tools->index(studio::Signal)==6,"Hub draft");
    skin::appearance.choose(false,false);skin::appearance.process();saved.load(home);
    check(saved.localEnglish()&&!saved.panelLight()&&!lang::english(),"Hub never saves its language");
    DestroyWindow(viewport);
    notifyPage(WPH_LANG_EN);
    check(createHubPage(game,data)&&label(h(TabRules))==L"Rules"&&!visible(Language),"remount");
    notifyPage(WPH_LANG_ZH);
    DestroyWindow(viewport);
    registration.recover();registration.poll(3000,&hub,createHubPage,data);
    check(lang::bound&&!lang::english(),"busy unregister");
    registration.poll(3400,&hub,createHubPage,data);
    check(!notify&&!lang::bound&&lang::english()&&registration.allowShortcut(),"retired");
    check(openCanvas(nullptr)&&visible(Language)&&label(h(Language))==L"中文","standalone restored");
    DestroyWindow(wnd);cleanupPanel();DestroyWindow(game);
    std::cout<<"PASS late Hub, legacy fallback, busy bind, language callback, remount, busy unregister, restore\n";
}
}
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2||!std::filesystem::path(argv[1]).is_absolute())return 2;
    sks::output=argv[1];
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RoInitialize(RO_INIT_SINGLETHREADED);
    ULONG_PTR token{};Gdiplus::GdiplusStartupInput options;
    Gdiplus::GdiplusStartup(&token,&options,nullptr);
    try{sks::run();}catch(const std::exception& ex){std::cerr<<"FAIL "<<ex.what()<<"\n";return 1;}
    Gdiplus::GdiplusShutdown(token);RoUninitialize();return 0;
}
