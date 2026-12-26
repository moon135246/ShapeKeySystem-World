#define NOMINMAX
#include "独立绘制.hpp"

#include "面板外观.hpp"
#include "镜窗布局.hpp"
#include "镜窗层级.hpp"
#include "版本.hpp"
#ifdef SKS_OVERLAY_PREVIEW
#include "overlay/接口.hpp"
#endif
#include <thread>
#include <iomanip>
#include <sstream>
namespace sks::mirror {
namespace {
constexpr wchar_t windowClass[]=L"WorldShapeKeysMirror";
constexpr int W=418,H=550,top=51,end=475;
constexpr wchar_t title[]=L"世界形态键 · 表情镜";
struct Button {int x,y,w,h;const wchar_t* label;};
constexpr Button buttons[]={{223,13,40,25,L"面部"},{263,13,40,25,L"半身"},{303,13,40,25,L"全身"},
    {381,10,32,30,L"×"},{15,485,46,25,L"左转"},{65,485,46,25,L"右转"},{131,485,29,25,L"−"},{218,485,29,25,L"＋"},
    {321,485,81,25,L"复位镜头"},{99,13,58,25,L"自由"},{157,13,58,25,L"经典"}};
constexpr const wchar_t* labels[]={L"自动表情",L"手动预览",L"已暂停",L"动作播放",L"等待信号"};
constexpr const char* codes[]={"auto","manual","off","motion","waiting"};
std::atomic<int> lastX{INT_MIN},lastY{INT_MIN};
struct Session {
    HWND game;RECT anchor;HWND hwnd{};
    int dpi;
    std::filesystem::path home;
    std::shared_ptr<Link> link;
    std::unique_ptr<Renderer> renderer;
    std::shared_ptr<const Frame> displayed;
    Camera camera;
    std::shared_ptr<const Outfit> framed;
    void reframe(const std::shared_ptr<const Outfit>& suit){
        if(framed==suit)return;
        camera.reframe(framed.get(),*suit);
        framed=suit;drag=pan=false;
        if(GetCapture()==hwnd&&!moving)ReleaseCapture();
    }
    bool useShaders=true;
    bool english=lang::english();
    bool light=skin::appearance.mirrorLight();
    MirrorOrder order;
#ifdef SKS_OVERLAY_PREVIEW
    bool offscreen=false;
    void* surface{};
#endif
    FullscreenMirror visibility;
    std::filesystem::path options=home.parent_path().parent_path().parent_path()/L"graphics_option.ini";
    int buttonCount()const{return int(std::size(buttons));}
    void scale(float k){camera.scale(k);dirty=true;}
    HFONT normal{},heading{},paperHeading{},numbers{},smallFont{};
    HDC buffer{}; HBITMAP bitmap{},original{};
    POINT pointer{};
    bool moving=false;RECT startRect{},workArea{};
    int hot=-1;
    bool drag=false,pan=false,dirty=true,failed=false,verify=false,blitOK=true,loading=false;
    uint64_t lastTrace=0,lastRevision=UINT64_MAX,previousEpoch=0,draws=0;
    std::ofstream trace;
    int px(int x) const {return MulDiv(x,dpi,96);}
    RECT rect(int x,int y,int w,int h) const{return {px(x),px(y),px(x+w),px(y+h)};}
    RECT area(const Button& btn)const{return rect(btn.x,btn.y,btn.w,btn.h);}
    #include "镜窗收放.inc"
    int hit(POINT p) const {
        auto t=tabRect();
        if(PtInRect(&t,p))return foldAction;
        if(compact)return -1;
        for(int i=0;i<buttonCount();++i){auto r=area(buttons[i]);if(PtInRect(&r,p))return i;}
        return -1;
    }
    // Composite the model, UI and values as one completed frame. Never clear visible text while painting.
    void paint(HDC target){
        if(!buffer){
            buffer=CreateCompatibleDC(target);
#ifdef SKS_OVERLAY_PREVIEW
            if(offscreen){
                BITMAPINFO info{};
                info.bmiHeader={sizeof(BITMAPINFOHEADER),px(W),-px(H),1,32,BI_RGB};
                bitmap=CreateDIBSection(buffer,&info,DIB_RGB_COLORS,&surface,nullptr,0);
            }else
#endif
            bitmap=CreateCompatibleBitmap(target,px(W),px(H));
            check(buffer&&bitmap,"mirror canvas");
            original=static_cast<HBITMAP>(SelectObject(buffer,bitmap));
        }
        auto dc=buffer;
        using namespace skin;
        const auto& tone=colors(light);
        auto body=viewport();
        if(displayed&&renderer&&!failed){
            blitOK=renderer->paint(dc,body.left,body.top);
        }
        if(!displayed||!renderer||failed||!blitOK){
            fill(dc,body,tone.field);
            auto titleArea=rect(15,221,W-30,34);
            OffsetRect(&titleArea,0,inset()-px(top)+(compact?px(25):0));
            type(dc,titleArea,failed?L"表情镜暂不可用"_ui:loading?L"正在载入装备"_ui:L"等待猎人"_ui,heading,tone.brass,DT_CENTER);
            if(!compact)type(dc,rect(12,263,W-24,26),failed?L"当前外观缺少可用模型或贴图，请切换装备"_ui:loading?
                L"正在读取本机模型与贴图"_ui:L"正在等待本地角色与装备姿态"_ui,normal,tone.muted,DT_CENTER);
        }
        // At high DPI the renderer is inset by more than a device pixel.
        // Paint the complete gutters, including the first waiting frame.
        fill(dc,{0,body.top,body.left,body.bottom},tone.ochre);
        fill(dc,{body.right,body.top,px(W),body.bottom},tone.ochre);
        if(compact){
            border(dc,RECT{0,0,px(W),height()},tone.ochre);
            drawFold(dc);
#ifdef SKS_OVERLAY_PREVIEW
            if(!target)return;
#endif
            BitBlt(target,0,0,px(W),height(),dc,0,0,SRCCOPY);
            return;
        }
        fill(dc,rect(0,0,W,top),tone.header);fill(dc,rect(0,end,W,H-end),tone.bg);
        border(dc,rect(0,0,W,H),tone.ochre);
        line(dc,px(1),px(top)-1,px(W-1),px(top)-1,tone.ochre);
        line(dc,px(1),px(end),px(W-1),px(end),tone.rule);
        if(light){
            fill(dc,rect(15,16,3,18),tone.brass);
            type(dc,rect(24,8,69,34),camera.view==2?L"全身镜"_ui:L"表情镜"_ui,paperHeading,tone.ink);
            for(int i=0;i<=96;++i){
                int x=px(17+4*i);
                line(dc,x,px(end)+1,x,px(end+(i%4?2:4)),tone.edge);
            }
            line(dc,px(16),px(514),px(402),px(514),tone.rule);
        }else{
            type(dc,rect(10,10,22,30),L"✧",heading,tone.brass,DT_CENTER);
            type(dc,rect(32,8,65,34),camera.view==2?L"全身镜"_ui:L"表情镜"_ui,heading,tone.ink,DT_CENTER);
        }
        auto zoomText=std::to_wstring(int(camera.zoom*100+.5f))+L"%";
        const bool ready=displayed&&renderer&&!failed;
        const auto tag=!ready?L"—":!useShaders?L"经典渲染"_ui:!renderer->available()?L"经典回退"_ui:
            renderer->scene.visibleApprox?(renderer->scene.visibleApprox==renderer->scene.submitted?L"通用材质"_ui:L"混合材质"_ui):
            renderer->scene.visiblePartial?L"材质近似"_ui:
            renderer->lit?L"场景光照"_ui:L"棚光"_ui;
        type(dc,rect(250,484,69,27),tag,smallFont,ready&&useShaders&&!renderer->available()?tone.brass:tone.muted,DT_CENTER);
        type(dc,rect(159,484,59,27),zoomText,numbers,tone.ink,DT_CENTER);
        for(int i=0;i<buttonCount();i++){
            auto b=buttons[i];auto r=area(b);bool active=i==camera.view||i==(useShaders?9:10);
            if(i!=3||hot==i){
                fill(dc,r,active?(light?tone.brass:tone.active):hot==i?(light?tone.active:tone.card):tone.raised);
                border(dc,r,active||hot==i?tone.brass:tone.edge);
            }
            type(dc,r,lang::tr(b.label),i==3?heading:normal,active&&light?tone.field:active||hot==i?tone.brass:tone.ink,DT_CENTER);
        }
        if(ready){
            auto& f=*displayed;
            type(dc,rect(16,516,89,24),camera.view==2||!renderer->mappedShapes?L"动作同步"_ui:lang::tr(labels[int(f.mode)]),smallFont,f.mode==Mode::Manual?tone.brass:tone.jade);
            wchar_t value[110];
            if(!renderer->morphs.empty()&&renderer->mappedShapes!=renderer->morphs.size())
                swprintf_s(value,L"%s     形态网格 %u / %u    部分未匹配"_ui,lang::tr(renderer->label.c_str()),
                    renderer->mappedShapes,unsigned(renderer->morphs.size()));
            else if(camera.view==2||!f.eyeAndMouth)swprintf_s(value,L"%s     网格 %u / %u    %s"_ui,
                lang::tr(renderer->label.c_str()),renderer->drawn,renderer->loaded,
                f.body.observed==renderer->loaded&&!renderer->missing?L"差分同步"_ui:f.body.observed?L"部分差分"_ui:L"默认显隐"_ui);
            else swprintf_s(value,L"左眼 %.3f    右眼 %.3f    张嘴 %.3f"_ui,f.left,f.right,f.jaw);
            type(dc,rect(104,516,298,24),value,smallFont,tone.muted,DT_RIGHT);

        }else type(dc,rect(16,516,W-32,24),L"当前装备  ·  实时预览"_ui,smallFont,tone.muted);
        drawFold(dc);
#ifdef SKS_OVERLAY_PREVIEW
        if(!target)return;
#endif
        BitBlt(target,0,0,px(W),height(),dc,0,0,SRCCOPY);
    }
    void redraw(){
#ifdef SKS_OVERLAY_PREVIEW
        if(offscreen){
            paint(nullptr);
            GdiFlush();
            if(!link->stop.load())overlay::mirrorImage(surface,px(W),height(),
                displayed&&renderer&&blitOK&&!failed,camera.view,!useShaders,compact,UINT(camera.zoom*100+.5f));
            return;
        }
#endif
        InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
    }
    void error(const char* why){
        failed=true;displayed.reset();renderer.reset();
        std::ofstream(home/L"mirror.log",std::ios::app)<<GetTickCount64()<<" mirror error "<<why<<"\n";
        redraw();
    }
    void sample(){
        auto& f=*displayed;auto now=GetTickCount64();
        if(!verify||(now-lastTrace<400&&f.revision==lastRevision&&!f.audited()))return;
        // Diagnostics only. Compare the actual viewer vertex buffer with the immutable post-fence snapshot.
        auto& r=*renderer;
        trace<<now<<" body change="<<r.change<<" motion="<<f.body.motion<<" time="<<f.body.time<<" view="<<camera.view
             <<" adapted="<<r.scene.adapted<<" partial="<<r.scene.visiblePartial<<" subscene="<<r.activeScene<<" requested="<<useShaders<<" material="<<r.scene.submitted<<" transparent="<<r.scene.translucent
             <<" shadows="<<r.scene.casting<<" selected="<<r.scene.lamps<<" held="<<f.body.heldLight
             <<" shift="<<camera.offsetX<<","<<camera.offsetY

             <<" lights="<<r.liveCount<<" timer="<<r.gameClock<<" sceneFrame="<<r.liveFrame
             <<" prepared="<<r.scene.prepared<<" yaw="<<camera.yaw<<" pitch="<<camera.pitch<<" zoom="<<camera.zoom
             <<" shapeStreams="<<r.mappedShapes<<" loaded="<<r.loaded<<" drawn="<<r.drawn<<" observed="<<f.body.observed<<" missing="<<r.missing;
        for(unsigned i=0;i<slots;i++)if(r.palettes[i]){
            auto n=r.rig[i].inverse.size()*sizeof(r.bones[i].m[0]);
            auto& cpu=r.activeScene?r.sceneBones[i]:r.bones[i];
            auto expected=crc32({reinterpret_cast<const uint8_t*>(&cpu),n});
            auto vb=(r.activeScene?r.scene.joints[i]:r.palettes[i]).Get();
            D3D11_BUFFER_DESC desc{};vb->GetDesc(&desc);desc.MiscFlags=desc.StructureByteStride=0;
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Buffer> copy;
            dxcheck(r.device->CreateBuffer(&desc,nullptr,&copy),"pose probe");
            r.ctx->CopyResource(copy.Get(),vb);
            D3D11_MAPPED_SUBRESOURCE data{};
            dxcheck(r.ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&data),"pose probe read");
            auto actual=crc32({static_cast<const uint8_t*>(data.pData),n});
            r.ctx->Unmap(copy.Get(),0);
            trace<<" slot"<<i<<"="<<expected<<","<<actual<<","<<(r.visible[i].to_string().substr(rowLimit-64))
                <<","<<f.body.outfit->pieces[i].path;
        }
        trace<<std::endl;
        for(size_t i=0;i<r.morphs.size();++i){
            auto& stream=r.morphs[i];if(!stream.mesh)continue;
            const auto& snapshot=f.shapes[i];
            auto vb=stream.mesh->positions.Get();
            D3D11_BUFFER_DESC desc{};vb->GetDesc(&desc);
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Buffer> reading;
            dxcheck(r.device->CreateBuffer(&desc,nullptr,&reading),"probe buffer");
            r.ctx->CopyResource(reading.Get(),vb);
            D3D11_MAPPED_SUBRESOURCE data{};
            dxcheck(r.ctx->Map(reading.Get(),0,D3D11_MAP_READ,0,&data),"probe read");
            auto crc=crc32({static_cast<const uint8_t*>(data.pData),desc.ByteWidth});
            r.ctx->Unmap(reading.Get(),0);
            if(stream.key.dynamicNormals){
                // Opt-in verification only. Read the interleaved DX11 stream,
                // including skinning/UV bytes, after the renderer has drawn it.
                auto streamBuffer=stream.mesh->appearance.Get();
                streamBuffer->GetDesc(&desc);
                desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                const auto& layout=stream.dynamicAppearance;
                check(snapshot.shading&&desc.ByteWidth==layout.size()*sizeof(Appearance),"probe layout");
                ComPtr<ID3D11Buffer> shade;
                dxcheck(r.device->CreateBuffer(&desc,nullptr,&shade),"probe appearance");
                r.ctx->CopyResource(shade.Get(),streamBuffer);
                std::vector<uint64_t> packed(layout.size());
                dxcheck(r.ctx->Map(shade.Get(),0,D3D11_MAP_READ,0,&data),"probe shading");
                const auto actual=static_cast<const Appearance*>(data.pData);
                bool intact=!memcmp(actual,layout.data(),desc.ByteWidth);
                for(size_t j=0;j<packed.size();++j){
                    memcpy(&packed[j],actual[j].n,4);
                    memcpy(reinterpret_cast<uint8_t*>(&packed[j])+4,actual[j].tangent,4);
                }
                r.ctx->Unmap(shade.Get(),0);
                trace<<now<<" shading serial="<<f.serial<<" slot="<<stream.key.slot<<" row="<<stream.key.row
                     <<" sent="<<shadingCRC(*snapshot.shading)<<" d3d11="<<shadingCRC(packed)
                     <<" intact="<<intact<<" verified="<<snapshot.verified<<std::endl;
            }
            trace<<now<<" draw serial="<<f.serial<<" epoch="<<snapshot.epoch<<" generation="<<f.generation
                 <<" revision="<<f.revision<<" mode="<<codes[int(f.mode)]<<" L="<<f.left<<" R="<<f.right<<" A="<<f.jaw
                 <<" slot="<<stream.key.slot<<" row="<<stream.key.row<<" sent="<<positionsCRC(*snapshot.points)<<" d3d11="<<crc<<" verified="<<snapshot.verified<<" view="<<camera.view
                 <<" age="<<now-f.created<<" rendered="<<draws<<std::endl;
        }
        lastTrace=now;lastRevision=f.revision;
    }

    void tick(){
        if(link->stop.load()||!IsWindow(game)){DestroyWindow(hwnd);return;}
        auto now=GetTickCount64();
#ifdef SKS_OVERLAY_PREVIEW
        if(offscreen){
            if(!overlay::ready()){
                link->suspended=true;
                if(displayed){displayed.reset();dirty=true;redraw();}
                return;
            }
            link->suspended=false;
            present(link->read(now),now);
            return;
        }
#endif
        visibility.refresh(options.c_str(),now);
        if(!visibility.canShow(GetForegroundWindow())){
            if(IsWindowVisible(hwnd))ShowWindow(hwnd,SW_HIDE);
            if(!link->suspended.load()){
                link->suspended=true;endDrag();hot=-1;showHint=false;
                displayed.reset();link->latest.store({});dirty=true;
            }
            return;
        }
        if(link->suspended.load()){
            link->suspended=false;
            ShowWindow(hwnd,SW_SHOWNOACTIVATE);redraw();
        }
        if(IsIconic(game)||!IsWindowVisible(hwnd)){
            if(displayed){displayed.reset();dirty=true;}
            return;
        }
        order.tick(hwnd,game,now);
        present(link->read(now),now);
    }
    void present(std::shared_ptr<const Frame> frame,uint64_t now){
        auto desired=skin::appearance.mirrorLight();
        if(light!=desired){
            light=desired;dirty=true;
            if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);
        }
        if(!blitOK){if(!failed)error("GDI surface");return;}
        if(failed){
            if(!frame||previousEpoch==frame->body.outfit->change)return;
            failed=false;
        }
        if(!frame){
            if(displayed||loading){
                displayed.reset();loading=false;dirty=true;redraw();
                if(verify)trace<<now<<" waiting"<<std::endl;
            }
            return;
        }
        if(!renderer||previousEpoch!=frame->body.outfit->change||renderer->change!=frame->body.outfit->change){
            auto epoch=frame->body.outfit->change;
            previousEpoch=epoch;
            displayed.reset();loading=true;redraw();
            renderer.reset();
            auto next=std::make_unique<Renderer>();
            next->open(home.parent_path().parent_path(),*frame->body.outfit,link->stop);
            next->preferScene=useShaders;
            next->resize(px(W-1)-px(1),sceneHeight());
            renderer=std::move(next);dirty=true;previousEpoch=epoch;
            reframe(frame->body.outfit);
            const auto& scene=renderer->scene;
            std::ofstream(home/L"mirror.log",std::ios::app)<<GetTickCount64()<<" mirror outfit="<<epoch
                <<" loaded="<<renderer->loaded<<" missing="<<renderer->missing
                <<" native="<<(scene.prepared-scene.approximated-scene.adapted)<<" adapted="<<scene.adapted<<" universal="<<scene.approximated
                <<" partial="<<scene.partial<<" faceLayers="<<scene.faces<<" waves="<<scene.waves
                <<" probes="<<scene.probeUsers<<" meshUpdates="<<scene.updateUsers<<" environment="<<scene.envUsers
                <<" common_missing="<<scene.commonMissing<<" typed_defaults="<<scene.typedDefaults<<" map_defaults="<<scene.defaultsUsed<<" available="<<renderer->available()
                <<" detail="<<scene.reason<<'\n';
            if(verify)trace<<GetTickCount64()<<" programs="<<renderer->scene.ready
                <<" complete="<<renderer->available()<<" textures="<<renderer->colors.size()
                <<" bytes="<<renderer->textureBytes<<" detail="<<renderer->scene.reason<<std::endl;
            frame=link->read(GetTickCount64());
            if(!frame||frame->body.outfit->change!=epoch)return;
        }
        if(!dirty&&frame==displayed)return;
        renderer->preferScene=useShaders;
        renderer->lightBackdrop=light;
        link->lightsWanted=useShaders&&renderer->available();
        renderer->render(camera,*frame);
        auto current=link->read(GetTickCount64());
        if(!current||!current->sameOutfit(*frame)){
            displayed.reset();dirty=true;loading=false;redraw();return;
        }
        displayed=std::move(frame);dirty=loading=false;++draws;
        redraw();if(blitOK)sample();
    }
    void action(int i){
#ifdef SKS_OVERLAY_PREVIEW
        if(offscreen&&i==foldAction){compact=!compact;redraw();return;}
#endif
        if(i==foldAction){fold();return;}
        if(i==3){DestroyWindow(hwnd);return;}
        if(i==9||i==10){
            if(useShaders==(i==9))return;
            // The camera belongs to the session, independent of the shading choice.
            useShaders=i==9;
            link->lightsWanted=useShaders&&(!renderer||renderer->available());
            if(failed){failed=false;blitOK=true;}
            if(verify)trace<<GetTickCount64()<<" renderer="<<(useShaders?"free":"classic")<<std::endl;
        }
        if(i>=0&&i<3){camera.view=i;camera.center();}
        if(i==4||i==5)camera.turn(i==4?-15.f:15.f,0);
        if(i==6||i==7)scale(i==6?1.f/1.2f:1.2f);
        if(i==8)camera.reset();
        dirty=true;InvalidateRect(hwnd,nullptr,FALSE);
    }
    LRESULT message(UINT msg,WPARAM wp,LPARAM lp){
        POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        switch(msg){
#ifdef SKS_OVERLAY_PREVIEW
        case WM_APP+17:
            if(offscreen&&wp<=WPH_MIRROR_FOLD)action(int(wp));
            return 0;
#endif
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);
            try{paint(dc);}catch(...){blitOK=false;}
            EndPaint(hwnd,&ps);return 0;
        }
        case WM_NCHITTEST:return HTCLIENT;
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_RBUTTONDOWN:
            if(inPicture(point)&&!moving&&!drag&&!tabDown){
                SetCapture(hwnd);drag=pan=GetCapture()==hwnd;pointer=point;
            }
            return 0;
        case WM_LBUTTONDBLCLK:
            // Do not turn a fast press on the pin into a camera reset.
            if(hit(point)==foldAction||tabDown||moving||pan||repeatedReveal(point))return 0;
            if(inPicture(point)){action(8);return 0;}
            [[fallthrough]];
        case WM_LBUTTONDOWN:{
            if(drag||moving||tabDown||repeatedReveal(point))return 0;
            int i=hit(point);
            if(i==foldAction)beginMove(true);
            else if(i>=0)action(i);
            else if(!compact&&point.y<px(top))beginMove(false);
            else if(inPicture(point)){
                SetCapture(hwnd);drag=GetCapture()==hwnd;pointer=point;
            }
            return 0;
        }
        case WM_RBUTTONUP:
            if(pan)endDrag();
            return 0;
        case WM_LBUTTONUP:{
            if(pan)return 0;
            bool activate=tabDown&&GetCapture()==hwnd&&hit(point)==foldAction;
            if(activate&&compact){
                releaseScreen=point;
                unfoldedAt=ClientToScreen(hwnd,&releaseScreen)?DWORD(GetMessageTime()):0;
            }
            endDrag();
            if(activate)action(foldAction);
            else if(hot==foldAction)InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        case WM_CANCELMODE:endDrag();[[fallthrough]];
        case WM_CAPTURECHANGED:
            moving=drag=pan=tabDown=showHint=false;
            if(hot==foldAction){hot=-1;InvalidateRect(hwnd,nullptr,FALSE);}
            return 0;
        case WM_MOUSEMOVE:{
            if((moving||tabDown)&&GetCapture()==hwnd){
                POINT screen{};
                if(GetCursorPos(&screen))moveWindow(screen);
                if(moving)SetCursor(LoadCursorW(nullptr,IDC_SIZEALL));
                return 0;
            }
            if(drag&&GetCapture()==hwnd){
                float scale=96.f/dpi;
                if(pan)camera.shift(2.f*(point.x-pointer.x)/(px(W-1)-px(1)),2.f*(point.y-pointer.y)/sceneHeight());
                else camera.turn((point.x-pointer.x)*.51f*scale,(point.y-pointer.y)*.29f*scale);
                pointer=point;dirty=true;
                return 0;
            }
            int next=hit(point);
            if(next!=hot){
                hot=next;showHint=false;InvalidateRect(hwnd,nullptr,FALSE);
                TRACKMOUSEEVENT e{sizeof(e),DWORD(TME_LEAVE|(overTab()?TME_HOVER:0)),hwnd,450};TrackMouseEvent(&e);
            }
            if(next>=0)SetCursor(LoadCursorW(nullptr,IDC_HAND));
            return 0;
        }
        case WM_MOUSEHOVER:
            if(overTab()&&!tabDown&&hit(point)==foldAction){showHint=true;InvalidateRect(hwnd,nullptr,FALSE);}
            return 0;
        case WM_MOUSELEAVE:hot=-1;showHint=false;InvalidateRect(hwnd,nullptr,FALSE);return 0;
        case WM_MOUSEWHEEL:scale(std::pow(1.18f,GET_WHEEL_DELTA_WPARAM(wp)/120.f));return 0;
        case WM_TIMER:
            if(english!=lang::english()){
                english=lang::english();
                SetWindowTextW(hwnd,lang::tr(title));InvalidateRect(hwnd,nullptr,FALSE);
            }
            try{tick();}catch(const std::exception& ex){
                if(link->stop.load())DestroyWindow(hwnd);

                else error(ex.what());
            }
            return 0;
        case WM_CLOSE:DestroyWindow(hwnd);return 0;
        case WM_DESTROY:{
#ifdef SKS_OVERLAY_PREVIEW
            if(!offscreen){
#endif
            RECT r{};GetWindowRect(hwnd,&r);
            lastX=r.left;lastY=r.top+inset()-px(top);
#ifdef SKS_OVERLAY_PREVIEW
            }
#endif
            link->lightsWanted=false;
            link->stop=true;KillTimer(hwnd,1);
            link->window.store(nullptr);
            PostQuitMessage(0);return 0;
        }
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
        Session* self=reinterpret_cast<Session*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            self=static_cast<Session*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd=w;SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(!self)return DefWindowProcW(w,msg,wp,lp);
        try{return self->message(msg,wp,lp);}
        catch(...){PostMessageW(w,WM_CLOSE,0,0);return 0;}
    }
    void makeFonts(){
        auto font=[&](const wchar_t* name,int n,int weight){
            return CreateFontW(-px(n),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,name);};
        normal=font(L"Microsoft YaHei UI",12,FW_NORMAL);smallFont=font(L"Microsoft YaHei UI",11,FW_NORMAL);
        paperHeading=font(L"Noto Serif SC",18,FW_EXTRABOLD);
        heading=font(L"SimSun",dpi<144?19:20,FW_BOLD);numbers=font(L"Consolas",14,FW_NORMAL);
    }
    void run(){
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSW cls{};cls.style=CS_DBLCLKS;cls.lpfnWndProc=proc;cls.lpszClassName=windowClass;
        cls.hInstance=GetModuleHandleW(L"WorldShapeKeys.dll");cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        check(RegisterClassW(&cls)||GetLastError()==ERROR_CLASS_ALREADY_EXISTS,"mirror register");
        MONITORINFO mon{sizeof(mon)};
        GetMonitorInfoW(MonitorFromWindow(game,MONITOR_DEFAULTTONEAREST),&mon);
        RECT g=layout::client(game),p=anchor;
        int width=px(W),height=px(H);
        int x=lastX.load(),y=lastY.load();
        if(x==INT_MIN||y==INT_MIN){
            x=g.left+px(20);y=layout::topWithin(g,mon.rcWork,p.top,height);
            if(x+width>p.left&&g.right-p.right>width+px(20))x=g.right-width-px(20);
        }
        x=std::max<int>(mon.rcWork.left,std::min<int>(x,mon.rcWork.right-width));
        y=std::max<int>(mon.rcWork.top,std::min<int>(y,mon.rcWork.bottom-height));
        makeFonts();
        verify=std::filesystem::is_regular_file(home/L"mirror.verify");
        if(verify)trace.open(home/L"mirror-test.log",std::ios::app);
#ifdef SKS_OVERLAY_PREVIEW
        if(offscreen){
            // Message queue only. Never create, activate or position a visible mirror window.
            check(CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,
                nullptr,cls.hInstance,this)!=nullptr,"mirror messages");
            redraw();
        }else
#endif
        check(CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,cls.lpszClassName,lang::tr(title),
            WS_POPUP,x,y,width,height,game,nullptr,cls.hInstance,this)!=nullptr,"mirror create");
        link->window.store(hwnd);
        if(verify)trace<<GetTickCount64()<<" open " SKS_VERSION<<std::endl;
        if(!link->stop.load()&&SetTimer(hwnd,1,16,nullptr)){
            // The panel can already have closed while the thread was starting.
            link->suspended=true;
#ifdef SKS_OVERLAY_PREVIEW
            if(offscreen){link->suspended=false;SetTimer(hwnd,1,33,nullptr);}
#endif
            MSG msg{};
            while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
        }else DestroyWindow(hwnd);
        if(verify)trace<<GetTickCount64()<<" close rendered="<<draws<<std::endl;
    }
    ~Session(){
        if(hwnd&&IsWindow(hwnd))DestroyWindow(hwnd);
        if(buffer&&original)SelectObject(buffer,original);
        if(buffer)DeleteDC(buffer);
        if(bitmap)DeleteObject(bitmap);
        for(auto f:{normal,smallFont,heading,paperHeading,numbers})if(f)DeleteObject(f);
    }
};
}
#ifdef SKS_OVERLAY_PREVIEW
static void toggleSession(HWND game,HWND panel,int dpi,const std::filesystem::path& folder,bool inGame){
#else
void toggle(HWND game,HWND panel,int dpi,const std::filesystem::path& folder){
#endif
    if(auto old=active.load()){
        wanted=false;old->stop=true;old->latest.store({});
        if(auto window=old->window.load())PostMessageW(window,WM_CLOSE,0,0);
        return;
    }
    auto link=std::make_shared<Link>();
    active.store(link);wanted=true;
    try{
        // The native Hub can destroy its child as soon as the button returns.
        // Capture placement now. Only the game owns the independent mirror.
#ifdef SKS_OVERLAY_PREVIEW
        RECT anchor{};if(panel)GetWindowRect(panel,&anchor);
        std::thread([game,anchor,dpi,folder,link,inGame]{
#else
        RECT anchor{};GetWindowRect(panel,&anchor);
        std::thread([game,anchor,dpi,folder,link]{
#endif
            try{
                Session session{game,anchor,nullptr,dpi,folder,link};
#ifdef SKS_OVERLAY_PREVIEW
                session.offscreen=inGame;
#endif
                session.run();
            }catch(...){}
            link->stop=true;link->latest.store({});
#ifdef SKS_OVERLAY_PREVIEW
            if(inGame)overlay::mirrorImage(nullptr,0,0,false,0,false,false,100);
#endif
            wanted=false;active.store({});
        }).detach();
    }catch(...){wanted=false;active.store({});throw;}
}
#ifdef SKS_OVERLAY_PREVIEW
void toggle(HWND game,HWND panel,int dpi,const std::filesystem::path& folder){
    toggleSession(game,panel,dpi,folder,false);
}
bool previewControl(HWND game,const std::filesystem::path& folder,UINT dpi,UINT op){
    auto link=active.load();
    if(op==WPH_MIRROR_TOGGLE||op==WPH_MIRROR_OPEN||op==WPH_MIRROR_CLOSE){
        if(op==WPH_MIRROR_CLOSE&&!link)return true;
        if(op==WPH_MIRROR_OPEN&&link)return !link->stop.load();
        if(link&&link->stop.load())return false;
        toggleSession(game,nullptr,dpi,folder,true);
        return true;
    }
    auto wnd=link?link->window.load():nullptr;
    return op<=WPH_MIRROR_FOLD&&wnd&&!link->stop.load()&&PostMessageW(wnd,WM_APP+17,op,0);
}
#endif
}
