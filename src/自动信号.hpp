#pragma once
#include "信浓表情组合.hpp"
#include "面板方案.hpp"

namespace sks {
inline void deriveSignals(RawFace& raw,const FaceValues& w){
    composeShinano(raw,w);
    for(int side=0;side<2;++side){
        const auto narrow=side?NarrowR:NarrowL,smile=side?SmileR:SmileL;
        if(raw.valid[narrow]&&raw.valid[Open]){
            const float round=w[narrow],jaw=w[Open];
            raw.set(side?FunnelR:FunnelL,round*jaw);
            raw.set(side?PuckerR:PuckerL,round*(1.f-jaw));
        }
        if(raw.valid[smile]&&std::isfinite(raw.detail[side].cheekUp))
            raw.set(side?MinorSmileR:MinorSmileL,w[smile]*faceWeight(raw.detail[side].cheekUp,.025f,.27f));
    }
}
// Scale independent, normalized automatic signals after decomposition. A
// rendered key may have many copies, and none of them owns this multiplier.
constexpr int signalRegion(int ch){
    if((ch>=BrowUpL&&ch<=InnerUpR)||(ch>=BringL&&ch<=BrowSurpR)||
       ch==LiftL||ch==LiftR||ch==InnerDownL||ch==InnerDownR)return GainBrow;
    if((ch>=GazeUp&&ch<=GazeRight)||(ch>=EyeYawPosL&&ch<=EyePitchNegR))return GainGaze;
    if((ch>=SquintL&&ch<=HalfR)||ch==LidLiftL||ch==LidLiftR)return GainEye;
    if((ch>=SmileL&&ch<=FrownR)||ch==DimpleL||ch==DimpleR||ch==MinorSmileL||ch==MinorSmileR)return GainCorner;
    if(ch==Open||(ch>=WideL&&ch<=NarrowR)||(ch>=U&&ch<=PressR)||(ch>=A&&ch<=PurseR)||
       (ch>=UpperLipL&&ch<=RollBottomR)||(ch>=FunnelL&&ch<=PuckerR)||(ch>=LipUp&&ch<=ChinUp))return GainMouth;
    return -1;
}
inline void regionalSignals(const Strengths& values,InputPose& input,const Control& cfg,Weights& inherited){
    if(values==legacyStrengths)return;
    std::array<float,GainCount> gains{};
    for(int i=GainBrow;i<GainCount;++i)gains[i]=float(values[i])/100.f;
    auto& s=input.signals;
    FaceMask explicitRange;
    for(auto& b:cfg.signals)explicitRange.set(b.channel);
    for(int ch=0;ch<SignalCount;ch++)if(input.available[ch]){
        int region=signalRegion(ch);
        if(region<0||gains[region]==1)continue;
        const float limit=upwardChannel(ch)&&!explicitRange[ch]?gazeLimit:1.f;
        s[ch]=std::clamp(s[ch]*gains[region],0.f,limit);
    }
    // Preserve total closure when more/less of it is carried by lid detail.
    if(gains[GainEye]!=1)for(int j=0;j<2;j++){
        if(!input.available[ShutL+j]||!input.available[BlinkL+j]||explicitRange[ShutL+j])continue;
        float remaining=s[BlinkL+j];
        auto consume=[&](int ch,float portion){
            if(!input.available[ch])return;
            s[ch]=std::min(s[ch],remaining/portion);
            remaining=std::max(0.f,remaining-portion*s[ch]);
        };
        consume(JoyL+j,.90f);consume(SquintL+j,.25f);consume(HalfL+j,.19f);
        s[ShutL+j]=remaining;
    }
    // Keep explicit bindings independent even if several ranges share an axis.
    for(auto& [name,ch]:input.automatic){
        int region=signalRegion(ch);
        if(region>=0&&gains[region]!=1)
            if(auto it=inherited.find(name);it!=inherited.end())
                it->second=std::clamp(it->second*gains[region],0.f,1.f);
    }
}
// The corrected domain drives all automatic consumers. Explicit ranges
// were authored against uncorrected measurements, including composite axes.
inline void automaticSignals(RawFace& raw,const RawFace* original,const Profile& profile,
                             const Control& config,InputPose& input,Weights& w){
    RawFace legacy;
    const bool separate=original&&!config.signals.empty();
    if(separate){
        legacy=*original;
        FaceValues old{};
        for(int i=0;i<BrowSurpL;++i)if(legacy.valid[i])
            old[i]=defaultSignalWeight(i,legacy.value[i]);
        for(const auto& b:config.signals)if(b.channel<BrowSurpL&&legacy.valid[b.channel])
            old[b.channel]=faceWeight(legacy.value[b.channel],b.zero,b.full);
        deriveSignals(legacy,old);
    }
    const auto& values=profile.strengths(profile.blinkScope);
    auto normalize=[&](int begin,int end){
        for(int i=begin;i<end;++i)if(raw.valid[i]){
            auto v=defaultSignalWeight(i,raw.value[i]);
            input.signals[i]=(i==BlinkL||i==BlinkR)?blinkResponse(v,values[GainBlink]):v;
        }
        const auto& units=separate?legacy:raw;
        for(const auto& b:config.signals)if(int(b.channel)>=begin&&int(b.channel)<end){
            if(!units.valid[b.channel]){
                raw.valid.reset(b.channel);input.signals[b.channel]=0;continue;
            }
            float weight=faceWeight(units.value[b.channel],b.zero,b.full);
            raw.valid.set(b.channel);
            input.signals[b.channel]=weight;
            if(!config.manual.contains(b.name)){
                w[b.name]=weight;input.automatic[b.name]=int(b.channel);
            }
        }
    };
    normalize(0,BrowSurpL);
    deriveSignals(raw,input.signals);
    normalize(BrowSurpL,SignalCount);
    input.available=raw.valid;
    regionalSignals(values,input,config,w);
}
}
