#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <cwchar>
#include <filesystem>

namespace sks::platform {
// Only the standalone panel uses these. The Hub owns its own bindings.
inline constexpr int popupKeyId=1;
inline constexpr UINT popupKey=VK_NEXT;
inline constexpr wchar_t popupKeyName[]=L"PgDn";
inline constexpr UINT modifiers(UINT key){return key==popupKey?0:MOD_CONTROL;}
inline const wchar_t* keyLabel(UINT key){
    switch(key){
        case VK_F11:return L"Ctrl+F11";
        case VK_F6:return L"Ctrl+F6";
        case VK_F5:return L"Ctrl+F5";
        case VK_F3:return L"Ctrl+F3";
        default:return popupKeyName;
    }
}
inline bool popupKeyMessage(const MSG& msg,UINT binding=popupKey) noexcept {
    return binding&&!msg.hwnd&&msg.message==WM_HOTKEY&&msg.wParam==popupKeyId&&
        HIWORD(msg.lParam)==binding&&(LOWORD(msg.lParam)&~UINT(MOD_NOREPEAT))==modifiers(binding);
}
// A system DLL, unrelated proxy or leftover OptiScaler.ini alone is not
// evidence of a live collision. Look only in the loaded module's VERSIONINFO.
inline bool optiResource(HMODULE module) noexcept {
    auto res=FindResourceW(module,MAKEINTRESOURCEW(1),MAKEINTRESOURCEW(16));
    if(!res)return false;
    auto data=static_cast<const unsigned char*>(LockResource(LoadResource(module,res)));
    if(!data)return false;
    auto end=data+SizeofResource(module,res);
    constexpr wchar_t original[]=L"OptiScaler.dll";
    auto id=reinterpret_cast<const unsigned char*>(original);
    return std::search(data,end,id,id+sizeof(original))!=end;
}
inline bool optiActive(const std::filesystem::path& root){
    if(GetModuleHandleW(L"OptiScaler.dll"))return true;
    for(auto name:{L"d3d12.dll",L"dxgi.dll",L"d3d11.dll",L"winmm.dll",L"version.dll",L"winhttp.dll"}){
        HMODULE m{};
        if(!GetModuleHandleExW(0,(root/name).c_str(),&m))continue;
        bool match=optiResource(m);
        FreeLibrary(m);
        if(match)return true;
    }
    return false;
}
inline UINT optiKey(const wchar_t* path,const wchar_t* field,UINT fallback){
    wchar_t value[48]{};
    if(!GetPrivateProfileStringW(L"Menu",field,L"auto",value,48,path)||!_wcsicmp(value,L"auto"))return fallback;
    if(!wcscmp(value,L"-1"))return 0;
    wchar_t* end{};
    auto key=wcstoul(value,&end,16);
    return end!=value&&!*end&&key<=255?UINT(key):fallback;
}
struct Shortcuts {
    std::array<UINT,4> keys{popupKey};
    bool contains(UINT key)const{return key&&std::find(keys.begin(),keys.end(),key)!=keys.end();}
    template<class Bind> UINT bind(Bind attempt)const{
        for(UINT key:keys)if(key&&attempt(key))return key;
        return 0;
    }
};
inline Shortcuts standaloneShortcuts(const std::filesystem::path& root,bool active){
    if(!active)return {};
    auto file=root/L"OptiScaler.ini";
    wchar_t menu[32]{};
    GetPrivateProfileStringW(L"Menu",L"OverlayMenu",L"auto",menu,32,file.c_str());
    if(!_wcsicmp(menu,L"false")||!wcscmp(menu,L"0"))return {};
    const std::array<UINT,4> used{
        optiKey(file.c_str(),L"ShortcutKey",VK_INSERT),optiKey(file.c_str(),L"FpsShortcutKey",VK_PRIOR),
        optiKey(file.c_str(),L"FpsCycleShortcutKey",VK_NEXT),optiKey(file.c_str(),L"FGShortcutKey",VK_END)};
    if(std::find(used.begin(),used.end(),popupKey)==used.end())return {};
    // Leave F7 for Lua Framework, including overlays that ignore modifiers.
    Shortcuts result{{VK_F11,VK_F6,VK_F5,VK_F3}};
    for(auto& key:result.keys)
        if(std::find(used.begin(),used.end(),key)!=used.end())key=0;
    return result;
}
}
