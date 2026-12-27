// Rebuild a private shadow atlas for the hunter. We only import light parameters.
// No shadow, colour or depth surface in this pipeline belongs to the game.
struct ShadowView { Bind vp;bool perspective; };
bool shadowCamera(Lamp& lamp,unsigned index,const LensSample& lens,ShadowView& tile){
    using namespace DirectX;
    auto center=XMVectorSet(lens.position[0],lens.position[1]+95,lens.position[2],1);
    XMMATRIX matrix;
    if(lamp.kind()==3){
        // Spotlights carry an ordinary light view-projection transform. Keep that
        // cone but repack the UV transform and texture region into a private tile.
        for(float f:lamp.shadow)if(!std::isfinite(f)||std::abs(f)>1.e7f)return false;
        Bind m;memcpy(&m,lamp.shadow,64);matrix=XMLoadFloat4x4(&m);
        auto p=XMVector4Transform(center,matrix);
        if(XMVectorGetW(p)<.5f||std::abs(XMVectorGetX(p))>XMVectorGetW(p)+500.f||
           std::abs(XMVectorGetY(p))>XMVectorGetW(p)+500.f)return false;
        lamp.params[0]=.25f;lamp.params[1]=-.25f;
        lamp.params[2]=.25f+.5f*(index&1);lamp.params[3]=.25f+.5f*(index>>1);
    }else if(lamp.kind()==1){
        // Directional lights normally use cascades. Only the local player is
        // present, so a single stable orthographic frustum covers the whole rig.
        auto direction=XMVector3Normalize(XMVectorSet(lamp.direction[0],lamp.direction[1],lamp.direction[2],0));
        auto eye=center+direction*320.f;
        auto up=std::abs(XMVectorGetY(direction))>.96f?XMVectorSet(0,0,1,0):XMVectorSet(0,1,0,0);
        matrix=XMMatrixLookAtRH(eye,center,up)*XMMatrixOrthographicRH(404,404,1,640);
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(lamp.direction),direction);
        XMFLOAT4X4 info;
        XMStoreFloat4x4(&info,XMMatrixSet(0,0,0,202,0,0,0,0,0,0,0,0,0,0,0,1));
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&info._11),eye);
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&info._41),up);
        memcpy(lamp.shadow,&info,64);
        lamp.params[0]=1.e6f;lamp.params[1]=lamp.params[2]=0;lamp.params[3]=640;
    }else return false;
    lamp.atlas[0]=scene.cell;
    lamp.atlas[1]=(index&1)*scene.cell|(((index>>1)*scene.cell)<<16);
    lamp.atlas[2]=lamp.atlas[3]=0;
    lamp.fields[0]|=0x01000000;
    // The material programs compare 1-z against a reversed D32 atlas.
    tile.perspective=lamp.kind()==3;
    XMStoreFloat4x4(&tile.vp,matrix*XMMatrixScaling(1,1,-1)*XMMatrixTranslation(0,0,1));
    return true;
}
void drawGeometry(const Geometry& m){
    ID3D11Buffer* vertex[]={m.positions.Get(),m.appearance.Get()};UINT strides[]={12,sizeof(Appearance)},offsets[]={0,0};
    ctx->IASetVertexBuffers(0,2,vertex,strides,offsets);
    ctx->IASetIndexBuffer(m.indices.Get(),DXGI_FORMAT_R16_UINT,0);
    ctx->DrawIndexed(m.size,0,0);
}
void castShadows(const ShadowView (&projections)[4]){
    auto& kit=scene;
    if(!kit.casting)return;
    if(!kit.shadowDepth){
        auto tex=target(kit.atlas,kit.atlas,DXGI_FORMAT_R32_TYPELESS,D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE);
        D3D11_DEPTH_STENCIL_VIEW_DESC ds{};ds.Format=DXGI_FORMAT_D32_FLOAT;ds.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
        dxcheck(device->CreateDepthStencilView(tex.Get(),&ds,&kit.shadowDepth),"player shadow depth");
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=DXGI_FORMAT_R32_FLOAT;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
        sv.Texture2D.MipLevels=1;
        dxcheck(device->CreateShaderResourceView(tex.Get(),&sv,&kit.shadowMap),"player shadow atlas");
    }
    ctx->OMSetRenderTargets(0,nullptr,kit.shadowDepth.Get());
    ctx->OMSetDepthStencilState(reverseZ.Get(),0);
    ctx->ClearDepthStencilView(kit.shadowDepth.Get(),D3D11_CLEAR_DEPTH,0,0);
    ctx->PSSetSamplers(0,1,regular.GetAddressOf());
    ctx->PSSetShader(kit.shadowPixel.Get(),nullptr,0);
    float lightView[67][4]{};
    for(unsigned i=0;i<kit.casting;i++){
        D3D11_VIEWPORT vp{float(i&1)*kit.cell,float(i>>1)*kit.cell,float(kit.cell),float(kit.cell),0,1};
        ctx->RSSetViewports(1,&vp);
        const auto& tile=projections[i];
        ctx->RSSetState(tile.perspective?kit.spotShadowState.Get():kit.shadowState.Get());
        memcpy(lightView,&tile.vp,sizeof(Bind));
        ctx->UpdateSubresource(kit.view.Get(),0,nullptr,lightView,0,0);
        for(auto& m:meshes)if(m.visible&&!m.material.blend&&m.material.layout&&m.material.layout->caster){
            kit.vertex(ctx.Get(),m.material,m.slot);
            ctx->PSSetShaderResources(0,1,colors[m.texture].GetAddressOf());
            drawGeometry(m);
        }
    }
    viewport(2*width,2*height);
    ctx->OMSetRenderTargets(1,hiView.GetAddressOf(),depthView.Get());
}
