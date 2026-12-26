// Experimental, compiled only by build.cmd --overlay-preview.
#include "接口.hpp"
#include "像素.hpp"
#include <fstream>

extern "C" __declspec(dllexport) void WINAPI WorldShapeKeys_OverlayPreviewV1(){}
namespace sks::overlay {
namespace {
using Microsoft::WRL::ComPtr;
using Image=std::shared_ptr<const Tile>;
struct Target {
    std::filesystem::path home;
    std::atomic<HWND> game{};
    std::atomic<UINT> width{},height{},view{},zoom{100};
    std::atomic<DXGI_FORMAT> format{};
    std::atomic<bool> enabled{},foreground{},full{},loaded{},classic{},folded{},armed{},fault{};
    std::atomic<uint64_t> last{},frames{},loss{},windowed{},resized{},errors{},busy{},left{},right{},updates{},liveFrames{};
    std::atomic<Image> mirror,panel;
};
// The renderer callbacks and Hub table are process-lifetime like the existing draw hooks.
Target& t=*new Target;

BOOL WINAPI state(WphOverlayState* out){
    if(!out||out->size!=sizeof(*out))return FALSE;
    *out={sizeof(*out),ready(),t.width,t.height,bool(t.mirror.load()),t.loaded,t.view,t.classic,t.folded,t.zoom};
    return TRUE;
}
BOOL WINAPI command(UINT op){
    try{
        if(!ready()||GetForegroundWindow()!=t.game.load())return FALSE;
        const UINT dpi=std::clamp(std::min(t.height*96/610,t.width*96/1050),80u,192u);
        return mirror::previewControl(t.game,t.home,dpi,op);
    }catch(...){return FALSE;}
}
BOOL WINAPI submit(const void* pixels,UINT w,UINT h,UINT x,UINT y){
    if(!pixels){t.panel.store({});return TRUE;}
    if(!ready()||!fits(w,h,x,y,t.width,t.height))return FALSE;
    try{
        t.panel.store(std::make_shared<Tile>(pixels,w,h,x,y,t.format));
        return TRUE;
    }catch(...){return FALSE;}
}
struct Layers {
    Image images[2];
    bool collect(IDXGISwapChain* swap){
        DXGI_SWAP_CHAIN_DESC desc{};
        BOOL full=FALSE;
        if(FAILED(swap->GetDesc(&desc))||FAILED(swap->GetFullscreenState(&full,nullptr))){
            ++t.errors;t.last=0;return false;
        }
        HWND game=desc.OutputWindow;
        DWORD pid{};
        if(!game||!GetWindowThreadProcessId(game,&pid)||pid!=GetCurrentProcessId()||
            (t.game.load()&&t.game.load()!=game))return false;
        auto& b=desc.BufferDesc;
        bool fg=GetForegroundWindow()==game&&!IsIconic(game);
        bool resized=t.width!=b.Width||t.height!=b.Height||t.format!=b.Format;
        if(t.armed){
            if(!full)++t.windowed;
            if(!fg)++t.loss;
            if(resized)++t.resized;
            ++t.liveFrames;
        }
        ++t.frames;
        t.game=game;t.full=!!full;t.foreground=fg;
        t.width=b.Width;t.height=b.Height;t.format=b.Format;
        if(!fg||!full||desc.SampleDesc.Count!=1||!supported(b.Format)||b.Width<960||b.Height<600||t.fault){
            t.last=0;return false;
        }
        t.last=GetTickCount64();
        images[0]=t.mirror.load();images[1]=t.panel.load();
        for(auto& im:images)if(im&&(im->format!=b.Format||!fits(im->w,im->h,im->x,im->y,b.Width,b.Height)))im.reset();
        if(!images[0]&&!images[1])return false;
        t.armed=true;
        return true;
    }
    void count(){
        if(images[0])++t.left;
        if(images[1])++t.right;
    }
};
#include "提交DX12.inc"
}
bool ready() noexcept {
    auto stamp=t.last.load();
    return stamp&&!t.fault&&GetTickCount64()-stamp<600;
}
void mirrorImage(const void* pixels,UINT w,UINT h,bool loaded,UINT view,bool classic,bool folded,UINT zoom){
    t.loaded=loaded;t.view=view;t.classic=classic;t.folded=folded;t.zoom=zoom;
    auto x=t.width/60,y=t.height/12;
    if(!pixels||!fits(w,h,x,y,t.width,t.height)){t.mirror.store({});return;}
    t.mirror.store(std::make_shared<Tile>(pixels,w,h,x,y,t.format));
    if(loaded)++t.updates;
}
void frame11(uintptr_t renderer) noexcept {
    if(!t.enabled)return;
    auto swap=swapIdentity11(renderer);
    Layers layers;
    if(!swap||!layers.collect(swap))return;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11Texture2D> target;
    if(FAILED(swap->GetDevice(IID_PPV_ARGS(&device)))||!device||
       FAILED(swap->GetBuffer(0,IID_PPV_ARGS(&target)))||!target){++t.errors;return;}
    D3D11_TEXTURE2D_DESC b{};target->GetDesc(&b);
    if(b.Width!=t.width||b.Height!=t.height||b.Format!=t.format||b.SampleDesc.Count!=1||b.Usage!=D3D11_USAGE_DEFAULT){
        ++t.errors;return;
    }
    ComPtr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext(&ctx);
    if(!ctx||ctx->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE){++t.errors;return;}
    for(auto& im:layers.images)if(im){
        D3D11_BOX area{im->x,im->y,0,im->x+im->w,im->y+im->h,1};
        ctx->UpdateSubresource(target.Get(),0,&area,im->data.data(),4*im->w,0);
    }
    layers.count();
}
void service(const std::filesystem::path& log,IDXGISwapChain* swap,ID3D12CommandQueue* queue,uint64_t now) noexcept {
    static bool checked=false,opted=false,registered=false;
    static uint64_t report=0,retry=0;
    static WphRegisterOverlayPreviewV1Fn attach=nullptr;
    try{
        if(!checked){
            checked=true;
            t.home=log.parent_path();
            auto options=t.home.parent_path().parent_path().parent_path()/L"graphics_option.ini";
            wchar_t mode[64]{};
            if(!std::filesystem::is_regular_file(t.home/L"overlay.preview")||
               !GetPrivateProfileStringW(L"GraphicsOption",L"ScreenMode",L"",mode,64,options.c_str())||
               _wcsicmp(mode,L"FullScreen"))return;
            std::ofstream(t.home/L"overlay.log")<<now<<" API="<<(swap?11:12)<<"\n";
            opted=true;retry=now+900;
        }
        if(!opted||now<retry)return;
        retry=now+200;
        if(!attach){
            auto module=GetModuleHandleW(L"WorldPluginHub.dll");
            if(module)attach=reinterpret_cast<WphRegisterOverlayPreviewV1Fn>(GetProcAddress(module,WPH_OVERLAY_PREVIEW_EXPORT));
            if(!attach)return;
        }
        if(!t.enabled&&!t.fault)t.enabled=swap!=nullptr||install12(queue);
        if(!registered&&t.game.load()){
            WphOverlayClient client{sizeof(client),1,t.game,state,command,submit};
            registered=!!attach(&client);
        }
        if(now>=report){
            report=now+500;
            std::ofstream(t.home/L"overlay.log",std::ios::app)
                <<now<<" attached="<<t.enabled<<" registered="<<registered<<" ready="<<ready()
                <<" full="<<t.full<<" fg="<<t.foreground<<" size="<<t.width<<"x"<<t.height<<" format="<<t.format
                <<" frames="<<t.frames<<" tracked="<<t.liveFrames<<" windowed="<<t.windowed<<" focusLoss="<<t.loss<<" resize="<<t.resized
                <<" panel="<<bool(t.panel.load())<<" mirror="<<bool(t.mirror.load())<<" loaded="<<t.loaded
                <<" view="<<t.view<<" zoom="<<t.zoom<<" updates="<<t.updates<<" left="<<t.left<<" right="<<t.right
                <<" failed="<<t.errors<<" busy="<<t.busy<<" fault="<<t.fault<<"\n";
        }
    }catch(...){t.fault=true;}
}
}
