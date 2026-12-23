#include "PulseDSP.h"
#include <iostream>
#include <cstdlib>
static void check(bool b,const char* s){if(!b){std::cerr<<"FAIL "<<s<<'\n';std::exit(1);}}
int main(){
 using namespace pulse;
 for(int k=0;k<20;++k){auto c=getCurve(k);for(int j=0;j<=100;++j){float g=curveValue(c,j/100.);check(g>=0&&g<=1&&std::isfinite(g),"curve bounds");}}
 check(curveValue(getCurve(0),0)<.01f,"duck start");
 check(curveValue(getCurve(0),1)>.99f,"duck end");
 check(wrap(-.25)==.75,"negative phase wrap");
 GainProcessor p;for(int i=0;i<10000;++i)p.setTarget(0,onePole(48000,1),onePole(48000,5));
 check(p.gain<.01f,"gain reduction");
 for(int i=0;i<10000;++i){float x=std::sin(i*.1f);float y=p.process(0,x,0,2,filterCoef(48000,120),filterCoef(48000,2000),1,1,1);check(std::abs(x-y)<1e-5,"complementary split bypass");}
 check(std::abs(p.process(0,1,1,0,.1,.2,1,1,1))<.01,"full-band duck");
 for(int i=0;i<10000;++i)p.setTarget(1,onePole(48000,1),onePole(48000,5));
 check(p.gain>.99f,"release");
 std::cout<<"PULSE DSP: all assertions passed\n";
}
