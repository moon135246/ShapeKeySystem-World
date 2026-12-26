#pragma once
#include "界面偏好.hpp"
#include <string_view>

namespace sks::lang {
// The initial notification is synchronous inside bind(). Publish ownership
// only after the worker sees WPH_OK. Never write Hub choices into ui.ini.
inline std::atomic<bool> bound{},hubEnglish{};
inline bool english() noexcept {
    return bound.load()?hubEnglish.load():skin::appearance.localEnglish();
}
inline const wchar_t* target() noexcept {return english()?L"中文":L"English";}

struct Entry {std::wstring_view key;const wchar_t* text;};
inline constexpr Entry dictionary[]={
#include "英文译文.inc"
};
static_assert(std::is_sorted(std::begin(dictionary),std::end(dictionary),
    [](auto& a,auto& b){return a.key<b.key;}));
inline const wchar_t* lookup(std::wstring_view key) noexcept {
    auto it=std::lower_bound(std::begin(dictionary),std::end(dictionary),key,
        [](auto& e,auto k){return e.key<k;});
    return it!=std::end(dictionary)&&it->key==key?it->text:nullptr;
}
// Only for built-in labels, never edit text, paths or preset names.
inline const wchar_t* tr(const wchar_t* zh) noexcept {
    if(english())if(auto text=lookup(zh))return text;
    return zh;
}
inline std::wstring profile(std::wstring name){
    if(english())if(auto i=name.find(L'（');i!=name.npos)name.resize(i);
    return name;
}
inline std::wstring fault(const std::wstring& issue){
    if(!english()||issue.empty())return issue;
    std::wstring text;
    for(size_t pos=0;pos<issue.size();){
        auto end=issue.find(L' ',pos);
        auto word=issue.substr(pos,end-pos);
        text+=tr(word.c_str());
        if(end==issue.npos)break;
        text+=' ';pos=end+1;
    }
    return text;
}
}
namespace sks {
inline const wchar_t* operator""_ui(const wchar_t* text,size_t) noexcept {return lang::tr(text);}
}
