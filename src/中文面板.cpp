#define NOMINMAX
#include "面板方案.hpp"
#include <commctrl.h>
#include <cwctype>
#include <thread>
#include "面板外观.hpp"
#include "表情镜同步.hpp"
#include "镜窗布局.hpp"
#include "平台接入.hpp"
#include "平台布局.hpp"
#include "组合编辑.hpp"
#include <roapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#pragma comment(lib,"windowsapp.lib")
#include "键名资源.inc"

namespace sks {
namespace {
constexpr const wchar_t* partNames[]={L"头部",L"身体",L"手臂",L"腰部",L"腿部",L"脸部"};
constexpr const char* modes[]={"","auto","manual","play","motion","off"};
enum Id {Slot=101,MeshBox,Search,Category,Keys,Slider,Source,Release,ApplyTemplate,Save,Mode,Status,Description,Value,KeyTitle,SourceLabel,Stats,SaveState,ClearSearch,Calibrate,PreviewTongue,MarkTongue,CharacterBox,Advanced,ModeLabel,ZoneBrow,ZoneEye,ZoneCheek,ZoneMouth,ClosePanel,LiveMode,MirrorButton,NetworkView,PrevHunter,NextHunter,
    PanelLight,PanelDark,MirrorLight,MirrorDark,NameMode,Language,TabFace,TabSculpt,TabGroups,TabRules,TabAnimation,TabDrive,TabCapture,TabFiles,
    BlinkLabel,BlinkScale,BlinkPeak,BlinkDefault,ResetGains,GainBox,ScaleRange,RoleFile,RoleExport,RoleImport,LastControl=RoleImport,RangeAlert};
platform::Registration registration;
bool pageEnglish{},pageManaged{};
const wchar_t* baseCaption[LastControl+1]{};
platform::Geometry geometry;
HINSTANCE module{};
HWND game{},wnd{},viewport{},tip{};
bool embedded{},shownInHub{},arranging{};
int popupDpi=96,scrollX{},scrollY{};
void layoutHub(bool jump=false);
bool updateFonts(int scale);
void releaseCanvas(HWND w) noexcept;
void refreshHubVisibility();
int mirrorDpi();
HFONT font{},titleFont{},smallFont{},monoFont{},strongFont{},brandFont{},headingFont{},keyFont{},buttonFont{};
struct SurfaceBrushes {HBRUSH header{},back{},card{},field{};};
SurfaceBrushes surfaces[2];
const SurfaceBrushes& brushes(){return surfaces[skin::appearance.panelLight()?1:0];}
skin::Portrait* portrait{};
int hoverZone=-1;
std::wstring equipmentCaption,health,partIssue,lastIssue;
bool cancelDrag=false;
constexpr int panelWidth=660,compactHeight=584,diagnosticHeight=685,advancedHeight=789;
PanelData* data{};int dpi=96;bool ready=false,shownOnce=false;
std::shared_ptr<const Outfit> outfit;
bool expanded=false,diagnostic=false;
unsigned inspected{};
std::shared_ptr<const OnlineStatus> network;
RECT logical(int x,int y,int w,int height);
RECT faceRect();
int contentHeight(){return !expanded?compactHeight:diagnostic?diagnosticHeight:advancedHeight;}
int diagnosticTop(){return embedded?geometry.advancedY:583;}
RECT diagnosticRect(int x,int y,int width,int height){
    if(!embedded)return logical(x,y+34,width,height);
    auto mapX=[](int v){return 15+MulDiv(v-19,geometry.width-30,622);};
    return logical(mapX(x),diagnosticTop()+y-549,mapX(x+width)-mapX(x),height);
}
int character=-1;
struct KeyIndex {
    size_t row,key;
    bool section=false;
    const linked::Group* group=nullptr;
    bool child=false;
    bool master()const{return group&&!child;}
};
std::set<linked::Id> opened;
std::vector<std::vector<labels::Title>> titles;
labels::Tooltip keyTip;
std::weak_ptr<const Outfit> titleOutfit;
std::shared_ptr<const labels::Bank> titleBank;
uint64_t titleRevision{};
int titleMode=-1;
bool updateTitles(){
    auto bank=labels::shared.load();
    std::map<std::string,combo::Label> aliases;
    auto& db=combo::service();
    {
        std::lock_guard guard(db.lock);
        if(titleBank==bank&&titleOutfit.lock()==outfit&&titleRevision==db.revision&&
           (outfit||titles.empty()))return false;
        titleRevision=db.revision;
        for(auto& [_,a]:db.actors)if(a.loaded&&(a.actor.kind==WSK_LOCAL||a.actor.kind==WSK_PREVIEW)){
            aliases=a.loaded->labels;break;
        }
    }
    titleBank=bank;titleOutfit=outfit;titles.clear();
    if(outfit)for(auto& row:outfit->rows){
        auto& group=titles.emplace_back();group.reserve(row.mesh->keys.size());
        for(auto& k:row.mesh->keys){
            auto& title=group.emplace_back(bank->describe(k.name));
            if(auto it=aliases.find(k.name);it!=aliases.end()){
                title.alias=labels::wide(it->second.alias);title.note=labels::wide(it->second.note);
            }
        }
        labels::distinguish(group);
    }
    return true;
}
const labels::Title& titleAt(const KeyIndex& ix){return titles[ix.row][ix.key];}
std::vector<KeyIndex> filtered;
std::shared_ptr<const Profile> current;std::shared_ptr<const Control> legacy;InputPose live;
int px(int n){return MulDiv(n,dpi,96);}
HWND h(int id){return GetDlgItem(wnd,id);}
std::wstring wide(const std::string& str){
    if(str.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,0,str.data(),int(str.size()),nullptr,0);
    std::wstring w(n,0);MultiByteToWideChar(CP_UTF8,0,str.data(),int(str.size()),w.data(),n);return w;
}
std::wstring label(HWND item){
    int n=GetWindowTextLengthW(item);std::wstring s(n+1,0);GetWindowTextW(item,s.data(),n+1);s.resize(n);return s;
}
void caption(int id,const std::wstring& text){if(label(h(id))!=text)SetWindowTextW(h(id),text.c_str());}
void tell(const std::wstring& text){caption(Status,text);}
void add(int id,const std::wstring& text){SendMessageW(h(id),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));}
int sel(int id){return int(SendMessageW(h(id),CB_GETCURSEL,0,0));}
void select(int id,int i){SendMessageW(h(id),CB_SETCURSEL,i,0);}
const KeyIndex* selection(){
    int i=int(SendMessageW(h(Keys),LB_GETCURSEL,0,0));
    return i>=0&&size_t(i)<filtered.size()&&!filtered[i].section&&titleAt(filtered[i]).divider.empty()?&filtered[i]:nullptr;
}
const EquippedRow* selectedRow(){
    auto s=selection();return s?&outfit->rows[s->row]:nullptr;
}
const Mesh* mesh(){auto r=selectedRow();return r?r->mesh:nullptr;}
const Key* key(){auto s=selection();return s?&outfit->rows[s->row].mesh->keys[s->key]:nullptr;}
const RowId& rowId(){return selectedRow()->id;}
const RowSettings* settingsFor(const EquippedRow* row){
    if(!row||!current)return nullptr;
    auto it=current->rows.find(row->id);return it==current->rows.end()?nullptr:&it->second;
}
const RowSettings* edited(){return settingsFor(selectedRow());}
bool master(){auto s=selection();return s&&s->master();}
template<class Fn> void forSelection(Fn fn){
    auto s=selection();if(!s)return;
    auto visit=[&](size_t i,size_t j){
        auto& r=outfit->rows[i];fn(r,r.mesh->keys[j]);
    };
    if(s->master())for(auto [i,j]:s->group->members)visit(i,j);
    else visit(s->row,s->key);
}
std::wstring rowLabel(const EquippedRow&);
std::wstring entryText(const KeyIndex& ix){
    const auto& row=outfit->rows[ix.row];const auto& k=row.mesh->keys[ix.key];
    if(ix.master())return std::wstring(opened.contains(ix.group->id)?L"▼  ":L"▶  ")+titleAt(ix).display(titleMode)+
        L"  ×"+std::to_wstring(ix.group->members.size())+L"   ·  "+lang::tr(wide(armorLabel(row.id.first).name).c_str());
    if(ix.child)return L"     └  "+rowLabel(row)+(linked::noDelta(*row.mesh,ix.key)?L"  ·  无位移"_ui:L"")+L"  ·  "+wide(k.name);
    auto line=titleAt(ix).display(titleMode);
    if(outfit->rows.size()>1)line+=L"   ["+rowLabel(row)+L"]";
    return line;
}
bool pinned(const EquippedRow& row,const Key& k){
    auto r=settingsFor(&row);return r&&r->manual.contains(k.name);
}
bool allPinned(const linked::Group& g){
    return std::all_of(g.members.begin(),g.members.end(),[](auto m){
        const auto& r=outfit->rows[m.row];return pinned(r,r.mesh->keys[m.key]);
    });
}
const catalog::Rule* reference(const EquippedRow& row,const std::string& name){
    if(character<0)return nullptr;
    const auto& keys=row.matches[character].keys;auto it=keys.find(name);
    return it==keys.end()?nullptr:&catalog::rules[it->second];
}
void refreshCharacters(){
    character=outfit->defaultChoice(*current);
    SendMessageW(h(CharacterBox),CB_RESETCONTENT,0,0);
    for(int i=0;i<int(outfit->combined.size());++i){
        const auto& t=catalog::templates[i];
        auto line=lang::profile(wide(t.label))+L"   "+std::to_wstring(outfit->combined[i].count)+L"/"+std::to_wstring(t.count);
        if(i==character){
            int n=drivenCount(*outfit,*current,i);
            if(n!=outfit->combined[i].count)line+=L"  · 已绑定 "_ui+std::to_wstring(n);
        }
        add(CharacterBox,line);
    }
    const bool pending=roles::needsChoice(*current,*outfit);
    if(pending)add(CharacterBox,L"多个匹配，请选择方案"_ui);
    else if(character==-2)add(CharacterBox,L"混合方案 · 分网格跟随"_ui);
    select(CharacterBox,pending||character==-2?int(outfit->combined.size()):character);
    bool matched=catalog::suggested(outfit->combined,1)>=0;
    EnableWindow(h(CharacterBox),matched);EnableWindow(h(ApplyTemplate),matched&&!pending);
}
int baseBinding(const std::string& name){
    int result=-1;for(const auto& b:legacy->signals)if(b.name==name)result=int(b.channel);return result;
}
int rowBinding(const EquippedRow* target,const std::string& name){
    auto row=settingsFor(target);if(row){if(row->suppressed.contains(name))return -1;auto i=row->bindings.find(name);if(i!=row->bindings.end())return i->second;}
    return -2;
}
int binding(const std::string& name){return rowBinding(selectedRow(),name);}
bool mixedSources(const linked::Group& group){
    std::optional<int> first;
    for(auto [i,j]:group.members){
        auto& row=outfit->rows[i];auto& name=row.mesh->keys[j].name;
        int b=rowBinding(&row,name);
        if(b==-2)b=baseBinding(name);
        if(!first)first=b;
        else if(*first!=b)return true;
    }
    return false;
}
bool eligible(const EquippedRow& row,const Key& k,int category,const std::wstring& term,const labels::Title& title,bool gearMatch){
    if(!term.empty()&&!gearMatch&&labels::searchText(title.search()+L" "+wide(row.equipmentLabel)+L" "+wide(k.name)).find(term)==std::wstring::npos)return false;
    if(!title.divider.empty())return category==0;
    static constexpr std::wstring_view groups[]={L"表情",L"脸型",L"身体",L"服装",L"头发",L"饰品",L"其他",L"ARKit",L"MMD"};
    if(category==17)return title.zh.empty()&&title.alias.empty();
    if(category>=8&&category<17)return title.category==groups[category-8];
    auto ref=reference(row,k.name);
    if(category==1)return ref!=nullptr;
    auto group=ref?std::string_view(ref->group):std::string_view{};
    if(category==2)return k.name.starts_with("eye_")||k.name=="vrc.Blink"||k.name.starts_with("vrc.Looking_")||group=="eye"||group=="gaze";
    if(category==3)return k.name.starts_with("eyebrow_")||group=="brow";
    if(category==4)return k.name.starts_with("mouth_")||k.name.starts_with("vrc.v_")||k.name.starts_with("tongue_")||group=="mouth"||group=="jaw"||group=="tongue";
    if(category==5){int b=rowBinding(&row,k.name);return (b==-2?baseBinding(k.name):b)>=0;}
    if(category==7)return group=="nose_cheek"||k.name.starts_with("cheek")||k.name.starts_with("nose")||k.name.starts_with("other_pout");
    if(category==6)return hasManual(*row.mesh,k,settingsFor(&row));
    return true;
}
WSK_Target localTarget{};
void sampleState(){
    {
        std::lock_guard guard(data->lock);
        current=data->effective;legacy=data->control;live=data->live;
        health=data->health;partIssue=data->partIssue;
        localTarget={data->localId,data->localRevision};
    }
    if(lang::english()){
        if(auto en=lang::lookup(health))health=en;
        partIssue=lang::fault(partIssue);
    }
}
std::wstring emptyEquipment(const Outfit* outfit){
    if(!partIssue.empty())return partIssue;
    if(!outfit)return L"等待猎人"_ui;
    bool known=false,loading=false,mixed=false;ArmorLabel first;
    for(auto& slot:outfit->slots){
        if(!slot.resolved){loading=true;continue;}
        if(slot.path.empty())continue;
        auto label=armorLabel(slot.path);
        if(known&&first.id!=label.id)mixed=true;
        if(!known){first=std::move(label);known=true;}
    }
    if(!known)return L"等待猎人或装备载入"_ui;
    if(loading)return L"正在核对装备"_ui;
    if(mixed)return L"混搭装备  ·  未检测到形态键"_ui;
    if(first.id.empty())return L"当前装备未检测到形态键"_ui;
    return std::wstring(lang::tr(wide(first.name).c_str()))+L"  ·  "+wide(first.id)+L"  ·  "+L"未检测到形态键"_ui;
}
std::wstring meshName(const EquippedRow& row){
    if(lang::english()&&row.mesh->materialName.empty())return L"Mesh "+std::to_wstring(row.mesh->ordinal+1);
    return wide(row.meshLabel);
}
std::wstring gearCaption(const EquippedRow& row){
    if(!lang::english())return wide(row.equipmentLabel);
    auto armor=armorLabel(row.id.first);
    auto text=std::wstring(lang::tr(wide(armor.name).c_str()))+L"  ·  "+meshName(row);
    if(!armor.id.empty())text+=L"  ·  "+wide(armor.id);
    return text;
}
linked::WeightSlider weightSlider;
bool valueOutside=false;
void showKey(bool updateSource,bool reveal=false){
    const auto* m=mesh();const auto* k=key();const auto* edit=edited();
    if(updateSource&&!master()){
        auto row=selectedRow();
        if(!row&&outfit&&outfit->rows.size()==1)row=&outfit->rows.front();
        equipmentCaption=row?gearCaption(*row):outfit&&!outfit->rows.empty()
            ?std::to_wstring(outfit->rows.size())+L" 个带形态键的网格"_ui:emptyEquipment(outfit.get());
        caption(Slot,equipmentCaption);
    }
    auto mode=current->mode.empty()?legacy->mode:current->mode;
    auto ix=selection();
    bool can=m&&k&&outfit->slots[selectedRow()->part].drawable&&(m->relative?k->low<k->high:m->keys.front().frame<m->keys.back().frame);
    if(master())can=ix->group->low<ix->group->high&&std::any_of(ix->group->members.begin(),ix->group->members.end(),[](auto a){
        auto& r=outfit->rows[a.row];return outfit->slots[r.part].drawable&&!pinned(r,r.mesh->keys[a.key]);
    });
    EnableWindow(h(Slider),can);EnableWindow(h(Value),can);if(h(Source))EnableWindow(h(Source),m&&k&&m->relative);
    EnableWindow(h(Release),master()?current->masters.contains(ix->group->id):
        m&&k&&edit&&(m->relative?edit->manual.contains(k->name):edit->time.has_value()));
    if(!master())caption(KeyTitle,k?((m->relative?L"":L"求值时间 · "_ui)+titleAt(*selection()).display(titleMode)):L"请选择形态键"_ui);
    if(!k){caption(Value,L"");if(h(Source)){caption(SourceLabel,L"原生信号"_ui);select(Source,-1);}return;}
    if(updateSource&&h(Source)){
        SendMessageW(h(Source),CB_DELETESTRING,SignalCount+2,0);
        int b=binding(k->name);
        auto ref=reference(*selectedRow(),k->name);
        bool mixed=master()&&mixedSources(*ix->group);
        if(mixed)add(Source,L"各网格绑定不同 · 展开查看"_ui);
        else if(b>=catalog::ruleBase|| (ref&&ref->formula>=0)){
            const auto& r=b>=catalog::ruleBase?catalog::rules[b-catalog::ruleBase]:*ref;
            add(Source,L"方案公式 · "_ui+wide(r.name));
        }
        select(Source,m->relative?(mixed||b>=catalog::ruleBase?SignalCount+2:b+2):-1);
    }
    if(h(SourceLabel)){
        const int inherited=baseBinding(k->name);
        caption(SourceLabel,inherited>=0&&binding(k->name)==-2?std::wstring(L"原生信号 · 继承"_ui)+lang::tr(signalSpecs[inherited].label):L"原生信号"_ui);
    }
    float lo=master()?ix->group->low:m->relative?k->low:m->keys.front().frame;
    float hi=master()?ix->group->high:m->relative?k->high:m->keys.back().frame;
    linked::Summary summary;
    std::vector<std::pair<linked::Member,float>> actual;
    auto measure=[&](linked::Member a){
        const auto& row=outfit->rows[a.row];auto target=row.mesh;auto r=settingsFor(&row);
        auto pose=resolvePose(live,r,*legacy,tongueWeight(live,r,row.id),target);
        auto v=target->relative?(mode=="off"?0:pose.weight(target->keys[a.key])):
            mode=="off"?lo:std::clamp(pose.time,lo,hi);
        if(mode=="auto"&&target->relative&&!hasManual(*target,target->keys[a.key],r))
            if(auto it=live.corrected.find(row.id);it!=live.corrected.end())
                if(auto value=it->second.find(target->keys[a.key].name);value!=it->second.end())v=value->second;
        actual.emplace_back(a,v);
    };
    if(master())for(auto a:ix->group->members)measure(a);else measure({ix->row,ix->key});
    bool external=false;
    if(mode!="off"&&localTarget.id&&GetCapture()!=h(Slider)){
        auto& db=combo::service();std::lock_guard guard(db.lock);
        if(auto* a=db.lookup(localTarget))for(auto& [index,v]:actual)
            if(auto owned=a->controlledValue(outfit->rows[index.row],index.key)){v=*owned;external=true;}
    }
    for(auto& [index,v]:actual){
        auto& row=outfit->rows[index.row];summary.add(v,pinned(row,row.mesh->keys[index.key]));
    }
    float v=summary.value;
    if(master()){
        auto& g=*ix->group;
        auto it=current->masters.find(g.id);
        if(it!=current->masters.end()&&mode!="off"&&!external&&!summary.allPinned())v=it->second;
        auto info=summary.allPinned()?L"全部独立 · 展开后恢复跟随"_ui:summary.mixed?L"各网格不同"_ui:L"总值"_ui;
        caption(KeyTitle,titleAt(*ix).display(titleMode)+L"  ·  "+info);
        auto armor=armorLabel(rowId().first);
        equipmentCaption=std::wstring(lang::tr(wide(armor.name).c_str()))+L"  ·  "+std::to_wstring(summary.count)+L" 个网格"_ui;
        if(!armor.id.empty())equipmentCaption+=L"  ·  "+wide(armor.id);
        if(summary.pins)equipmentCaption+=L"  ·  "+std::to_wstring(summary.pins)+L" 独立"_ui;
        caption(Slot,equipmentCaption);
    }
    weightSlider.select({lo,hi},m->relative,v,updateSource||reveal);
    weightSlider.show(h(Slider));
    if(updateSource||GetFocus()!=h(Value)){
        valueOutside=m->relative&&WeightRange::beyondUnit(v);
        wchar_t value[48];swprintf_s(value,L"%.3f",v);caption(Value,value);
    }
}
struct KeyChoice {RowId row;std::string name;bool child=false;};
KeyChoice selectedKey(){return key()?KeyChoice{rowId(),key()->name,selection()->child}:KeyChoice{};}
std::wstring rowLabel(const EquippedRow& r){
    return std::wstring(lang::tr(partNames[r.part]))+L" · "+meshName(r);
}
void fillKeys(KeyChoice prefer={}){
    if(prefer.name.empty())prefer=selectedKey();
    bool shown=(GetWindowLongW(h(Keys),GWL_STYLE)&WS_VISIBLE)!=0;
    if(shown)SendMessageW(h(Keys),WM_SETREDRAW,FALSE,0);
    SendMessageW(h(Keys),LB_RESETCONTENT,0,0);filtered.clear();
    updateTitles();titleMode=skin::appearance.keyNames();caption(NameMode,labels::formatMode(titleMode));

    auto term=labels::searchText(label(h(Search)));int category=sel(Category);
    int chosen=-1,preferred=-1,best=-1;
    size_t matched=0;
    std::array<bool,modelSlots> gearMatch{};
    if(outfit&&!term.empty())for(size_t i=0;i<modelSlots;i++){
        auto zh=wide(armorLabel(outfit->slots[i].path).name);
        auto en=lang::lookup(zh);
        gearMatch[i]=en&&labels::searchText(en).find(term)!=std::wstring::npos;
    }
    if(outfit)for(auto& group:outfit->channels.groups){
        auto hit=std::find_if(group.members.begin(),group.members.end(),[&](auto a){
            const auto& r=outfit->rows[a.row];
            return eligible(r,r.mesh->keys[a.key],category,term,titles[a.row][a.key],gearMatch[r.part]);
        });
        if(hit==group.members.end())continue;
        ++matched;
        const bool joined=group.merged()||(!group.id.first.empty()&&current->masters.contains(group.id));
        auto addItem=[&](linked::Member a,bool child){
            auto [r,i]=a;const auto& row=outfit->rows[r];const auto& k=row.mesh->keys[i];const auto& title=titles[r][i];
            if(!child&&!title.section.empty()){
                filtered.push_back({r,i,true});
                SendMessageW(h(Keys),LB_ADDSTRING,0,LPARAM(title.section.c_str()));
            }
            int index=int(filtered.size());
            if(row.id==prefer.row&&k.name==prefer.name&&child==prefer.child)chosen=index;
            int score=reference(row,k.name)?row.matches[character].count:0;
            if(!child&&title.divider.empty()&&score>best){best=score;preferred=index;}
            filtered.push_back({r,i,false,joined?&group:nullptr,child});
            auto line=entryText(filtered.back());
            SendMessageW(h(Keys),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line.c_str()));
        };
        addItem(group.members.front(),false);
        if(joined&&opened.contains(group.id))for(auto a:group.members)addItem(a,true);
    }
    SendMessageW(h(Keys),LB_SETCURSEL,chosen>=0?chosen:preferred,0);
    if(shown)SendMessageW(h(Keys),WM_SETREDRAW,TRUE,0);
    InvalidateRect(h(Keys),nullptr,TRUE);
    caption(Description,std::to_wstring(matched)+L" / "+std::to_wstring(outfit?outfit->channels.groups.size():0));
    for(int id=ZoneBrow;id<=ZoneMouth;++id)InvalidateRect(h(id),nullptr,FALSE);
    RECT face=faceRect();InvalidateRect(wnd,&face,FALSE);
    showKey(true);
}
void reloadSlots(){
    std::shared_ptr<const Outfit> fresh;
    {std::lock_guard guard(data->lock);fresh=data->outfit;
     current=data->effective;legacy=data->control;}
    if(outfit==fresh)return;
    if(h(BlinkScale)&&GetCapture()==h(BlinkScale)){
        SendMessageW(h(BlinkScale),WM_CANCELMODE,0,0);
        if(GetCapture()==h(BlinkScale))ReleaseCapture();
    }
    if(GetCapture()==h(Slider)){
        cancelDrag=true;
        SendMessageW(h(Slider),WM_CANCELMODE,0,0);
        if(GetCapture()==h(Slider))ReleaseCapture();
        PostMessageW(wnd,WM_APP+8,0,0);
    }
    auto previous=selectedKey();opened.clear();filtered.clear();weightSlider={};outfit=std::move(fresh);
    auto badge=embedded?logical(geometry.keyX(),6,76,26):logical(38,112,61,25);InvalidateRect(wnd,&badge,FALSE);
    refreshCharacters();fillKeys(previous);tell(partIssue);
}
#include "联机面板.inc"
void refreshStatus(){
    bool dirty=false,failed=false;{std::lock_guard guard(data->lock);dirty=data->dirty;failed=data->loadFailed;}
    caption(SaveState,skin::appearance.unsaved()?L"界面设置未保存"_ui:failed?L"原方案读取失败"_ui:dirty?L"有未保存的修改"_ui:L"方案已同步"_ui);
    const wchar_t* modeLabel=L"等待驱动"_ui;
    constexpr const wchar_t* modeNames[]={L"自动表情",L"手动权重",L"循环演示",L"游戏动作帧",L"已暂停"};
    for(int i=1;i<6;++i)if(live.mode==modes[i])modeLabel=lang::tr(modeNames[i-1]);
    caption(LiveMode,health.empty()?modeLabel:health);
    if(partIssue!=lastIssue){tell(partIssue);lastIssue=partIssue;}
    if(!expanded)return;
    if(diagnostic){refreshNetwork();return;}
    int region=std::clamp(sel(GainBox),0,int(GainCount)-1);
    const int pct=current->percent(region);
    const bool hasRole=outfit&&!outfit->rows.empty()&&!current->blinkScope.empty();
    const auto& defaults=defaultStrengths(current->blinkScope);
    const bool custom=current->customGains.contains(current->blinkScope);
    caption(RoleFile,hasRole?L"profiles/"+wide(current->blinkScope)+L".txt  ·  "+
        (custom?L"自定强度"_ui:L"默认强度"_ui):L"—");
    EnableWindow(h(RoleImport),hasRole&&!failed);
    EnableWindow(h(RoleExport),hasRole&&!failed);
    caption(BlinkLabel,std::to_wstring(pct)+L"%");
    EnableWindow(h(GainBox),hasRole);
    EnableWindow(h(BlinkScale),hasRole);
    EnableWindow(h(BlinkDefault),hasRole&&pct!=defaults[region]);
    EnableWindow(h(ResetGains),hasRole&&custom);
    if(GetCapture()!=h(BlinkScale)&&SendMessageW(h(BlinkScale),TBM_GETPOS,0,0)!=pct)
        SendMessageW(h(BlinkScale),TBM_SETPOS,TRUE,pct);
    auto peak=[](int side)->std::wstring{
        if(!live.face||!live.available[BlinkL+side])return L"—";
        return std::to_wstring(int(live.blinkPeaks[side]*100+.5f))+L"%";
    };
    caption(BlinkPeak,region==GainBlink?L"峰值 左"_ui+peak(0)+L" 右"_ui+peak(1):
            L"默认 "_ui+std::to_wstring(defaults[region])+L"%");
    std::wstring str=live.mode=="auto"?L"等待原生脸部信号"_ui:L"自动表情模式可查看原生信号"_ui;
    if(live.face){
        int ch=-1;
        if(auto k=key()){ch=binding(k->name);if(ch==-2)ch=baseBinding(k->name);}
        if(ch>=0){
            str=ch>=catalog::ruleBase?L"角色方案公式"_ui:std::wstring(lang::tr(signalSpecs[ch].label));
            auto value=signalValue(ch,live,tongueWeight(live,edited(),rowId()),edited());
            str+=L" · ";str+=value?std::to_wstring(std::lround(*value*100))+L"%":L"采集中或缺少对应骨骼"_ui;
        }else str=L"已读到 "_ui+std::to_wstring(live.available.count())+L" 路原生信号"_ui;
    }
    auto selected=key();
    bool mixed=master()&&mixedSources(*selection()->group);
    if(mixed)str=L"各网格绑定不同，展开后可单独修改"_ui;
    bool tongue=selected&&!mixed&&binding(selected->name)==TongueCue;
    ShowWindow(h(Calibrate),tongue?SW_HIDE:SW_SHOWNA);
    ShowWindow(h(PreviewTongue),tongue?SW_SHOWNA:SW_HIDE);ShowWindow(h(MarkTongue),tongue?SW_SHOWNA:SW_HIDE);
    if(tongue){
        const auto* row=edited();bool marked=row&&row->tongueCue;
        caption(MarkTongue,marked?L"清除动作帧"_ui:L"记住动作帧"_ui);
        EnableWindow(h(MarkTongue),live.mode=="auto"&&(marked||live.motion!=UINT_MAX));
        bool manual=master()?current->masters.contains(selection()->group->id)||allPinned(*selection()->group):hasManual(*mesh(),*selected,row);
        EnableWindow(h(PreviewTongue),live.mode=="auto"&&!manual);
        if(marked)str=L"已记动作 "_ui+std::to_wstring(row->tongueCue->motion)+L" · 第 "_ui+std::to_wstring(int(row->tongueCue->frame))+L" 帧"_ui;
        else if(live.motion!=UINT_MAX)str=L"当前动作 "_ui+std::to_wstring(live.motion)+L" · "+std::to_wstring(int(live.frame))+L" 帧"_ui;
        else str=L"可试播，等待原生动作帧"_ui;
        if(manual)str=L"手动预览中 · 恢复跟随后可试播"_ui;
        caption(SourceLabel,L"伸舌 · 自定动作触发"_ui);
    }
    EnableWindow(h(Calibrate),live.mode=="auto"&&live.face);caption(Stats,str);
}
void requestRoleChoice(){tell(L"同一网格匹配多个方案，请先手选角色方案。"_ui);}
template<class Change> bool edit(bool scoped,Change change){
    std::unique_lock guard(data->lock);
    if(data->outfit!=outfit||(scoped&&!mesh()))return false;
    if(scoped){
        bool ambiguous=false;
        forSelection([&](const EquippedRow& row,const Key&){
            if(roles::needsChoice(*data->effective,row))ambiguous=true;
        });
        if(ambiguous){guard.unlock();requestRoleChoice();return false;}
    }
    auto modified=std::make_shared<Profile>(*data->profile);
    if(scoped){
        alignRows(*modified,*outfit);
        alignTimes(*modified,*outfit,data->effective->blinkScope);
        forSelection([&](const EquippedRow& row,const Key&){
            auto found=data->effective->rows.find(row.id);
            auto& edit=modified->rows[row.id];
            if(found!=data->effective->rows.end())edit=found->second;
            edit.signature=row.signature;
            if(found==data->effective->rows.end()&&!row.mesh->relative&&modelHasRole(*data->effective,*outfit,row))
                edit.character=data->effective->blinkScope;
        });
    }
    change(*modified);data->profile=modified;data->resolve();
    current=data->effective;data->dirty=true;return true;
}
void syncMode(){
    if(!h(Mode))return;
    const auto& active=current->mode;
    for(int i=0;i<6;++i)if(active==modes[i]){select(Mode,i);break;}
}
void adjustGain(int value,bool reset=false){
    int part=sel(GainBox);
    if(part<0||part>=GainCount||cancelDrag)return;
    if(!expanded||diagnostic||!current||current->blinkScope.empty()||value==current->percent(part)
       ||!IsWindowEnabled(h(BlinkScale))||value<(part?0:blinkMin)||value>(part?gainMax:blinkMax))return;
    if(edit(false,[&](Profile& p){p.setPercent(current->blinkScope,part,value);})){
        tell(reset?L"当前幅度已恢复默认"_ui:L"仅调整当前方案的自动表情，保存后沿用"_ui);
        InvalidateRect(h(BlinkScale),nullptr,FALSE);refreshStatus();
    }
}
void changeWeight(float value,bool commit){
    if(cancelDrag||!IsWindowEnabled(h(Slider)))return;
    auto k=key();auto m=mesh();if(!k||!m)return;
    auto selected=selection();if(!selected)return;
    auto group=selected->master()?selected->group:nullptr;
    if(group&&allPinned(*group)){tell(L"全部网格已独立，请展开后恢复跟随。"_ui);return;}
    const auto* previous=edited();
    bool alreadyManual=group?current->masters.contains(group->id):previous&&(m->relative?previous->manual.contains(k->name):previous->time.has_value());
    value=weightSlider.original.limit(value,m->relative);
    if(edit(!group,[&](Profile& p){
        if((p.mode.empty()?legacy->mode:p.mode)=="off")p.mode="manual";
        if(group)editTotal(p,*outfit,*group,current->blinkScope,value);
        else{auto& e=p.rows[rowId()];if(m->relative)e.manual[k->name]=value;else e.time=value;}
    })){
        if(m->relative&&localTarget.id){
            auto& db=combo::service();std::lock_guard guard(db.lock);
            if(auto* actor=db.lookup(localTarget)){
                if(group){
                    for(auto [i,j]:group->members){
                        auto& row=outfit->rows[i];
                        if(!pinned(row,row.mesh->keys[j]))actor->panelEdit(row,j,true);
                    }
                }else actor->panelEdit(outfit->rows[selected->row],selected->key,false);
            }
        }
        if(!alreadyManual)InvalidateRect(h(Keys),nullptr,FALSE);
        InvalidateRect(h(Slider),nullptr,FALSE);
        syncMode();tell(L"手动预览中"_ui);showKey(false,commit);refreshStatus();
        if(commit&&m->relative&&WeightRange::beyondUnit(value))SendMessageW(wnd,linked::rangeNotice,0,0);
    }
}
LRESULT CALLBACK weightInput(HWND box,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg==WM_PRINTCLIENT||(msg==WM_PAINT&&GetFocus()!=box)){
        PAINTSTRUCT ps{};auto dc=msg==WM_PRINTCLIENT?HDC(wp):BeginPaint(box,&ps);
        RECT r{};GetClientRect(box,&r);const auto& tone=skin::panelColors();
        skin::fill(dc,r,tone.card);
        wchar_t text[48]{};GetWindowTextW(box,text,48);
        skin::type(dc,r,text,monoFont,valueOutside?skin::outsideInk():tone.brass,DT_RIGHT);
        if(msg==WM_PAINT)EndPaint(box,&ps);
        return 0;
    }
    if(msg==WM_GETDLGCODE&&wp==VK_RETURN)return DLGC_WANTMESSAGE;
    if(msg==WM_CHAR&&wp==VK_RETURN)return 0;
    if(msg==WM_KEYDOWN&&wp==VK_RETURN){
        const auto text=label(box);wchar_t* end{};
        float v=wcstof(text.c_str(),&end);
        if(end==text.c_str()||*end||!std::isfinite(v)){
            tell(L"请输入有效数值"_ui);SendMessageW(box,EM_SETSEL,0,-1);return 0;
        }
        if(ready&&IsWindowEnabled(box)&&key()){
            SetFocus(h(Slider));
            changeWeight(v,true);
        }
        return 0;
    }
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(box,weightInput,1);
    auto result=DefSubclassProc(box,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_SETTEXT)InvalidateRect(box,nullptr,FALSE);
    return result;
}
void release(){
    auto k=key();if(!k)return;
    if(edit(!master(),[&](Profile& p){
        if(master())editTotal(p,*outfit,*selection()->group,current->blinkScope);
        else{auto& r=p.rows[rowId()];if(mesh()->relative)r.manual.erase(k->name);else r.time.reset();}
    })){
        fillKeys();tell(L"已恢复跟随"_ui);refreshStatus();
    }
}
void setBinding(){
    auto k=key();int b=sel(Source)-2;if(!k||b< -2||b>SignalCount)return;
    if(b==SignalCount){
        if(master()&&mixedSources(*selection()->group))return;
        auto ref=reference(*selectedRow(),k->name);
        if(binding(k->name)>=catalog::ruleBase)b=binding(k->name);
        else if(ref&&ref->formula>=0)b=catalog::source(int(ref-catalog::rules));
        else return;
    }
    if(edit(true,[&](Profile& p){
        if(master())editTotal(p,*outfit,*selection()->group,current->blinkScope);
        forSelection([&](const EquippedRow& row,const Key& item){
            auto& r=p.rows[row.id];r.reviewed=true;
            if(b==-2)r.bindings.erase(item.name);else r.bindings[item.name]=b;
            if(!master())r.manual.erase(item.name);
        });
        if(b>=0)p.mode="auto";
    })){syncMode();refreshCharacters();fillKeys();tell(L"绑定已应用，保存方案后下次启动生效。"_ui);refreshStatus();}
}
void useTemplate(bool automatic){
    int active=outfit->savedChoice(*current);
    int next=automatic?catalog::suggested(outfit->combined,1,active):sel(CharacterBox);
    if(next<0||next>=int(outfit->combined.size())||!outfit->combined[next].score()){
        refreshCharacters();tell(L"当前装备没有可驱动的匹配键。"_ui);return;
    }
    if(edit(false,[&](Profile& p){
        alignRows(p,*outfit);
        for(const auto& row:outfit->rows){
            if(!row.mesh->relative)continue;
            auto was=settingsFor(&row);int old=assignedTemplate(was,row.matches);
            if(!row.matches[next].score()&&old<0)continue;
            roles::selectRole(p,row,next,*legacy,automatic);
        }
        p.mode="auto";
    })){
        character=next;refreshCharacters();syncMode();fillKeys();
        tell((automatic?std::wstring(L"已自动识别 "_ui):std::wstring(L"已套用 "_ui))+lang::profile(wide(catalog::templates[next].label))
             +L" · 绑定 "_ui+std::to_wstring(drivenCount(*outfit,*current,next))+L" 项"_ui);
        refreshStatus();
    }
}
#include "面板保存.inc"
bool inGame(){
    auto fg=GetForegroundWindow();auto link=mirror::active.load();
    return fg&&(fg==game||fg==wnd||(link&&fg==link->window.load()));
}
void advancedLayout(bool open);
constexpr bool additionalControl(int id);
void moveCanvas(int,int);
#include "范围提醒.inc"
#include "功能导航.inc"
void syncWeightRange(){
    const auto mode=skin::appearance.weightRange();
    if(auto box=h(ScaleRange);box&&sel(ScaleRange)!=mode&&!SendMessageW(box,CB_GETDROPPEDSTATE,0,0))
        select(ScaleRange,mode);
    if(weightSlider.preferred!=mode&&key())weightSlider.show(h(Slider));
    if(tools)tools->refreshScales();
}
void hide(){if(embedded)return;dismissRangeAlert();if(activeTab!=TabFace)showTab(TabFace);bool focus=inGame();ShowWindow(wnd,SW_HIDE);if(diagnostic){diagnostic=false;advancedLayout(true);}if(focus&&IsWindow(game))SetForegroundWindow(game);}
void toggle(){
    if(IsWindowVisible(wnd)){hide();return;}
    {std::lock_guard guard(data->lock);++data->reviewRequest;}
    sampleState();reloadSlots();syncMode();showKey(true);refreshStatus();
    if(!shownOnce){
        RECT g=mirror::layout::client(game),p{};GetWindowRect(wnd,&p);
        SetWindowPos(wnd,HWND_TOP,std::max(g.left,g.right-(p.right-p.left)-px(20)),std::max(g.top,g.top+(g.bottom-g.top-(p.bottom-p.top))/2),0,0,SWP_NOSIZE);
    }
    shownOnce=true;ShowWindow(wnd,SW_SHOW);SetForegroundWindow(wnd);
}
#include "面板控件.inc"
void changeAppearance(int id){
    bool mirrorStyle=id==MirrorLight||id==MirrorDark;
    bool light=id==PanelLight||id==MirrorLight;
    if(!skin::appearance.choose(mirrorStyle,light))return;
    if(!mirrorStyle){
        updateFonts(dpi);
        if(embedded)SendMessageW(h(Slot),WM_SETFONT,reinterpret_cast<WPARAM>(geometry.narrowHeader()?smallFont:font),FALSE);
        SetWindowTheme(h(Keys),light?L"Explorer":L"DarkMode_Explorer",nullptr);
        // Keep the current native controls, IME, list position and slider.
        // Recolour the complete viewport and the non-client list scrollbar.
        RedrawWindow(embedded?viewport:wnd,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
    }else{
        for(int button:{MirrorLight,MirrorDark})InvalidateRect(h(button),nullptr,FALSE);
    }
    refreshStatus();
}
void updateLanguage();
LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_PRINTCLIENT:{RECT r{};GetClientRect(w,&r);drawPanel(reinterpret_cast<HDC>(wp),r);return 0;}
    case WM_PAINT:{PAINTSTRUCT ps;auto dc=BeginPaint(w,&ps);drawPanel(dc,ps.rcPaint);EndPaint(w,&ps);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_NCHITTEST:{
        auto hit=DefWindowProcW(w,msg,wp,lp);POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(w,&p);
        return !embedded&&hit==HTCLIENT&&p.y>=0&&p.y<px(69)?HTCAPTION:hit;}
    case WM_MOUSEWHEEL:if(diagnostic){POINT cursor{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(w,&cursor);
        if(cursor.y>=px(diagnosticTop())){browseNetwork(GET_WHEEL_DELTA_WPARAM(wp)<0?1:-1);return 0;}}break;
    case WM_MOUSEMOVE:{
        int next=skin::hitZone(faceRect(),GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
        if(next>=0){SetCursor(LoadCursorW(nullptr,IDC_HAND));TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);}
        if(hoverZone!=next){hoverZone=next;auto r=faceRect();InvalidateRect(w,&r,FALSE);}return 0;}
    case WM_MOUSELEAVE:if(hoverZone>=0){hoverZone=-1;auto r=faceRect();InvalidateRect(w,&r,FALSE);}return 0;
    case WM_LBUTTONUP:{
        int zone=skin::hitZone(faceRect(),GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
        if(zone>=0&&ready)pickZone(zone);return 0;}
    case WM_NOTIFY:{
        if(keyTip.notify(lp,h(Keys),[](size_t i){return i<filtered.size()?titleAt(filtered[i]).hint():L"";}))return 0;
        auto note=reinterpret_cast<NMHDR*>(lp);
        if(note->code==TTN_GETDISPINFOW&&note->idFrom==reinterpret_cast<UINT_PTR>(h(Slot))){
            reinterpret_cast<NMTTDISPINFOW*>(lp)->lpszText=equipmentCaption.data();return 0;
        }
        break;}
    case WM_DRAWITEM:if(drawItem(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)))return TRUE;break;
    case WM_MEASUREITEM:{auto& m=*reinterpret_cast<MEASUREITEMSTRUCT*>(lp);m.itemHeight=px(m.CtlType==ODT_LISTBOX?26:24);return TRUE;}
    case WM_CLOSE:if(!embedded)hide();return 0;
    case WM_DESTROY:releaseCanvas(w);break;
    case WM_TIMER:{
        if(ready){updateLanguage();syncWeightRange();}
        if(embedded&&ready)refreshHubVisibility();
        if(ready&&(embedded?shownInHub:IsWindowVisible(wnd))){
            caption(MirrorButton,mirror::showing()?L"关闭表情镜"_ui:L"打开表情镜"_ui);
            bool faceActive=live.mode=="auto"&&live.face;
            sampleState();reloadSlots();
            if(activeTab==TabFace&&(updateTitles()||titleMode!=skin::appearance.keyNames()))fillKeys();
            showKey(false);saves.display();refreshStatus();
            if(faceActive!=(live.mode=="auto"&&live.face)){auto r=embedded?logical(geometry.cut-98,108,15,23):logical(498,22,19,25);InvalidateRect(w,&r,FALSE);}
        }
        return 0;}
    case WM_APP+8:cancelDrag=false;return 0;
    case linked::rangeNotice:if(ready)showRangeAlert();return 0;
    case WM_HSCROLL:
        if(ready&&reinterpret_cast<HWND>(lp)==h(Slider)){
            bool commit=linked::committed(h(Slider),LOWORD(wp));
            changeWeight(weightSlider.read(h(Slider),commit),commit);
        }
        if(ready&&lp&&reinterpret_cast<HWND>(lp)==h(BlinkScale))
            adjustGain(int(SendMessageW(h(BlinkScale),TBM_GETPOS,0,0)));
        return 0;
    case WM_COMMAND:{
        if(!ready||arranging)return 0;
        int id=LOWORD(wp),ev=HIWORD(wp);
        if(id==RangeAlert&&ev==BN_CLICKED){dismissRangeAlert();return 0;}
        if(id==Value&&ev==EN_SETFOCUS)tell(L"输入权重，按回车应用"_ui);
        if(id==Language&&ev==BN_CLICKED){
            if(!lang::bound.load())skin::appearance.switchLanguage();
            updateLanguage();return 0;
        }
        if(id==GainBox&&ev==CBN_SELCHANGE){
            bool blink=sel(GainBox)==GainBlink;
            SendMessageW(h(BlinkScale),TBM_SETRANGE,TRUE,MAKELONG(blink?blinkMin:0,blink?blinkMax:gainMax));
            refreshStatus();InvalidateRect(h(BlinkScale),nullptr,FALSE);
        }
        if(id==CharacterBox&&ev==CBN_SELCHANGE)useTemplate(false);
        if(id==NameMode&&ev==BN_CLICKED){skin::appearance.cycleNames();fillKeys();}
        if(id==Category&&ev==CBN_SELCHANGE)fillKeys();
        if(id==Search&&ev==EN_CHANGE)fillKeys();
        if(id>=ZoneBrow&&id<=ZoneMouth&&ev==BN_CLICKED)pickZone(id-ZoneBrow);
        if(!embedded&&id==ClosePanel&&ev==BN_CLICKED)hide();
        if(id==MirrorButton&&ev==BN_CLICKED){
            try{mirror::toggle(game,embedded?GetAncestor(wnd,GA_ROOT):wnd,mirrorDpi(),data->file.parent_path());}
            catch(...){tell(L"表情镜窗口启动失败"_ui);}
            caption(MirrorButton,mirror::showing()?L"关闭表情镜"_ui:L"打开表情镜"_ui);
        }
        if(id==ClearSearch&&ev==BN_CLICKED)SetWindowTextW(h(Search),L"");
        if(id==Keys&&ev==LBN_SELCHANGE)showKey(true);
        if(id==Keys&&ev==LBN_DBLCLK&&master()){
            auto& group=*selection()->group;
            auto top=SendMessageW(h(Keys),LB_GETTOPINDEX,0,0);
            if(!opened.erase(group.id))opened.insert(group.id);
            fillKeys();SendMessageW(h(Keys),LB_SETTOPINDEX,top,0);
        }
        if(id==ScaleRange&&ev==CBN_SELCHANGE&&expanded&&!diagnostic){
            skin::appearance.chooseWeightRange(sel(ScaleRange));
            showKey(false,true);
            if(tools)tools->refreshScales();
            tell(L"已调整滑块范围，当前权重不变"_ui);
        }
        if(id==Release&&ev==BN_CLICKED)release();
        if((id==BlinkDefault||id==ResetGains)&&ev==BN_CLICKED&&expanded&&!diagnostic&&
           lp&&reinterpret_cast<HWND>(lp)==h(id)&&IsWindowEnabled(h(id))&&current&&!cancelDrag){
            const auto scope=current->blinkScope;
            int part=sel(GainBox);
            if(id==BlinkDefault){
                if(part>=0&&part<GainCount)adjustGain(defaultStrengths(scope)[part],true);
            }else if(edit(false,[&](Profile& p){p.resetStrengths(scope);})){
                tell(L"当前方案的六项强度已恢复默认，保存后沿用。"_ui);
                refreshStatus();InvalidateRect(h(BlinkScale),nullptr,FALSE);
            }
        }
        if(id==Source&&ev==CBN_SELCHANGE)setBinding();
        if(id==ApplyTemplate&&ev==BN_CLICKED)useTemplate(true);
        if(id>=TabFace&&id<=TabFiles&&ev==BN_CLICKED)showTab(id);
        if(id==Advanced&&ev==BN_CLICKED)advancedLayout(!expanded);
        if(expanded&&id==NetworkView&&ev==BN_CLICKED){diagnostic=!diagnostic;advancedLayout(true);}
        if(diagnostic&&(id==PrevHunter||id==NextHunter)&&ev==BN_CLICKED)browseNetwork(id==NextHunter?1:-1);
        if(expanded&&!diagnostic&&ev==BN_CLICKED&&(id==Save||id==RoleExport||id==RoleImport||(id>=PanelLight&&id<=MirrorDark))&&
           lp&&reinterpret_cast<HWND>(lp)==h(id)&&IsWindowEnabled(h(id))){
            if(id==Save)save();
            else if(id==RoleImport||id==RoleExport)transferRole(id==RoleImport);
            else changeAppearance(id);
        }
        if(id==PreviewTongue&&ev==BN_CLICKED&&key()&&binding(key()->name)==TongueCue){
            std::lock_guard guard(data->lock);
            if(data->outfit==outfit){
                data->previewRow=rowId();data->previewRows.clear();
                forSelection([&](const EquippedRow& r,const Key&){data->previewRows.insert(r.id);});
                data->previewStart=GetTickCount64();
            }
        }
        if(id==MarkTongue&&ev==BN_CLICKED&&key()&&binding(key()->name)==TongueCue){
            sampleState();
            if(edit(true,[&](Profile& p){
                const bool clear=p.rows[rowId()].tongueCue.has_value();
                forSelection([&](const EquippedRow& row,const Key&){
                    auto& cue=p.rows[row.id].tongueCue;
                    if(clear)cue.reset();else if(live.motion!=UINT_MAX)cue=MotionCue{live.motion,live.frame};
                });
            })){tell(L"伸舌动作帧已更新。保存方案后，下次进入游戏会沿用。"_ui);refreshStatus();}
        }
        if(id==Calibrate&&ev==BN_CLICKED){
            {std::lock_guard guard(data->lock);++data->neutralRequest;}
            tell(L"已请求重采中性脸。采集时请保持自然表情约一秒。"_ui);
        }
        if(id==Mode&&ev==CBN_SELCHANGE){int i=sel(Mode);if(i>=0&&i<6){edit(false,[&](Profile& p){p.mode=modes[i];});tell(L"驱动模式已切换。"_ui);refreshStatus();}}
        return 0;}
    case WM_CTLCOLORSTATIC:{
        int id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));auto dc=reinterpret_cast<HDC>(wp);
        if(id==LiveMode||embedded&&id==Slot){
            bool dark=embedded&&id==LiveMode;
            SetBkColor(dc,dark?skin::panelColors().bg:skin::panelColors().header);SetTextColor(dc,id==Slot?skin::panelColors().ink:skin::panelColors().jade);
            return reinterpret_cast<LRESULT>(dark?brushes().back:brushes().header);
        }
        bool footer=id!=KeyTitle;
        SetBkColor(dc,footer?skin::panelColors().bg:skin::panelColors().card);
        SetTextColor(dc,id==KeyTitle||id==Slot?skin::panelColors().ink:skin::panelColors().muted);
        return reinterpret_cast<LRESULT>(footer?brushes().back:brushes().card);}
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{
        if(reinterpret_cast<HWND>(lp)==h(Value)){
            auto dc=HDC(wp);auto& tone=skin::panelColors();
            SetBkColor(dc,tone.field);SetTextColor(dc,tone.ink);
            return LRESULT(brushes().field);
        }
        auto dc=reinterpret_cast<HDC>(wp);SetBkColor(dc,skin::panelColors().field);SetTextColor(dc,skin::panelColors().ink);return reinterpret_cast<LRESULT>(brushes().field);}
    }
    return DefWindowProcW(w,msg,wp,lp);
}
constexpr bool additionalControl(int id){
    switch(id){
    case RoleFile:case RoleExport:case RoleImport:case Save:case PanelLight:case PanelDark:case MirrorLight:case MirrorDark:
    case ScaleRange:case GainBox:case BlinkLabel:case BlinkScale:case BlinkPeak:case BlinkDefault:case ResetGains:
    case SourceLabel:case ModeLabel:case Source:case Mode:case Stats:case Calibrate:case PreviewTongue:
    case MarkTongue:case NetworkView:case PrevHunter:case NextHunter:return true;
    default:return false;
    }
}
LRESULT CALLBACK focusScroll(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
HWND child(const wchar_t* type,const wchar_t* text,DWORD style,int id,int x,int y,int width,int height){
    if(embedded&&wcscmp(type,L"STATIC")==0)style|=SS_CENTERIMAGE;
    HWND item=CreateWindowExW(0,type,text,WS_CHILD|WS_CLIPSIBLINGS|(embedded?0:WS_VISIBLE)|style,px(x),px(!embedded&&y>=70?y+34:y),px(width),px(height),wnd,reinterpret_cast<HMENU>(INT_PTR(id)),nullptr,nullptr);
    if(!item)return nullptr;
    SendMessageW(item,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
    if(embedded&&(style&WS_TABSTOP))SetWindowSubclass(item,focusScroll,2,0);
    return item;
}
void populateCategory(){
    SendMessageW(h(Category),CB_RESETCONTENT,0,0);
    for(auto s:{L"全部形态键",L"当前角色方案",L"眼部与视线",L"眉部",L"口部",L"已绑定信号",L"有手动权重",L"鼻部与面颊",L"表情",L"脸型",L"身体",L"服装",L"头发",L"饰品",L"其他",L"ARKit",L"MMD",L"未翻译"})add(Category,lang::tr(s));
}
void populateAdvanced(){
    for(int id:{Source,Mode,GainBox,ScaleRange})SendMessageW(h(id),CB_RESETCONTENT,0,0);
    for(auto label:{L"常规 0～1",L"扩展 −1～2",L"完整 −10～10"})add(ScaleRange,lang::tr(label));
    select(ScaleRange,skin::appearance.weightRange());
    add(Source,L"沿用原配置"_ui);add(Source,L"不绑定"_ui);
    for(auto& spec:signalSpecs)add(Source,lang::tr(spec.label));
    for(auto s:{L"沿用原配置",L"自动表情",L"手动权重",L"循环演示",L"游戏动作帧",L"暂停并还原"})add(Mode,lang::tr(s));
    for(auto label:{L"眨眼幅度",L"眉毛幅度",L"睁眼与眯眼",L"视线幅度",L"口型幅度",L"嘴角幅度"})add(GainBox,lang::tr(label));
}
void widgets(bool detailsOnly=false){
    auto stat=[](const wchar_t* text,int id,int x,int y,int width,int height=20){
        return child(L"STATIC",lang::tr(text),SS_NOPREFIX|SS_LEFTNOWORDWRAP|SS_ENDELLIPSIS,id,x,y,width,height);};
    auto combo=[](int id,int x,int y,int width){
        auto box=child(L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL|WS_TABSTOP,id,x,y,width,300);
        if(!embedded)SendMessageW(box,CB_SETITEMHEIGHT,(WPARAM)-1,px(22));
        SetWindowSubclass(box,paintControl,1,0);return box;};
    auto button=[](int id,const wchar_t* t,int x,int y,int width,int height=28){
        baseCaption[id]=t;
        return child(L"BUTTON",id==Language?t:lang::tr(t),BS_OWNERDRAW|WS_TABSTOP,id,x,y,width,height);};
    if(!detailsOnly){
        for(int i=TabFace;i<=TabFiles;++i)button(i,tabTitles[i-TabFace],0,0,10,32);
        if(!embedded)arrangeTabs(panelWidth);
        button(Language,lang::target(),260,20,91,29);
        button(MirrorButton,L"打开表情镜",363,20,104,29);
        button(NameMode,L"中文",311,158,79,23);
        stat(L"",LiveMode,embedded?504:478,27,54);
        if(!embedded){
            const auto label=std::wstring(platform::keyLabel(data->standaloneKey))+L"   收起"_ui;
            button(ClosePanel,L"",540,22,109,25);caption(ClosePanel,label);
        }
        auto slot=child(L"STATIC",L"等待装备载入形态键"_ui,SS_NOTIFY|SS_NOPREFIX|SS_ENDELLIPSIS,Slot,101,82,533,20);
        tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
            CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,wnd,nullptr,nullptr,nullptr);
        TOOLINFOW info{sizeof(info)};info.hwnd=wnd;info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
        info.uId=reinterpret_cast<UINT_PTR>(slot);info.lpszText=LPSTR_TEXTCALLBACKW;
        SendMessageW(tip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
        info.uId=reinterpret_cast<UINT_PTR>(h(Language));
        static wchar_t languageTip[]=L"语言 / Language";info.lpszText=languageTip;
        SendMessageW(tip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
        combo(CharacterBox,101,108,422);
        if(!embedded)SendMessageW(h(CharacterBox),CB_SETDROPPEDWIDTH,px(422),0);
        button(ApplyTemplate,L"自动识别角色",533,108,108,26);
        child(L"STATIC",L"",SS_RIGHT|SS_NOPREFIX,Description,555,162,86,20);
        child(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,Search,298,190,191,20);
        SendMessageW(h(Search),EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(4),px(3)));
        button(ClearSearch,L"清空",493,189,37,21);combo(Category,537,187,104);
        populateCategory();
        select(Category,0);
        for(int i=0;i<4;++i)button(ZoneBrow+i,skin::zoneLabels[i],19+(i%2)*92,356+(i/2)*28,88,23);
        child(L"LISTBOX",L"",LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_TABSTOP,Keys,226,219,415,188);
        SetWindowSubclass(h(Keys),linked::treeInput,6,0);
        keyTip.attach(wnd,h(Keys),tip);
        SetWindowTheme(h(Keys),skin::appearance.panelLight()?L"Explorer":L"DarkMode_Explorer",nullptr);
        stat(L"",KeyTitle,95,432,383,25);child(L"EDIT",L"",ES_RIGHT|ES_AUTOHSCROLL|WS_TABSTOP,Value,508,430,121,30);
        SetWindowSubclass(h(Value),weightInput,1,0);
        SendMessageW(h(Value),EM_SETLIMITTEXT,24,0);
        SendMessageW(h(KeyTitle),WM_SETFONT,reinterpret_cast<WPARAM>(strongFont),FALSE);
        SendMessageW(h(Value),WM_SETFONT,reinterpret_cast<WPARAM>(monoFont),FALSE);
        child(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP,Slider,26,460,507,24);
        SendMessageW(h(Slider),TBM_SETRANGE,TRUE,MAKELONG(0,1000));SendMessageW(h(Slider),TBM_SETPAGESIZE,0,50);
        SetWindowSubclass(h(Slider),paintControl,1,0);button(Release,L"恢复跟随",545,461,84,23);
        button(Advanced,L"展开高级设置",19,507,111,26);child(L"STATIC",L"",SS_RIGHT|SS_NOPREFIX|SS_CENTERIMAGE|SS_ENDELLIPSIS,SaveState,517,507,124,26);
        stat(L"",Status,141,513,365);
    }
    // Skip the two large signal selectors until the first expansion in Hub.
    // The standalone panel creates these controls immediately.
    if(embedded&&!expanded)return;
    stat(L"原生信号",SourceLabel,19,559,362);stat(L"驱动模式",ModeLabel,391,559,249);
    combo(Source,19,579,362);combo(Mode,391,579,250);
    button(NetworkView,L"同场诊断",332,610,97,27);
    button(PrevHunter,L"上一位",495,554,68,24);button(NextHunter,L"下一位",573,554,68,24);
    stat(L"",Stats,19,618,300);button(Calibrate,L"重采中性脸",544,610,97,27);
    button(PreviewTongue,L"试播伸舌",439,610,98,27);button(MarkTongue,L"记住动作帧",544,610,97,27);
    combo(GainBox,19,649,113);combo(ScaleRange,399,683,131);
    populateAdvanced();
    select(GainBox,GainBlink);
    stat(L"100%",BlinkLabel,137,654,49);
    child(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP,BlinkScale,188,649,129,25);
    SendMessageW(h(BlinkScale),TBM_SETRANGE,TRUE,MAKELONG(blinkMin,blinkMax));
    SendMessageW(h(BlinkScale),TBM_SETPAGESIZE,0,10);
    SetWindowSubclass(h(BlinkScale),paintControl,1,0);
    stat(L"",BlinkPeak,324,654,128);
    button(BlinkDefault,L"恢复默认",459,648,74,27);button(ResetGains,L"恢复全部强度",540,648,101,27);
    button(PanelLight,L"主界面浅色",71,684,46,25);button(PanelDark,L"主界面深色",117,684,46,25);
    button(MirrorLight,L"表情镜浅色",237,684,46,25);button(MirrorDark,L"表情镜深色",283,684,46,25);
    stat(L"",RoleFile,19,724,246,24);
    button(RoleExport,L"导出角色方案",277,719,121,27);
    button(RoleImport,L"导入角色方案",408,719,122,27);
    button(Save,L"保存方案",540,719,101,27);
}
void advancedLayout(bool open){
    expanded=open;if(!open)diagnostic=false;
    if(embedded&&open&&!h(NetworkView)){
        widgets(true);
        for(int id=Slot;id<=LastControl;id++)if(additionalControl(id)&&!h(id)){
            for(int j=Slot;j<=LastControl;j++)if(additionalControl(j)&&h(j))DestroyWindow(h(j));
            expanded=diagnostic=false;tell(L"无法展开高级设置，请重试。"_ui);return;
        }
        syncMode();
    }
    if(!diagnostic){
        network.reset();inspected=0;
        std::lock_guard guard(data->lock);data->wantNetwork=false;data->network.reset();
    }else data->wantNetwork=!embedded||shownInHub;
    if(h(NetworkView)){
        caption(NetworkView,diagnostic?L"返回设置"_ui:L"同场诊断"_ui);
        if(!embedded)SetWindowPos(h(NetworkView),nullptr,px(diagnostic?544:332),px(644),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        ShowWindow(h(NetworkView),open?SW_SHOWNA:SW_HIDE);
        for(int id:{PrevHunter,NextHunter})ShowWindow(h(id),diagnostic?SW_SHOWNA:SW_HIDE);
        for(int id:{SourceLabel,Source,ModeLabel,Mode,Stats,Calibrate,PreviewTongue,MarkTongue,PanelLight,PanelDark,MirrorLight,MirrorDark,RoleFile,RoleExport,RoleImport,Save,ScaleRange,GainBox,BlinkLabel,BlinkScale,BlinkPeak,BlinkDefault,ResetGains})
            ShowWindow(h(id),open&&!diagnostic?SW_SHOWNA:SW_HIDE);
    }
    caption(Advanced,open?L"收起高级设置"_ui:L"展开高级设置"_ui);
    if(embedded){
        layoutHub(open);
        if(ready){showKey(true);refreshStatus();}
        return;
    }
    RECT rect{0,0,px(panelWidth),px(contentHeight())},pos{};
    AdjustWindowRectExForDpi(&rect,WS_POPUP|WS_CLIPCHILDREN,FALSE,WS_EX_TOOLWINDOW,dpi);
    GetWindowRect(wnd,&pos);int height=rect.bottom-rect.top;
    MONITORINFO mon{sizeof(mon)};GetMonitorInfoW(MonitorFromWindow(game,MONITOR_DEFAULTTONEAREST),&mon);
    RECT g=mirror::layout::client(game);
    int top=pos.left>=g.left&&pos.right<=g.right&&pos.top>=g.top&&pos.top<g.bottom?
        mirror::layout::topWithin(g,mon.rcWork,pos.top,height):std::max(mon.rcWork.top,std::min(pos.top,mon.rcWork.bottom-height));
    SetWindowPos(wnd,nullptr,pos.left,top,rect.right-rect.left,height,SWP_NOZORDER|SWP_NOACTIVATE);
    InvalidateRect(wnd,nullptr,FALSE);if(ready){showKey(true);refreshStatus();}
}
// Keep the native controls, input state and trial weights when relabeling.
void updateLanguage(){
    bool managed=lang::bound.load(),english=lang::english();
    if(!ready||(pageManaged==managed&&pageEnglish==english))return;
    pageManaged=managed;pageEnglish=english;
    ShowWindow(h(Language),managed?SW_HIDE:SW_SHOWNA);
    caption(Language,lang::target());
    SetWindowTextW(wnd,L"世界形态键"_ui);
    if(viewport)SetWindowTextW(viewport,english?L"Shape Key System":platform::displayName);
    SendMessageW(tip,TTM_POP,0,0);
    for(int id=Slot;id<=LastControl;id++)
        if(id!=Language&&baseCaption[id]&&h(id))caption(id,lang::tr(baseCaption[id]));
    if(!embedded)caption(ClosePanel,std::wstring(platform::keyLabel(data->standaloneKey))+L"   收起"_ui);
    caption(MirrorButton,mirror::showing()?L"关闭表情镜"_ui:L"打开表情镜"_ui);
    caption(Advanced,expanded?L"收起高级设置"_ui:L"展开高级设置"_ui);
    int category=sel(Category);
    populateCategory();select(Category,category);
    if(h(Mode)){
        caption(NetworkView,diagnostic?L"返回设置"_ui:L"同场诊断"_ui);
        caption(ModeLabel,L"驱动模式"_ui);
        int gain=sel(GainBox);
        populateAdvanced();syncMode();select(GainBox,gain);
    }
    sampleState();
    auto top=SendMessageW(h(Keys),LB_GETTOPINDEX,0,0);
    refreshCharacters();fillKeys();
    SendMessageW(h(Keys),LB_SETTOPINDEX,top,0);
    tell(partIssue);refreshStatus();
    if(tools)tools->relabel();
    RedrawWindow(wnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
#include "平台页面.inc"
}
void startPanel(PanelData& state){
    static std::once_flag initialised;
    std::call_once(initialised,[&]{data=&state;std::thread(panelLoop).detach();});
}
}
