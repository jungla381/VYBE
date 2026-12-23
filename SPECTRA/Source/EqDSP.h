#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <complex>

namespace spectra {
constexpr double pi = 3.14159265358979323846;
enum Type { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass };
struct Coeff { double b0=1,b1=0,b2=0,a1=0,a2=0; };
inline double dbGain(double d) { return std::pow(10.0,d/20.0); }
inline Coeff makeCoeff(int type,double sr,double hz,double q,double db,bool first=false)
{
    sr=std::max(sr,1000.0); hz=std::clamp(hz,10.0,sr*.475); q=std::clamp(q,.1,40.0);
    const double w=2*pi*hz/sr, c=std::cos(w), s=std::sin(w), a=s/(2*q), A=std::pow(10.0,db/40.0);
    double b0=1,b1=0,b2=0,a0=1,a1=0,a2=0;
    if(first && (type==LowCut || type==HighCut)) {
      double t=std::tan(pi*hz/sr), norm=1/(1+t); a1=(t-1)*norm;
      if(type==LowCut) {b0=norm;b1=-norm;} else {b0=t*norm;b1=b0;}
    } else switch(type) {
      case Bell: b0=1+a*A;b1=-2*c;b2=1-a*A;a0=1+a/A;a1=-2*c;a2=1-a/A;break;
      case LowShelf: {double z=std::sqrt(2*A)*s;
        b0=A*((A+1)-(A-1)*c+z);b1=2*A*((A-1)-(A+1)*c);b2=A*((A+1)-(A-1)*c-z);
        a0=(A+1)+(A-1)*c+z;a1=-2*((A-1)+(A+1)*c);a2=(A+1)+(A-1)*c-z;break;}
      case HighShelf: {double z=std::sqrt(2*A)*s;
        b0=A*((A+1)+(A-1)*c+z);b1=-2*A*((A-1)+(A+1)*c);b2=A*((A+1)+(A-1)*c-z);
        a0=(A+1)-(A-1)*c+z;a1=2*((A-1)-(A+1)*c);a2=(A+1)-(A-1)*c-z;break;}
      case LowCut:b0=(1+c)*.5;b1=-(1+c);b2=b0;a0=1+a;a1=-2*c;a2=1-a;break;
      case HighCut:b0=(1-c)*.5;b1=1-c;b2=b0;a0=1+a;a1=-2*c;a2=1-a;break;
      case Notch:b0=1;b1=-2*c;b2=1;a0=1+a;a1=-2*c;a2=1-a;break;
      case BandPass:b0=a;b1=0;b2=-a;a0=1+a;a1=-2*c;a2=1-a;break;
      default:break;
    }
    return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
inline double response(const Coeff& c,double sr,double hz) {
  const auto z=std::polar(1.0,-2*pi*hz/sr);
  return std::abs((c.b0+c.b1*z+c.b2*z*z)/(1.0+c.a1*z+c.a2*z*z));
}
inline int stages(int type,int slope) { if(type!=LowCut && type!=HighCut) return 1; constexpr int n[]={1,1,2,4,8};return n[std::clamp(slope,0,4)]; }
inline Coeff stageCoeff(int type,double sr,double hz,double q,double db,int slope,int n) {
  int k=stages(type,slope);
  if(k>1) q=1/(2*std::cos(pi*(2*n+1)/(4*k)));
  return makeCoeff(type,sr,hz,q,db,(type==LowCut || type==HighCut)&&slope==0);
}
struct Filter {
  Coeff c; double s1=0,s2=0;
  float run(float x) noexcept {
    const double y=c.b0*x+s1;
    s1=c.b1*x-c.a1*y+s2;s2=c.b2*x-c.a2*y;
    if(!std::isfinite(y) || !std::isfinite(s1)||!std::isfinite(s2)){reset();return 0;}
    return static_cast<float>(y);
  }
  void reset(){s1=s2=0;}
};
struct Params { bool on=false;int type=Bell,slope=1,channel=0;float freq=1000,gain=0,q=.707f;bool dyn=false;float threshold=-24,range=-4,attack=20,release=180;};
struct Band {
  std::array<std::array<Filter,8>,2> filters; Filter detector; float envelope=0,dynamicGain=0; int previousType=-1,previousSlope=-1,previousChannel=-1;
  void reset(){ for(auto& row:filters) for(auto& f:row)f.reset();detector.reset();envelope=dynamicGain=0;previousType=-1; }
  void process(float* left,float* right,int n,double sr,const Params& p) {
    if(!p.on || n<=0){if(previousType!=-1)reset();return;}
    if(previousType!=p.type||previousSlope!=p.slope||previousChannel!=p.channel){reset(); previousType=p.type;previousSlope=p.slope;previousChannel=p.channel;}
    float desired=0;
    if(p.dyn && (p.type<=HighShelf)){
      detector.c=makeCoeff(BandPass,sr,p.freq,p.q,0);
      float peak=0;for(int i=0;i<n;++i){ auto x=left[i]; if(right)x=p.channel==4? (x-right[i])*.5f: p.channel==2?right[i]:p.channel==1?x:(x+right[i])*.5f; peak=std::max(peak,std::abs(detector.run(x))); }
      float alpha=float(std::exp(-n/(sr*.001*std::max(peak>envelope?p.attack:p.release,.1f))));
      envelope=alpha*envelope+(1-alpha)*peak;
      float level=20*std::log10(std::max(envelope,1e-8f));
      desired=p.range * std::clamp((level-p.threshold)/12.f,0.f,1.f);
    }
    // Slow coefficient transitions for continuous automation; dynamic gain is block-rate.
    dynamicGain += .3f*(desired-dynamicGain);
    auto count=stages(p.type,p.slope);
    for(auto& row:filters) for(int j=0;j<count;++j)row[j].c=stageCoeff(p.type,sr,p.freq,p.q,p.gain+dynamicGain,p.slope,j);
    auto apply=[&](float v,int channel){for(int j=0;j<count;++j)v=filters[channel][j].run(v);return v;};
    for(int i=0;i<n;++i){
      if(!right){ if(p.channel!=2&&p.channel!=4)left[i]=apply(left[i],0); }
      else if(p.channel==0){left[i]=apply(left[i],0);right[i]=apply(right[i],1);}
      else if(p.channel==1)left[i]=apply(left[i],0);
      else if(p.channel==2)right[i]=apply(right[i],1);
      else {float m=(left[i]+right[i])*.5f,s=(left[i]-right[i])*.5f;if(p.channel==3)m=apply(m,0);else s=apply(s,1);left[i]=m+s;right[i]=m-s;}
    }
  }
};
}
