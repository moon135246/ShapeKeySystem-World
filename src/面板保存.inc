// One in-flight immutable snapshot. A native page may be destroyed between
// two messages, so neither the request nor its completion contains a HWND.
struct SaveMailbox {
    enum State {idle,queued,writing,complete,conflict,error,retry};
    std::atomic<State> state{idle};
    SaveSnapshot snapshot;
    bool send(SaveSnapshot&& s){
        if(state.load()!=idle)return false; // one UI producer
        snapshot=std::move(s);state=queued;return true;
    }
    void process() noexcept {
        State expected=queued;
        if(!state.compare_exchange_strong(expected,writing))return;
        try{
            const auto& s=snapshot;
            check(!s.failed,"profile load failed");
            roles::save(s.path,data->onDisk,*data->saved,*s.profile);
            bool committed;
            {std::lock_guard guard(data->lock);committed=commitSave(*data,s);}
            snapshot={};state=committed?complete:conflict;
        }catch(...){
            std::error_code ec;
            bool pending=std::filesystem::exists(snapshot.path.parent_path()/L"profiles"/roles::pending,ec);
            snapshot={};state=pending?retry:error;
        }
    }
    void display(){
        auto result=state.load();
        if(result==queued||result==writing){
            if(h(Save)&&IsWindowEnabled(h(Save)))EnableWindow(h(Save),FALSE);
            tell(L"正在保存方案…"_ui);return;
        }
        if(h(Save)&&!IsWindowEnabled(h(Save)))EnableWindow(h(Save),TRUE);
        if(result==idle)return;
        state=idle;
        tell(result==complete?L"已保存，下次启动自动载入。"_ui:
             result==conflict?L"已保存快照，仍有新的修改。"_ui:
             result==retry?L"写入中断，重启后会重试。请保留 _pending。"_ui:L"保存失败，请检查目录、外部修改或磁盘空间并重启。"_ui);
    }
} saves;
void save(){
    try{
        SaveSnapshot s{};
        {
            std::lock_guard guard(data->lock);
            if(data->outfit==outfit)s=captureSave(*data);
        }
        if(!s.profile){tell(L"装备已更换，请在面板更新后再保存。"_ui);return;}
        if(s.failed){tell(L"方案读取异常，已暂停写入。请检查日志并重启。"_ui);return;}
        if(saves.send(std::move(s))&&!embedded)saves.process();
        saves.display();
    }catch(...){tell(L"无法创建方案快照。"_ui);}
    refreshStatus();
}
struct RoleView {
    HWND owner=wnd;
    std::shared_ptr<const Outfit> worn;
    std::shared_ptr<const Profile> edits,active;
    uint64_t revision{};
    RoleView(){
        std::lock_guard guard(data->lock);
        worn=data->outfit;active=data->effective;edits=data->profile;revision=data->revision;
        check(valid()&&!worn->rows.empty()&&current==active,"stale profile");
    }
    bool valid()const{
        return owner==wnd&&IsWindow(owner)&&data->outfit==worn&&outfit==worn&&
            data->revision==revision&&!data->loadFailed&&saves.state==SaveMailbox::idle;
    }
};
std::wstring importSummary(const Profile& active,const roles::Document& doc){
    auto incoming=doc.profile;incoming.blinkScope=doc.id;
    std::wstring s=wide(doc.id)+L"   ·   "+(doc.full?L"分区强度和网格设置"_ui:L"仅分区强度"_ui);
    s+=L"\n\n";s+=L"将覆盖此方案的六项强度（当前 → 导入）"_ui;
    const wchar_t* fields[]={L"眨眼幅度",L"眉毛幅度",L"睁眼与眯眼",L"视线幅度",L"口型幅度",L"嘴角幅度"};
    for(int i=0;i<GainCount;++i)s+=L"\n"+std::wstring(lang::tr(fields[i]))+L"    "+
        std::to_wstring(active.percent(i))+L"%  →  "+std::to_wstring(incoming.percent(i))+L"%";
    s+=L"\n\n";
    if(doc.full){
        s+=L"将替换匹配网格的绑定、手动值、时间和伸舌动作，文件中缺少的项目会清除。"_ui;
        s+=L"\n";s+=L"匹配网格数  "_ui;s+=std::to_wstring(doc.profile.rows.size());
    }else s+=L"保留全部绑定、手动值、时间和伸舌动作。"_ui;
    s+=L"\n";s+=L"确认后可预览，点「保存方案」才会写入。"_ui;
    return s;
}
template<class Confirm> bool importRole(const RoleView& view,roles::Document doc,bool strengthsOnly,Confirm confirm){
    if(strengthsOnly){doc.profile.rows.clear();doc.full=false;}
    auto next=std::make_shared<Profile>(roles::preview(*view.edits,*view.active,*view.worn,doc));
    auto message=importSummary(*view.active,doc);
    if(!confirm(message))return false;
    {
        std::lock_guard guard(data->lock);
        check(view.valid(),"profile changed during confirmation");
        data->profile=next;data->resolve();data->dirty=true;current=data->effective;
    }
    refreshCharacters();fillKeys();refreshStatus();
    tell(L"已导入预览，点「保存方案」保留。"_ui);
    return true;
}
void transferRole(bool importing){
    auto owner=wnd;
    try{
        RoleView view;
        const auto id=view.active->blinkScope;
        const bool en=lang::english(),named=catalog::templateIndex(id)>=0;
        wchar_t path[4096]{};
        if(!importing)wcscpy_s(path,(wide(id)+L".txt").c_str());
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner=owner;dialog.lpstrFile=path;dialog.nMaxFile=DWORD(std::size(path));
        dialog.lpstrDefExt=L"txt";dialog.nFilterIndex=1;
        auto title=std::wstring(importing?L"导入角色方案"_ui:L"导出角色方案"_ui)+L"  ·  "+wide(id)+L"  ·  "+L"在文件类型中选择范围"_ui;
        dialog.lpstrTitle=title.c_str();
        if(importing)dialog.lpstrFilter=en?
            L"Use file scope (*.txt)\0*.txt\0Strengths only (*.txt)\0*.txt\0\0":
            L"按文件范围导入 (*.txt)\0*.txt\0仅分区强度 (*.txt)\0*.txt\0\0";
        else if(named)dialog.lpstrFilter=en?
            L"Strengths only (*.txt)\0*.txt\0Strengths + current mesh bindings, pins, time and tongue cues (*.txt)\0*.txt\0\0":
            L"仅分区强度 (*.txt)\0*.txt\0强度及当前网格的绑定、手动值、时间和伸舌动作 (*.txt)\0*.txt\0\0";
        else dialog.lpstrFilter=en?L"Strengths only (*.txt)\0*.txt\0\0":L"仅分区强度 (*.txt)\0*.txt\0\0";
        dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_NOTESTFILECREATE|OFN_PATHMUSTEXIST|(importing?OFN_FILEMUSTEXIST:0);
        if(!(importing?GetOpenFileNameW(&dialog):GetSaveFileNameW(&dialog))){
            check(!CommDlgExtendedError(),"profile dialog failed");return;
        }
        {std::lock_guard guard(data->lock);check(view.valid(),"profile changed during dialog");}
        roles::Path target(path);
        check(!_wcsicmp(target.extension().c_str(),L".txt"),"expected txt extension");
        if(importing){
            auto doc=roles::decode(roles::read(target));
            importRole(view,std::move(doc),dialog.nFilterIndex==2,[&](auto& message){
                return MessageBoxW(owner,message.c_str(),L"导入角色方案"_ui,MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)==IDOK;
            });
        }else{
            auto doc=roles::share(*view.active,*view.worn,dialog.nFilterIndex==2);
            auto bytes=roles::encode(id,doc.profile,doc.full);
            roles::decode(bytes);
            auto home=data->file.parent_path();
            check(!std::filesystem::equivalent(target.parent_path(),home)&&
                  (!std::filesystem::exists(home/L"profiles")||!std::filesystem::equivalent(target.parent_path(),home/L"profiles")),
                  "export to a separate directory");
            roles::publish(target,bytes);
            tell((doc.full?L"分区强度和网格设置"_ui:L"仅分区强度"_ui)+std::wstring(L"  ·  ")+target.filename().wstring());
        }
    }catch(const roles::ChoiceRequired&){
        if(owner==wnd&&IsWindow(owner))requestRoleChoice();
    }catch(...){
        if(owner==wnd&&IsWindow(owner))tell(importing?L"导入失败，请核对文件、角色、网格或改选仅强度。"_ui:
            L"导出失败，请在配置目录外使用新文件名或仅导出强度。"_ui);
    }
}
