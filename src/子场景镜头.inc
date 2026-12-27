#include "人物投影.inc"
// Private projection. Geometry stays in the player's space, with the origin a metre above the root.
// RenderSubScene shaders use positive camera distance and row-major matrices as in MT Framework.
void subsceneFrame(Uniforms& state,const Frame& frame){
    using namespace DirectX;
    auto& kit=scene;
    kit.submitted=kit.translucent=0;
    for(unsigned slot=0;slot<slots;slot++)if(palettes[slot])
        ctx->UpdateSubresource(kit.joints[slot].Get(),0,nullptr,&sceneBones[slot],0,0);
    float cameraCB[67][4]{};
    float dist=1.f/state.lens[2];
    XMMATRIX rotation=XMMatrixRotationY(std::atan2(state.spin[1],state.spin[0]))*
                      XMMatrixRotationX(std::atan2(state.spin[3],state.spin[2]));
    auto view=XMMatrixTranslation(0,-state.lens[3],-state.frame[2])*rotation*XMMatrixTranslation(0,0,-dist);
    auto projection=XMMatrixPerspectiveRH(2.f/(state.lens[0]*dist),2.f/(state.lens[1]*dist),1.f,dist+640.f);
    projection.r[2]=XMVectorSet(-state.frame[0],-state.frame[1],XMVectorGetZ(projection.r[2]),-1);
    if(lit)view=XMMatrixInverse(nullptr,XMLoadFloat4x4(&poseWorld))*view;
    // CPU projections use normal depth, native materials use reversed Z.
    const float nz=1.f,fz=dist+640.f;
    projection.r[2]=XMVectorSetZ(projection.r[2],nz/(fz-nz));
    projection.r[3]=XMVectorSetZ(projection.r[3],nz*fz/(fz-nz));
    auto vp=view*projection,inv=XMMatrixInverse(nullptr,view);
    auto store=[&](int k,FXMMATRIX m){XMFLOAT4X4 tmp;XMStoreFloat4x4(&tmp,m);memcpy(cameraCB[k],&tmp,64);};
    store(0,vp);store(4,view);store(8,projection);store(12,inv);
    store(16,XMMatrixInverse(nullptr,projection));store(20,XMMatrixInverse(nullptr,vp));
    memcpy(cameraCB[24],cameraCB[15],12);
    for(int k=0;k<3;k++)cameraCB[25][k]=-cameraCB[14][k];
    cameraCB[26][0]=fz/nz;cameraCB[26][1]=fz/nz-1;cameraCB[26][2]=fz;cameraCB[26][3]=nz;
    cameraCB[27][0]=fz;cameraCB[27][1]=dist;
    // Keep the player visible when zooming in.
    cameraCB[28][0]=cameraCB[28][2]=cameraCB[28][3]=1;
    cameraCB[66][0]=.5f/width;cameraCB[66][1]=2.f;
    auto set=[&](auto& dest,const auto& data){ctx->UpdateSubresource(dest.Get(),0,nullptr,&data,0,0);};
    kit.casting=kit.lamps=0;
    float w=width*2.f,h=height*2.f;
    const float screen[28]={1,-1,.5f,-.5f,w,h,1/w,1/h,0,0,0,0,0,0,w,h,1/w,1/h,1,1,1,1,1,1,1,1};
    const uint32_t timing[20]={0,0,uint32_t(frame.created&0xffffff),0};
    uint32_t modelData[48]{};modelData[37]=UINT_MAX;modelData[38]=2;
    float rop[12]={0,.45f,0,0,.1f,1,0,0,0,0,1,0};
    const unsigned alphaTest=1;memcpy(rop,&alphaTest,4);
    set(kit.screen,screen);set(kit.model,modelData);set(kit.rop,rop);
    ID3D11SamplerState* samplers[16]{};
    for(auto& s:samplers)s=anisotropic.Get();
    ctx->VSSetSamplers(0,16,samplers);ctx->PSSetSamplers(0,16,samplers);
    if(lit){
        const auto& sample=*frame.body.lighting;
        LightData cb{};cb.primary=UINT_MAX;
        memcpy(cb.sh,sample.data.sh,sizeof cb.sh);
        memcpy(cb.controls,sample.data.controls,sizeof cb.controls);
        std::array<Lamp,256> drawLights{};
        Bind shadows[4]{};
        LightPlan plan;
        for(unsigned i=0;i<sample.data.count;i++){
            const Lamp& src=sample.params[i];
            if(!(src.channel()&modelData[38]))continue;
            if(src.kind()!=1){
                float d2=0;
                for(int k=0;k<3;k++){
                    float delta=src.position[k]-frame.body.lens.position[k];d2+=delta*delta;
                }
                float cutoff=src.position[3]+480.f;
                if(d2>cutoff*cutoff)continue;
            }
            plan.add(cb.count,src,frame.body.lens.position);
            auto& dst=drawLights[cb.count++];
            dst=src;dst.fields[0]&=0xffff;
            // The primary directional light can depend on a projected world mask.
            // White would inject full sunlight even under a roof. In its absence,
            // bound that one light by the sampled ambient irradiance. Keep its hue,
            // direction and local shadow, without touching any unmasked lights.
            if(src.kind()==1&&(src.fields[0]&0x04000000)&&
               (sample.data.primary==i||sample.data.primary==sample.data.offset+i)){
                float ambient=0,peak=0;
                for(unsigned k=0;k<3;k++){
                    ambient=std::max(ambient,cb.sh[k][3]);peak=std::max(peak,src.color[k]);
                }
                const float attenuation=std::clamp(3.14159265f*ambient/std::max(.001f,peak),.05f,1.f);
                for(unsigned k=0;k<3;k++)dst.color[k]*=attenuation;
            }
        }
        plan.prioritize(unsigned(std::size(shadows)));
        for(unsigned i=0;i<plan.count&&kit.casting<std::size(shadows);++i){
            auto& lamp=drawLights[plan.candidates[i].index];
            if(shadowCamera(lamp,kit.casting,frame.body.lens,shadows[kit.casting]))++kit.casting;
        }
        state.frame[3]=-1.f-plan.contrast(cb.sh);
        kit.lamps=cb.count;
        set(kit.time,sample.timing);set(kit.global,sample.global);
        kit.environment(ctx.Get(),cb.sh);
        set(kit.light,cb);set(kit.lights,drawLights);
        castShadows(shadows);
    }else{
    const float neutral[8]={0,1,0,0,1};
    set(kit.global,neutral);set(kit.time,timing);
    float light[19][4]{};
    float parameters[256][14][4]{};
    // Studio light fallback for scenes without sampled game lights.
    auto key=[&](int i,float x,float y,float z,float r,float g,float b){
        auto& p=parameters[i];
        auto direction=XMVector3Normalize(XMVector3TransformNormal(XMVectorSet(x,y,z,0),inv));
        p[1][0]=XMVectorGetX(direction);p[1][1]=XMVectorGetY(direction);p[1][2]=XMVectorGetZ(direction);
        const uint32_t kind=0xff01;
        memcpy(p[2],&kind,4);p[3][0]=r;p[3][1]=g;p[3][2]=b;p[3][3]=.094f;
    };
    key(0,-.42f,.68f,.83f,5.1f,4.65f,4.22f);
    key(1,.87f,.25f,-.4f,3.2f,4.f,5.35f);
    key(2,.35f,-.32f,.65f,.73f,.85f,1.1f);
    const uint32_t meta[4]={0,3,UINT_MAX,0};
    memcpy(light,meta,sizeof meta);
    for(unsigned i=0;i<3;i++){light[2+i][3]=1.16f+i*.08f;light[2+i][1]=.28f;}
    kit.environment(ctx.Get(),light+2);
    set(kit.light,light);set(kit.lights,parameters);
    }
    set(kit.view,cameraCB);
}
void subsceneDraw(Geometry& m){
    auto& layer=m.material;
    ctx->RSSetState(layer.cullBack?scene.back.Get():scene.both.Get());
    scene.bind(ctx.Get(),layer,m.slot,volumeDepth.Get(),background.Get());
    ID3D11SamplerState* ps[16];
    std::fill_n(ps,16,anisotropic.Get());
    if(layer.layout&&layer.layout->comparison>=0)ps[layer.layout->comparison]=scene.depthCompare.Get();
    ctx->PSSetSamplers(0,16,ps);
    drawGeometry(m);
}
void subscenePass(Uniforms& state,const Frame& frame){
    subsceneFrame(state,frame);
    ctx->OMSetDepthStencilState(reverseZ.Get(),0);
    // Resolve our own background before a refracting pass. Never bind the
    // writable HDR image itself, or reuse an earlier outfit/frame's contents.
    auto snapshot=[&](){
        if(!refraction){
            refraction=target(2*width,2*height,DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_SHADER_RESOURCE);
            dxcheck(device->CreateShaderResourceView(refraction.Get(),nullptr,&background),"refraction");
        }
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ComPtr<ID3D11Resource> src;hiView->GetResource(&src);ctx->CopyResource(refraction.Get(),src.Get());
    };
    bool opaqueLens=false;
    for(auto& m:meshes)if(m.visible&&!m.material.blend){
        if(m.material.refracts())opaqueLens=true;
        else subsceneDraw(m);
    }
    if(opaqueLens){
        snapshot();
        ctx->OMSetRenderTargets(1,hiView.GetAddressOf(),depthView.Get());
        for(auto& m:meshes)if(m.visible&&!m.material.blend&&m.material.refracts())subsceneDraw(m);
        ID3D11ShaderResourceView* empty[28]{};
        ctx->PSSetShaderResources(0,28,empty);
    }
    if(std::any_of(layers.begin(),layers.end(),[](auto* m){return m->visible&&m->material.refracts();}))snapshot();
    ctx->OMSetRenderTargets(1,hiView.GetAddressOf(),depthRead.Get());
    ctx->OMSetBlendState(lit?sceneLayers.Get():transparent.Get(),nullptr,0xffffffff);
    ctx->OMSetDepthStencilState(reverseRead.Get(),0);
    for(auto* m:layers)if(m->visible)subsceneDraw(*m);
    ctx->RSSetState(front.Get());ctx->IASetInputLayout(input.Get());
    ctx->PSSetSamplers(0,1,regular.GetAddressOf());ctx->PSSetSamplers(1,1,comparison.GetAddressOf());
    ID3D11ShaderResourceView* empty[28]{};
    ctx->PSSetShaderResources(0,28,empty);ctx->VSSetShaderResources(0,12,empty);
    ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());
}
