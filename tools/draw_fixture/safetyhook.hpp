// Test double for test_draw_setup.cpp. No code allocation or installation.
#pragma once
namespace safetyhook {
struct Context {uintptr_t rcx,rbx,rdi,rsi,rsp,r9,rdx,r8;};
struct Allocator {
    bool reserved{};
    static auto create(){return std::make_shared<Allocator>();}
    static auto global(){return create();}
    bool allocate_near(const std::vector<unsigned char*>& sites,size_t n,size_t limit){
        ++reservations;
        sks::check(sites.size()==2&&sites[0]==target+0x63&&sites[1]==target+0xd0&&
            n>=4096&&limit<=0x7fff0000,"unexpected reserve request");
        return reserved=space;
    }
};
struct MidHook {
    struct Error {enum{BAD_INLINE_HOOK} type;struct {int type;}inline_hook_error;};
    enum {StartDisabled};
    unsigned length{};
    std::array<unsigned char,16> bytes{};
    static std::expected<MidHook,Error> create(const std::shared_ptr<Allocator>& pool,
            unsigned char* at,void(*)(Context&),int flags){
        sks::check((at==target+0x63||at==target+0xd0)&&flags==StartDisabled,"unexpected site");
        MidHook h;
        h.length=pool->reserved||space?(at==target+0x63?7u:5u):14u;
        memcpy(h.bytes.data(),at,h.length);++created;
        if(changeDuringCreate&&at==target+0xd0)target[0x63]^=1;
        return h;
    }
    static std::expected<MidHook,Error> create(unsigned char* at,void(*fn)(Context&),int flags){
        return create(Allocator::global(),at,fn,flags);
    }
    auto original_bytes()const{return std::span<const unsigned char>(bytes.data(),length);}
    std::expected<void,Error> enable(){++enabled;return {};}
};
}
