// One in-flight immutable snapshot. A native page may be destroyed between
// two messages, so neither the request nor its completion contains a HWND.
struct SaveMailbox {
    enum State {idle,queued,writing,complete,conflict,error};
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
            if(std::filesystem::exists(s.path)){
                bool old=false;
                {std::ifstream f(s.path);std::string header;old=std::getline(f,header)&&header=="WorldShapeKeys 1";}
                if(old||s.failed){
                    auto backup=s.path;backup+=L".bak."+std::to_wstring(GetTickCount64());
                    std::filesystem::copy_file(s.path,backup);
                }
            }
            saveProfile(*s.profile,s.path);
            bool committed;
            {std::lock_guard guard(data->lock);committed=commitSave(*data,s);}
            snapshot={};state=committed?complete:conflict;
        }catch(...){snapshot={};state=error;}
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
             result==conflict?L"已保存快照，仍有新的修改。"_ui:L"保存失败，请检查方案目录或可用空间。"_ui);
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
        if(saves.send(std::move(s))&&!embedded)saves.process();
        saves.display();
    }catch(...){tell(L"无法创建方案快照。"_ui);}
    refreshStatus();
}
