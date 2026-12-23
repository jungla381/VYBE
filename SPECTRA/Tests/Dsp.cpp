#include "../Source/EqDSP.h"
#include <iostream>
int main(){
 int failures=0;auto check=[&](bool ok,const char* s){std::cout<<(ok?"PASS ":"FAIL ")<<s<<'\n';failures+=!ok;};
 for(double sr:{44100.,48000.,96000.,192000.}){
   auto p=spectra::makeCoeff(spectra::Bell,sr,1000,1.0,6);check(std::abs(20*std::log10(spectra::response(p,sr,1000))-6)<.01,"Bell gain");
   p=spectra::makeCoeff(spectra::LowCut,sr,1000,.707,0);check(spectra::response(p,sr,50)<.004 && spectra::response(p,sr,10000)>.95,"Low Cut");
   p=spectra::makeCoeff(spectra::HighCut,sr,1000,.707,0);check(spectra::response(p,sr,50)>.95 && spectra::response(p,sr,10000)<.02,"High Cut");
   spectra::Band b; spectra::Params params;params.on=true;params.gain=6;params.freq=1000;params.dyn=true;params.threshold=-40;
   std::array<float,256> x{};for(int j=0;j<20;++j){for(int i=0;i<256;++i)x[i]=.5f*std::sin(2*spectra::pi*1000*(j*256+i)/sr);b.process(x.data(),nullptr,256,sr,params);}
   check(std::all_of(x.begin(),x.end(),[](float f){return std::isfinite(f);})&&b.dynamicGain<-.1,"Dynamic EQ finite and active");
 }
 return failures?1:0;
}
