#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace pulse {
constexpr int nodeCount=17;
using Curve=std::array<float,nodeCount>;
inline constexpr double pi=3.14159265358979323846;
struct Preset { const char* name; float sustain, release, shape, floor; int mode; float depth; };
inline constexpr std::array<Preset,20> presets{{
    {"Tight Kick",.05f,.24f,1.3f,0.f,0,100.f},
    {"Soft Duck",.02f,.55f,.8f,.3f,0,75.f},
    {"Hard Duck",.15f,.60f,2.1f,0.f,0,100.f},
    {"Deep Pump",.10f,.85f,1.6f,0.f,0,100.f},
    {"Smooth Pump",.01f,.75f,.6f,.05f,0,85.f},
    {"Short Kick",.01f,.16f,1.0f,.03f,0,100.f},
    {"Long Kick",.25f,.76f,1.2f,0.f,0,100.f},
    {"EDM Pump",.04f,.93f,2.4f,0.f,0,100.f},
    {"House Groove",.10f,.60f,.9f,.08f,0,85.f},
    {"Techno Drive",.12f,.64f,1.5f,.05f,0,95.f},
    {"Trap 808",.08f,.50f,1.1f,0.f,2,100.f},
    {"Drill 808",.04f,.33f,1.4f,0.f,2,100.f},
    {"Reggaeton Bass",.06f,.46f,.9f,.08f,2,90.f},
    {"Hip Hop Groove",.02f,.40f,1.2f,.15f,0,85.f},
    {"Drum and Bass",.01f,.21f,1.8f,0.f,2,90.f},
    {"Gentle Duck",.01f,.30f,.7f,.5f,0,60.f},
    {"Sub Bass Focus",.08f,.55f,1.5f,0.f,0,100.f},
    {"Rhythmic Gate",.50f,.56f,1.0f,0.f,0,100.f},
    {"Synth Pulse",.22f,.48f,1.3f,.1f,0,100.f},
    {"Creative Stutter",.30f,.36f,2.0f,.04f,0,100.f}
}};
inline float clamp01(float x) { return std::clamp(x,0.f,1.f); }
inline Curve getCurve (int index) {
    const auto& p = presets[(size_t) std::clamp(index,0,(int)presets.size()-1)];
    Curve v{};
    for(int i=0;i<nodeCount;++i) {
        float t = (float)i/(nodeCount-1);
        if (index==19) t=std::fmod(t*3.f,1.f);
        if (index==18) t=1.f-std::abs(2.f*t-1.f);
        float x = clamp01((t-p.sustain)/std::max(.01f,p.release-p.sustain));
        v[(size_t)i] = p.floor+(1.f-p.floor)*std::pow(x,p.shape);
    }
    v.back()=1.f;
    return v;
}
inline double wrap(double phase) { return phase-std::floor(phase); }
inline float curveValue(const Curve& c, double phase) {
    const float p=(float)std::clamp(phase,0.0,1.0)*(nodeCount-1);
    const int i=std::clamp((int)p,0,nodeCount-2);
    return c[(size_t)i]+(p-i)*(c[(size_t)i+1]-c[(size_t)i]);
}
inline float ampDb(float db) { return std::pow(10.f,db*.05f); }
inline float onePole(double sr,float ms) {
    return (float)(1.-std::exp(-1./(std::max(1.0,sr)*std::max(.0001,(double)ms*.001))));
}
inline float filterCoef(double sr, float hz) {
    return (float)(1.-std::exp(-2.*pi*std::clamp((double)hz,5.0,sr*.45)/sr));
}
struct GainProcessor {
    float gain=1.f;
    std::array<float,2> lpLow{}, lpHigh{};
    void reset(){gain=1.f;lpLow={};lpHigh={};}
    void setTarget(float target,float attack,float release) {
        target=clamp01(target);
        gain+=(target-gain)*(target<gain?attack:release);
    }
    float process(int ch, float sample,float mix,int band,float lowCoef,float highCoef,
                  float lowDepth,float midDepth,float highDepth) {
        // Complementary first-order splits: recombine exactly at equal gain.
        auto idx=(size_t)std::clamp(ch,0,1);
        lpLow[idx]+=lowCoef*(sample-lpLow[idx]);
        lpHigh[idx]+=highCoef*(sample-lpHigh[idx]);
        float lo=lpLow[idx],mid=lpHigh[idx]-lo,hi=sample-lpHigh[idx];
        float g=1.f+(gain-1.f)*mix;
        if(band==1)return lo*g+mid+hi;
        if(band==2)return lo*(1.f+(g-1.f)*lowDepth)+mid*(1.f+(g-1.f)*midDepth)+hi*(1.f+(g-1.f)*highDepth);
        return sample*g;
    }
};
}
