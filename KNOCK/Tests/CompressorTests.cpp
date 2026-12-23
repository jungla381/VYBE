#include "Compressor.h"
#include <iostream>
#include <vector>
#include <cmath>
static int errors=0;
static void check(bool b,const char* msg){if(!b){std::cerr<<"FAIL: "<<msg<<"\n";++errors;}else std::cout<<"OK: "<<msg<<"\n";}
int main(){
  using namespace knock;
  check(std::abs(curve(0,-20,4,0)-15)<.001f,"4:1 compression curve");
  check(curve(-30,-20,4,0)==0,"below threshold unaffected");
  check(std::abs(curve(-20,-20,4,8)-.75f)<.001f,"soft knee at threshold");
  for(double sr:{44100.,48000.,96000.,192000.}){
    Engine e;e.prepare(sr);Settings s;s.threshold=-20;s.ratio=4;s.attack=.1;s.release=100;s.knee=0;s.sidechainHP=0;
    int n=(int)sr;std::vector<float> l(n,.5f),r(n,.5f);float* p[]{l.data(),r.data()};
    e.process(p,2,n,nullptr,0,s);
    check(std::isfinite(l.back())&&l.back()<.3f&&l.back()>.1f,"steady compression");
    check(std::abs(l.back()-r.back())<1.e-6f,"stereo link");
    e.reset();s.ratio=1;s.mix=100;std::fill(l.begin(),l.end(),0);l[0]=.6f;
    float* mono[]{l.data()};e.process(mono,1,n,nullptr,0,s);
    check(std::abs(l[(size_t)e.latency()]-.6f)<1.e-5f,"reported latency and unity");
    e.reset();s.ratio=8;s.external=true;std::vector<float> sc(n,.9f);const float* scp[]{sc.data()};
    std::fill(l.begin(),l.end(),.3f);e.process(mono,1,n,scp,1,s);
    check(l.back()<.1f,"external sidechain triggers gain reduction");
    e.reset();s.bypass=true;std::fill(l.begin(),l.end(),0);l[0]=.7f;e.process(mono,1,n,scp,1,s);
    check(std::abs(l[(size_t)e.latency()]-.7f)<1.e-5f,"bypass retains compensation");
  }
  std::cout<<errors<<" errors\n";return errors?1:0;
}
