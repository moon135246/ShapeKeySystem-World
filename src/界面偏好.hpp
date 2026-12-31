#pragma once
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

namespace sks::skin {
// Independent of the expression profile. UI callbacks only publish preferences
// atomically. The panel worker reads/writes this file, also across page remounts.
class Appearance {
    std::filesystem::path file;
    std::string original;
    bool writable=false,existed=false;
    static constexpr unsigned panelBit=1,mirrorBit=2,englishBit=16,defaults=mirrorBit;
    static constexpr unsigned rangeShift=5,rangeMask=3u<<rangeShift,revision=1u<<(rangeShift+2);
    std::atomic<unsigned long long> intent{defaults},failed{0};
    unsigned long long processed=defaults;
    static std::string encode(unsigned bits){
        return std::string("[Appearance]\r\nPanel=")+(bits&panelBit?"Dark":"Light")+
               "\r\nMirror="+(bits&mirrorBit?"Dark":"Light")+"\r\n"+
               ((bits&12)==4?"KeyNames=Raw\r\n":(bits&12)==8?"KeyNames=Both\r\n":"")+
               (bits&englishBit?"Language=en\r\n":"")+
               ((bits&rangeMask)==(1u<<rangeShift)?"WeightRange=Extended\r\n":
                (bits&rangeMask)==(2u<<rangeShift)?"WeightRange=Full\r\n":"");
    }
    static bool decode(const std::string& s,unsigned& result){
        std::string clean;
        for(char c:s)if(c!='\r')clean+=c;
        if(clean.starts_with("\xEF\xBB\xBF"))clean.erase(0,3);
        if(!clean.ends_with('\n'))clean+='\n';
        for(unsigned mask=0;mask<revision;mask++){
            if((mask&12)==12||(mask&rangeMask)==rangeMask)continue;
            auto a=encode(mask);
            a.erase(std::remove(a.begin(),a.end(),'\r'),a.end());
            if(a==clean){result=mask;return true;}
        }
        return false;
    }
    static bool read(const std::filesystem::path& file,bool& exists,std::string& dest){
        std::error_code ec;
        exists=std::filesystem::exists(file,ec);
        if(ec)return false;
        dest.clear();
        if(!exists)return true;
        if(!std::filesystem::is_regular_file(file,ec)||ec||
           std::filesystem::is_symlink(file,ec)||ec||std::filesystem::file_size(file,ec)>1024||ec)return false;
        std::ifstream in(file,std::ios::binary);
        char b[1025];in.read(b,sizeof(b));
        if(!in.eof()||in.bad()||in.gcount()>=sizeof(b))return false;
        dest.assign(b,size_t(in.gcount()));return true;
    }
    bool write(unsigned bits){
        if(!writable)return false;
        bool exists=false;std::string now;
        // Never replace a foreign/malformed file, or an edit made during play.
        if(!read(file,exists,now)||exists!=existed||now!=original)return false;
        auto content=encode(bits);
        if(content==original)return true;
        auto tmp=file;tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
        auto h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        DWORD n=0;
        bool ok=WriteFile(h,content.data(),DWORD(content.size()),&n,nullptr)&&n==content.size()&&FlushFileBuffers(h);
        ok=CloseHandle(h)&&ok;
        if(!ok||!MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH|(existed?MOVEFILE_REPLACE_EXISTING:0))){
            DeleteFileW(tmp.c_str());return false;
        }
        original=std::move(content);existed=true;return true;
    }
public:
    // Call once on the worker, before creating or registering the UI.
    void load(const std::filesystem::path& home) noexcept {
        // An existing theme pair, including Light / Light, is always explicit.
        unsigned bits=defaults;
        try{
            file=home/L"ui.ini";
            writable=home.is_absolute()&&read(file,existed,original)&&(!existed||decode(original,bits));
        }catch(...){writable=false;}
        intent=processed=bits;failed=0;
    }
    bool panelLight() const noexcept{return !(intent.load()&panelBit);}
    bool mirrorLight() const noexcept{return !(intent.load()&mirrorBit);}
    bool unsaved() const noexcept {auto v=failed.load();return v&&v==intent.load();}
    bool choose(bool mirror,bool light) noexcept {
        unsigned bit=mirror?mirrorBit:panelBit;
        auto old=intent.load();
        if(bool(old&bit)==!light&&!unsaved())return false;
        // Only one UI thread produces changes. A fresh revision also permits a
        // retry on the same selection after a failed write.
        intent=((old+revision)&~static_cast<unsigned long long>(bit))|(light?0u:bit);
        return true;
    }
    bool localEnglish()const noexcept{return (intent.load()&englishBit)!=0;}
    void switchLanguage() noexcept{
        intent=(intent.load()+revision)^englishBit;
    }
    int keyNames()const noexcept{return int(intent.load()>>2)&3;}
    int weightRange()const noexcept{return int((intent.load()&rangeMask)>>rangeShift);}
    void chooseWeightRange(int mode) noexcept{
        if(mode<0||mode>2||(mode==weightRange()&&!unsaved()))return;
        intent=((intent.load()+revision)&~static_cast<unsigned long long>(rangeMask))|(unsigned(mode)<<rangeShift);
    }
    void cycleNames() noexcept{
        auto old=intent.load();
        intent=((old+revision)&~12ull)|(((old>>2&3)+1)%3<<2);
    }
    void process() noexcept {
        auto v=intent.load();
        if(v==processed)return;
        bool ok=false;
        try{ok=write(unsigned(v&(revision-1)));}catch(...){}
        failed=ok?0:v;processed=v;
    }
};
inline Appearance appearance;
}
