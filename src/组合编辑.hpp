#pragma once
#include "组合接口.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include "面板外观.hpp"
#include "键名提示.hpp"
#include "编辑角色.hpp"
#pragma comment(lib,"comdlg32.lib")

namespace sks::linked {
// Both standalone and Hub tool pages report successful user actions to
// their owning panel. Never publish a warning from the animation thread.
inline constexpr UINT rangeNotice=WM_APP+41;
inline bool committed(HWND bar,UINT code){
    return code==TB_ENDTRACK||(code!=TB_THUMBTRACK&&GetCapture()!=bar);
}
// View only. Keep the global preference separate from the value being
// displayed. A drag retains its coordinate system until the user commits.
struct WeightSlider {
    bool available{},tiered{};
    WeightRange original{};
    float displayed{};
    int required{},preferred{};
    bool tracking{};
    void revealValue(){
        required=0;
        if(tiered&&WeightRange::beyondUnit(displayed))required=WeightRange{-1,2}.outside(displayed)?2:1;
    }
    void select(WeightRange bounds,bool relative,float value,bool reveal=true){
        original=bounds;
        available=relative&&bounds.unit();
        // A custom key can display a narrower scale without granting it
        // permission to write outside the author's endpoints.
        tiered=relative&&bounds.low<=0&&bounds.high>=1&&bounds.low>=-10&&bounds.high<=10;
        displayed=value;
        if(reveal){tracking=false;revealValue();}
    }
    // Painting, ticks and inverse mapping must all use the scale last shown
    // on this trackbar, even if an SDK write has already changed the default.
    int scale()const{return tiered?std::max(required,preferred):0;}
    WeightRange range()const{
        if(!tiered)return original;
        auto view=WeightRange{0,1}.expanded(scale());
        if(available)return view;
        return {std::max(original.low,view.low),std::min(original.high,view.high)};
    }
    int ticks()const{
        auto [lo,hi]=range();
        return tiered?int(std::lround((hi-lo)*1000)):1000;
    }
    float read(HWND bar,bool commit){
        tracking=!commit;
        int pos=int(SendMessageW(bar,TBM_GETPOS,0,0));
        auto [lo,hi]=range();
        int n=ticks();
        if(pos<=0)return lo;
        if(pos>=n)return hi;
        if(tiered&&lo*1000==std::round(lo*1000)&&hi*1000==std::round(hi*1000))
            return float(pos+int(lo*1000))/1000;
        return std::lerp(lo,hi,float(pos)/n);
    }
    void show(HWND bar){
        if(tracking||GetCapture()==bar)return;
        int mode=skin::appearance.weightRange();
        if(mode!=preferred){preferred=mode;revealValue();}
        auto [lo,hi]=range();
        int n=ticks(),pos=hi>lo?int(std::lround(n*std::clamp((displayed-lo)/(hi-lo),0.f,1.f))):0;
        if(SendMessageW(bar,TBM_GETRANGEMAX,0,0)!=n)SendMessageW(bar,TBM_SETRANGEMAX,TRUE,n);
        if(SendMessageW(bar,TBM_GETPOS,0,0)!=pos)SendMessageW(bar,TBM_SETPOS,TRUE,pos);
    }
};
// The disclosure arrow toggles on a single click. The rest of the row
// retains normal ListBox selection and double-click semantics.
inline LRESULT CALLBACK treeInput(HWND list,UINT m,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR){
    if(m==WM_LBUTTONDOWN&&LOWORD(b)<MulDiv(27,GetDpiForWindow(list),96)){
        auto hit=SendMessageW(list,LB_ITEMFROMPOINT,0,b);
        if(!HIWORD(hit)&&LOWORD(hit)<SendMessageW(list,LB_GETCOUNT,0,0)){
            SetFocus(list);
            SendMessageW(list,LB_SETCURSEL,LOWORD(hit),0);
            SendMessageW(GetParent(list),WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(list),LBN_SELCHANGE),LPARAM(list));
            SendMessageW(GetParent(list),WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(list),LBN_DBLCLK),LPARAM(list));
            return 0;
        }
    }
    if(m==WM_KEYDOWN&&a==VK_SPACE&&!(b&(1LL<<30))){
        SendMessageW(GetParent(list),WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(list),LBN_DBLCLK),LPARAM(list));return 0;
    }
    return DefSubclassProc(list,m,a,b);
}
}
namespace sks::combo::studio {
using W=std::wstring;
inline W wide(const S& u){
    if(u.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,u.data(),int(u.size()),nullptr,0);
    W v(n,0);MultiByteToWideChar(CP_UTF8,0,u.data(),int(u.size()),v.data(),n);return v;
}
inline S utf(const W& u){
    if(u.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,u.data(),int(u.size()),nullptr,0,nullptr,nullptr);
    S v(n,0);WideCharToMultiByte(CP_UTF8,0,u.data(),int(u.size()),v.data(),n,nullptr,nullptr);return v;
}
inline S quote(const S& str){std::ostringstream f;f<<std::quoted(str);return f.str();}
inline S number(float value){std::ostringstream f;f<<std::setprecision(8)<<value;return f.str();}
inline void atomicSave(const fs::path& path,const S& data,bool local){
    auto config=parse(data);
    auto folder=path.parent_path();
    if(local){
        auto& db=service();
        check(fs::equivalent(folder,db.dir),"wrong folder");
        for(auto& f:fs::directory_iterator(folder))if(f.path().extension()==L".wsk"&&f.is_regular_file()){
             auto other=parse(loadText(f.path()));
             bool same=_wcsicmp(f.path().filename().c_str(),path.filename().c_str())==0;
             check((other.name==config.name)==same,"name collision");
        }
    }
    auto temp=path;temp+=L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    auto fp=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(fp!=INVALID_HANDLE_VALUE,"write failed");
    DWORD written{};
    bool ok=WriteFile(fp,data.data(),DWORD(data.size()),&written,nullptr)&&written==data.size()&&FlushFileBuffers(fp);
    CloseHandle(fp);
    if(!ok||!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp.c_str());throw std::runtime_error("cannot save");
    }
}
enum Id {
    Who=600,Refresh,Scan,Filter,List,Detail,Live,Weight,Precise,Apply,Follow,Initial,All,Take,
    Config,Load,Select,Groups,Options,Scale,Choose,Off,Return,Title,GroupName,OptionName,
    New,AddGroup,AddOption,AddKey,Merge,Alias,Note,Label,Doc,Preview,Stop,Undo,Redo,
    Save,Import,Export,Info,StartRec,Signal,Map,Min,Max,Rule,Poke,Inputs,CaptureAll,Diagnostic,ActorLabel,PresetLabel,PageTitle,FilterLabel,Text1,Text2,Text3,Text4,Hint,FileTitle,
    ExtraRule,Track,Gain,Bias,Smooth,Duration,Curve,Loop,Scope,Priority,Rebind,Combine,AutoMap,CaptureInfo,RecordInfo,NameMode,Speech,Meal,EndId=Meal
};
struct Memory {W text,group,option,title;bool dirty{};};
struct View:std::enable_shared_from_this<View> {
    S preferredKey,preferredMesh;int preferredPart=-1;bool preferredChild=false;
    HWND w{};HFONT font{};HBRUSH bg{};int dpi=96;
    std::vector<picker::Choice> actors;std::vector<WSK_Key> keys;std::vector<WSK_Entry> entries;
    std::vector<U> visible;
    std::vector<labels::Title> titles;
    std::shared_ptr<const labels::Bank> bank;
    labels::Tooltip tooltip,actorTip;
    HWND actorPopup{};
    W actorHint;
    void attachActorTips(){
        COMBOBOXINFO info{sizeof(info)};
        if(GetComboBoxInfo(h(Who),&info)&&info.hwndList){
            actorPopup=info.hwndList;
            actorTip.attach(w,actorPopup,tooltip.window);
        }
        TOOLINFOW ti{sizeof(ti)};ti.hwnd=w;ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS|TTF_TRANSPARENT;
        ti.uId=UINT_PTR(h(Who));ti.lpszText=LPSTR_TEXTCALLBACKW;
        SendMessageW(tooltip.window,TTM_ADDTOOLW,0,LPARAM(&ti));
    }
    bool actorInfo(LPARAM param){
        auto info=reinterpret_cast<NMTTDISPINFOW*>(param);
        if(info->hdr.code!=TTN_GETDISPINFOW)return false;
        if(info->hdr.idFrom==UINT_PTR(h(Who))){
            auto i=U(index(Who));
            actorHint=i<actors.size()?actors[i].hint():L"选择要编辑的角色"_ui;
            info->lpszText=actorHint.data();return true;
        }
        return actorPopup&&actorTip.notify(param,actorPopup,[&](size_t i){
            return i<actors.size()?actors[i].hint():W{};
        });
    }
    int displayMode=-1;
    void updateTitles(){
        bank=labels::shared.load();titles.clear();titles.reserve(keys.size());
        for(auto& k:keys){
            auto& title=titles.emplace_back(bank->describe(k.name));
            if(!(k.flags&WSK_TRANSLATED))title.alias=wide(k.alias);
            title.note=wide(k.note);
        }
        labels::distinguish(titles);
    }
    std::vector<S> sources;
    WSK_Target target{};
    bool ready=false,dirty=false;
    T seen{},recStart{};
    S record,recordSelector;
    U recordKey{};
    std::vector<W> history,future;
    bool waitingForChoice=false;
    int px(int n)const{return MulDiv(n,dpi,96);}
    HWND h(int id)const{return GetDlgItem(w,id);}
    LRESULT msg(int id,U code,WPARAM a=0,LPARAM b=0)const{return SendMessageW(h(id),code,a,b);}
    int index(int id)const{return int(msg(id,CB_GETCURSEL));}
    W value(int id)const{W a(GetWindowTextLengthW(h(id))+1,0);a.resize(GetWindowTextW(h(id),a.data(),int(a.size())));return a;}
    void set(int id,const W& a){if(id==Doc||value(id)!=a)SetWindowTextW(h(id),a.c_str());}
    void status(const W& a){set(Info,a);}
    void add(int id,const W& a){msg(id,CB_ADDSTRING,0,(LPARAM)a.c_str());}
    void child(int id,const wchar_t* type,const wchar_t* text,DWORD style=0){
        HWND item=CreateWindowExW(0,type,text,WS_CHILD|style,0,0,0,0,w,(HMENU)INT_PTR(id),nullptr,nullptr);
        check(item!=nullptr,"control");
    }
    #include "功能页布局.inc"
    #include "功能页操作.inc"
    bool namedDraft=false;
    template<class Button> void captions(Button btn){
        for(auto p:{L"直线"_ui,L"平滑"_ui,L"缓入"_ui,L"缓出"_ui,L"阶跃"_ui})add(Curve,p);
        for(auto p:{L"本机与选档"_ui,L"队友"_ui,L"全部 NPC"_ui,L"演出角色"_ui,L"所有角色"_ui})add(Scope,p);
        add(Loop,L"播放后保持"_ui);add(Loop,L"循环往返"_ui);add(Combine,L"同时满足"_ui);add(Combine,L"任一满足"_ui);
        btn(Speech,L"说话示例");btn(Meal,L"进食示例");
        btn(NameMode,L"中文");btn(Refresh,L"刷新");btn(Scan,L"重扫");btn(Select,L"切换");btn(Load,L"读入草稿");
        btn(Take,L"收回所有来源");btn(Apply,L"设定");btn(Initial,L"初始值");btn(Follow,L"恢复跟随");btn(All,L"清除试调");
        btn(Label,L"加入别名与备注");btn(Map,L"添加映射");btn(Rule,L"新建规则");btn(ExtraRule,L"追加条件");
        btn(StartRec,L"录制选中键");btn(Poke,L"按住互动");btn(Track,L"生成轨道");btn(AutoMap,L"自动匹配");
        btn(Choose,L"应用");btn(Off,L"关闭组");btn(Return,L"归还");
        btn(New,L"新建");btn(AddGroup,L"追加键组");btn(AddOption,L"追加选项");btn(AddKey,L"加入当前键");btn(CaptureAll,L"加入已试调键");
        btn(Preview,L"预览草稿");btn(Stop,L"停止");btn(Undo,L"撤销");btn(Redo,L"重做");btn(Import,L"导入文件");btn(Export,L"导出文件");
        btn(Save,L"保存个人预设");btn(Rebind,L"绑定所选装备");
        if(!recordKey)set(RecordInfo,L"最长录制 60 秒，按当前键的最终权重采样"_ui);
        const wchar_t* cues[]={L"预设名",L"键组名",L"选项名",L"输入部位、名称或备注",L"别名",L"备注"};
        int j=0;for(int id:{Title,GroupName,OptionName,Filter,Alias,Note})msg(id,EM_SETCUEBANNER,1,(LPARAM)lang::tr(cues[j++]));
    }
    void relabel(){
        // Reuse every edit HWND, the current audition, recording, filters and
        // undo history. refresh()/loadActor() would replace unsent edits.
        msg(Merge,WM_SETTEXT,0,LPARAM(L"合并同名键"_ui));
        int selections[]={index(Curve),index(Loop),index(Scope),index(Combine),index(Who)};
        for(int id:{Curve,Loop,Scope,Combine,Who})msg(id,CB_RESETCONTENT);
        captions([&](int id,const wchar_t* text){set(id,lang::tr(text));});
        if(recordKey)set(StartRec,L"停止并插入"_ui);
        set(NameMode,labels::formatMode(displayMode));
        picker::arrange(actors);
        for(auto& actor:actors)add(Who,actor.name);
        int i=0;
        for(int id:{Curve,Loop,Scope,Combine,Who})msg(id,CB_SETCURSEL,selections[i++]);
        SendMessageW(tooltip.window,TTM_POP,0,0);
        if(auto a=U(index(Who));a<actors.size())status(actors[a].name+L"  ·  "+actors[a].count);
        else status(actors.empty()?L"等待带形态键的装备，可先导入预设"_ui:L"请在上方选择编辑角色"_ui);
        selectKey(true);
        set(Live,L"");
        channelMode=-1;
        if(!namedDraft&&GetWindowTextLengthW(h(Doc))==0){
            set(Title,L"我的组合"_ui);set(GroupName,L"造型"_ui);set(OptionName,L"造型一"_ui);
            namedDraft=false;
        }
        if(page)layout(page,dpi,true);
    }
    void init(){
        for(int id:{Detail,Live,Info,Diagnostic,ActorLabel,PresetLabel,PageTitle,FilterLabel,Text1,Text2,Text3,Text4,Hint,FileTitle,CaptureInfo,RecordInfo})
            child(id,L"STATIC",L"",SS_CENTERIMAGE|SS_ENDELLIPSIS|SS_NOPREFIX);
        auto field=[&](int id,const wchar_t* text){child(id,L"EDIT",text,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL);};
        auto btn=[&](int id,const wchar_t* text){child(id,L"BUTTON",lang::tr(text),BS_OWNERDRAW|WS_TABSTOP);};
        for(int id:{Who,Config,Groups,Options,Curve,Signal,Scope,Loop,Combine})
            child(id,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL|
                (id==Who?CBS_OWNERDRAWFIXED|CBS_HASSTRINGS:0));
        child(List,L"LISTBOX",L"",LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT|WS_BORDER|WS_VSCROLL|WS_TABSTOP);
        SetWindowSubclass(h(List),linked::treeInput,6,0);
        for(int id:{Weight,Inputs}){
            child(id,TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP);
            msg(id,TBM_SETRANGE,1,MAKELONG(0,1000));
        }
        showStrength(1);
        child(Merge,L"BUTTON",L"合并同名键"_ui,BS_AUTOCHECKBOX|WS_TABSTOP);msg(Merge,BM_SETCHECK,BST_CHECKED);
        child(Doc,L"EDIT",L"",ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL|WS_HSCROLL|WS_VSCROLL|WS_BORDER|WS_TABSTOP);
        msg(Doc,EM_SETLIMITTEXT,1048576);
        field(Filter,L"");field(Precise,L"0");field(Alias,L"");field(Note,L"");field(Min,L"0.5");field(Max,L"1");
        field(Scale,L"1");field(Title,L"我的组合"_ui);field(GroupName,L"造型"_ui);field(OptionName,L"造型一"_ui);
        field(Gain,L"1");field(Bias,L"0");field(Smooth,L"0");field(Duration,L"1200");field(Priority,L"10");
        tooltip.attach(w,h(List));attachActorTips();
        captions(btn);
        for(int i:{Curve,Loop,Scope,Combine})msg(i,CB_SETCURSEL,i==Curve||i==Loop?1:0);
        sources={"base","blink","breath","hp","hurt","heal","motion","frame","combat","in.touch","in.capture","face","preview"};
        for(auto& spec:signalSpecs)sources.push_back(spec.name);
        for(auto& input:Capture::names())sources.push_back(input);
        ready=true;refresh();SetTimer(w,1,100,nullptr);
        RECT rc{};GetClientRect(w,&rc);if(rc.right)layout(Sculpt,dpi);
    }
    static W part(U index){static const wchar_t* parts[]={L"头部",L"身体",L"手臂",L"腰部",L"腿部",L"脸部"};return lang::tr(parts[index]);}
    WSK_Key* selected(){
        U i=U(msg(List,LB_GETCURSEL));return i<visible.size()&&!(keys[visible[i]].flags&WSK_SEPARATOR)?&keys[visible[i]]:nullptr;
    }
#include "同名试调.inc"
    linked::WeightSlider slider;
    linked::WeightSlider groupSlider;
    void showStrength(float v){
        groupSlider.select({0,1},true,v);
        groupSlider.show(h(Inputs));
    }
    void refreshScales(){
        // Do not reselect the key or overwrite unfinished numeric edits.
        auto mode=skin::appearance.weightRange();
        if(slider.preferred!=mode&&selected())slider.show(h(Weight));
        if(groupSlider.preferred!=mode)groupSlider.show(h(Inputs));
    }
    void warnIfExtended(float v){
        if(WeightRange::beyondUnit(v))SendMessageW(GetParent(w),linked::rangeNotice,0,0);
    }
    void selectKey(bool textOnly=false){
        auto k=selected();if(!k){slider.select({},false,0);set(Detail,L"");set(Live,L"");return;}
        auto g=selectedGroup();
        if(g){
            auto v=summary(*g);
            set(Detail,L"总值  ·  "_ui+wide(g->id.first.substr(g->id.first.rfind('/')+1))+L"  ·  "+
                std::to_wstring(g->members.size())+L" 个网格"_ui+(v.count<g->members.size()?L" · 缺原脸输入"_ui:L""));
        }
        else set(Detail,((k->flags&WSK_NO_FACE_INPUT)?(blocked(*k)?L"无原脸输入 · 暂不可用  "_ui:L"仅装备 · 无原脸输入  "_ui):L"")+part(k->part)+L"  #"+std::to_wstring(k->mesh)+L"  "+wide(k->material)+L"  "+wide(k->note));
        if(textOnly)return;
        set(Alias,k->flags&WSK_TRANSLATED?L"":wide(k->alias));set(Note,wide(k->note));
        float v=g?(masters.contains(g->id)?masters.at(g->id):summary(*g).value):k->current;
        set(Precise,wide(number(v)));
        slider.select({g?g->low:k->low,g?g->high:k->high},!(k->flags&WSK_ABSOLUTE),v);
        slider.show(h(Weight));
    }
    void filter(){
        displayMode=skin::appearance.keyNames();set(NameMode,labels::formatMode(displayMode));
        bool shown=(GetWindowLongW(h(List),GWL_STYLE)&WS_VISIBLE)!=0;
        W q=labels::searchText(value(Filter));
        if(shown)msg(List,WM_SETREDRAW,FALSE);
        msg(List,LB_RESETCONTENT);visible.clear();children.clear();
        auto matches=[&](size_t i){
            if(q.empty())return true;
            auto& k=keys[i];W str=part(k.part)+L" · "+wide(k.category)+L"  "+titles[i].search();
            str+=L"  "+wide(k.name)+L"  "+wide(k.material)+L"   #"+std::to_wstring(k.mesh)+L"  "+wide(k.path)+L"  "+wide(k.note);
            return labels::searchText(str).find(q)!=W::npos;
        };
        auto addRow=[&](size_t i,bool child){
            auto str=titles[i].search();
            msg(List,LB_ADDSTRING,0,(LPARAM)str.c_str());visible.push_back(U(i));children.push_back(child);
        };
        if(joined){
            for(auto& g:channels.groups){
                if(!std::any_of(g.members.begin(),g.members.end(),[&](auto m){return matches(m.key);}))continue;
                addRow(g.members.front().key,false);
                if(g.merged()&&opened.contains(g.id))for(auto m:g.members)addRow(m.key,true);
            }
        }else for(U i=0;i<keys.size();++i)if(matches(i))addRow(i,false);
        for(U i=0;i<visible.size();++i)if(!(keys[visible[i]].flags&WSK_SEPARATOR)){msg(List,LB_SETCURSEL,i);break;}
        if(shown)msg(List,WM_SETREDRAW,TRUE);InvalidateRect(h(List),nullptr,TRUE);selectKey();
    }
    void options(){
        msg(Options,CB_RESETCONTENT);
        auto group=utf(value(Groups));int sel=0;
        for(auto& e:entries)if(group==e.group){
            if(e.type==WSK_LIST_OPTION){
                if(e.selected)sel=int(msg(Options,CB_GETCOUNT));add(Options,wide(e.option));
            }else if(e.type==WSK_LIST_GROUP){
                set(Scale,wide(number(e.scale)));showStrength(e.scale);
                if(e.missing)status(L"当前选项缺少 "_ui+std::to_wstring(e.missing)+L" 个键或输入"_ui);
                else if(e.status==WSK_CONFLICT)status(L"部分键由优先级更高的来源控制"_ui);
            }
        }
        msg(Options,CB_SETCURSEL,sel);
    }
    void loadActor(){
        int cur=index(Who);
        auto next=cur>=0&&cur<int(actors.size())?actors[cur].actor.target:WSK_Target{};
        bool switching=next.id!=target.id||next.revision!=target.revision;
        U preserve=!switching&&selected()?selected()->id:0;
        bool child=joined&&preserve&&children[size_t(msg(List,LB_GETCURSEL))];
        if(switching){
            if(GetCapture()==h(Weight))SendMessageW(h(Weight),WM_CANCELMODE,0,0);
            slider={};set(Scale,L"1");showStrength(1);
            clearTrials();opened.clear();recordKey=0;record.clear();set(StartRec,L"录制选中键"_ui);
        }
        visible.clear();children.clear();target=next;
        if(switching&&target.id){
            int kind=actors[cur].actor.kind;
            if(value(Doc).empty())msg(Scope,CB_SETCURSEL,kind==WSK_CINEMATIC?3:kind==WSK_NPC?2:kind==WSK_PEER?1:0);
        }
        keys.clear();entries.clear();msg(Config,CB_RESETCONTENT);msg(Groups,CB_RESETCONTENT);
        if(target.id){
            int n=list<WSK_Key>(target,nullptr,0);if(n>0){keys.resize(n);if(list(target,keys.data(),n)!=n)keys.clear();}
            int m=list<WSK_Entry>(target,nullptr,0);if(m>0){entries.resize(m);if(list(target,entries.data(),m)!=m)entries.clear();}
        }
        rebuildChannels();updateTitles();
        if(target.id&&!preferredKey.empty()&&actors[cur].actor.kind<=WSK_PREVIEW){
            for(size_t i=0;i<keys.size();++i){
                auto& item=keys[i];
                if(item.part!=preferredPart||preferredMesh!=item.signature||preferredKey!=item.name)continue;
                child=joined&&preferredChild&&channel(i).merged();
                if(child)opened.insert(channel(i).id);
                preserve=item.id;break;
            }
            preferredKey.clear();
        }
        filter();
        if(preserve)for(U i=0;i<visible.size();++i){
            if(children[i]!=child)continue;
            if(keys[visible[i]].id==preserve||(master(i)&&std::any_of(channel(visible[i]).members.begin(),
                channel(visible[i]).members.end(),[&](auto m){return keys[m.key].id==preserve;}))){
                msg(List,LB_SETCURSEL,i);selectKey();break;
            }
        }
        int select=-1;
        for(auto& e:entries){
            if(e.type==WSK_LIST_PRESET){if(e.selected)select=int(msg(Config,CB_GETCOUNT));add(Config,wide(e.preset));}
            if(e.type==WSK_LIST_GROUP)add(Groups,wide(e.group));
        }
        msg(Config,CB_SETCURSEL,select);msg(Groups,CB_SETCURSEL,0);
        if(target.id){
            auto& choice=actors[cur];auto& a=choice.actor;
            status(choice.name+L"  ·  "+choice.count+(*a.preset?L"  ·  "+wide(a.preset):L""));
        }else status(actors.empty()?L"等待带形态键的装备，可先导入预设"_ui:L"请在上方选择编辑角色"_ui);
        options();
    }
    void refresh(){
        std::error_code ec;
        sampleFiles=fs::is_directory(service().dir.parent_path()/L"builtin/animations",ec);
        // One coherent roster snapshot. Format and measure text without the driver lock.
        std::vector<picker::Choice> roster;
        {
            auto& db=service();std::lock_guard guard(db.lock);
            db.requested=true;seen=db.running?db.revision:0;
            if(db.running){
                roster.reserve(db.actors.size());
                for(auto& [_,a]:db.actors){
                    auto& c=roster.emplace_back();c.actor=a.actor;c.models=a.models;
                    c.separators=a.separators;c.times=a.times;c.duplicates=joined?a.duplicates:0;
                }
            }
        }
        picker::arrange(roster);
        SendMessageW(tooltip.window,TTM_POP,0,0);
        msg(Who,CB_RESETCONTENT);actors=std::move(roster);int sel=-1;
        for(auto& choice:actors){
            auto& a=choice.actor;
            bool same=a.target.id==target.id&&a.target.revision==target.revision;
            if(same||(!target.id&&!waitingForChoice&&sel<0&&a.kind<=WSK_PREVIEW))sel=int(msg(Who,CB_GETCOUNT));
            add(Who,choice.name);
        }
        if(sel<0){if(target.id)waitingForChoice=true;recordKey=0;set(StartRec,L"录制选中键"_ui);}
        msg(Who,CB_SETCURSEL,sel);loadActor();
        auto& db=service();std::lock_guard guard(db.lock);
        if(labels::failed)status(L"译名文件读取失败，继续使用之前的词库"_ui);
        else if(!db.error.empty())status(L"预设加载失败，保留原有内容  ·  "_ui+wide(db.error));
    }
    bool outsideValue(int id){
        if(id!=Scale&&id!=Precise)return false;
        if(id==Precise){auto k=selected();if(!k||(k->flags&WSK_ABSOLUTE))return false;}
        auto val=value(id);wchar_t* end{};auto x=wcstof(val.c_str(),&end);
        return end!=val.c_str()&&!*end&&std::isfinite(x)&&WeightRange::beyondUnit(x);
    }
    float numeric(int id){
        auto val=value(id);wchar_t* end{};auto x=wcstof(val.c_str(),&end);
        check(end!=val.c_str()&&!*end&&std::isfinite(x),"invalid number");return x;
    }
    bool send(WSK_Edit e){
        e.priority=100;e.ttlMs=2000;
        WSK_Result result{};int rc=submitEdits(player,target,&e,1,&result,e.op==WSK_GROUP);
        status(rc<0?L"实例已变更，请重新选择"_ui:result.status==WSK_CONFLICT?L"已由其他来源控制"_ui:
           result.status==WSK_UNAVAILABLE?L"当前通道不可用，请检查原脸和装备"_ui:
           result.status==WSK_PARTIAL?L"部分键缺失，保留有效项"_ui:result.status==WSK_DISABLED?L"当前已暂停"_ui:
           result.status<0?L"目标不存在或数值超出范围"_ui:e.release?L"已归还"_ui:L"本次试调生效，返回表情页时归还"_ui);
        return rc>=0&&(result.status==WSK_PENDING||result.status==WSK_PARTIAL);
    }
    void chooseGroup(int id,bool commit){
        if(value(Groups).empty()||(id==Choose&&value(Options).empty())){
            // The same slider sets the strength of a group being drafted.
            if(id==Choose&&commit)showStrength(numeric(Scale));
            return;
        }
        WSK_Edit e{};e.op=WSK_GROUP;e.enterMs=e.exitMs=180;e.curve=1;
        put(e.name,utf(value(Groups)));if(id==Choose)put(e.option,utf(value(Options)));
        e.release=id==Return;e.value=id==Choose?numeric(Scale):0;
        if(send(e)&&id==Choose&&commit){showStrength(e.value);warnIfExtended(e.value);}
    }
    S selector(){
        auto k=selected();check(k,"no key");
        return selectedGroup()?groupSelector(*k):exactSelector(*k);
    }
    void doc(S text,bool append=false,bool clean=false){
        W old=value(Doc);
        if(history.size()>=20)history.erase(history.begin());history.push_back(old);future.clear();
        W out=append?old:L"";
        if(append&&!out.empty()&&out.back()!=L'\n')out+=L"\r\n";
        for(auto ch:wide(text)){
            if(ch==L'\r')continue;
            if(ch==L'\n')out+=L'\r';out+=ch;
        }
        set(Doc,out);msg(Doc,EM_SETSEL,-1,-1);msg(Doc,EM_SCROLLCARET);dirty=!clean;
    }
    S draft(){auto data=utf(value(Doc));std::erase(data,'\r');return data;}
    void audition(bool enable){
        std::shared_ptr<Preset> p=enable?std::make_shared<Preset>(parse(draft())):nullptr;
        auto& db=service();std::lock_guard guard(db.lock);
        auto a=db.lookup(target);check(a,"missing actor");
        check(!p||a->matches(*p),"wrong equipment or actor");
        clearTrials();a->nextAudition=p;a->auditionPending=true;a->dirty=true;
        std::erase_if(a->leases,[](auto& item){item.second.erase(player);return item.second.empty();});
        status(enable?L"草稿预览中，可在键组页切换选项"_ui:L"已退出草稿预览"_ui);
    }
    void file(int action){
        bool importing=action==Import;
        fs::create_directories(service().dir);
        S data;W name;
        if(!importing){
            data=draft();auto p=parse(data);name=wide(p.name)+L".wsk";
            check(name.find_first_of(L"/\\:*?\"<>|")==W::npos,"bad file name");
        }
        wchar_t path[4096]{};wcscpy_s(path,name.c_str());
        OPENFILENAMEW of{sizeof(of)};of.hwndOwner=w;of.lpstrFile=path;of.nMaxFile=4096;
        of.lpstrInitialDir=service().dir.c_str();of.lpstrDefExt=L"wsk";
        of.lpstrFilter=lang::english()?L"Shape key presets (*.wsk)\0*.wsk\0\0":L"形态预设 (*.wsk)\0*.wsk\0\0";
        of.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(importing?OFN_FILEMUSTEXIST:OFN_OVERWRITEPROMPT);
        // A file dialog can pump a Hub remount before returning.
        auto guard=weak_from_this().lock();
        if(!(importing?GetOpenFileNameW(&of):GetSaveFileNameW(&of))||!IsWindow(w)||
           GetWindowLongPtrW(w,GWLP_USERDATA)!=(LONG_PTR)this)return;
        if(importing){
            data=loadText(path);auto p=parse(data);doc(data);syncHeader();status(L"已导入草稿，点预览确认。需要自动加载时保存到个人预设。"_ui);
        }else{
            fs::path dest(path);check(dest.extension()==L".wsk","use .wsk");
            atomicSave(dest,data,action==Save||fs::equivalent(dest.parent_path(),service().dir));dirty=false;
            status(L"已保存到 "_ui+dest.wstring());
        }
    }
    void releaseView(){
        clearTrials();keep(player,target,0,true);
        auto& db=service();std::lock_guard guard(db.lock);
        if(auto a=db.lookup(target);a&&(a->audition||a->auditionPending)){
            a->nextAudition.reset();a->auditionPending=true;a->dirty=true;
        }
        recordKey=0;touched=false;set(StartRec,L"录制选中键"_ui);set(RecordInfo,L"最长录制 60 秒，按当前键的最终权重采样"_ui);
    }
    bool recordUnit{};
    void addSample(T dt,float v){
        if(recordUnit&&(v<0||v>1)&&record.starts_with("track "))record.insert(5,"+");
        record+=" "+std::to_string(dt)+" "+number(v);
    }
    void timer(){
        if(suspended)return;
        if(!msg(Who,CB_GETDROPPEDSTATE)&&(apiRevision()!=seen||bank!=labels::shared.load()||displayMode!=skin::appearance.keyNames())&&GetCapture()!=h(Weight)&&GetCapture()!=h(Inputs))refresh();
        if(!target.id)return;
        keep(player,target,2000,false);
        refreshKeyReadings();
        updateSignal();
        if(recordKey){
            WSK_Key k{};
            if(getKey(target,recordKey,&k)<0){recordKey=0;set(StartRec,L"录制选中键"_ui);return;}
            auto dt=tick()-recStart;
            if(dt)set(RecordInfo,L"正在录制  ·  "_ui+std::to_wstring(dt/1000)+L" 秒"_ui);
            if(dt)addSample(dt,k.current);
            if(dt>=60000)command(StartRec,BN_CLICKED);
        }
        if((page==Rules||page==Drivers)&&(msg(Poke,BM_GETSTATE)&BST_PUSHED))touch(true);
        else if(touched)touch(false);
    }
    bool touched=false;
    void touch(bool active){
        if(active==touched)return;
        WSK_Edit e{};e.op=WSK_INPUT;put(e.name,"in.touch");e.value=1;e.release=!active;
        send(e);touched=active;
    }
    void command(int id,int code){
        if(!ready)return;
        if(code==EN_CHANGE&&(id==Title||id==GroupName||id==OptionName))namedDraft=true;
        if(id==Filter&&code==EN_CHANGE){filter();return;}
        if(id==Doc&&code==EN_CHANGE){dirty=true;return;}
        if(id==List&&code==LBN_DBLCLK){
            if(auto g=selectedGroup()){
                if(!opened.erase(g->id))opened.insert(g->id);
                auto top=msg(List,LB_GETTOPINDEX),pos=msg(List,LB_GETCURSEL);
                filter();msg(List,LB_SETCURSEL,pos);msg(List,LB_SETTOPINDEX,top);selectKey();
            }
            return;
        }
        if(id==List&&code==LBN_SELCHANGE){selectKey();return;}
        if(id==Who){
            // Browsing a dropped list must not release an active preview.
            if(code==CBN_SELENDCANCEL){
                int previous=-1;
                for(size_t i=0;i<actors.size();++i)if(actors[i].actor.target.id==target.id&&
                    actors[i].actor.target.revision==target.revision)previous=int(i);
                msg(Who,CB_SETCURSEL,previous);return;
            }
            if(code!=CBN_SELENDOK&&(code!=CBN_SELCHANGE||msg(Who,CB_GETDROPPEDSTATE)))return;
            auto i=U(index(Who));if(i>=actors.size())return;
            auto next=actors[i].actor.target;
            if(next.id==target.id&&next.revision==target.revision)return;
            if(locked([&](Registry& db){return db.lookup(next)?WSK_OK:WSK_STALE;})!=WSK_OK){
                refresh();status(L"角色已离场或换装，请重新选择"_ui);return;
            }
            waitingForChoice=false;releaseView();loadActor();return;
        }
        if(id==Groups&&code==CBN_SELCHANGE){options();return;}
        if(code!=BN_CLICKED)return;
        auto k=selected();
        WSK_Edit e{};e.enterMs=180;e.exitMs=180;e.curve=1;
        switch(id){
        case Speech:case Meal:sampleAnimation(id);break;
        case Track:makeTrack();break;
        case AutoMap:mapping(true);break;
        case Rebind:rebind();break;
        case ExtraRule:makeCondition(true);break;
        case Refresh:refresh();break;
        case NameMode:
            skin::appearance.cycleNames();displayMode=skin::appearance.keyNames();
            set(NameMode,labels::formatMode(displayMode));layout(page,dpi);InvalidateRect(h(List),nullptr,TRUE);break;
        case Scan:labels::reload=true;rescan();status(L"已申请重扫，装备代次将更新"_ui);break;
        case Apply:applyKeys(numeric(Precise));break;
        case Merge:joined=msg(Merge,BM_GETCHECK)==BST_CHECKED;refresh();break;
        case Initial:if(k)applyKeys(k->initial,false,true);break;
        case Follow:applyKeys(0,true);break;
        case All:releaseView();status(L"已退出本窗口的试调与草稿预览"_ui);break;
        case Take:{
            auto& db=service();std::lock_guard guard(db.lock);
            if(auto a=db.lookup(target)){a->leases.clear();clearTrials();status(L"已收回当前实例的全部来源。其他插件可再次申请。"_ui);}
            break;
        }
        case Select:if(index(Config)<0){status(L"请选择预设，或到预设管理导入文件"_ui);break;}e.op=WSK_PRESET;put(e.name,utf(value(Config)));send(e);break;
        case Choose:case Off:case Return:chooseGroup(id,true);break;
        case New:case AddGroup:case AddOption:{
            if(id!=New&&draft().empty()){status(L"请先新建草稿，或在捏脸页加入当前键"_ui);break;}
            S title=utf(value(Title)),group=utf(value(GroupName)),option=utf(value(OptionName));
            check(!title.empty()&&!group.empty()&&!option.empty(),"missing name");
            S line;
            if(id==New){
                check(k,"select a model");
                line=header();
            }
            float strength=id==AddOption?1.f:numeric(Scale);
            check(std::abs(strength)<=10,"group strength must be in [-10, 10]");
            if(id!=AddOption)line+=(WeightRange::beyondUnit(strength)?"group+ ":"group ")+quote(group)+" "+quote(option)+" "+number(strength)+" 180 180 1\n";
            doc(line+"option "+quote(option)+"\n",id!=New);status(L"已建选项，请加入当前键或添加轨道、映射"_ui);
            if(id!=AddOption){showStrength(strength);warnIfExtended(strength);}
            break;
        }
        case CaptureAll:{
            S rows=captureTrials();
            check(!rows.empty(),"no edited keys");appendAction(rows);break;
        }
        case AddKey:appendAction(selectedKeyLine());acceptDraftWeight();break;
        case Label:if(k){check(!value(Alias).empty(),"missing alias");doc((draft().empty()?header():S{})+"label "+quote(k->name)+" "+quote(utf(value(GroupName)))+" "+quote(utf(value(Alias)))+" "+
                         quote(value(Note).empty()?"-":utf(value(Note)))+"\n",true);}break;
        case Map:mapping(false);break;
        case Rule:makeCondition(false);break;
        case Preview:case Stop:
            if(id==Preview&&draft().empty()){status(L"请先加入一个键、规则、轨道或映射"_ui);break;}
            audition(id==Preview);break;
        case Undo:case Redo:{
            auto& in=id==Undo?history:future;auto& out=id==Undo?future:history;
            if(!in.empty()){out.push_back(value(Doc));set(Doc,in.back());in.pop_back();dirty=true;syncHeader();}
            break;
        }
        case Load:{
            if(index(Config)<0){status(L"请先在上方选择预设，或点导入文件"_ui);break;}
            auto& db=service();S text,name=utf(value(Config));
            {std::lock_guard guard(db.lock);auto i=db.library.files.find(name);check(i!=db.library.files.end(),"no preset");text=i->second;}
            doc(text,false,true);syncHeader();break;
        }
        case StartRec:
            if(!recordKey&&k){
                if(auto g=selectedGroup()){
                    auto i=std::find_if(g->members.begin(),g->members.end(),[&](auto m){auto& item=keys[m.key];return !blocked(item)&&!pins.contains(item.id);});
                    check(i!=g->members.end(),"no follower");k=&keys[i->key];
                }
                recordUnit=slider.available;
                record="track "+selector()+" 0 0";addSample(0,k->current);
                recStart=tick();recordKey=k->id;set(StartRec,L"停止并插入"_ui);
            }else if(recordKey){
                if(tick()>recStart){WSK_Key item{};if(getKey(target,recordKey,&item)>=0){
                    addSample(tick()-recStart+1,item.current);appendAction(record+"\n");}}
                recordKey=0;set(StartRec,L"录制选中键"_ui);set(RecordInfo,L"录制已结束，可在预设管理查看轨道"_ui);
            }
            break;
        case Import:case Save:case Export:file(id);break;
        }
    }
};
inline LRESULT CALLBACK handle(HWND hwnd,UINT m,WPARAM a,LPARAM b){
    View* v=(View*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    try{
        if(m==WM_CREATE){
            v=(View*)((CREATESTRUCTW*)b)->lpCreateParams;v->w=hwnd;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)v);v->init();return 0;
        }
        if(v)switch(m){
        case WM_MEASUREITEM:((MEASUREITEMSTRUCT*)b)->itemHeight=v->px(23);return TRUE;
        case WM_DRAWITEM:v->draw(*(DRAWITEMSTRUCT*)b);return TRUE;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:case WM_CTLCOLORBTN:{
            int id=GetDlgCtrlID(HWND(b));const auto& c=skin::panelColors();
            bool box=m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX;
            bool bar=id==ActorLabel||id==PresetLabel||id==Info;
            auto dc=HDC(a);SetTextColor(dc,v->outsideValue(id)?skin::outsideInk():id==Diagnostic||id==Live||id==CaptureInfo?c.jade:
                id==PageTitle||id==FileTitle?c.brass:box||id==Info?c.ink:c.muted);
            SetBkMode(dc,OPAQUE);SetBkColor(dc,box?c.field:bar?c.card:c.bg);
            SetDCBrushColor(dc,GetBkColor(dc));return (LRESULT)GetStockObject(DC_BRUSH);
        }
        case WM_ERASEBKGND:return 1;
        case WM_PRINTCLIENT:v->paint(HDC(a));return 0;
        case WM_PAINT:{PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);v->paint(dc);EndPaint(hwnd,&ps);return 0;}
        case WM_COMMAND:v->command(LOWORD(a),HIWORD(a));return 0;
        case WM_NOTIFY:
            if(v->actorInfo(b))return 0;
            if(v->tooltip.notify(b,v->h(List),[&](size_t i){return i<v->visible.size()?v->titles[v->visible[i]].hint():L"";}))return 0;
            break;
        case WM_TIMER:v->timer();return 0;
        case WM_HSCROLL:{
            bool commit=linked::committed(HWND(b),LOWORD(a));
            if((HWND)b==v->h(Weight)){
                if(v->selected())v->applyKeys(v->slider.read(HWND(b),commit),false,false,commit);
            }else if((HWND)b==v->h(Inputs)){
                v->set(Scale,wide(number(v->groupSlider.read(HWND(b),commit))));
                v->chooseGroup(Choose,commit);
            }return 0;}
        case WM_CLOSE:return 0;
        case WM_DESTROY:v->suspend();SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);return 0;
        }
    }catch(const std::exception& e){
        if(m==WM_CREATE)return -1;
        if(v)v->status(L"操作未完成，检查草稿或当前选择  ·  "_ui+wide(e.what()));
        return 0;
    }catch(...){return m==WM_CREATE?-1:0;}
    return DefWindowProcW(hwnd,m,a,b);
}
}
