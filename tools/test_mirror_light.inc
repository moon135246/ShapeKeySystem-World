// Uniform fields let us exercise both ends of the real HDR pipeline without
// game assets. A normalized blur leaves the single-pixel glare field unchanged.
#include "SkyVS.h"
#include "LuminousPS.h"
#include "QuadPS.h"
void mirrorResolve(Device& device){
    auto dev=device.dev.Get();auto ctx=device.ctx.Get();
    auto ok=[](HRESULT hr){check(SUCCEEDED(hr),"mirror HDR fixture");};
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> gather,resolve;
    ok(dev->CreateVertexShader(SkyVS,sizeof SkyVS,nullptr,&vs));
    ok(dev->CreatePixelShader(LuminousPS,sizeof LuminousPS,nullptr,&gather));
    ok(dev->CreatePixelShader(QuadPS,sizeof QuadPS,nullptr,&resolve));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> input,glow,out,staging;
    ok(dev->CreateTexture2D(&desc,nullptr,&input));
    ok(dev->CreateTexture2D(&desc,nullptr,&glow));
    ok(dev->CreateTexture2D(&desc,nullptr,&out));
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ok(dev->CreateTexture2D(&desc,nullptr,&staging));
    ComPtr<ID3D11ShaderResourceView> source,halo;
    ComPtr<ID3D11RenderTargetView> bright,display;
    ok(dev->CreateShaderResourceView(input.Get(),nullptr,&source));
    ok(dev->CreateShaderResourceView(glow.Get(),nullptr,&halo));
    ok(dev->CreateRenderTargetView(glow.Get(),nullptr,&bright));
    ok(dev->CreateRenderTargetView(out.Get(),nullptr,&display));
    D3D11_VIEWPORT vp{0,0,1,1,0,1};ctx->RSSetViewports(1,&vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.Get(),nullptr,0);
    ComPtr<ID3D11SamplerState> sampler;
    D3D11_SAMPLER_DESC s{};s.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    s.ComparisonFunc=D3D11_COMPARISON_NEVER;s.MaxLOD=D3D11_FLOAT32_MAX;
    ok(dev->CreateSamplerState(&s,&sampler));ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
    auto cb=device.make(D3D11_BIND_CONSTANT_BUFFER,D3D11_USAGE_DEFAULT,Bytes(64));
    ctx->PSSetConstantBuffers(0,1,cb.GetAddressOf());
    using Pixel=std::array<float,4>;
    auto run=[&](Pixel color,float contrast=1.f,float reduction=0.f,float nearbyGlare=0.f){
        float params[16]{};params[11]=-1-contrast;params[12]=params[14]=1;params[15]=reduction;
        ctx->UpdateSubresource(cb.Get(),0,nullptr,params,0,0);
        ctx->UpdateSubresource(input.Get(),0,nullptr,color.data(),sizeof(Pixel),0);
        ID3D11ShaderResourceView* nil=nullptr;ctx->PSSetShaderResources(2,1,&nil);
        ctx->PSSetShaderResources(0,1,source.GetAddressOf());
        ctx->OMSetRenderTargets(1,bright.GetAddressOf(),nullptr);
        ctx->PSSetShader(gather.Get(),nullptr,0);ctx->Draw(3,0);
        ctx->OMSetRenderTargets(1,display.GetAddressOf(),nullptr);
        if(nearbyGlare>0){
            // Simulate a bright neighbour scattering onto a dimmer surface.
            Pixel field{nearbyGlare,nearbyGlare,nearbyGlare,1};
            ctx->UpdateSubresource(glow.Get(),0,nullptr,field.data(),sizeof(Pixel),0);
        }
        ctx->PSSetShaderResources(2,1,halo.GetAddressOf());
        ctx->PSSetShader(resolve.Get(),nullptr,0);ctx->Draw(3,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(staging.Get(),out.Get());
        D3D11_MAPPED_SUBRESOURCE raw{};ok(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&raw));
        Pixel v;memcpy(&v,raw.pData,sizeof v);ctx->Unmap(staging.Get(),0);return v;
    };
    float prev=-1;
    for(float x:{0.f,.25f,1.f,4.f,5.f,7.f,12.f}){
        const auto c=run({x,x,x,1});
        check(c[0]>prev&&c[0]<=1&&std::abs(c[0]-c[2])<.001f,"monotone neutral shoulder");
        prev=c[0];
    }
    Pixel pale{5,5,5,1},sky{8,10,12,0};
    auto high=run(pale),mid=run(pale,.5f),studio=run(pale,0);
    check(.70f<high[1]&&high[1]<.8f&&high[1]<mid[1]&&mid[1]<studio[1],"pale highlight control");
    auto skyHigh=run(sky),skyBase=run(sky,0);
    check(skyHigh==skyBase&&run(sky,.6f,.4f)==skyBase,"sky must not emit or change exposure");
    check(run({10,10,10,1},1,.5f)==high,"same exposure before glare and resolve");
    auto blue=run({1,2,12,1});
    check(blue[2]>.9f&&blue[0]<blue[1]&&blue[1]<.7f,"coloured highlight separation");
    // An ordinary midtone should still follow the unmodified scene transfer.
    float middle=.042f+.943f*std::sqrt(1.f-std::exp(-.21f));
    check(std::abs(run({2,2,2,1})[1]-middle)<.001f,"mirror midtone unchanged");
    auto spill=run({2,2,2,1},1,0,25);
    check(spill[1]>middle&&spill[1]<run({3,3,3,1})[1],"limit white glare on the model");
    check(run({2,2,2,0},1,0,25)[1]>.9f,"preserve glare outside the model");
    for(float contrast:{0.f,.5f,1.f}){
        auto grey=[&](float x){return run({x,x,x,1},contrast)[1];};
        float a=grey(8),b=grey(12),c=grey(24),d=grey(48),e=grey(96);
        check(a>.80f&&b-a>.01f&&c>b&&d>c&&e>d&&e<.98f,"mirror highlight gradation");
    }
    auto skyWhite=run({24,24,24,0}),edge=run({24,24,24,.5f}),solid=run({24,24,24,1});
    check(skyWhite[1]>.98f&&skyWhite[1]>edge[1]&&edge[1]>solid[1],"mirror coverage only");
    ctx->ClearState();
    std::cout<<"PASS mirror HDR curve, soft limits, glare, colour and sky\n";
}
