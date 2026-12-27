// pl106 预览使用独立的相机坐标。所有位置均来自 MOD3 模型空间。
cbuffer Settings:register(b0) {
    float4 spin;   // cos yaw, sin yaw, cos pitch, sin pitch
    float4 lens;   // xy scale, 1/f, pivot y
    float4 frame;  // offset xy, pivot z, material (HDR: -1 minus spotlight contrast)
    float4 info;   // width / height, view, pixel step, effect clock (HDR resolve: exposure reduction)
};
Texture2D baseTex:register(t0);
Texture2D<float> depthMap:register(t1);
Texture2D normalTex:register(t2);
Texture2D surfaceTex:register(t3);
Texture2D glowTex:register(t4);
Texture2D matcapTex:register(t5);
Texture2D opacityTex:register(t6);
SamplerState linearSampler:register(s0);
SamplerComparisonState cmp:register(s1);
struct Joint {float4 x;float4 y;float4 z;};
cbuffer Bones:register(b1){Joint bone[256];};
struct Vertex{
    float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD;
    uint4 i0:BLENDINDICES0;uint4 i1:BLENDINDICES1;
    uint4 w0:BLENDWEIGHT0;uint4 w1:BLENDWEIGHT1;
};
// Deform after the game's shape key vertex update. Share skinning between depth and color.
void pose(inout Vertex v){
    float inv=1./max(1.,dot(float4(v.w0+v.w1),float4(1,1,1,1)));
    float4 x=0,y=0,z=0;
    [unroll]for(uint j=0;j<4;++j){
        Joint a=bone[v.i0[j]];
        float w=v.w0[j]*inv;
        x+=a.x*w;y+=a.y*w;z+=a.z*w;
        if(v.w1[j]){
            Joint b=bone[v.i1[j]];w=v.w1[j]*inv;
            x+=b.x*w;y+=b.y*w;z+=b.z*w;
        }
    }
    float4 p=float4(v.p,1);
    v.p=float3(dot(x,p),dot(y,p),dot(z,p));
    v.n=float3(dot(x.xyz,v.n),dot(y.xyz,v.n),dot(z.xyz,v.n));
}
struct Fragment{float4 p:SV_Position;float3 n:NORMAL;float2 uv:TEXCOORD;float3 light:TEXCOORD1;float3 eye:TEXCOORD2;};
struct Full{float4 p:SV_Position;float2 uv:TEXCOORD;};
float3 turn(float3 v){
    float3 a=float3(spin.x*v.x+spin.y*v.z,v.y,-spin.y*v.x+spin.x*v.z);
    return float3(a.x,spin.z*a.y-spin.w*a.z,spin.w*a.y+spin.z*a.z);
}
float3 lightSpace(float3 p){
    float3 z=normalize(float3(-.32,.66,.84));
    float3 x=normalize(cross(float3(0,1,0),z)),y=cross(z,x);
    return float3(dot(p,x)/96.,dot(p,y)/125.,.5-dot(p,z)/360.);
}
Fragment ModelVS(Vertex v){
    pose(v);
    Fragment o;
    float3 p=turn(v.p-float3(0,lens.w,frame.z));
    float w=1-p.z*lens.z;
    o.p=float4(p.xy*lens.xy+frame.xy*w,(w-p.z/320.)*.5,w);
    o.uv=v.uv;
    o.n=turn(v.n);o.eye=p;
    o.light=lightSpace(v.p)*float3(.5,-.5,1)+float3(.5,.5,0);
    return o;
}
Full DepthVS(Vertex v){
    pose(v);
    Full o;o.p=float4(lightSpace(v.p),1);o.uv=v.uv;return o;
}
// UV_Pack must stay in register 5, matching the original skinned vertex programs.
struct Caster {
    float4 p:SV_Position;float3 w:WorldPosition;float4 n:WorldNormal;
    float4 t:WorldTangent;float4 b:WorldBiNormal;float4 uv:UV_Pack;
};
void CasterPS(Caster v){clip(baseTex.Sample(linearSampler,v.uv.xy).a-.45);}
void DepthPS(Full v){clip(baseTex.Sample(linearSampler,v.uv).a-.42);}
float occlude(float3 p){
    float2 s=float2(.31,.19);
    float sum=0;
    [unroll]for(int i=0;i<16;++i){
        sum+=depthMap.SampleCmpLevelZero(cmp,p.xy+s*(.00165*sqrt(float(i)+.5)),p.z-.00058);
        s=float2(-.7374*s.x-.6755*s.y,.6755*s.x-.7374*s.y);
    }
    return 1.-sum/16.;
}
float4 ModelPS(Fragment v):SV_Target{
    float4 tex=baseTex.SampleBias(linearSampler,v.uv,-.35);
    uint key=(uint)frame.w,kind=key&7, maps=key>>3;
    clip(tex.a-((maps&512)?.08:.42));
    float3 n=normalize(v.n);
    if(n.z<0&&kind!=4)n=-n;
    if(maps&1){
        // Obtain a tangent basis from the actual deformed surface, including mirrored UV islands.
        float3 dx=ddx(v.eye),dy=ddy(v.eye);
        float2 du=ddx(v.uv),dv=ddy(v.uv);
        float3 x=cross(dy,n),y=cross(n,dx);
        float3 tangent=x*du.x+y*dv.x,bitangent=x*du.y+y*dv.y;
        float2 nm=(normalTex.Sample(linearSampler,v.uv).rg*2.-1.)*float2(.58,-.58);
        float scale=rsqrt(max(1e-12,max(dot(tangent,tangent),dot(bitangent,bitangent))));
        n=normalize(n+scale*(tangent*nm.x+bitangent*nm.y));
    }
    float3 l=normalize(float3(-.39,.55,.85));
    float d=dot(n,l),s=smoothstep(-.46,.72,d);
    float rim=pow(1.-saturate(n.z),3.5)*saturate(.6+.32*n.y+.2*n.x);
    float spec=saturate(dot(n,normalize(l+float3(0,0,1))));
    float3 rgb=tex.rgb;
    if(kind==1||kind==4){
        rgb*=float3(1.75,1.70,1.705)*(1.-(kind==4?.095:.16)*(1-s));
        rgb+=float3(.034,.032,.034)*rim;
    }else if(kind==2){
        rgb*=lerp(float3(1.15,1.16,1.24),float3(1.735,1.70,1.726),s);
        rgb+=float3(.08,.09,.115)*rim+.047*pow(spec,36.);
    }else{
        rgb*=lerp(float3(.64,.64,.73),float3(1.015,.984,.997),s);
        rgb+=float3(.14,.16,.21)*rim+float3(1.,.91,.78)*pow(spec,kind==3?44.:32.)*(kind==3?.3:.073);
        if(kind==3)rgb*=float3(.93,.90,.86);
    }
    rgb*=1.-float3(1.,1.04,.8)*occlude(v.light)*(kind==4?.126:.20);
    float2 surface=float2(.65,0);
    if(maps&2){
        surface=surfaceTex.Sample(linearSampler,v.uv).rg;
        float h=pow(spec,lerp(96.,18.,surface.r));
        rgb+=h*(.03+.12*surface.g)*float3(1,.94,.87);
    }
    if(maps&8){
        float3 coat=max(0.,matcapTex.Sample(linearSampler,.5+float2(.49,-.49)*n.xy).rgb);
        float metal=saturate(surface.g*1.4);
        float sun=pow(saturate(dot(n,normalize(float3(-.72,.45,.53)))),22.);
        float shade=saturate(.18+max(coat.r,max(coat.g,coat.b))*2.8+.65*s);
        rgb*=.51+.45*shade;
        rgb+=min(coat,.85)*(.24+.88*metal);
        rgb+=sun*float3(.61,.42,.31)*(.19+metal);
    }
    if((maps&4096)&&kind==2)rgb=rgb*float3(1.17,1.12,1.13)+.03;
    float alpha=1.;
    float t=info.w;
    if(maps&16)alpha=saturate(opacityTex.Sample(linearSampler,v.uv).r*1.12);
    if(maps&4){
        float3 emit=glowTex.Sample(linearSampler,v.uv).rgb;
        if(maps&32){
            float ripple=.5+.5*cos(6.2831853*(emit.r*3.-t*.5));
            rgb=lerp(float3(.18,.15,.47),float3(.32,.88,1),saturate(emit.b+.5*ripple));
            alpha*=.66+.22*ripple;
        }else if(maps&64){
            float pulse=.5+.5*cos(6.2831853*(emit.b-t*.75));
            rgb=float3(.26,.56,1)+float3(.35,.39,.26)*pulse;
            alpha=saturate(emit.g*(.52+1.13*pulse));
        }else if(maps&1024){
            rgb=float3(.12,.38,.77)+float3(.23,.46,.24)*emit.g;
            alpha*=.56;
        }else if(maps&2048){
            rgb=float3(.39,.65,1);alpha*=.28;
        }else rgb+=emit*emit*.34;
    }
    if(maps&128){rgb=lerp(float3(.13,.09,.41),float3(.29,.68,.96),tex.g);alpha*=tex.a;}
    if(maps&256)rgb+=tex.rgb*.6;
    return float4(rgb,alpha);
}
Full SkyVS(uint i:SV_VertexID){
    Full o;o.uv=float2((i<<1)&2,i&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),1,1);return o;
}
float noise(float2 p){
    float3 v=frac(float3(p.xyx)*float3(.109,.183,.1299));
    v+=dot(v,v.yzx+33.33);return frac((v.x+v.y)*v.z);
}
float4 SkyPS(Full v):SV_Target{
    float2 uv=v.uv-.5;uv.x*=info.x;
    float2 st=uv/min(1.,info.x);float r=length(st);
    float3 col=lerp(float3(.226,.366,.433),float3(.048,.123,.176),smoothstep(.05,.66,length(uv*float2(.94,1.16))));
    float2 cell=floor(uv*16.);
    float2 q=frac(uv*16.)-.12-.76*float2(noise(cell),noise(cell+3));
    float a=noise(cell+7);
    float star=saturate(1-length(q)*24);
    if(a>.95)star+=saturate(1-abs(q.x)*88-abs(q.y)*8)+saturate(1-abs(q.y)*88-abs(q.x)*12);
    col+=star*a*float3(.72,.69,.54);
    float theta=atan2(st.y,st.x+1e-7)*.15915494;
    float2 t=abs(frac(theta*float2(240,12)+.5)-.5);
    float k=abs(frac(theta*48+.5)-.5);
    float dial=max(1-abs(r-.475)*780,1-abs(r-.429)*950);
    if(r>.434&&r<(k<.07?.461:.446))dial=max(dial,1.-t.x*8);
    dial=max(dial,1.-abs(r-.475)*63.-t.y*25.);
    if(info.w<0.){
        // A cool blue-grey field behind pale hair, with a brighter edge
        // and restrained blue degree marks, matching the Hub's paper ink.
        float vignette=smoothstep(.18,.68,length(st*float2(.94,1.1)));
        float3 paper=lerp(float3(.653,.749,.894),float3(.941,.96,.994),vignette);
        paper+=.055*st.y+.024*st.x;
        paper+=star*a*.22;
        float dots=1.-length(float2((r-.475)*290.,t.y*41.));
        float compass=saturate(max(dial,dots));
        paper=lerp(paper,float3(.17,.34,.76),compass*.52);
        // Convert only the sky colour for the existing scene resolve. Sky
        // alpha stays zero so it cannot feed the emitter/glare pass.
        if(frame.w<0.){
            float3 inverseKnee=pow(saturate((paper-.042)/.943),1./.900);
            paper=-log(max(.003,1.-inverseKnee))/float3(.344,.324,.347);
        }
        return float4(paper,0);
    }
    col=lerp(col,float3(.88,.72,.44),saturate(dial)*.46);
    return float4(frame.w<0?pow(abs(col),1.62)*4.0:col,0);
}
// Harvest only bright material pixels and scatter their light in screen space.
// Apply the same exposure to model radiance before bloom and resolve.
// Sky pixels have zero coverage. The blurred light is already exposed.
float3 exposed(float4 sample){
    return sample.rgb*(1.-info.w*saturate(sample.a));
}
// Keep sky stars and the dial out of the glare buffer.
float4 LuminousPS(Full v):SV_Target{
    float2 pixel=info.z*float2(1./info.x,1.);
    float3 radiance=0;
    [unroll]for(int i=0;i<4;++i)[unroll]for(int j=0;j<4;++j){
        float2 uv=v.uv+pixel*(float2(i,j)-1.5);
        float4 sample=baseTex.SampleLevel(linearSampler,clamp(uv,.5*pixel,1.-.5*pixel),0);
        float3 rgb=clamp(exposed(sample),0.,25.);
        float intensity=max(rgb.r,max(rgb.g,rgb.b));
        float soft=smoothstep(2.4,7.2,intensity)*saturate(sample.a*16.);
        // Under strong spots scatter only energy above the knee. Preserve the
        // colour ratio and let the first unit above the threshold enter gradually.
        float excess=max(intensity-4.,0.);
        float weight=excess*excess/((excess+1.)*max(intensity,1.));
        radiance+=rgb*lerp(soft,weight*saturate(sample.a),saturate(-frame.w-1.));
    }
    return float4(radiance*(1./16.),1);
}
float4 ScatterPS(Full v):SV_Target{
    float2 delta=frame.xy;
    float3 c=baseTex.SampleLevel(linearSampler,v.uv,0).rgb*.227027;
    float2 uv1=delta*1.384615,uv2=delta*3.230769;
    c+=(baseTex.SampleLevel(linearSampler,v.uv-uv1,0).rgb+baseTex.SampleLevel(linearSampler,v.uv+uv1,0).rgb)*.316216;
    c+=(baseTex.SampleLevel(linearSampler,v.uv-uv2,0).rgb+baseTex.SampleLevel(linearSampler,v.uv+uv2,0).rgb)*.070270;
    return float4(c,1.);
}
float3 studioDisplay(float3 hdr){
    return .042+.943*pow(saturate(1.-exp(-hdr*float3(.344,.324,.347))),.900);
}
// The sampled lights drive the material shaders before the main camera's
// display transform. Use one neutral response for all three channels, with
// a gradual shoulder and no crop-dependent exposure or display-space tint.
float3 sceneDisplay(float3 hdr){
    float3 mapped=sqrt(saturate(1.-exp(-hdr*(.07+.0175*hdr))));
    // Ease very bright reflections towards white without bleaching saturated
    // emitters that have no energy in one or more channels.
    float peak=max(hdr.r,max(hdr.g,hdr.b));
    float floorChannel=min(hdr.r,min(hdr.g,hdr.b));
    float white=.4*smoothstep(8.,21.,peak)*saturate(.5*floorChannel);
    return .042+.943*lerp(mapped,1.,white);
}
// Keep the mirror's HDR highlights distinct before the display transfer
// flattens them. Scale RGB together so a saturated emitter can stay vivid.
float3 modelShoulder(float3 rgb,float y,float coverage,float knee,float ceiling){
    float span=ceiling-knee;
    float d=max(y-knee,0.);
    // k + d*span/(d+span) meets the original line with unit slope at k.
    float gain=(knee+span*d/(d+span))/max(y,knee);
    return rgb*lerp(1.,gain,coverage);
}
float4 QuadPS(Full v):SV_Target{
    float4 source=baseTex.SampleLevel(linearSampler,v.uv,0);
    float3 color=source.rgb;
    if(frame.w<0){
        float3 glare=normalTex.SampleLevel(linearSampler,v.uv,0).rgb;
        float contrast=saturate(-frame.w-1.);
        float peak=max(glare.x,max(glare.y,glare.z));
        float chroma=peak-min(glare.x,min(glare.y,glare.z));
        float scatter=.12+.242*smoothstep(1.6,4.,peak)+.36*smoothstep(.235,1.18,chroma);
        float coverage=saturate(source.a);
        float3 halo=lerp(scatter,.28,contrast)*glare;
        // Rein in broad white glare on the model before it veils the fabric.
        // Leave coloured halos and scatter over the sky alone.
        halo=modelShoulder(halo,min(halo.x,min(halo.y,halo.z)),coverage,.45,.95);
        float3 hdr=max(exposed(source)+halo,0.);
        float y=dot(hdr,float3(.2126,.7152,.0722));
        hdr=min(modelShoulder(hdr,y,coverage,lerp(4.,5.,contrast),11.5),40.);
        float3 encoded=studioDisplay(hdr);
        // Soft display-space toe and shoulder. Maintain cool shadows and retain
        // the chroma of thin coloured layers against bright neighbouring channels.
        float3 v=255.*encoded;
        float3 shadow=smoothstep(12.,75.,v)*(1.-smoothstep(65.,177.,v));
        float3 mid=smoothstep(46.,127.,v)*(1.-smoothstep(175.,255.,v));
        float3 sat=smoothstep(.15,.62,max(hdr.x,max(hdr.y,hdr.z))-hdr)*(1.-smoothstep(.12,1.1,hdr));
        float3 balance=float3(14.,11.,1.)*mid+float3(0.,0.,6.)*shadow
            +float3(-3.,-2.,2.)*(1.-smoothstep(15.,64.,v))-float3(9.,7.65,.9)*sat;
        float3 soft=saturate(encoded+balance*(saturate(source.a*16.)/255.));
        // Both sky themes have zero coverage and use the studio curve.
        return float4(lerp(soft,sceneDisplay(hdr),contrast*saturate(source.a)),1.);
    }
    // A low intensity highlight halo, restricted to bright model pixels.
    float2 pixel=info.z*float2(1./info.x,1.);
    float3 bloom=0;
    float2 dir=float2(1,0);
    [unroll]for(int i=0;i<8;++i){
        float2 uv=saturate(v.uv+pixel*dir*(1.6+float(i%2)*2.1));
        float4 p=baseTex.SampleLevel(linearSampler,clamp(uv,pixel,1.-pixel),0);
        bloom+=p.rgb*p.a*smoothstep(.79,1.,dot(p.rgb,float3(.23,.59,.18)));
        dir=float2(dir.x-dir.y,dir.x+dir.y)*.7071068;
    }
    return float4(color+.009*bloom,1);
}
