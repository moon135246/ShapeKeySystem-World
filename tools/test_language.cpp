// Hidden Win32 controls, no game, input simulation or foreground windows.
// Only the OS picker and modal reply are substituted. Exercise the actual
// WM_COMMAND handlers, option filters, confirmation text and disk writes.
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <string>
namespace dialogs {
std::wstring path,title,warning,filter;
DWORD selection=1;
UINT flags{};
int reply=IDCANCEL;
BOOL choose(OPENFILENAMEW* dialog){
    title=dialog->lpstrTitle;
    filter=dialog->lpstrFilter;
    dialog->nFilterIndex=selection;
    return !wcscpy_s(dialog->lpstrFile,dialog->nMaxFile,path.c_str());
}
int confirm(HWND,const wchar_t* text,const wchar_t*,UINT style){
    warning=text;flags=style;return reply;
}
}
#define GetOpenFileNameW dialogs::choose
#define GetSaveFileNameW dialogs::choose
#define MessageBoxW dialogs::confirm
#include "中文面板.cpp"
#undef GetOpenFileNameW
#undef GetSaveFileNameW
#undef MessageBoxW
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
        // WM_PRINT enumerates children front to back without sibling clipping.
        // Verify the real z order, then composite the top child last.
        if(auto alert=h(RangeAlert)){
            check(GetTopWindow(wnd)==alert,"range notice behind a sibling");
            RECT box{};GetWindowRect(alert,&box);MapWindowPoints(nullptr,wnd,(POINT*)&box,2);
            int saved=SaveDC(dc);
            SetViewportOrgEx(dc,box.left,box.top,nullptr);
            SendMessageW(alert,WM_PRINT,WPARAM(dc),PRF_CLIENT|PRF_ERASEBKGND);
            RestoreDC(dc,saved);
        }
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
void run(std::wstring_view first){
    PanelData state;data=&state;
    auto home=output/L"fixture"/std::to_string(GetTickCount64());
    fs::create_directories(home);
    state.file=home/L"profiles.txt";state.health.clear();state.live.mode="auto";
    constexpr auto initialUi="[Appearance]\r\nPanel=Light\r\nMirror=Dark\r\n";
    std::ofstream(home/L"ui.ini",std::ios::binary)<<initialUi;
    auto model=std::make_shared<Model>();
    auto& mesh=model->meshes.emplace_back();
    mesh.materialName="Face_Base";mesh.relative=true;
    for(auto name:{"Basis","eyeBlinkLeft","eyeBlinkRight","eyeWideLeft","eyeWideRight","jawOpen","mouthSmileLeft","mouthSmileRight","cheekPuff","browInnerUp"}){
        auto& k=mesh.keys.emplace_back();k.name=name;k.high=1.f;k.mask=-1;
    }
    if(!first.empty()){
        auto& authored=mesh.keys[1];
        authored.low=-1;authored.high=2;authored.value=1.25f;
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
        check(local.weightRange()==0,"legacy slider default");
        local.chooseWeightRange(mode);local.switchLanguage();local.process();local.load(dir);
        check(local.weightRange()==mode,"slider persistence");
        check(local.localEnglish()&&local.keyNames()==mode&&local.mirrorLight()&&!local.panelLight(),"English persistence");
        local.choose(true,false);local.cycleNames();local.process();local.load(dir);
        check(local.localEnglish()&&local.keyNames()==(mode+1)%3&&!local.mirrorLight(),"independent flags");
        local.switchLanguage();local.process();local.load(dir);
        check(!local.localEnglish()&&local.weightRange()==mode,"Chinese persistence");
        local.chooseWeightRange(0);local.process();local.load(dir);
        check(local.weightRange()==0&&!local.unsaved(),"restore default");
        std::ofstream(dir/L"ui.ini",std::ios::binary)<<"user edit";
        local.chooseWeightRange(2);local.process();
        check(local.unsaved()&&local.weightRange()==2,"preference conflict");
        std::string line;std::ifstream changed(dir/L"ui.ini");std::getline(changed,line);
        check(line=="user edit","overwrote edited preferences");
    }
    std::cout<<"PASS dictionary, native signals, NPCs and preference round trips\n";
    game=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,0,0,940,730,nullptr,nullptr,nullptr,nullptr);
    skin::Portrait art;
    check(game&&setupPanel(art),"init");
    skin::appearance.enableRangeApi(true);
    auto range=combo::table(WSK_ABI,sizeof(WSK_API))->weightRange;
    auto externalRange=[&](int mode){
        int result=WSK_ERROR;
        std::thread client([&]{result=range(mode);});client.join();
        check(result==mode&&range(-1)==mode,"worker range update");
        SendMessageW(wnd,WM_TIMER,1,0);
    };
    popupDpi=144;
    registration.poll(0,nullptr,createHubPage,data);
    check(registration.allowShortcut()&&openCanvas(nullptr),"standalone");
    check(visible(Language)&&label(h(Language))==L"English","switch target");
    auto chooseRange=[&](int mode){
        check(visible(ScaleRange)&&IsWindowEnabled(h(ScaleRange)),"missing advanced range");
        select(ScaleRange,mode);
        SendMessageW(wnd,WM_COMMAND,MAKEWPARAM(ScaleRange,CBN_SELCHANGE),LPARAM(h(ScaleRange)));
        check(skin::appearance.weightRange()==mode&&range(-1)==mode,"range selection");
    };
    auto ticks=[](HWND bar){return SendMessageW(bar,TBM_GETRANGEMAX,0,0);};
    auto chooseGain=[](int part){
        select(GainBox,part);
        SendMessageW(wnd,WM_COMMAND,MAKEWPARAM(GainBox,CBN_SELCHANGE),LPARAM(h(GainBox)));
    };
    auto slideGain=[](int percent){
        SendMessageW(h(BlinkScale),TBM_SETPOS,TRUE,percent);
        SendMessageW(wnd,WM_HSCROLL,TB_ENDTRACK,LPARAM(h(BlinkScale)));
    };
    auto checkRangeText=[]{
        check(visible(RoleFile)&&visible(RoleImport)&&visible(RoleExport)&&visible(Save),"missing profile controls");
        check(label(h(RoleFile)).starts_with(L"profiles/arkit.txt")&&visible(ResetGains)&&
              label(h(ResetGains))==(lang::english()?L"Reset all gains":L"恢复全部强度")&&
              label(h(RoleExport))==(lang::english()?L"Export profile":L"导出角色方案")&&
              label(h(RoleImport))==(lang::english()?L"Import profile":L"导入角色方案"),"profile translations");
        RECT client{};GetClientRect(wnd,&client);LONG right=0;
        for(int id:{RoleFile,RoleExport,RoleImport,Save}){
            auto item=h(id);RECT box{};GetWindowRect(item,&box);MapWindowPoints(nullptr,wnd,(POINT*)&box,2);
            auto dc=GetDC(item);auto old=SelectObject(dc,id==Save?buttonFont:font);
            auto text=label(item);SIZE size{};GetTextExtentPoint32W(dc,text.data(),int(text.size()),&size);
            SelectObject(dc,old);ReleaseDC(item,dc);
            check(box.left>=right&&box.bottom<=client.bottom&&box.right<=client.right&&
                  box.right-box.left>=size.cx+px(id==Save?20:5),"profile control clipped");
            right=box.right;
        }
        right=0;
        for(int id:{GainBox,BlinkLabel,BlinkScale,BlinkPeak,BlinkDefault,ResetGains}){
            auto item=h(id);RECT box{};GetWindowRect(item,&box);MapWindowPoints(nullptr,wnd,(POINT*)&box,2);
            check(box.left>=right&&box.right<=client.right&&box.bottom<=client.bottom,"gain controls overlap");
            right=box.right;
            if(id==GainBox||id==BlinkScale)continue;
            auto dc=GetDC(item);auto old=SelectObject(dc,font);
            auto text=label(item);
            if(id==BlinkPeak)text=std::wstring(L"峰值 左"_ui)+L"100%"+L" 右"_ui+L"100%";
            SIZE size{};GetTextExtentPoint32W(dc,text.data(),int(text.size()),&size);
            SelectObject(dc,old);ReleaseDC(item,dc);
            if(size.cx+px(4)>box.right-box.left){
                std::cerr<<"gain control "<<id<<" text "<<size.cx<<" available "<<box.right-box.left<<" at "<<dpi<<" DPI\n";
                check(false,"gain control clipped");
            }
        }
        auto box=h(ScaleRange);
        RECT rc{};GetClientRect(box,&rc);
        auto dc=GetDC(box);auto old=SelectObject(dc,font);
        int available=rc.right-px(6)-px(21);
        bool fits=true;
        for(int i=0;i<3;++i){
            auto text=itemText(box,CB_GETLBTEXTLEN,CB_GETLBTEXT,i);
            SIZE size{};GetTextExtentPoint32W(dc,text.data(),int(text.size()),&size);
            if(text.empty()||size.cx>available){
                std::cerr<<"range "<<i<<" needs "<<size.cx<<" px, available "<<available<<" at "<<dpi<<" DPI\n";
                fits=false;
            }
        }
        SelectObject(dc,old);ReleaseDC(box,dc);
        check(fits,"range text clipped");
    };
    check(!visible(ScaleRange),"range on collapsed page");
    if(first.empty())snapshot(L"expression-zh.png");
    clickButton(Advanced);
    check(visible(ScaleRange)&&sel(ScaleRange)==0&&SendMessageW(h(ScaleRange),CB_GETCOUNT,0,0)==3,"advanced ranges");
    if(first.empty()){
        checkRangeText();chooseGain(GainMouth);
        check(label(h(BlinkPeak))==L"默认 80%"&&label(h(BlinkLabel))==L"80%"&&!IsWindowEnabled(h(BlinkDefault))&&
              !IsWindowEnabled(h(ResetGains))&&!state.dirty&&state.onDisk.empty(),"fresh mouth UI");
        snapshot(L"advanced-zh.png");chooseGain(GainBlink);
        dialogs::path=(home.parent_path()/("share-"+std::to_string(GetTickCount64())+".txt")).wstring();
        clickButton(RoleExport);
        auto gainsBytes=roles::read(dialogs::path);
        check(!roles::decode(gainsBytes).full&&dialogs::title.find(L"arkit")!=std::wstring::npos&&
              dialogs::filter.starts_with(L"仅分区强度"),"export default");
        dialogs::selection=2;clickButton(RoleExport);
        check(roles::read(dialogs::path)==gainsBytes&&label(h(Status)).starts_with(L"导出失败"),"overwrote existing file");
        dialogs::path+=L".full.txt";clickButton(RoleExport);
        check(roles::decode(roles::read(dialogs::path)).full,"full button export");
        dialogs::selection=1;clickButton(RoleImport);
        check(dialogs::warning.find(L"会清除")!=std::wstring::npos&&(dialogs::flags&MB_DEFBUTTON2)&&!state.dirty,
              "cancel not default or overwritten");
        std::cout<<"PASS native role buttons, file scope, no clobber and default cancel (simulated OS dialogs)\n";
        {
            RoleView view;
            auto doc=roles::share(*current,*outfit,true);
            doc.profile.setBlink(doc.id,173);
            check(!importRole(view,doc,false,[](auto& s){
                check(s.find(L"173%")!=s.npos&&s.find(L"会清除")!=s.npos,"missing overwrite warning");
                return false;
            })&&!state.dirty&&state.revision==view.revision&&state.profile==view.edits,"cancel mutated profile");
            check(importRole(view,doc,true,[](auto& s){return s.find(L"保留全部绑定")!=s.npos;})&&
                  state.dirty&&current->blinkPercent()==173&&state.profile->rows.empty(),"gains preview");
            bool refused=false;
            try{importRole(view,doc,false,[](auto&){return true;});}catch(...){refused=true;}
            check(refused&&state.profile->rows.empty(),"stale dialog applied");
            clickButton(Save);
            check(!state.dirty&&state.onDisk.size()==1&&state.onDisk.contains("arkit"),"save from native panel");
            clickButton(BlinkDefault);clickButton(Save);
            check(roles::combine(state.onDisk).customGains.at("arkit")[GainBlink]==100&&
                  IsWindowEnabled(h(ResetGains)),"single reset should keep custom state");
            chooseGain(GainCorner);slideGain(83);chooseGain(GainMouth);slideGain(100);
            check(IsWindowEnabled(h(BlinkDefault))&&IsWindowEnabled(h(ResetGains))&&label(h(BlinkLabel))==L"100%"&&
                  label(h(BlinkPeak))==L"默认 80%"&&label(h(RoleFile)).ends_with(L"自定强度"),"mouth at explicit 100");
            snapshot(L"strength-custom-zh.png");
            clickButton(BlinkDefault);
            check(current->percent(GainMouth)==80&&current->percent(GainCorner)==83&&!IsWindowEnabled(h(BlinkDefault)),
                  "single reset changed the wrong gains");
            clickButton(Save);
            const auto previous=state.onDisk;
            clickButton(ResetGains);
            check(state.dirty&&state.onDisk==previous&&current->percent(GainMouth)==80&&current->percent(GainCorner)==50&&
                  !IsWindowEnabled(h(ResetGains))&&label(h(RoleFile)).ends_with(L"默认强度"),"all reset or premature write");
            clickButton(Save);
            Profile restarted;roles::Files disk;roles::load(state.file,disk,restarted);
            check(restarted.customGains.empty()&&restarted.strengths("arkit")==Strengths{100,100,100,100,80,50}&&
                  disk.at("arkit").find("strengths default\n")!=std::string::npos,"reset did not survive restart");
            std::cout<<"PASS default 80/50, explicit 100, single vs all resets, custom marker, save and restart\n";
            std::cout<<"PASS role controls, cancel, preview, stale confirmation, save and reset\n";
        }
        {
            const auto saved=state.profile;
            const auto& row=outfit->rows.front();
            auto paired=std::make_shared<Profile>(*saved);
            roles::selectRole(*paired,row,catalog::templateIndex("arkit"),{},false);
            paired->rows.at(row.id).manual["jawOpen"]=.25f;
            roles::selectRole(*paired,row,catalog::templateIndex("endfield"),{},false);
            paired->rows.at(row.id).manual["jawOpen"]=.75f;
            paired->selected.clear(); // Simulate installing two independent files.
            state.profile=paired;state.resolve();current=state.effective;
            refreshCharacters();fillKeys();refreshStatus();
            check(key()&&roles::needsChoice(*current,row)&&!IsWindowEnabled(h(ApplyTemplate))&&
                  sel(CharacterBox)==int(outfit->combined.size()),"ambiguous mesh fixture");
            const auto prior=state.revision;
            dialogs::warning.clear();dialogs::reply=IDOK;clickButton(RoleImport);
            check(dialogs::warning.empty()&&label(h(Status)).starts_with(L"同一网格")&&
                  state.revision==prior&&!state.dirty,"ambiguous import was confirmed");
            snapshot(L"role-conflict-zh.png");
            clickButton(Language);clickButton(RoleImport);
            check(label(h(Status)).starts_with(L"Several profiles")&&
                  itemText(h(CharacterBox),CB_GETLBTEXTLEN,CB_GETLBTEXT,sel(CharacterBox))==L"Select a profile",
                  "English conflict prompt");
            snapshot(L"role-conflict-en.png");
            clickButton(Language);
            dialogs::selection=2;clickButton(RoleExport);
            check(label(h(Status)).starts_with(L"同一网格"),"ambiguous export");
            tell(L"");changeWeight(.5f,true);
            check(label(h(Status)).starts_with(L"同一网格")&&state.revision==prior&&
                  state.profile==paired&&!state.dirty,"ambiguous manual edit");
            select(CharacterBox,catalog::templateIndex("arkit"));
            SendMessageW(wnd,WM_COMMAND,MAKEWPARAM(CharacterBox,CBN_SELCHANGE),LPARAM(h(CharacterBox)));
            check(state.dirty&&IsWindowEnabled(h(ApplyTemplate))&&!roles::needsChoice(*current,row)&&
                  current->rows.at(row.id).manual.at("jawOpen")==.25f,
                  "explicit panel selection");
            dialogs::selection=1;clickButton(RoleImport);
            check(label(h(Status)).starts_with(L"已导入预览")&&state.profile->rows.size()==2,
                  "confirmed full import after selection");
            state.profile=saved;state.resolve();current=state.effective;state.dirty=false;
            refreshCharacters();fillKeys();refreshStatus();tell(L"");dialogs::reply=IDCANCEL;
            std::cout<<"PASS native conflict prompt, blocked import/export/edit, explicit selection and import preview\n";
        }
        auto revision=state.revision;
        externalRange(2);
        check(sel(ScaleRange)==2&&ticks(h(Slider))==20000&&revision==state.revision&&!rangeAlertShown,
              "background range missed expression panel");
        snapshot(L"range-api-zh.png");
        std::ofstream(home/L"ui.ini",std::ios::binary)<<"external edit";
        skin::appearance.process();refreshStatus();
        check(label(h(SaveState))==L"界面设置未保存"&&range(-1)==2,"SDK save warning");
        std::ofstream(home/L"ui.ini",std::ios::binary)<<initialUi;
        externalRange(2);skin::appearance.process();refreshStatus();
        check(label(h(SaveState))!=L"界面设置未保存"&&!skin::appearance.unsaved(),"SDK save retry");
        std::cout<<"PASS SDK save failure badge and explicit retry\n";
        chooseRange(1);snapshot(L"advanced-extended-zh.png");
        chooseRange(2);snapshot(L"advanced-full-zh.png");
        clickButton(PanelDark);snapshot(L"advanced-dark-zh.png");clickButton(PanelLight);
        chooseRange(0);
    }
    select(GainBox,3);
    check(!filtered.empty(),"keys");
    if(!first.empty()){
        chooseRange(2);
        check(!weightSlider.available&&weightSlider.range().low==-1&&weightSlider.range().high==2,
              "author bounds changed");
        chooseRange(0);
        check(!rangeAlertShown&&label(h(Value))==L"1.250","exported rest consumed notice or lost weight");
        auto& db=combo::service();db.running=true;
        auto& actor=db.actors[1];actor.actor.kind=WSK_LOCAL;actor.actor.status=WSK_OK;
        actor.actor.target={1,1};actor.add(mesh,2,slots[2].path,1,2);actor.initialize({});
        actor.actor.keyCount=unsigned(actor.keys.size());
        actor.audition=std::make_shared<combo::Preset>(combo::parse(
            "WSK1 saved local * 0\ngroup+ g a -0.5 0 0 0\noption a\nkey+ -1 * * eyeBlinkRight 1.5\n"));
        auto now=combo::tick();actor.begin(now);actor.planFrame(state.live,now,-1);
        auto typeWeight=[](const wchar_t* text){
            SetWindowTextW(h(Value),text);SendMessageW(h(Value),WM_KEYDOWN,VK_RETURN,0);
        };
        clickButton(first==L"group"?TabGroups:first==L"rule"?TabRules:first==L"track"?TabAnimation:TabSculpt);
        auto& t=*tools;
        check(t.selected()&&t.numeric(studio::Scale)==-.5f&&!rangeAlertShown,"preset load consumed notice");
        t.command(studio::Initial,BN_CLICKED);t.command(studio::Follow,BN_CLICKED);
        check(!rangeAlertShown,"rest or follow consumed notice");
        if(first==L"precise"){
            clickButton(TabFace);typeWeight(L"-0.75");
        }else if(first==L"group"){
            t.msg(studio::Inputs,TBM_SETPOS,TRUE,2500);
            SendMessageW(t.w,WM_HSCROLL,TB_THUMBTRACK,LPARAM(t.h(studio::Inputs)));
            check(!rangeAlertShown&&t.numeric(studio::Scale)==1.5f,"group drag interrupted");
            SendMessageW(t.w,WM_HSCROLL,TB_ENDTRACK,LPARAM(t.h(studio::Inputs)));
            auto lease=actor.claim({WSK_GROUP,0,"g"},combo::tick());
            check(lease&&lease->value==1.5f,"group trial not admitted");
        }else{
            t.set(studio::Precise,L"-0.75");t.msg(studio::Signal,CB_SETCURSEL,9);
            t.command(first==L"sculpt"?studio::Apply:first==L"rule"?studio::Rule:studio::Track,BN_CLICKED);
        }
        check(rangeAlertShown&&visible(RangeAlert),"first manual action missed notice");
        snapshot(L"notice.png");clickButton(RangeAlert);clickButton(TabFace);typeWeight(L"1.75");
        check(!h(RangeAlert),"notice repeated across inputs");
        DestroyWindow(wnd);db.running=false;db.actors.clear();cleanupPanel();DestroyWindow(game);
        std::cout<<"PASS exported rest, preset playback, initial, follow, first manual action and dismissal ("<<combo::studio::utf(std::wstring(first))<<")\n";
        return;
    }
    snapshot(L"standalone-zh.png");
    auto rangeKey=key()->name;
    auto moveSlider=[&](int pos,float v){
        SendMessageW(h(Slider),TBM_SETPOS,TRUE,pos);
        SendMessageW(wnd,WM_HSCROLL,TB_THUMBTRACK,LPARAM(h(Slider)));
        check(edited()&&edited()->manual.at(rangeKey)==v,"range slider position");
    };
    auto beforeRange=state.revision;
    auto enter=[&](const wchar_t* s){
        SetWindowTextW(h(Value),s);
        SendMessageW(h(Value),WM_KEYDOWN,VK_RETURN,0);
    };
    enter(L"NaN");enter(L"-");
    check(state.revision==beforeRange&&!rangeAlertShown,"invalid input committed");
    chooseRange(1);
    check(weightSlider.scale()==1&&state.revision==beforeRange&&
          SendMessageW(h(Slider),TBM_GETRANGEMAX,0,0)==3000,"range switch changed a pose");
    auto selectedRow=SendMessageW(h(Keys),LB_GETCURSEL,0,0);
    SendMessageW(h(Keys),LB_SETCURSEL,(selectedRow+1)%filtered.size(),0);showKey(true);
    check(weightSlider.scale()==1,"global preference missing on second key");
    SendMessageW(h(Keys),LB_SETCURSEL,selectedRow,0);showKey(true);
    check(weightSlider.scale()==1,"selected key lost its scale");
    moveSlider(500,-.5f);check(label(h(Value))==L"-0.500","negative reading");
    snapshot(L"extended-negative.png");
    auto endDrag=[&]{SendMessageW(wnd,WM_HSCROLL,TB_ENDTRACK,LPARAM(h(Slider)));};
    externalRange(2);
    check(sel(ScaleRange)==2&&ticks(h(Slider))==3000,"expression drag changed scale");
    moveSlider(1250,.25f);endDrag();
    check(ticks(h(Slider))==20000&&edited()->manual.at(rangeKey)==.25f,"expression drag commit");
    externalRange(1);
    moveSlider(1000,0);endDrag();moveSlider(2000,1);endDrag();moveSlider(2500,1.5f);
    check(!rangeAlertShown&&!h(RangeAlert),"drag preview or endpoint consumed notice");
    check(label(h(Value))==L"1.500","positive reading");
    snapshot(L"extended-positive.png");
    endDrag();
    check(rangeAlertShown&&visible(RangeAlert),"missing first notice");
    snapshot(L"first-range-zh.png");
    clickButton(Language);snapshot(L"first-range-en.png");clickButton(Language);
    clickButton(RangeAlert);
    enter(L"-0.625");
    check(!h(RangeAlert)&&edited()->manual.at(rangeKey)==-.625f&&label(h(Value))==L"-0.625","precise input or repeated notice");
    chooseRange(2);moveSlider(0,-10);moveSlider(20000,10);
    linked::WeightSlider bound;
    for(int pref:{0,1,2}){
        chooseRange(pref);
        bound.preferred=pref;
        for(float v:{-3.25f,-1.f,-.75f,0.f,.5f,1.f,1.75f,2.f,3.25f}){
            bound.select({0,1},true,v);
            int needed=v<-1||v>2?2:v<0||v>1?1:0;
            check(bound.scale()==std::max(pref,needed)&&!bound.range().outside(v)&&sel(ScaleRange)==pref,
                  "rest did not use the smallest sufficient tier");
        }
        bound.select({-.25f,1.125f},true,1.125f);
        check(!bound.available&&bound.range().low==-.25f&&bound.range().high==1.125f,"author ceiling widened");
        bound.select({-2,2},true,.25f);
        check(bound.range().low==(pref==2?-2:pref==1?-1:0)&&bound.range().high==(pref?2:1),"unneeded expansion");
        bound.select({-.8f,-.2f},true,-.3f);
        check(bound.range().low==-.8f&&bound.range().high==-.2f,"negative-only key changed");
    }
    bound.select({0,1},false,.5f);check(bound.scale()==0,"absolute time widened");
    bound.select({.3f,.3f},true,.3f);check(bound.scale()==0,"locked key widened");
    chooseRange(0);check(weightSlider.scale()==2&&edited()->manual.at(rangeKey)==10,"range switch clamped weight");
    clickButton(Release);check((!edited()||!edited()->manual.contains(rangeKey))&&weightSlider.scale()==0,"restore follow");
    clickButton(NetworkView);check(!visible(ScaleRange)&&!visible(ResetGains)&&!visible(RoleImport)&&!visible(RoleExport),"role overlap on diagnostics");clickButton(NetworkView);
    clickButton(Advanced);enter(L"1.5");
    check(!visible(ScaleRange)&&weightSlider.scale()==1&&ticks(h(Slider))==3000&&
          skin::appearance.weightRange()==0&&label(h(Value))==L"1.500","local precise expansion");
    snapshot(L"precise-zh.png");
    SendMessageW(h(Keys),LB_SETCURSEL,(selectedRow+1)%filtered.size(),0);showKey(true);
    check(weightSlider.scale()==0&&ticks(h(Slider))==1000,"local range leaked");
    SendMessageW(h(Keys),LB_SETCURSEL,selectedRow,0);showKey(true);
    check(weightSlider.scale()==1&&edited()->manual.at(rangeKey)==1.5f,"lost precise range");
    enter(L"-3.25");check(weightSlider.scale()==2&&ticks(h(Slider))==20000&&range(-1)==0,"full auto range");
    enter(L"-0.5");check(weightSlider.scale()==1,"shrink to extended");
    snapshot(L"precise-negative-zh.png");
    enter(L"0.4");check(weightSlider.scale()==0,"precise range did not reset");
    clickButton(Release);clickButton(Advanced);
    check(sel(ScaleRange)==0,"temporary range changed preference");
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
    checkRangeText();chooseGain(GainCorner);
    check(label(h(BlinkPeak))==L"Default 50%"&&label(h(BlinkLabel))==L"50%","English default label");
    snapshot(L"standalone-en.png");
    check(importSummary(*current,roles::share(*current,*outfit,true)).find(L"will be cleared")!=std::wstring::npos,
          "English import summary");
    dialogs::selection=2;dialogs::reply=IDOK;clickButton(RoleImport);
    check(dialogs::warning.find(L"Keep all bindings")!=std::wstring::npos&&dialogs::filter.starts_with(L"Use file scope")&&
          label(h(Status)).starts_with(L"Imported for preview"),"English strengths-only button import");
    check(IsWindowEnabled(h(ResetGains)),"explicit import of defaults must stay custom");
    slideGain(90);snapshot(L"strength-custom-en.png");
    clickButton(ResetGains);check(current->percent(GainCorner)==50,"English reset all");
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
            t.set(studio::Precise,L"-");externalRange(1);
            check(t.value(studio::Precise)==L"-"&&ticks(t.h(studio::Weight))==3000,"unfinished precise edit");
            t.msg(studio::Weight,TBM_SETPOS,TRUE,1250);
            SendMessageW(t.w,WM_HSCROLL,TB_THUMBTRACK,LPARAM(t.h(studio::Weight)));
            externalRange(2);
            check(ticks(t.h(studio::Weight))==3000&&ticks(t.h(studio::Inputs))==20000,"sculpt drag changed scale");
            SendMessageW(t.w,WM_HSCROLL,TB_ENDTRACK,LPARAM(t.h(studio::Weight)));
            check(ticks(t.h(studio::Weight))==20000&&t.numeric(studio::Precise)==.25f,"sculpt drag commit");
            externalRange(0);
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
        if(i==TabGroups){
            auto& t=*tools;
            t.set(studio::Scale,L"-0.5");t.command(studio::New,BN_CLICKED);
            t.set(studio::Precise,L"1.5");t.command(studio::AddKey,BN_CLICKED);
            auto p=combo::parse(t.draft());
            check(p.groups.at(0).scale==-.5f&&p.groups.at(0).options.at(0).keys.at(0).amount==1.5f,"group draft");
            check(t.groupSlider.scale()==1&&t.numeric(studio::Scale)==-.5f,"group range changed strength");
            check(t.slider.scale()==1&&ticks(t.h(studio::Weight))==3000,"draft precise slider");
            snapshot(L"group-extended.png");
            auto draft=t.draft();
            externalRange(2);
            check(ticks(t.h(studio::Weight))==20000&&ticks(t.h(studio::Inputs))==20000&&
                  t.numeric(studio::Scale)==-.5f&&t.draft()==draft,"external range modified draft");
            externalRange(0);
            check(ticks(t.h(studio::Inputs))==3000&&range(-1)==0,"group expansion leaked to SDK");
            clickButton(TabFace);chooseRange(2);clickButton(TabGroups);
            check(t.groupSlider.scale()==2&&ticks(t.h(studio::Inputs))==20000&&
                  ticks(t.h(studio::Weight))==20000&&t.numeric(studio::Scale)==-.5f&&t.draft()==draft,
                  "global range changed draft or missed cached sliders");
            clickButton(TabFace);chooseRange(0);clickButton(TabGroups);
            check(t.groupSlider.scale()==1&&ticks(t.h(studio::Inputs))==3000,"group auto range on return");
            t.msg(studio::Inputs,TBM_SETPOS,TRUE,1500);
            SendMessageW(t.w,WM_HSCROLL,TB_THUMBTRACK,LPARAM(t.h(studio::Inputs)));
            externalRange(2);
            check(t.groupSlider.scale()==1&&ticks(t.h(studio::Inputs))==3000,"changed coordinates during drag");
            SendMessageW(t.w,WM_HSCROLL,TB_ENDTRACK,LPARAM(t.h(studio::Inputs)));
            check(t.groupSlider.scale()==2&&t.numeric(studio::Scale)==.5f&&t.draft()==draft,"group drag commit");
            externalRange(0);
            check(t.groupSlider.scale()==0&&t.numeric(studio::Scale)==.5f&&
                  t.msg(studio::Inputs,TBM_GETPOS)==500,"draft slider did not settle");
            std::cout<<"PASS SDK range sync, expression, sculpt and group drags, temporary scales and draft isolation\n";
        }
        if(i==TabDrive){
            clickButton(TabFace);chooseRange(2);clickButton(TabDrive);
            auto& t=*tools;
            t.doc("");t.msg(studio::Signal,CB_SETCURSEL,9);
            t.set(studio::Precise,L"0.5");t.command(studio::Apply,BN_CLICKED);
            t.command(studio::Map,BN_CLICKED);
            check(t.slider.scale()==2&&t.draft().find("\nmap ")!=std::string::npos&&
                  t.draft().find("map+ ")==std::string::npos,"preference changed mapping behavior");
            t.set(studio::Precise,L"1.5");t.command(studio::Apply,BN_CLICKED);
            t.doc("");t.command(studio::Map,BN_CLICKED);
            check(t.draft().find("\nmap+ ")!=std::string::npos,"lost extended mapping");
            clickButton(TabFace);chooseRange(0);clickButton(TabDrive);
            std::cout<<"PASS global range, local expansion, cached sliders, draft strength and mapping isolation\n";
        }
        if(i==TabRules){
            auto& t=*tools;t.doc("");t.msg(studio::Signal,CB_SETCURSEL,9);
            t.set(studio::Precise,L"-0.75");t.command(studio::Rule,BN_CLICKED);
            auto p=combo::parse(t.draft());
            auto& o=p.groups.at(0).options.at(0);
            check(o.when.size()==1&&o.keys.at(0).extended&&o.keys.at(0).amount==-.75f,"rule draft");
        }
        check(!h(RangeAlert),"repeated notice after changing tabs");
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
    clickButton(TabFace);check(visible(ScaleRange),"restore advanced range");chooseRange(1);
    clickButton(Language);check(sel(ScaleRange)==1,"translation lost selection");
    snapshot(L"advanced-wide-zh.png");
    clickButton(TabSculpt);snapshot(L"sculpt-zh.png");clickButton(TabGroups);snapshot(L"groups-zh.png");
    clickButton(TabFace);clickButton(Language);clickButton(Advanced);
    check(!visible(ScaleRange),"range survived collapse");
    skin::appearance.process();saved.load(home);check(saved.weightRange()==1,"global range not saved");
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
    enter(L"1.75");
    check(!h(RangeAlert)&&edited()->manual.at(key()->name)==1.75f,"panel remount reset notice");
    clickButton(Release);
    std::cout<<"PASS signed group and rule drafts, precise input, commit only, one notice across tabs and remount\n";
    snapshot(L"hub-fallback.png");
    registration.poll(2000,&hub,createHubPage,data,&languageApi);
    SendMessageW(wnd,WM_TIMER,1,0);
    check(registers==1&&binds==2&&lang::bound&&!visible(Language)&&!lang::english(),"Hub takeover");
    snapshot(L"hub-zh.png");
    clickButton(Advanced);check(visible(ScaleRange)&&sel(ScaleRange)==1,"Hub missing preference");
    externalRange(2);
    check(sel(ScaleRange)==2&&ticks(h(Slider))==20000&&!lang::english(),"Hub range sync");
    externalRange(1);
    snapshot(L"hub-advanced-zh.png");
    chooseRange(2);snapshot(L"hub-full-zh.png");clickButton(Advanced);
    clickButton(Language);check(!lang::english()&&skin::appearance.localEnglish(),"managed guard");
    notifyPage(WPH_LANG_EN);check(label(h(TabFiles))==L"Presets"&&!visible(Language),"live Hub English");
    snapshot(L"hub-en.png");
    SetWindowPos(game,nullptr,0,0,540,398,SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(viewport,nullptr,0,0,540,398,SWP_NOZORDER|SWP_NOACTIVATE);
    layoutHub();snapshot(L"hub-small.png");
    clickButton(Advanced);check(sel(ScaleRange)==2,"Hub full range lost");
    chooseGain(GainMouth);slideGain(85);
    checkRangeText();snapshot(L"hub-small-advanced.png");
    notifyPage(WPH_LANG_ZH);snapshot(L"hub-small-advanced-zh.png");checkRangeText();
    clickButton(ResetGains);check(current->percent(GainMouth)==80&&
        current->percent(GainCorner)==50&&!IsWindowEnabled(h(ResetGains)),"Hub reset");
    for(int scale:{96,120,144,168,192}){
        SetWindowPos(viewport,nullptr,0,0,MulDiv(624,scale,96),MulDiv(644,scale,96),SWP_NOZORDER|SWP_NOACTIVATE);
        layoutHub();checkRangeText();
        notifyPage(WPH_LANG_EN);checkRangeText();notifyPage(WPH_LANG_ZH);
    }
    notifyPage(WPH_LANG_EN);
    std::cout<<"PASS range labels in both languages on narrow Hub pages at 82 to 192 DPI\n";
    clickButton(Advanced);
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
    if((argc!=2&&argc!=3)||!std::filesystem::path(argv[1]).is_absolute())return 2;
    sks::output=argv[1];
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RoInitialize(RO_INIT_SINGLETHREADED);
    ULONG_PTR token{};Gdiplus::GdiplusStartupInput options;
    Gdiplus::GdiplusStartup(&token,&options,nullptr);
    try{sks::run(argc==3?argv[2]:L"");}catch(const std::exception& ex){std::cerr<<"FAIL "<<ex.what()<<"\n";return 1;}
    Gdiplus::GdiplusShutdown(token);RoUninitialize();return 0;
}
