#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <cstdio>
int main(int argc,char**argv){
 juce::ScopedJuceInitialiser_GUI gui;
 if(argc!=2)return 2;
 juce::VST3PluginFormat format;juce::OwnedArray<juce::PluginDescription> types;format.findAllTypesForFile(types,argv[1]);if(types.isEmpty())return 3;
 for(double sr:{44100.,48000.,96000.}){
  juce::String err;auto p=format.createInstanceFromDescription(*types[0],sr,512,err);if(!p){std::puts(err.toRawUTF8());return 4;}
  p->setPlayConfigDetails(2,2,sr,512);p->prepareToPlay(sr,512);
  juce::AudioBuffer<float> b(2,512);juce::MidiBuffer midi;double phase=0;float peak=0;
  for(int j=0;j<int(sr*2/512);j++){for(int i=0;i<512;i++){phase+=2*juce::MathConstants<double>::pi*223/sr;float v=.3f*float(std::sin(phase));b.setSample(0,i,v);b.setSample(1,i,v);}p->processBlock(b,midi);for(int c=0;c<2;c++)for(int i=0;i<512;i++){float v=b.getSample(c,i);if(!std::isfinite(v))return 5;peak=std::max(peak,std::abs(v));}}
  if(peak<.00001f||peak>20)return 6;
  juce::MemoryBlock state;p->getStateInformation(state);if(state.getSize()==0)return 7;p->setStateInformation(state.getData(),int(state.getSize()));
  if(sr==44100&&p->hasEditor()){for(int i=0;i<2;i++){std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditorIfNeeded());if(!editor)return 8;}}
  p->releaseResources();std::printf("PASS %.0f Hz; peak %f\n",sr,peak);
 }
 return 0;
}
