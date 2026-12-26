// The Hub maps the same diagnostic rows to its resizable advanced section.
// The inspected slot has no relationship to selection(), edited() or panel.live.
void refreshNetwork(){
    std::shared_ptr<const OnlineStatus> next;
    {std::lock_guard guard(data->lock);next=data->network;}
    const auto now=GetTickCount64();
    if(next&&now>next->published+1800)next.reset();
    if(next!=network){
        network=std::move(next);
        if(network&&std::none_of(network->people.begin(),network->people.end(),
            [](auto& r){return r.slot==inspected;}))inspected=network->people.empty()?0:network->people.front().slot;
        auto area=diagnosticRect(10,550,640,98);InvalidateRect(wnd,&area,FALSE);
    }
    bool canPage=network&&network->people.size()>1;
    for(int id:{PrevHunter,NextHunter})if(bool(IsWindowEnabled(h(id)))!=canPage)EnableWindow(h(id),canPage);
}
void browseNetwork(int direction){
    if(!diagnostic||!network||network->people.empty())return;
    auto& a=network->people;int count=int(a.size()),i=0;
    while(i<count&&a[i].slot!=inspected)++i;
    inspected=a[(i+direction+count)%count].slot;
    auto area=diagnosticRect(10,550,640,98);InvalidateRect(wnd,&area,FALSE);
}
std::wstring durationLabel(uint64_t ms){
    if(ms<1000)return std::to_wstring(ms)+L" 毫秒"_ui;
    return std::to_wstring(ms/1000)+L"."+std::to_wstring(ms%1000/100)+L" 秒"_ui;
}
std::wstring sizeLabel(uint64_t bytes){
    auto tenths=(bytes*10+524288)/1048576;
    return std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10);
}
const wchar_t* npcDisplay(unsigned number){
    switch(number){
#include "NPC名称.inc"
    default:return L"";
    }
}
void drawNetwork(HDC dc){
    using namespace skin;
    const auto& tone=panelColors();
    auto word=[&](int x,int y,int width,const std::wstring& value,HFONT f,COLORREF color,UINT align=DT_LEFT){
        type(dc,diagnosticRect(x,y,width,20),value,f,color,align);
    };
    word(19,557,99,L"◆  同场诊断"_ui,buttonFont,tone.brass);
    if(!network){word(127,557,360,L"正在核对同场装备与绘制状态…"_ui,font,tone.muted);return;}
    const auto& a=*network;auto n=[](auto v){return std::to_wstring(v);};
    const auto total=a.people.size();
    auto row=std::find_if(a.people.begin(),a.people.end(),[](auto& it){return it.slot==inspected;});
    auto info=L"同场 "_ui+n(total)+L" 人   ·   有键 "_ui+n(a.keyed)+L" 人   ·   独立绘制 "_ui+n(a.separate)+L" 人"_ui;
    if(a.npcs)info=L"猎人 "_ui+n(total-a.npcs)+L"  ·  NPC "+n(a.npcs)+L"  ·  有键 "_ui+n(a.keyed)+L"  ·  独绘 "_ui+n(a.separate);
    word(127,557,286,a.invalid?L"名册失效 · 等待本机定位"_ui:info,font,a.invalid?tone.brass:tone.ink);
    if(row!=a.people.end())word(415,557,62,n(1+(row-a.people.begin()))+L" / "+n(total),smallFont,tone.muted,DT_RIGHT);
    if(row!=a.people.end()){
        const auto& r=*row;
        auto tag=std::wstring(r.local?L"本机"_ui:L"队友"_ui);
        if(r.npc)tag=(r.cinematic?L"演出 "_ui:L"NPC ")+n(r.npc+1000).substr(1);
        else if(r.slot)tag+=std::wstring(r.slot<10?L"  0":L"  ")+n(r.slot);
        word(19,579,78,tag,buttonFont,r.local?tone.brass:tone.jade);
        auto outfitName=r.suit.empty()?std::wstring(L"等待装备"_ui):wide(r.suit);
        if(lang::english()&&!r.suit.empty()){
            bool mixed=outfitName.starts_with(L"混搭 · ");
            if(mixed)outfitName.erase(0,5);
            auto split=outfitName.rfind(L"  ");
            outfitName.replace(0,split,lang::tr(outfitName.substr(0,split).c_str()));
            if(mixed)outfitName=L"Mixed · "+outfitName;
        }
        if(!r.scheme.empty())outfitName+=L"   ·   "+lang::profile(lang::tr(wide(r.scheme).c_str()));
        else if(r.keyed&&(!r.npc||r.compatible))outfitName+=L"   ·   自定义"_ui;
        if(r.npc&&r.joints)outfitName+=L"   ·   "+n(r.joints)+L" 关节"_ui;
        word(103,579,405,outfitName,font,tone.ink);
        word(511,579,130,lang::tr(r.status.c_str()),buttonFont,r.healthy?tone.jade:tone.brass,DT_RIGHT);
        std::wstring signal=L"原生  "_ui;
        if(r.npc&&r.keyed&&!r.compatible)signal+=L"中性待机"_ui;
        else if(!r.keyed||!r.automatic)signal+=L"未采样"_ui;
        else if(r.shortHold)signal+=L"缺帧保持"_ui;
        else if(!r.touched||r.status==L"缺少信号"||r.status==L"身份失效")signal+=L"暂无有效输入"_ui;
        else if(r.ageChange<350)signal+=L"更新中"_ui;
        else signal+=L"保持 "_ui+durationLabel(r.ageChange)+(r.probe?L" · 探测"_ui:L"");
        std::wstring draw=!r.independent?(r.local&&r.keyed&&!r.retries&&r.status!=L"等待初始化"&&r.status!=L"身份失效"?L"本机直绘"_ui:L"无独立绘制"_ui):
            (r.drawn?L"绘制  "_ui+durationLabel(r.ageDraw)+L"前"_ui:L"暂无绘制记录"_ui);
        std::wstring ref=(!r.keyed||!r.automatic)?L"仅控制本机"_ui:
            (r.warmup<61?L"中性采样 "_ui+n(r.warmup)+L"/61":r.confidence<5?L"临时参考"_ui:
            r.confidence<61?L"校正中 "_ui+n(r.confidence)+L"/61":L"中性已标定"_ui);
        if(r.npc&&r.closedRest&&r.automatic&&r.keyed)ref=r.confidence<61?L"眯眼校正 "_ui+n(r.confidence)+L"/61":L"眯眼参考"_ui;
        if(r.npc&&r.keyed&&!r.compatible)ref=L"未驱动"_ui;
        word(19,601,199,signal,smallFont,tone.muted);
        word(222,601,167,draw,smallFont,tone.muted);
        word(391,601,140,ref,smallFont,tone.muted);
    }else word(19,579,498,L"等待猎人进入场景"_ui,font,tone.ink);
    std::wstring prep=std::wstring(L"分人绘制  "_ui)+lang::tr(a.setup.c_str());
    if(!a.renderer&&a.attempts)prep+=L" · 代码 "_ui+n(a.detail)+L" · "+durationLabel(a.retry)+L"后重试"_ui;
    else if(row!=a.people.end()&&row->retries)prep=lang::fault(row->fault)+L" · "+durationLabel(row->wait)+L"后重试"_ui;
    else if(row!=a.people.end()&&row->npc&&a.renderer){
        prep=lang::tr(npcDisplay(row->npc));
        if(!prep.empty())prep+=L"  ·  ";
        if(row->compatible)prep+=row->feline?(row->joints==68?L"艾露面部（单眼同步）"_ui:row->integrated?L"艾露面部（身体内置）"_ui:L"艾露面部（独立）"_ui):L"人形面部"_ui;
        else prep+=L"无适用信号"_ui;
        prep+=L"  ·  仅查看"_ui;
    }else if(a.renderer)prep+=L" · 第 "_ui+n(a.attempts)+L" 次"_ui;
    std::wstring memory=L"独立缓冲  "_ui+sizeLabel(a.bytes)+L" / "+n(a.budget>>20)+L" MiB   ·   已复用 "_ui+n(a.recycles)+L" 次"_ui;
    word(19,622,264,prep,smallFont,a.renderer?tone.muted:tone.brass);
    word(287,622,242,memory,smallFont,tone.muted);
}
