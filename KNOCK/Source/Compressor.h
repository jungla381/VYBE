#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace knock {
struct Settings {
    float threshold=-18, ratio=4, attack=10, release=100, knee=6, makeup=0, input=0, output=0, mix=100,
        lookahead=0, sidechainHP=70, link=100, drive=0;
    int mode=0, detector=0;
    bool autoGain=false, autoRelease=false, external=false, bypass=false;
};
inline float dbToAmp(float d) noexcept {return std::pow(10.f,d/20.f);}
inline float ampToDb(float x) noexcept {return 20.f*std::log10(std::max(1.0e-9f,x));}
inline float curve(float db,float threshold,float ratio,float knee) noexcept {
    const float d=db-threshold; const float slope=1.f-1.f/std::max(1.f,ratio);
    if(knee<=0.0001f) return std::max(0.f,d)*slope;
    if(d<=-knee*0.5f)return 0;
    if(d>=knee*0.5f)return d*slope;
    const float q=d+knee*0.5f;return slope*q*q/(2.f*knee);
}
class Engine {
    std::array<std::vector<float>,2> delayed,detectorDelay;
    std::array<float,2> gainDb{{0,0}},rms{{0,0}},hpIn{{0,0}},hpOut{{0,0}};
    size_t pos=0,sz=0; int delay=0; float rate=48000;
public:
    float inPeak=0,outPeak=0,reduction=0;
    int latency() const noexcept {return delay;}
    void prepare(double sr) {
        rate=(float)std::clamp(sr,8000.,384000.);delay=(int)std::ceil(rate*.010f);sz=(size_t)delay+2;
        for(auto& d:delayed)d.assign(sz,0.f);
        for(auto& d:detectorDelay)d.assign(sz,0.f);
        reset();
    }
    void reset() noexcept {
        for(auto& d:delayed)std::fill(d.begin(),d.end(),0);
        for(auto& d:detectorDelay)std::fill(d.begin(),d.end(),0);
        gainDb.fill(0);rms.fill(0);hpIn.fill(0);hpOut.fill(0);pos=0;inPeak=outPeak=reduction=0;
    }
    void process(float* const* main,int channels,int n,const float* const* side,int sideChannels,const Settings& s) noexcept {
        if(sz==0||channels<1||channels>2||n<=0)return;
        const float inputAmp=dbToAmp(s.input), outputAmp=dbToAmp(s.output);
        const float wet=std::clamp(s.mix*.01f,0.f,1.f);
        const float knee = s.knee + (s.mode==2?6.f:s.mode==3?3.f:0.f);
        const float attack=std::max(.01f,s.attack)*(s.mode==1?.5f:s.mode==2?2.f:s.mode==3?1.2f:1.f);
        const float release=std::max(5.f,s.release)*(s.mode==1?.8f:s.mode==2?1.8f:1.f);
        const float a=std::exp(-1000.f/(rate*attack));
        const float r=std::exp(-1000.f/(rate*release));
        const float rmsCoef=std::exp(-1000.f/(rate*(s.mode==2?35.f:12.f)));
        const float hp=std::exp(-6.28318530718f*std::clamp(s.sidechainHP,0.f,rate*.45f)/rate);
        const size_t ahead=(size_t)std::clamp((int)std::round(rate*.001f*s.lookahead),0,delay);
        const float link=std::clamp(s.link*.01f,0.f,1.f);
        const float makeup=dbToAmp(s.makeup+(s.autoGain?std::min(12.f,curve(-12.f,s.threshold,s.ratio,knee)*.65f):0.f));
        const float drive=std::clamp(s.drive/100.f,0.f,1.f);
        const float colour=s.mode==1?.08f:s.mode==2?.025f:0.f;
        inPeak=outPeak=reduction=0.f;
        for(int i=0;i<n;++i) {
            std::array<float,2> levels{{0,0}};
            const auto rd=(pos+sz-(size_t)delay)%sz;
            const auto detRd=(pos+sz-(size_t)delay+ahead)%sz;
            for(int c=0;c<channels;++c) {
                float x=main[c][i];if(!std::isfinite(x))x=0;
                delayed[(size_t)c][pos]=x;
                inPeak=std::max(inPeak,std::abs(x));
                float d=s.external&&side&&sideChannels>0?side[std::min(c,sideChannels-1)][i]:x;
                if(!std::isfinite(d))d=0.f;
                d*=inputAmp;
                const float f=hp*(hpOut[(size_t)c]+d-hpIn[(size_t)c]);
                hpIn[(size_t)c]=d;hpOut[(size_t)c]=std::abs(f)<1.0e-20f?0.f:f;
                d=s.sidechainHP>0.1f?f:d;
                const float sq=d*d;
                rms[(size_t)c]=rmsCoef*rms[(size_t)c]+(1-rmsCoef)*sq;
                const float peak=std::abs(d);
                detectorDelay[(size_t)c][pos]=s.detector==1||s.mode==2?std::sqrt(std::max(0.f,rms[(size_t)c])):peak;
                levels[(size_t)c]=detectorDelay[(size_t)c][detRd];
            }
            const float maxLevel=std::max(levels[0],channels==2?levels[1]:levels[0]);
            for(int c=0;c<channels;++c) {
                const float lev=levels[(size_t)c]*(1.f-link)+maxLevel*link;
                const float target=curve(ampToDb(lev),s.threshold,s.ratio,knee);
                const float rel=s.autoRelease?std::exp(-1000.f/(rate*release*(1.f+gainDb[(size_t)c]*.05f))):r;
                const float coef=target>gainDb[(size_t)c]?a:rel;
                auto& g=gainDb[(size_t)c]; g=coef*g+(1.f-coef)*target;
                if(g<1.0e-12f)g=0;
                const float dry=delayed[(size_t)c][rd];
                float signal=dry*inputAmp*dbToAmp(-g)*makeup;
                const float tone=std::min(1.f,drive+colour);
                if(tone>0.f){const float gain=1.f+3.f*tone;const float shaped=std::tanh(signal*gain)/std::tanh(gain);signal=signal*(1.f-tone)+shaped*tone;}
                const float y=s.bypass?dry:(dry*(1.f-wet)+signal*wet)*outputAmp;
                main[c][i]=std::isfinite(y)?y:0.f;
                outPeak=std::max(outPeak,std::abs(main[c][i]));
                reduction=std::max(reduction,g);
            }
            pos=(pos+1)%sz;
        }
    }
};
}
