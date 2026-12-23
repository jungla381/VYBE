#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "EqDSP.h"

namespace {
constexpr int bandCount=24;
juce::String id(int i,const char* suffix){return "b"+juce::String(i+1)+suffix;}
struct Preset{const char* name;float lowcut,body,air,focus,focusGain;};
constexpr Preset presets[]={
 {"Studio Vocal",75,-2,2,3000,1.5},{"Vocal Cleanup",90,-4,0,3500,-1},{"Male Vocals",65,-2,1.5,2800,1.5},
 {"Female Vocals",95,-1.5,2,4500,1},{"Modern Trap",95,-3,3,2200,2},{"UK Drill",90,-2,2,1800,3},
 {"Reggaeton Lead",100,-2,3,3200,2},{"Pop Vocals",75,-2,2,3500,1.5},{"Rock Vocals",85,-3,0,1800,3},
 {"Remove Mud",35,-5,0,350, -2},{"Remove Harshness",35,0,0,5500,-4},{"Vocal Air",65,-1,5,2800,1},
 {"Vocal Presence",65,-2,1,3000,3},{"Deep Voice",45,2,0,1200,1},{"Bright Voice",85,-2, -2,4100,-3},
 {"Smooth R&B",70,-2,1,2500,1},{"Guitar Clean",90,-2,0,2000,2},{"Acoustic Guitar",70,-3,3,4000,1},
 {"808 EQ",20,2,-3,100,2},{"Kick Punch",25,0,1,70,3},{"Snare Presence",80,-2,2,2500,3},
 {"Drum Bus",30,-1,1,3500,1},{"Bass Control",25,1,-1,220,-2},{"Mastering Clean",20,-.5f,.5f,400,-.5f},
 {"Transparent Master",20,0,.5f,3000,.5f}
};
constexpr auto black=0xff12151b, panel=0xff1d242f, teal=0xff41e6cb, violet=0xffb89bff, fg=0xffe6ecf4;
juce::AudioProcessorValueTreeState::ParameterLayout layout(){
 using namespace juce; AudioProcessorValueTreeState::ParameterLayout p;
 auto fl=[&](String i,String name,float lo,float hi,float d,float step=.1f,float skew=1.f){p.add(std::make_unique<AudioParameterFloat>(ParameterID{i,1},name,NormalisableRange<float>(lo,hi,step,skew),d));};
 auto ch=[&](String i,String name,StringArray opts,int d){p.add(std::make_unique<AudioParameterChoice>(ParameterID{i,1},name,opts,d));};
 auto bo=[&](String i,String name,bool d){p.add(std::make_unique<AudioParameterBool>(ParameterID{i,1},name,d));};
 fl("in","Input",-24,24,0); fl("out","Output",-24,24,0);fl("mix","Mix",0,100,100);bo("bypass","Bypass",false);bo("autogain","Auto Gain",false);
 for(int i=0;i<bandCount;++i){
  auto name="Band "+String(i+1)+" ";
  bo(id(i,"on"),name+"Enabled",false);
  ch(id(i,"type"),name+"Type",{"Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch","Band Pass"},0);
  fl(id(i,"freq"),name+"Frequency",10,30000,1000,1,.25f);
  fl(id(i,"gain"),name+"Gain",-30,30,0);
  fl(id(i,"q"),name+"Q",.1f,40,.707f,.001f,.25f);
  ch(id(i,"slope"),name+"Slope",{"6","12","24","48","96"},1);
  ch(id(i,"channel"),name+"Channel",{"Stereo","Left","Right","Mid","Side"},0);
  bo(id(i,"dynamic"),name+"Dynamic",false);
  fl(id(i,"threshold"),name+"Threshold",-60,0,-24);fl(id(i,"range"),name+"Dynamic Range",-24,24,-4);
  fl(id(i,"attack"),name+"Attack",.1f,500,20,.1f,.3f);fl(id(i,"release"),name+"Release",10,5000,180,1,.3f);
 }
 return p;
}
}

class Processor final:public juce::AudioProcessor{
public:
 juce::UndoManager undo;
 juce::AudioProcessorValueTreeState apvts;
 std::atomic<float> inputPeak{0},outputPeak{0};std::atomic<int> solo{-1};
 std::array<std::atomic<float>,bandCount> dynGain{};
 juce::AbstractFifo spectrumFifo{8192};
 std::array<float,8192> specInput{},specOutput{};
 Processor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),apvts(*this,&undo,"SPECTRA",layout()) {
    for(int i=0;i<bandCount;++i){auto& a=raw[i];a={get(id(i,"on")),get(id(i,"type")),get(id(i,"freq")),get(id(i,"gain")),get(id(i,"q")),get(id(i,"slope")),get(id(i,"channel")),get(id(i,"dynamic")),get(id(i,"threshold")),get(id(i,"range")),get(id(i,"attack")),get(id(i,"release"))};dynGain[i].store(0);}
    in=get("in");out=get("out");mix=get("mix");bypass=get("bypass");autoGain=get("autogain");
    for(int i=0;i<bandCount;++i) bands[i].reset();
    other=apvts.copyState();
 }
 std::atomic<float>* get(const juce::String& s){return apvts.getRawParameterValue(s);}
 spectra::Params params(int i) const{
   const auto& a=raw[i];spectra::Params p; p.on=a.on->load()>.5f;p.type=int(a.type->load());p.freq=a.freq->load();p.gain=a.gain->load();p.q=a.q->load();p.slope=int(a.slope->load());p.channel=int(a.channel->load());p.dyn=a.dyn->load()>.5f;p.threshold=a.threshold->load();p.range=a.range->load();p.attack=a.attack->load();p.release=a.release->load();return p;
 }
 void set(const juce::String& name,float value){
  if(auto* p=apvts.getParameter(name)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();}
 }
 void loadPreset(int index) {
  if(index<0||index>=getNumPrograms())return; program=index;
  for(int i=0;i<bandCount;++i){set(id(i,"on"),0);set(id(i,"dynamic"),0);set(id(i,"channel"),0);set(id(i,"q"),.707f);set(id(i,"slope"),1);}
  auto band=[&](int i,int t,float f,float gain,float q){set(id(i,"type"),float(t));set(id(i,"freq"),f);set(id(i,"gain"),gain);set(id(i,"q"),q);set(id(i,"on"),1);};
  const auto& p=presets[index];
  band(0,spectra::LowCut,p.lowcut,0,.707f);band(1,spectra::Bell,260,p.body,1);band(2,spectra::HighShelf,9500,p.air,.707f);band(3,spectra::Bell,p.focus,p.focusGain,1.3f);
 }
 void swapAB(){auto temp=apvts.copyState();apvts.replaceState(other);other=temp;slotB=!slotB;}
 bool slotB=false;
 void prepareToPlay(double rate,int block) override {sr=rate;dry.setSize(std::max(2,getTotalNumOutputChannels()),std::max(1,block));for(auto& b:bands)b.reset();soloFilters={};wetGain=1;spectrumFifo.reset();}
 void releaseResources()override{}
 bool isBusesLayoutSupported(const BusesLayout& l)const override {auto o=l.getMainOutputChannelSet();return (o==juce::AudioChannelSet::mono()||o==juce::AudioChannelSet::stereo())&&o==l.getMainInputChannelSet();}
 void processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer&)override{
  juce::ScopedNoDenormals no;
  int channels=buffer.getNumChannels(),n=buffer.getNumSamples();if(channels<1||n<1)return;
  auto* l=buffer.getWritePointer(0);auto* r=channels>1?buffer.getWritePointer(1):nullptr;
  const float gi=float(spectra::dbGain(in->load())),go=float(spectra::dbGain(out->load())),wet=mix->load()/100.f;
  const bool bypassed=bypass->load()>.5f; const double rate=sr.load();
  float ip=0,op=0;
  auto fifo=spectrumFifo.write(n);int total=fifo.blockSize1+fifo.blockSize2;
  auto fifoIndex=[&](int k){return k<fifo.blockSize1?fifo.startIndex1+k:fifo.startIndex2+k-fifo.blockSize1;};
  for(int i=0;i<n;++i){ip=std::max(ip,std::max(std::abs(l[i]),r?std::abs(r[i]):0));if(i<total)specInput[fifoIndex(i)]=r?.5f*(l[i]+r[i]):l[i];}
  if(!bypassed&&dry.getNumSamples()>0){
    int step=dry.getNumSamples();
    for(int o=0;o<n;o+=step){
      int count=std::min(n-o,step);auto* d0=dry.getWritePointer(0);auto* d1=dry.getWritePointer(1);
      float before=0,after=0;
      for(int j=0;j<count;++j){d0[j]=l[o+j];l[o+j]*=gi;if(r){d1[j]=r[o+j];r[o+j]*=gi;}before+=std::abs(l[o+j])+(r?std::abs(r[o+j]):0);}
      int s=solo.load();
      if(s>=0&&s<bandCount){
        auto p=params(s);auto c=spectra::makeCoeff(spectra::BandPass,rate,p.freq,p.q,0);for(auto& f:soloFilters)f.c=c;for(int j=0;j<count;++j){l[o+j]=soloFilters[0].run(l[o+j]);if(r)r[o+j]=soloFilters[1].run(r[o+j]);}
      } else {
        for(int i=0;i<bandCount;++i){auto p=params(i);bands[i].process(l+o,r?r+o:nullptr,count,rate,p);dynGain[i].store(bands[i].dynamicGain);}
      }
      for(int j=0;j<count;++j)after+=std::abs(l[o+j])+(r?std::abs(r[o+j]):0);
      float target=autoGain->load()>.5f&&before>.0001f&&after>.0001f?juce::jlimit(.25f,4.f,before/after):1;
      float smoothing=float(1-std::exp(-1/(rate*.2)));
      for(int j=0;j<count;++j){wetGain+=(target-wetGain)*smoothing;l[o+j]=d0[j]*(1-wet)+l[o+j]*(wet*go*wetGain);if(r)r[o+j]=d1[j]*(1-wet)+r[o+j]*(wet*go*wetGain);}
    }
  }
  for(int i=0;i<n;++i){if(!std::isfinite(l[i]))l[i]=0;if(r&&!std::isfinite(r[i]))r[i]=0;op=std::max(op,std::max(std::abs(l[i]),r?std::abs(r[i]):0));if(i<total)specOutput[fifoIndex(i)]=r?.5f*(l[i]+r[i]):l[i];}
  inputPeak.store(std::max(inputPeak.load(),ip));outputPeak.store(std::max(outputPeak.load(),op));
 }
 const juce::String getName()const override{return "SPECTRA";}
 bool acceptsMidi()const override{return false;}bool producesMidi()const override{return false;}bool isMidiEffect()const override{return false;}
 double getTailLengthSeconds()const override{return .1;}
 bool hasEditor()const override{return true;}juce::AudioProcessorEditor* createEditor()override;
 int getNumPrograms()override{return int(sizeof(presets)/sizeof(*presets));}
 int getCurrentProgram()override{return program;}
 void setCurrentProgram(int p)override{loadPreset(p);}
 const juce::String getProgramName(int i)override{return i>=0&&i<getNumPrograms()?presets[i].name:"";}
 void changeProgramName(int,const juce::String&)override{}
 void getStateInformation(juce::MemoryBlock& b)override{auto state=apvts.copyState();state.setProperty("selectedPreset",program,nullptr);auto xml=state.createXml();if(xml)copyXmlToBinary(*xml,b);}
 void setStateInformation(const void* data,int n)override{auto xml=getXmlFromBinary(data,n);if(xml&&xml->hasTagName(apvts.state.getType())){auto state=juce::ValueTree::fromXml(*xml);program=juce::jlimit(0,getNumPrograms()-1,int(state.getProperty("selectedPreset",0)));apvts.replaceState(state);}}
 double sampleRate() const{return sr.load();}
private:
 struct Raw{std::atomic<float> *on,*type,*freq,*gain,*q,*slope,*channel,*dyn,*threshold,*range,*attack,*release;};
 std::array<Raw,bandCount> raw{};
 std::array<spectra::Band,bandCount> bands{};
 std::array<spectra::Filter,2> soloFilters{};
 std::atomic<float> *in,*out,*mix,*bypass,*autoGain;
 juce::AudioBuffer<float> dry;float wetGain=1; std::atomic<double> sr{48000};int program=0;juce::ValueTree other;
};

class Plot final:public juce::Component,private juce::Timer{
public:
 Plot(Processor& p,std::function<void(int)> callback):proc(p),select(std::move(callback)){inSpectrum.fill(-100);outSpectrum.fill(-100);startTimerHz(24);}
 ~Plot() override{stopTimer();}
 int current=0;bool autoNodes=true;float inputMeter=0,outputMeter=0;
 void paint(juce::Graphics& g)override{
  auto area=getLocalBounds().toFloat().reduced(12);g.setColour(juce::Colour(panel));g.fillRoundedRectangle(getLocalBounds().toFloat(),10);
  auto gridColour=juce::Colour(0xff384353);g.setColour(gridColour);g.setFont(11);
  for(float f:{20.f,50.f,100.f,200.f,500.f,1000.f,2000.f,5000.f,10000.f,20000.f}){auto x=xFor(f);g.drawVerticalLine(int(x),area.getY(),area.getBottom()-14);g.drawText(f>=1000?juce::String(f/1000,0)+"k":juce::String(f,0),int(x)-17,int(area.getBottom()-14),34,14,juce::Justification::centred);}
  for(float db:{-30.f,-18.f,-6.f,0.f,6.f,18.f,30.f}){auto y=yFor(db);g.setColour(db==0?juce::Colour(0xff657183):gridColour);g.drawHorizontalLine(int(y),area.getX(),area.getRight());g.setColour(juce::Colour(fg).withAlpha(.5f));g.drawText(juce::String(db,0),int(area.getX()),int(y-12),28,12,juce::Justification::left);}
  plotSpectrum(g,inSpectrum,juce::Colour(violet).withAlpha(.6f));plotSpectrum(g,outSpectrum,juce::Colour(teal).withAlpha(.7f));
  juce::Path curve;float last=0;
  for(int i=0;i<=200;++i){
   float x=area.getX()+area.getWidth()*i/200.f;float f=fFor(x);double db=0;
   for(int b=0;b<bandCount;++b){auto p=proc.params(b);if(!p.on)continue;
     int count=spectra::stages(p.type,p.slope);for(int j=0;j<count;++j)db+=20*std::log10(std::max(spectra::response(spectra::stageCoeff(p.type,proc.sampleRate(),p.freq,p.q,p.gain+proc.dynGain[b].load(),p.slope,j),proc.sampleRate(),f),1e-8));
   }
   last=yFor(float(db));if(i==0)curve.startNewSubPath(x,last);else curve.lineTo(x,last);
  }
  g.setColour(juce::Colour(teal));g.strokePath(curve,juce::PathStrokeType(2.2f));
  for(int i=0;i<bandCount;++i){auto p=proc.params(i);if(!p.on)continue;float x=xFor(p.freq),y=yFor(p.gain);g.setColour(juce::Colour(i==current?teal:violet));g.fillEllipse(x-8,y-8,16,16);g.setColour(juce::Colour(black));g.setFont(10);g.drawText(juce::String(i+1),int(x-9),int(y-9),18,18,juce::Justification::centred);}
 }
 void mouseDown(const juce::MouseEvent& e)override{int best=-1;float distance=16;for(int i=0;i<bandCount;++i){auto p=proc.params(i);if(!p.on)continue;float d=e.position.getDistanceFrom({xFor(p.freq),yFor(p.gain)});if(d<distance){distance=d;best=i;}}
  if(e.getNumberOfClicks()>=2 && best<0){for(int i=0;i<bandCount;++i){if(!proc.params(i).on){best=i;proc.set(id(i,"on"),1);proc.set(id(i,"freq"),fFor(e.position.x));proc.set(id(i,"gain"),dbFor(e.position.y));break;}}}
  if(best>=0){current=best;select(best);if(e.mods.isPopupMenu()){proc.set(id(current,"on"),0);return;}dragging=true;}
 }
 void mouseDrag(const juce::MouseEvent& e)override{if(dragging){proc.set(id(current,"freq"),fFor(e.position.x));proc.set(id(current,"gain"),dbFor(e.position.y));}}
 void mouseUp(const juce::MouseEvent&)override{dragging=false;}
 void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails& w)override{proc.set(id(current,"q"),juce::jlimit(.1f,40.f,proc.params(current).q*std::exp(w.deltaY))); }
private:
 static constexpr int fftSize=2048;Processor& proc;std::function<void(int)> select;bool dragging=false;
 juce::dsp::FFT fft{11};std::array<float,fftSize> timeIn{},timeOut{},inSpectrum{},outSpectrum{};std::array<float,2*fftSize> work{};int filled=0;
 float xFor(float f)const{auto a=getLocalBounds().toFloat().reduced(12);return a.getX()+a.getWidth()*juce::jlimit(0.f,1.f,std::log(std::max(10.f,f)/10.f)/std::log(2000.f));}
 float fFor(float x)const{auto a=getLocalBounds().toFloat().reduced(12);return 10*std::pow(2000.f,juce::jlimit(0.f,1.f,(x-a.getX())/std::max(1.f,a.getWidth())));}
 float yFor(float db)const{auto a=getLocalBounds().toFloat().reduced(12);return a.getY()+(a.getHeight()-18)*(30-juce::jlimit(-30.f,30.f,db))/60;}
 float dbFor(float y)const{auto a=getLocalBounds().toFloat().reduced(12);return juce::jlimit(-30.f,30.f,30-60*(y-a.getY())/std::max(1.f,a.getHeight()-18));}
 void analyze(const std::array<float,fftSize>& data,std::array<float,fftSize>& spec){work.fill(0);for(int i=0;i<fftSize;++i)work[i]=data[i]*float(.5-.5*std::cos(2*spectra::pi*i/(fftSize-1)));fft.performFrequencyOnlyForwardTransform(work.data());for(int i=0;i<fftSize/2;++i){float d=20*std::log10(std::max(work[i]/(fftSize*.25f),1e-6f));spec[i]=.75f*spec[i]+.25f*d;}}
 void plotSpectrum(juce::Graphics& g,const std::array<float,fftSize>& spec,juce::Colour colour){juce::Path p;bool start=true;for(int b=1;b<fftSize/2;++b){float f=float(proc.sampleRate())*b/fftSize;if(f>20000)break;if(f<10)continue;auto x=xFor(f),y=yFor((juce::jlimit(-100.f,0.f,spec[b])+100)*.6f-30);if(start){p.startNewSubPath(x,y);start=false;}else p.lineTo(x,y);}g.setColour(colour);g.strokePath(p,juce::PathStrokeType(1.f));}
 void timerCallback()override{
  auto read=proc.spectrumFifo.read(proc.spectrumFifo.getNumReady());
  auto visit=[&](int start,int size){for(int k=0;k<size;++k){timeIn[filled]=proc.specInput[start+k];timeOut[filled]=proc.specOutput[start+k];if(++filled==fftSize){analyze(timeIn,inSpectrum);analyze(timeOut,outSpectrum);filled=0;}}};
  visit(read.startIndex1,read.blockSize1);visit(read.startIndex2,read.blockSize2);
  inputMeter=std::max(inputMeter*.85f,proc.inputPeak.exchange(0));outputMeter=std::max(outputMeter*.85f,proc.outputPeak.exchange(0));repaint();if(auto* parent=getParentComponent())parent->repaint(0,0,parent->getWidth(),55);
 }
};
class Editor final:public juce::AudioProcessorEditor{
 using SA=juce::AudioProcessorValueTreeState::SliderAttachment;
 using CA=juce::AudioProcessorValueTreeState::ComboBoxAttachment;
 using BA=juce::AudioProcessorValueTreeState::ButtonAttachment;
 struct Knob {juce::Slider slider;juce::Label label;std::unique_ptr<SA> attachment;};
public:
 explicit Editor(Processor& p):AudioProcessorEditor(p),proc(p),plot(p,[this](int i){band.setSelectedId(i+1,juce::dontSendNotification);choose(i);}){
  setSize(1100,650);setResizable(true,true);setResizeLimits(980,560,1700,1000);
  addAndMakeVisible(plot);
  auto combo=[&](juce::ComboBox& b,const juce::StringArray& items){addAndMakeVisible(b);b.setColour(juce::ComboBox::backgroundColourId,juce::Colour(panel));b.setColour(juce::ComboBox::textColourId,juce::Colour(fg));b.addItemList(items,1);};
  juce::StringArray names;for(int i=0;i<proc.getNumPrograms();++i)names.add(proc.getProgramName(i));
  combo(preset,names);preset.setTextWhenNothingSelected("Factory presets");preset.onChange=[this]{proc.loadPreset(preset.getSelectedItemIndex());};
  juce::StringArray bands;for(int i=1;i<=bandCount;++i)bands.add("Band "+juce::String(i));
  combo(band,bands);band.setSelectedId(1,juce::dontSendNotification);band.onChange=[this]{choose(band.getSelectedId()-1);};
  combo(type,{"Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch","Band Pass"});
  combo(slope,{"6 dB","12 dB","24 dB","48 dB","96 dB"});
  combo(channel,{"Stereo","Left","Right","Mid","Side"});
  for(auto* b:{&on,&dynamic,&soloButton,&bypassButton,&autoButton}){addAndMakeVisible(*b);b->setColour(juce::ToggleButton::textColourId,juce::Colour(fg));b->setColour(juce::ToggleButton::tickColourId,juce::Colour(teal));}
  on.setButtonText("Enabled");dynamic.setButtonText("Dynamic EQ");soloButton.setButtonText("Band Solo");bypassButton.setButtonText("Bypass");autoButton.setButtonText("Auto Gain");
  soloButton.onClick=[this]{proc.solo.store(soloButton.getToggleState()?selected:-1);};
  auto action=[&](juce::TextButton& b,juce::String name,std::function<void()> callback){b.setButtonText(name);addAndMakeVisible(b);b.setColour(juce::TextButton::buttonColourId,juce::Colour(panel));b.setColour(juce::TextButton::textColourOffId,juce::Colour(teal));b.onClick=std::move(callback);};
  action(ab,"A/B",[this]{proc.swapAB();ab.setButtonText(proc.slotB?"B → A":"A → B");});action(undoButton,"Undo",[this]{proc.undo.undo();});action(redoButton,"Redo",[this]{proc.undo.redo();});
  auto makeKnob=[&](Knob& k,juce::String title){
    addAndMakeVisible(k.slider);addAndMakeVisible(k.label);k.label.setText(title,juce::dontSendNotification);k.label.setColour(juce::Label::textColourId,juce::Colour(fg));k.label.setJustificationType(juce::Justification::centred);k.label.setFont(juce::Font(12.f));
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,20);
    k.slider.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(teal));k.slider.setColour(juce::Slider::rotarySliderOutlineColourId,juce::Colour(panel));k.slider.setColour(juce::Slider::thumbColourId,juce::Colour(violet));k.slider.setColour(juce::Slider::textBoxTextColourId,juce::Colour(fg));k.slider.setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
  };
  const char* namesKnob[]={"Frequency","Gain","Q","Threshold","Dynamic range","Attack","Release","Input","Output","Mix"};
  for(int i=0;i<10;++i)makeKnob(knobs[i],namesKnob[i]);
  knobs[0].slider.setTextValueSuffix(" Hz");knobs[1].slider.setTextValueSuffix(" dB");knobs[3].slider.setTextValueSuffix(" dB");knobs[4].slider.setTextValueSuffix(" dB");knobs[5].slider.setTextValueSuffix(" ms");knobs[6].slider.setTextValueSuffix(" ms");knobs[7].slider.setTextValueSuffix(" dB");knobs[8].slider.setTextValueSuffix(" dB");knobs[9].slider.setTextValueSuffix("%");
  knobs[7].attachment=std::make_unique<SA>(proc.apvts,"in",knobs[7].slider);knobs[8].attachment=std::make_unique<SA>(proc.apvts,"out",knobs[8].slider);knobs[9].attachment=std::make_unique<SA>(proc.apvts,"mix",knobs[9].slider);
  bpAttach=std::make_unique<BA>(proc.apvts,"bypass",bypassButton);autoAttach=std::make_unique<BA>(proc.apvts,"autogain",autoButton);
  choose(0);
 }
 ~Editor() override{proc.solo.store(-1);}
 void choose(int i){if(i<0||i>=bandCount)return;selected=i;plot.current=i;
  const char* suffix[]={"freq","gain","q","threshold","range","attack","release"};
  for(int j=0;j<7;++j){knobs[j].attachment.reset();knobs[j].attachment=std::make_unique<SA>(proc.apvts,id(i,suffix[j]),knobs[j].slider);}
  typeAttach.reset();slopeAttach.reset();channelAttach.reset();onAttach.reset();dynAttach.reset();
  typeAttach=std::make_unique<CA>(proc.apvts,id(i,"type"),type);slopeAttach=std::make_unique<CA>(proc.apvts,id(i,"slope"),slope);
  channelAttach=std::make_unique<CA>(proc.apvts,id(i,"channel"),channel);onAttach=std::make_unique<BA>(proc.apvts,id(i,"on"),on);dynAttach=std::make_unique<BA>(proc.apvts,id(i,"dynamic"),dynamic);
  if(soloButton.getToggleState())proc.solo.store(i);plot.repaint();
 }
 void paint(juce::Graphics& g)override{
  g.fillAll(juce::Colour(black));g.setColour(juce::Colour(teal));g.setFont(juce::Font(28.f,juce::Font::bold));g.drawText("SPECTRA",18,4,170,34,juce::Justification::left);
  g.setColour(juce::Colour(violet));g.setFont(juce::Font(12.f));g.drawText("NEXUS STUDIO / DYNAMIC EQ",20,34,230,18,juce::Justification::left);
  auto meter=[&](int x,float value,juce::Colour c,const char* label){g.setColour(juce::Colour(panel));g.fillRoundedRectangle(float(x),32,74.f,7.f,3);g.setColour(c);float norm=juce::jlimit(0.f,1.f,(20.f*std::log10(std::max(value,1e-5f))+60.f)/60.f);g.fillRoundedRectangle(float(x),32,74.f*norm,7.f,3);g.setFont(10);g.drawText(label,x,8,74,20,juce::Justification::centred);};
  meter(getWidth()-176,plot.inputMeter,juce::Colour(violet),"INPUT");meter(getWidth()-88,plot.outputMeter,juce::Colour(teal),"OUTPUT");
  g.setColour(juce::Colour(fg).withAlpha(.65f));g.setFont(12);g.drawText("Double-click to add • Drag to edit • Wheel for Q • Right-click node to disable",18,getHeight()-26,getWidth()-36,20,juce::Justification::centredLeft);
  g.setColour(juce::Colour(panel));g.drawRoundedRectangle(12.f,float(getHeight()-170),float(getWidth()-24),140.f,10,1);
 }
 void resized()override{
  int w=getWidth(),h=getHeight();preset.setBounds(248,13,170,30);ab.setBounds(428,13,62,30);undoButton.setBounds(500,13,64,30);redoButton.setBounds(574,13,64,30);bypassButton.setBounds(646,13,80,30);
  plot.setBounds(12,61,w-24,h-266);
  int y=h-198,x=18;band.setBounds(x,y,94,26);x+=104;type.setBounds(x,y,108,26);x+=116;channel.setBounds(x,y,85,26);x+=92;slope.setBounds(x,y,72,26);x+=84;on.setBounds(x,y,88,26);x+=94;dynamic.setBounds(x,y,105,26);x+=108;soloButton.setBounds(x,y,90,26);x+=92;autoButton.setBounds(x,y,90,26);
  int width=(w-32)/10;for(int i=0;i<10;++i){int left=16+i*width;knobs[i].label.setBounds(left,h-166,width,20);knobs[i].slider.setBounds(left+2,h-142,width-4,106);}
 }
private:
 Processor& proc;Plot plot;int selected=0;
 juce::ComboBox preset,band,type,slope,channel;juce::ToggleButton on,dynamic,soloButton,bypassButton,autoButton;juce::TextButton ab,undoButton,redoButton;
 std::array<Knob,10> knobs;
 std::unique_ptr<CA> typeAttach,slopeAttach,channelAttach;
 std::unique_ptr<BA> onAttach,dynAttach,bpAttach,autoAttach;
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
