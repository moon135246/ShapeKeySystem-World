#pragma once
#include <bcrypt.h>
#include <array>
#include <string_view>
#pragma comment(lib,"bcrypt.lib")

// Original D3D11 RenderSubScene programs. No bytecode in the plugin or its package.
// This runs on the mirror's own device. Never submit to the main camera's command list.
namespace sks::mirror::subscene {
using Microsoft::WRL::ComPtr;
inline unsigned mapType(unsigned code){
    const unsigned def=code&4095u;
    return def==8?3:def==9?5:def==10?6:2;
}
inline bool authentic(const Bytes& d,const char* expected){
    BCRYPT_ALG_HANDLE provider=nullptr;
    if(BCryptOpenAlgorithmProvider(&provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    uint8_t hash[32]{};
    const auto code=BCryptHash(provider,nullptr,0,const_cast<PUCHAR>(d.data()),ULONG(d.size()),hash,32);
    BCryptCloseAlgorithmProvider(provider,0);
    if(code<0)return false;
    constexpr auto digits="0123456789abcdef";
    for(unsigned i=0;i<32;++i)if(expected[i*2]!=digits[hash[i]>>4]||expected[i*2+1]!=digits[hash[i]&15])return false;
    return true;
}
// Open a single verified variant on demand. A bad entry must not invalidate
// unrelated programs. Keep no SDF file handles after outfit construction.
inline bool readProgram(std::ifstream& in,const Digest& f,Bytes& bytes){
    in.clear();
    unsigned header[5]{};
    if(!in.seekg(0).read(reinterpret_cast<char*>(header),sizeof header)||header[0]!=0x20464453||header[1]!=8||
       header[3]!=45887||header[4]!=10425)return false;
    uint64_t table{},offset{};unsigned length{};
    if(!in.seekg(72).read(reinterpret_cast<char*>(&table),8)||table!=2001488||
       !in.seekg(table+f.id*80u+16).read(reinterpret_cast<char*>(&offset),8)||
       !in.read(reinterpret_cast<char*>(&length),4)||length!=f.bytes)return false;
    bytes.resize(length);
    return offset<=(1ull<<31)&&in.seekg(offset).read(reinterpret_cast<char*>(bytes.data()),length)&&authentic(bytes,f.hex);
}
using Modules=std::array<Bytes,std::size(catalog)>;
inline bool programs(const fs::path& file,Modules& out){
    std::ifstream in(file,std::ios::binary);
    for(unsigned i=0;i<out.size();++i)if(!readProgram(in,catalog[i],out[i]))return false;
    return true;
}
struct Material {
    const Family* layout=nullptr;
    int family=-1;
    unsigned priority{};
    bool blend{},cullBack{};
    ID3D11VertexShader* vs{};
    ID3D11PixelShader* ps{};
    ID3D11InputLayout* input{};
    ComPtr<ID3D11Buffer> local[4],common;
    bool partial=false;
    std::array<ID3D11ShaderResourceView*,28> resources{};
    std::array<ID3D11ShaderResourceView*,12> vertexViews{};
    bool refracts()const{return layout&&std::find(std::begin(layout->pixelMaps),std::end(layout->pixelMaps),7)!=std::end(layout->pixelMaps);}
};
struct Kit {
    struct Program {
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11InputLayout> input;
        ComPtr<ID3D11PixelShader> ps;
        bool attempted=false;
    };
    std::map<unsigned,Program> cache;
    fs::path sources[2];
    Program universal,bridge[3];
    ComPtr<ID3D11Buffer> waveSystem;
    ComPtr<ID3D11ShaderResourceView> wavePoints,extra[5],envMap;
    ComPtr<ID3D11Texture2D> envCube;
    unsigned commonMissing{},adapted{},faces{},waves{},probeUsers{},updateUsers{},envUsers{},typedDefaults{},partial{},visiblePartial{};
    unsigned approximated{},defaultsUsed{},visibleApprox{};
    ComPtr<ID3D11Buffer> zeros;
    ComPtr<ID3D11ShaderResourceView> defaults[5];
    ComPtr<ID3D11RasterizerState> back,both,shadowState,spotShadowState;
    ComPtr<ID3D11SamplerState> depthCompare;
    ComPtr<ID3D11PixelShader> shadowPixel;
    ComPtr<ID3D11DepthStencilView> shadowDepth;
    ComPtr<ID3D11ShaderResourceView> shadowMap;
    ComPtr<ID3D11Buffer> joints[slots];
    ComPtr<ID3D11ShaderResourceView> jointViews[slots];
    ComPtr<ID3D11Buffer> view,screen,time,model,rop,global,light,lights,probes,fog;
    bool ready=false;
    unsigned prepared{},submitted{},translucent{},casting{},lamps{};
    static constexpr unsigned cell=768,atlas=cell*2;
    std::string reason;
    static void need(HRESULT result,const char* what){if(FAILED(result))throw std::runtime_error(what);}
    static void input(ID3D11Device* dev,bool eight,const Bytes& binary,ID3D11InputLayout** layout){
        D3D11_INPUT_ELEMENT_DESC elements[11]{};
        UINT n=0;
        auto elem=[&](const char* name,DXGI_FORMAT fmt,unsigned stream,unsigned at,unsigned index=0u){
            elements[n++]={name,index,fmt,stream,at,D3D11_INPUT_PER_VERTEX_DATA,0};
        };
        elem("POSITION",DXGI_FORMAT_R32G32B32_FLOAT,0,0);
        elem("Normal",DXGI_FORMAT_R8G8B8A8_SNORM,1,0);
        elem("Tangent",DXGI_FORMAT_R8G8B8A8_SNORM,1,32);
        elem("UV_Primary",DXGI_FORMAT_R16G16_FLOAT,1,4);
        elem("UV_Secondary",DXGI_FORMAT_R16G16_FLOAT,1,36);
        elem("Weight",DXGI_FORMAT_R10G10B10A2_UNORM,1,44);
        if(eight)elem("Weight",DXGI_FORMAT_R8G8B8A8_UNORM,1,48,1);
        elem("Joint",DXGI_FORMAT_R8G8B8A8_UINT,1,8);
        if(eight)elem("Joint",DXGI_FORMAT_R8G8B8A8_UINT,1,12,1);
        elem("Color",DXGI_FORMAT_R8G8B8A8_UNORM,1,40);
        elem("PositionPF",DXGI_FORMAT_R32G32B32_FLOAT,0,0);
        need(dev->CreateInputLayout(elements,n,binary.data(),binary.size(),layout),"subscene vertex layout");
    }
    void openBridge(ID3D11Device* dev){
        D3D11_INPUT_ELEMENT_DESC input[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R8G8B8A8_SNORM,1,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TANGENT",0,DXGI_FORMAT_R8G8B8A8_SNORM,1,32,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R16G16_FLOAT,1,4,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R16G16_FLOAT,1,36,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,1,40,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",0,DXGI_FORMAT_R8G8B8A8_UINT,1,8,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",1,DXGI_FORMAT_R8G8B8A8_UINT,1,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDWEIGHT",0,DXGI_FORMAT_R16G16B16A16_UINT,1,16,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDWEIGHT",1,DXGI_FORMAT_R16G16B16A16_UINT,1,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
        for(unsigned i=0;i<3;++i){
            auto blob=i==2?OutfitWaveVS:i?OutfitGIVS:OutfitVS;
            auto bytes=i==2?sizeof OutfitWaveVS:i?sizeof OutfitGIVS:sizeof OutfitVS;
            need(dev->CreateVertexShader(blob,bytes,nullptr,&bridge[i].vs),"gear VS");
            need(dev->CreateInputLayout(input,UINT(std::size(input)),blob,bytes,&bridge[i].input),"gear layout");
        }
    }
    // A low-frequency proxy for scene reflections, not the world's reflection capture.
    void environment(ID3D11DeviceContext* ctx,const float sh[][4]){
        if(!envUsers||!envCube||!envMap)return;
        for(unsigned face=0;face<6;++face){
            float rgba[4]={0,0,0,1};
            for(unsigned c=0;c<3;++c){
                float x=sh[c][3]+((face&1)?-1:1)*sh[c][face/2];
                rgba[c]=std::isfinite(x)?std::clamp(x,0.f,16.f):0.f;
            }
            ctx->UpdateSubresource(envCube.Get(),face,nullptr,rgba,sizeof rgba,sizeof rgba);
        }
    }
    void openExtras(ID3D11Device* dev){
        // A wearable has no dynamic wave emitters. Explicit point count 0, unit time scale.
        const float system[4]={0,1,0,0};
        waveSystem=constant(dev,16,system);
        D3D11_BUFFER_DESC b{};b.ByteWidth=b.StructureByteStride=48;
        b.BindFlags=D3D11_BIND_SHADER_RESOURCE;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.Usage=D3D11_USAGE_IMMUTABLE;
        const float empty[12]{};
        D3D11_SUBRESOURCE_DATA init{empty};
        ComPtr<ID3D11Buffer> points;
        need(dev->CreateBuffer(&b,&init,&points),"empty wave points");
        need(dev->CreateShaderResourceView(points.Get(),nullptr,&wavePoints),"wave point view");
        // Typed fallbacks avoid reading a 2D null texture through an array or cube view.
        const unsigned pixels[]={0xff282828,0xff282828,0xff484848,0xff141414,0xff303030,0xff303030};
        D3D11_SUBRESOURCE_DATA data[6]{};
        for(int i=0;i<6;i++)data[i]={&pixels[i],4,4};
        unsigned black=0xff000000;
        for(unsigned i=0;i<4;i++){
            if(i==2)for(auto& init:data)init.pSysMem=&black;
            D3D11_TEXTURE2D_DESC d{};
            d.Width=d.Height=d.MipLevels=d.SampleDesc.Count=1;d.ArraySize=(i==1||i==2)?6:2;
            d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            if(d.ArraySize==6)d.MiscFlags=D3D11_RESOURCE_MISC_TEXTURECUBE;
            ComPtr<ID3D11Texture2D> tex;
            need(dev->CreateTexture2D(&d,data,&tex),"typed default");
            need(dev->CreateShaderResourceView(tex.Get(),nullptr,&extra[i+1]),"typed view");
        }
        D3D11_TEXTURE2D_DESC f{};
        f.Width=f.Height=f.MipLevels=f.SampleDesc.Count=1;
        f.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;f.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        f.ArraySize=6;f.MiscFlags=D3D11_RESOURCE_MISC_TEXTURECUBE;
        need(dev->CreateTexture2D(&f,nullptr,&envCube),"sky proxy");
        need(dev->CreateShaderResourceView(envCube.Get(),nullptr,&envMap),"sky proxy view");
        D3D11_TEXTURE3D_DESC d{};
        d.Width=d.Height=d.Depth=d.MipLevels=1;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture3D> tex;
        unsigned zero=0;D3D11_SUBRESOURCE_DATA blank{&zero,4,4};
        need(dev->CreateTexture3D(&d,&blank,&tex),"volume default");
        need(dev->CreateShaderResourceView(tex.Get(),nullptr,&extra[0]),"volume default view");
    }
    void open(ID3D11Device* dev,const fs::path& native,ID3D11InputLayout* fallbackInput){
        for(unsigned i=0;i<2;i++)try{
            sources[i]=asset(native,i?"pl/moon/SDF/moon_Shader":"system/shader/ShaderPackage",L".sdf");
        }catch(const std::exception&){}
        need(dev->CreateVertexShader(SurfaceVS,sizeof SurfaceVS,nullptr,&universal.vs),"universal VS");
        need(dev->CreatePixelShader(SurfacePS,sizeof SurfacePS,nullptr,&universal.ps),"universal PS");
        universal.input=fallbackInput;
        try{openBridge(dev);}catch(const std::exception& e){reason=e.what();}
        try{openExtras(dev);}catch(const std::exception& e){reason=e.what();}
        const unsigned neutral[464]{};
        zeros=constant(dev,sizeof neutral,neutral);
        constexpr unsigned fill[]={0,0xffffffff,0xffff8080,0xff808080,0xff0000ff};
        for(unsigned i=0;i<5;++i){
            D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA init{&fill[i],4,0};
            ComPtr<ID3D11Texture2D> tex;
            need(dev->CreateTexture2D(&d,&init,&tex),"null texture");
            need(dev->CreateShaderResourceView(tex.Get(),nullptr,&defaults[i]),"null view");
        }
        D3D11_RASTERIZER_DESC rs{};rs.CullMode=D3D11_CULL_BACK;rs.FillMode=D3D11_FILL_SOLID;rs.DepthClipEnable=TRUE;
        // The camera looks down -Z. MOD3's geometric normals agree with the
        // counterclockwise order of visible triangles. SubScene uses SV_IsFrontFace.
        rs.FrontCounterClockwise=TRUE;
        need(dev->CreateRasterizerState(&rs,&back),"subscene raster");
        rs.CullMode=D3D11_CULL_NONE;
        need(dev->CreateRasterizerState(&rs,&both),"two sided subscene");
        rs.DepthBias=-850;rs.SlopeScaledDepthBias=-1.8f;rs.DepthBiasClamp=-.0015f;
        need(dev->CreateRasterizerState(&rs,&shadowState),"subscene caster");
        // A near perspective light has much steeper depth gradients than
        // the orthographic sun. Let its slope bias cover grazing texels
        // without increasing the constant bias or moving flat surfaces.
        rs.DepthBiasClamp=-.0045f;
        need(dev->CreateRasterizerState(&rs,&spotShadowState),"spot caster");
        D3D11_SAMPLER_DESC cmp{};
        cmp.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;cmp.ComparisonFunc=D3D11_COMPARISON_GREATER_EQUAL;
        cmp.AddressU=cmp.AddressV=cmp.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;cmp.MaxLOD=D3D11_FLOAT32_MAX;
        need(dev->CreateSamplerState(&cmp,&depthCompare),"subscene shadow sampler");
        need(dev->CreatePixelShader(CasterPS,sizeof CasterPS,nullptr,&shadowPixel),"shadow coverage");
        for(unsigned i=0;i<slots;i++){
            D3D11_BUFFER_DESC d{};d.ByteWidth=boneLimit*48;d.Usage=D3D11_USAGE_DEFAULT;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            d.StructureByteStride=16;
            need(dev->CreateBuffer(&d,nullptr,&joints[i]),"joint buffer");
            D3D11_SHADER_RESOURCE_VIEW_DESC v{};v.Format=DXGI_FORMAT_UNKNOWN;
            v.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;v.Buffer.NumElements=boneLimit*3;
            need(dev->CreateShaderResourceView(joints[i].Get(),&v,&jointViews[i]),"joint view");
        }
        view=constant(dev,1072);screen=constant(dev,112);time=constant(dev,80);
        model=constant(dev,192);rop=constant(dev,48);global=constant(dev,32);
        light=constant(dev,304);lights=constant(dev,57344);probes=constant(dev,336,neutral);fog=constant(dev,160,neutral);
        ready=true;
    }
    static ComPtr<ID3D11Buffer> constant(ID3D11Device* dev,unsigned size,const void* data=nullptr){
        D3D11_BUFFER_DESC d{};d.ByteWidth=size;d.Usage=data?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        ComPtr<ID3D11Buffer> buffer;D3D11_SUBRESOURCE_DATA init{data};
        need(dev->CreateBuffer(&d,data?&init:nullptr,&buffer),"subscene constant buffer");
        return buffer;
    }
    Program& acquire(ID3D11Device* dev,unsigned index,bool vertex,bool eight){
        auto& p=cache[index];
        if(!p.attempted){
            p.attempted=true;
            Bytes bytes;
            for(auto& path:sources){
                if(path.empty())continue;
                std::ifstream in(path,std::ios::binary);
                if(!in||!readProgram(in,catalog[index],bytes))continue;
                if(vertex){
                    input(dev,eight,bytes,&p.input);
                    need(dev->CreateVertexShader(bytes.data(),bytes.size(),nullptr,&p.vs),"subscene VS");
                }else need(dev->CreatePixelShader(bytes.data(),bytes.size(),nullptr,&p.ps),"subscene PS");
                break;
            }
        }
        check(vertex?bool(p.vs):bool(p.ps),"no verified material program");
        return p;
    }
    template<class Load> void prepare(ID3D11Device* dev,Material& mat,const Layers& l,bool eight,Load load){
        mat.blend=l.translucent();mat.cullBack=l.cullBack();mat.priority=l.order&15;
        auto texture=[&](unsigned code)->ID3D11ShaderResourceView*{
            if(code==11)return envMap?envMap.Get():extra[2].Get(); // scene reflection proxy, not a captured cubemap
            if(code==13)return wavePoints.Get();
            if(code<4096)return nullptr;
            auto it=l.bindings.find(code&~4095u);
            unsigned def=code&4095u;
            unsigned type=mapType(code);
            if(it!=l.bindings.end()&&!it->second.empty()){
                auto& name=it->second;
                if(name.starts_with("Assets\\default_tex\\")){
                    if(type==6&&name.ends_with("null_black"))return extra[3].Get();
                    if(type==5&&name.ends_with("null_black"))return extra[4].Get();
                    if(type==2){
                        if(name.ends_with("null_white"))def=1;
                        if(name.ends_with("null_NM"))def=2;
                        if(name.ends_with("null_gray_LIN"))def=3;
                    }
                }else try{return load(name,type);}
                catch(const std::exception& e){++defaultsUsed;mat.partial=true;if(reason.empty())reason=e.what();}
            }
            if(type!=2){++typedDefaults;mat.partial=true;return extra[def-8].Get();}
            return defaults[def].Get();
        };
        auto f=l.family;
        if(f)try{
            for(unsigned i=0;i<f->count;++i){
                check(l.local[i].size()==f->blocks[i].bytes,"missing local material block");
                mat.local[i]=constant(dev,f->blocks[i].bytes,l.local[i].data());
            }
            auto& v=(f->flags&Family::Bridge)?bridge[(f->flags&Family::Wave)?2:bool(f->flags&Family::VertexGI)]:
                acquire(dev,f->program[eight],true,eight);
            check(v.input&&v.vs,"no compatible VS");
            auto& p=acquire(dev,f->program[mat.blend?2:3],false,false);
            if(!l.hasCommon&&(std::string_view(f->vertexCB).find('C')!=std::string_view::npos||
                              std::string_view(f->pixelCB).find('C')!=std::string_view::npos)){
                ++commonMissing;mat.partial=true;
            }
            mat.common=constant(dev,32,l.common.data());
            for(unsigned j=0;j<mat.resources.size();++j)mat.resources[j]=texture(f->pixelMaps[j]);
            for(unsigned j=0;j<mat.vertexViews.size();++j)mat.vertexViews[j]=texture(f->vertexMaps[j]);
            mat.layout=f;mat.family=int(f-families);
            mat.vs=v.vs.Get();mat.input=v.input.Get();mat.ps=p.ps.Get();
            if(f->flags&(Family::Bridge|Family::Substitute))++adapted;
            if(f->flags&(Family::Bridge|Family::Substitute|Family::Face|Family::Wave|Family::Environment))
                mat.partial=true;
            if(f->flags&Family::Face)++faces;
            if(f->flags&Family::Wave)++waves;
            if(f->flags&Family::Probes)++probeUsers;
            if(f->flags&Family::Updates)++updateUsers;
            if(f->flags&Family::Environment)++envUsers;
            if(mat.partial)++partial;
        }catch(const std::exception& e){if(reason.empty())reason=e.what();}
        if(!mat.layout){
            if(reason.empty())reason=l.placeholder?"placeholder or debug program":"unrecognized material layout";
            // A null/debug program is a checkerboard, not a wearable material.
            // Preserve an authored map. Use a neutral swatch for a missing one.
            mat.vs=universal.vs.Get();mat.ps=universal.ps.Get();mat.input=universal.input.Get();
            mat.resources.fill(nullptr);mat.vertexViews.fill(nullptr);
            mat.resources[9]=texture(l.color.empty()?0x52ad9003:0x52ad9001);
            mat.resources[10]=texture(0xc2545002);
            mat.resources[11]=texture(0x76826000);
            mat.resources[12]=texture(0x93fa6004);
            ++approximated;
        }
        ++prepared;
    }
    ID3D11Buffer* cb(char key,const Material& m)const{
        switch(key){
        case 'V':return view.Get();case 'S':return screen.Get();case 'T':return time.Get();
        case 'M':return model.Get();case 'R':return rop.Get();case 'G':return global.Get();
        case 'L':return light.Get();case 'P':return lights.Get();case 'F':return fog.Get();
        case 'C':return m.common.Get();case 'A':return m.local[0].Get();case 'D':return m.local[1].Get();
        case 'E':return m.local[2].Get();case 'X':return m.local[3].Get();
        case 'W':return waveSystem.Get();case 'B':return probes.Get();
        case 'Z':return zeros.Get();
        default:return nullptr;
        }
    }
    void vertex(ID3D11DeviceContext* ctx,const Material& m,unsigned slot){
        ctx->IASetInputLayout(m.input);ctx->VSSetShader(m.vs,nullptr,0);
        auto srv=m.vertexViews;
        if(m.layout){
            for(unsigned i=0;i<srv.size();++i)if(m.layout->vertexMaps[i]==12)srv[i]=jointViews[slot].Get();
        }else srv[0]=jointViews[slot].Get();
        ctx->VSSetShaderResources(0,UINT(srv.size()),srv.data());
        ID3D11Buffer* vc[12]={view.Get()};
        if(m.layout)for(unsigned i=0;i<12;i++)vc[i]=cb(m.layout->vertexCB[i],m);
        if(m.layout&&(m.layout->flags&Family::VertexGI))vc[5]=light.Get();
        ctx->VSSetConstantBuffers(0,12,vc);
    }
    void bind(ID3D11DeviceContext* ctx,const Material& m,unsigned slot,ID3D11ShaderResourceView* depth,ID3D11ShaderResourceView* opaque){
        vertex(ctx,m,slot);ctx->PSSetShader(m.ps,nullptr,0);
        auto resources=m.resources;
        ID3D11Buffer* pc[12]={view.Get(),nullptr,nullptr,nullptr,nullptr,light.Get(),lights.Get()};
        if(m.layout){
            for(unsigned i=0;i<12;i++)pc[i]=cb(m.layout->pixelCB[i],m);
            for(unsigned i=0;i<resources.size();++i)switch(m.layout->pixelMaps[i]){
                case 5:if(casting)resources[i]=shadowMap.Get();break;
                case 6:if(m.blend)resources[i]=depth;break;
                case 7:resources[i]=opaque;break;
            }
        }
        ctx->PSSetShaderResources(0,UINT(resources.size()),resources.data());
        ctx->PSSetConstantBuffers(0,12,pc);
        ++submitted;translucent+=m.blend;visibleApprox+=!m.layout;visiblePartial+=m.partial&&m.layout;
    }
};
} // namespace sks::mirror::subscene
