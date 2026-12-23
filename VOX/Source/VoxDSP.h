#pragma once
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace vox {
inline float db(float x){return std::pow(10.f,x/20.f);}
inline float level(float x){return 20.f*std::log10(std::max(1e-8f,x));}
inline float clamp(float x,float a,float b){return std::max(a,std::min(b,x));}
inline float coef(double sr,float ms){return std::exp(-1.f/(float(sr)*std::max(.0001f,ms*.001f)));}
struct Band {float hz=1000,gain=0,q=1; int type=0; bool on=true;};
struct Params {
 bool gate=true,noise=false,eq=true,deess=true,comp=true,sat=true,tone=true,parallel=false,air=true,width=false,reverb=false,delay=false,limiter=true,autogain=false;
 float gateThreshold=-55,gateRange=30,gateAttack=4,gateHold=25,gateRelease=100,noiseAmount=20,noiseFloor=-65;
 std::array<Band,8> bands{};
 float deHz=6500,deThreshold=-28,deRange=5,deAttack=2,deRelease=75,deMix=100;
 float threshold=-20,ratio=3,attack=12,release=100,knee=6,makeup=2,compMix=100,compInput=0,compOutput=0,scHz=80;int compType=0;bool autoGain=false,autoRelease=false;
 float drive=3,satTone=50,satAmount=100,satMix=20,satOut=0;int satType=0;
 float body=0,presence=1.5,airGain=2,airHz=9000,airMix=100,parallelMix=15;
 float widthAmount=40,doublerMs=18,detune=4,balance=0,widthMix=25;
 float reverbDecay=1.5,preDelay=20,size=60,diffusion=65,lowCut=180,highCut=7500,damping=55,reverbMix=8;int room=1;
 float delayMs=250,feedback=20,delayLow=180,delayHigh=6500,delayStereo=40,delayMix=8,duck=35;bool pingpong=true;
 float ceiling=-1,limitRelease=60,limitInput=0,output=0,overallMix=100;
};
struct Biquad {
 float b0=1,b1=0,b2=0,a1=0,a2=0;std::array<float,2> z1{},z2{};
 void reset(){z1={};z2={};}
 void configure(double sr,const Band& b){
  if(!b.on){b0=1;b1=b2=a1=a2=0;reset();return;}
  const float w=6.28318530718f*clamp(b.hz,15.f,float(sr*.46))/float(sr), c=std::cos(w),s=std::sin(w),q=clamp(b.q,.1f,20.f),alpha=s/(2*q),A=std::pow(10.f,b.gain/40.f);float n0,n1,n2,d0,d1,d2;
  switch(b.type){
   case 1: {float t=2*std::sqrt(A)*s*.70710678f; n0=A*((A+1)-(A-1)*c+t);n1=2*A*((A-1)-(A+1)*c);n2=A*((A+1)-(A-1)*c-t);d0=(A+1)+(A-1)*c+t;d1=-2*((A-1)+(A+1)*c);d2=(A+1)+(A-1)*c-t;break;}
   case 2: {float t=2*std::sqrt(A)*s*.70710678f;n0=A*((A+1)+(A-1)*c+t);n1=-2*A*((A-1)+(A+1)*c);n2=A*((A+1)+(A-1)*c-t);d0=(A+1)-(A-1)*c+t;d1=2*((A-1)-(A+1)*c);d2=(A+1)-(A-1)*c-t;break;}
   case 3:n0=(1+c)*.5f;n1=-(1+c);n2=n0;d0=1+alpha;d1=-2*c;d2=1-alpha;break;
   case 4:n0=(1-c)*.5f;n1=1-c;n2=n0;d0=1+alpha;d1=-2*c;d2=1-alpha;break;
   case 5:n0=1;n1=-2*c;n2=1;d0=1+alpha;d1=-2*c;d2=1-alpha;break;
   default:n0=1+alpha*A;n1=-2*c;n2=1-alpha*A;d0=1+alpha/A;d1=-2*c;d2=1-alpha/A;break;
  } b0=n0/d0;b1=n1/d0;b2=n2/d0;a1=d1/d0;a2=d2/d0;
 }
 float process(float x,int ch){float y=b0*x+z1[ch];z1[ch]=b1*x-a1*y+z2[ch];z2[ch]=b2*x-a2*y;return std::isfinite(y)?y:0.f;}
};
struct DelayLine {
 std::vector<float> v;size_t pos=0;void prepare(size_t n){v.assign(n,0);pos=0;}void push(float x){v[pos]=x;if(++pos==v.size())pos=0;}
 float get(float delay)const {if(v.empty())return 0;delay=clamp(delay,1,float(v.size()-2));float idx=float(pos)-delay;while(idx<0)idx+=float(v.size());auto i=size_t(idx);float a=idx-i;return (1-a)*v[i]+a*v[(i+1)%v.size()];}
};
struct Analysis {
 double squares=0,low=0,high=0,peak=0,noise=0,mid=0;int64_t count=0,quiet=0;float lp=0,hp=0;double sr=44100;
 void reset(double s){*this={};sr=s;}
 void push(float x){float lpa=1-std::exp(-6.2831853f*250.f/float(sr)),hpa=1-std::exp(-6.2831853f*5000.f/float(sr));lp+=lpa*(x-lp);hp+=hpa*(x-hp);
  if(std::abs(x)<.00316f){noise+=x*x;++quiet;return;}squares+=x*x;low+=lp*lp;high+=(x-hp)*(x-hp);mid+=(hp-lp)*(hp-lp);peak=std::max(peak,double(std::abs(x)));++count;
 }
 float progress()const{return std::min(1.f,float(count/(sr*10.0)));}
 float rmsDb()const{return level(float(std::sqrt(squares/std::max<int64_t>(1,count))));}
 float peakDb()const{return level(float(peak));}
 float lowRatio()const{return float(low/std::max(1e-10,squares));}
 float highRatio()const{return float(high/std::max(1e-10,squares));}
 float noiseDb()const{return level(float(std::sqrt(noise/std::max<int64_t>(1,quiet))));}
};
class Chain {
 double sr=44100;std::array<Biquad,8> filters;std::array<Biquad,2> tonal;std::array<DelayLine,2> dly,dbl,pre;std::array<std::array<DelayLine,4>,2> rv;
 std::array<std::array<float,4>,2> rvLP{};std::array<float,2> deLP{},airLP{},satLP{},delayLP{},delayHP{},revHP{},revLP{},scLP{};
 float gateEnvelope=0,gateGain=1,compEnv=0,compGain=1,deEnv=0,deGain=1,limGain=1;int hold=0;float phase=0;
 float ca=0,cr=0,ga=0,gr=0,dea=0,der=0,lr=0,scCoef=0,deCoef=0,airCoef=0,satCoef=0,delayLC=0,delayHC=0,rvLC=0,rvHC=0;
 static float compReduction(float x,float t,float r,float k){float d=x-t;if(k<=0)return d>0?d*(1/r-1):0;if(d<=-k/2)return 0;if(d>=k/2)return d*(1/r-1);return (1/r-1)*(d+k/2)*(d+k/2)/(2*k);}
 float lpCoef(float hz) const{return 1-std::exp(-6.2831853f*clamp(hz,10,float(sr*.46))/float(sr));}
public:
 float reduction=0,deReduction=0;
 void prepare(double rate){sr=rate;for(int ch=0;ch<2;ch++){dly[ch].prepare(size_t(sr*2.1));dbl[ch].prepare(size_t(sr*.1));pre[ch].prepare(size_t(sr*.3));for(auto& x:rv[ch])x.prepare(size_t(sr*.22));}for(auto& f:filters)f.reset();for(auto& f:tonal)f.reset();gateEnvelope=compEnv=deEnv=0.;gateGain=compGain=deGain=limGain=1;hold=0;phase=0;rvLP={};deLP=airLP=satLP=delayLP=delayHP=revHP=revLP=scLP={};}
 void set(const Params&p){for(int i=0;i<8;i++)filters[i].configure(sr,p.bands[i]);tonal[0].configure(sr,{160,p.body,.8f,1,true});tonal[1].configure(sr,{3200,p.presence,.8f,0,true});
  ca=coef(sr,p.attack*(p.compType==1?.55f:p.compType==2?1.7f:1));cr=coef(sr,p.autoRelease?140.f:p.release*(p.compType==2?1.5f:1));ga=coef(sr,p.gateAttack);gr=coef(sr,p.gateRelease);dea=coef(sr,p.deAttack);der=coef(sr,p.deRelease);lr=coef(sr,p.limitRelease);scCoef=lpCoef(p.scHz);deCoef=lpCoef(p.deHz);airCoef=lpCoef(p.airHz);satCoef=lpCoef(800.f+170.f*p.satTone);delayLC=lpCoef(p.delayLow);delayHC=lpCoef(p.delayHigh);rvLC=lpCoef(p.lowCut);rvHC=lpCoef(p.highCut);}
 void preProcess(float&l,float&r,const Params&p){float peak=std::max(std::abs(l),std::abs(r)); gateEnvelope=std::max(peak,gateEnvelope*.999f);if(level(gateEnvelope)>p.gateThreshold)hold=int(sr*p.gateHold*.001);else if(hold>0)--hold;
  float target=(!p.gate||hold>0||level(gateEnvelope)>p.gateThreshold)?1:db(-p.gateRange);if(p.noise&&level(peak)<p.noiseFloor+7)target*=1-p.noiseAmount*.008f;float c=target>gateGain?ga:gr;gateGain=c*gateGain+(1-c)*target;l*=gateGain;r*=gateGain;}
 void process(float&l,float&r,const Params&p){
  std::array<float,2>x{l,r},high{};for(int ch=0;ch<2;ch++){if(p.eq)for(auto&f:filters)x[ch]=f.process(x[ch],ch);deLP[ch]+=deCoef*(x[ch]-deLP[ch]);high[ch]=x[ch]-deLP[ch];}
  float h=std::max(std::abs(high[0]),std::abs(high[1]));float d=clamp(level(h)-p.deThreshold,0,p.deRange);float dg=db(-d*p.deMix*.01f);deGain=(dg<deGain?dea:der)*deGain+(1-(dg<deGain?dea:der))*dg;deReduction=p.deess?-level(deGain):0;
  if(p.deess)for(int ch=0;ch<2;ch++)x[ch]-=high[ch]*(1-deGain);
  for(int ch=0;ch<2;ch++){x[ch]*=db(p.compInput);scLP[ch]+=scCoef*(x[ch]-scLP[ch]);}
  float detector=std::max(std::abs(x[0]-scLP[0]),std::abs(x[1]-scLP[1]));float ec=detector>compEnv?ca:cr;compEnv=ec*compEnv+(1-ec)*detector;
  float rg=compReduction(level(compEnv),p.threshold,std::max(1.f,p.ratio),p.knee);float target=db(rg),cg=target<compGain?ca:cr;compGain=cg*compGain+(1-cg)*target;reduction=p.comp?-level(compGain):0;
  for(int ch=0;ch<2;ch++){float v=x[ch];if(p.comp){float gain=compGain*db(p.makeup+(p.autoGain?std::max(0.f,-p.threshold)*.2f:0.f));v=v+(v*gain-v)*p.compMix*.01f;}if(p.parallel){float g=db(compReduction(level(compEnv),p.threshold-10,8,3)+6);v+=v*(g-1)*p.parallelMix*.01f;}v*=db(p.compOutput);if(p.sat){float a=db(p.drive),z=v*a;float s=p.satType==1?z/(1+std::abs(z)):p.satType==2?std::atan(z)*.8f:p.satType==4?clamp(z,-.85f,.85f):std::tanh(z);s/=std::max(1.f,a*.55f);satLP[ch]+=satCoef*(s-satLP[ch]);s=(p.satTone*.01f)*s+(1-p.satTone*.01f)*satLP[ch];v+=(s-v)*p.satMix*.01f*p.satAmount*.01f;v*=db(p.satOut);}if(p.tone)for(auto&f:tonal)v=f.process(v,ch);airLP[ch]+=airCoef*(v-airLP[ch]);if(p.air)v+=(v-airLP[ch])*(db(p.airGain)-1)*p.airMix*.01f;x[ch]=v;}
  phase+=float(6.2831853*.4/sr);if(phase>6.2831853f)phase-=6.2831853f;auto original=x;
  for(int ch=0;ch<2;ch++){float mod=std::sin(phase+(ch?3.14159265f:0))*p.detune*.12f;dbl[ch].push(original[ch]);if(p.width){float wet=dbl[1-ch].get(float(sr)*.001f*std::max(2.f,p.doublerMs+mod));float bal=1+(ch?1:-1)*p.balance*.01f;float blend=p.widthMix*.01f*p.widthAmount*.01f; x[ch]=x[ch]*(1-blend*.5f)+wet*blend*.5f*bal;}}
  auto beforeFx=x;std::array<float,2> delayTap{};for(int ch=0;ch<2;ch++)delayTap[ch]=dly[ch].get(float(sr*.001)*p.delayMs*(ch?1+p.delayStereo*.002f:1));
  for(int ch=0;ch<2;ch++){float t=delayTap[ch];delayHP[ch]+=delayLC*(t-delayHP[ch]);t-=delayHP[ch];delayLP[ch]+=delayHC*(t-delayLP[ch]);t=delayLP[ch];float src=p.pingpong?delayTap[1-ch]:t;dly[ch].push((p.delay?beforeFx[ch]:0)+clamp(p.feedback*.01f,0,.92f)*src*(p.delay?1:0));if(p.delay)x[ch]+=t*p.delayMix*.01f/(1+p.duck*.1f*std::abs(beforeFx[ch]));
   pre[ch].push(p.reverb?beforeFx[ch]:0);float in=pre[ch].get(float(sr*.001)*p.preDelay);float sum=0;for(int k=0;k<4;k++){float m[4]={.0297f,.0371f,.0411f,.0437f};float len=m[k]*(.5f+p.size*.018f)*(p.room==0?.75f:p.room==2?1.3f:1.f)*(ch?1.07f:1);float t0=rv[ch][k].get(float(sr)*len);rvLP[ch][k]+=(1-p.damping*.0095f)*(t0-rvLP[ch][k]);float fb=std::pow(.001f,len/std::max(.1f,p.reverbDecay));rv[ch][k].push(in*(.5f+p.diffusion*.005f)+rvLP[ch][k]*fb);sum+=t0*.25f;}revHP[ch]+=rvLC*(sum-revHP[ch]);sum-=revHP[ch];revLP[ch]+=rvHC*(sum-revLP[ch]);if(p.reverb)x[ch]+=revLP[ch]*p.reverbMix*.01f;
  }
  float maxv=std::max(std::abs(x[0]),std::abs(x[1]))*db(p.limitInput);float lg=std::min(1.f,db(p.ceiling)/std::max(1e-8f,maxv));limGain=lg<limGain?lg:lr*limGain+(1-lr)*lg;
  l=x[0]*(p.limiter?limGain*db(p.limitInput):1)*db(p.output);r=x[1]*(p.limiter?limGain*db(p.limitInput):1)*db(p.output);
  if(!std::isfinite(l))l=0;if(!std::isfinite(r))r=0;
 }
};
}
