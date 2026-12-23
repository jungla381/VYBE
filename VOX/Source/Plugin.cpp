#include <map>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "VoxDSP.h"
#include "dsp/VybeEngine.h"
#include "dsp/ScaleEngine.h"
using namespace juce;
namespace {
const Colour bg(0xff11151d),panel(0xff1d2330),teal(0xff40e8cf),violet(0xffb49aff),muted(0xffa3aec2);
struct Spec {String id,name,group,unit;float lo,hi,def;StringArray choices;bool flag=false;};
const StringArray presets{
"Modern Trap Lead","Melodic Trap","Dark Trap","Aggressive Drill","UK Drill","Spanish Drill","Hard Tune","Street Rap","Deep Rap Vocal","Reggaeton Clean","Reggaeton Bright","Latin Urban","Perreo Vocal","Romantic Reggaeton","Urban Main Vocal","Modern Pop","Radio Ready","Emotional Pop","Smooth R&B","Airy R&B","Intimate Vocal","Powerful Pop Vocal","Pop Rock Lead","Emo Rock","Indie Vocal","Rock Grit","Alternative Voice","Robotic Voice","Telephone Vocal","Vintage Voice","Wide Doubles","Backing Vocals","Atmospheric Adlibs","Dark Adlibs","Whisper Vocal","Natural Studio","Soft Correction","Dry Studio Vocal","Live Vocal","Bright Studio Vocal"};
const std::vector<Spec>& specs(){static auto result=[]{
 std::vector<Spec> v;
 auto f=[&](String id,String n,String g,float lo,float hi,float d,String unit=""){v.push_back({id,n,g,unit,lo,hi,d,{},false});};
 auto b=[&](String id,String n,String g,bool d){v.push_back({id,n,g,"",0,1,d?1.f:0.f,{},true});};
 auto c=[&](String id,String n,String g,StringArray names,int i){v.push_back({id,n,g,"",0,float(names.size()-1),float(i),names,false});};
 const String B="BASIC",T="TUNE",E="EQ",D="DYNAMICS",C="COLOR",S="SPACE",O="OUTPUT";
 f("mTune","Tune",B,0,100,50,"%");f("mClean","Clean",B,0,100,50,"%");f("mBody","Body",B,0,100,50,"%");f("mClarity","Clarity",B,0,100,50,"%");f("mDyn","Dynamics",B,0,100,50,"%");f("mColor","Color",B,0,100,50,"%");f("mAir","Air",B,0,100,50,"%");f("mWidth","Width",B,0,100,50,"%");f("mSpace","Space",B,0,100,50,"%");f("overallMix","Intensity",B,0,100,100,"%");f("output","Output",B,-24,18,0,"dB");b("bypass","Bypass",B,false);
 c("style","Auto style",B,{"Auto","Trap / Drill","Latin","Pop / R&B","Rock","Creative"},0);
 b("tune","Pitch correction",T,true);c("key","Key",T,{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"},0);StringArray scales;for(int i=0;i<vybe::ScaleEngine::kNumScales-1;i++)scales.add(vybe::ScaleEngine::scaleName(i));c("scale","Scale",T,scales,4);
 f("retune","Retune",T,0,400,25,"ms");f("humanize","Humanize",T,0,100,25,"%");f("flex","Flex",T,0,100,10,"%");f("amount","Correction",T,0,100,65,"%");f("tracking","Tracking",T,0,100,50,"%");f("formant","Formant",T,-12,12,0,"st");f("transpose","Transpose",T,-24,24,0,"st");f("tuneMix","Tune Mix",T,0,100,100,"%");b("preserve","Preserve formants",T,true);
 b("eq","Corrective EQ",E,true);float freq[]={75,180,350,700,1400,3200,6500,11000};float gain[]={0,-1.2f,-1,0,0,1,0,1};for(int i=0;i<8;i++){String p="eq"+String(i+1);b(p+"on","Band "+String(i+1)+" on",E,true);c(p+"type","Band "+String(i+1)+" type",E,{"Bell","Low shelf","High shelf","Low cut","High cut","Notch"},i==0?3:i==7?2:0);f(p+"hz","B"+String(i+1)+" Frequency",E,20,20000,freq[i],"Hz");f(p+"gain","B"+String(i+1)+" Gain",E,-18,18,gain[i],"dB");f(p+"q","B"+String(i+1)+" Q",E,.15f,18,i==0?.707f:1,"");}
 b("gate","Gate",D,true);f("gateThreshold","Gate Threshold",D,-85,-5,-55,"dB");f("gateRange","Gate Range",D,0,80,30,"dB");f("gateAttack","Gate Attack",D,.1f,100,4,"ms");f("gateHold","Gate Hold",D,0,250,25,"ms");f("gateRelease","Gate Release",D,5,1000,100,"ms");b("noise","Noise attenuation",D,false);f("noiseFloor","Noise threshold",D,-90,-25,-65,"dB");f("noiseAmount","Noise amount",D,0,100,20,"%");
 b("deess","De-esser",D,true);f("deHz","De-ess Frequency",D,2000,12000,6500,"Hz");f("deThreshold","De-ess Threshold",D,-60,0,-28,"dB");f("deRange","De-ess Range",D,0,18,5,"dB");f("deAttack","De-ess Attack",D,.1f,50,2,"ms");f("deRelease","De-ess Release",D,10,500,75,"ms");f("deMix","De-ess Mix",D,0,100,100,"%");
 b("comp","Compressor",D,true);c("compType","Compression style",D,{"Clean","Fast","Optical"},0);f("threshold","Threshold",D,-60,0,-20,"dB");f("ratio","Ratio",D,1,20,3,":1");f("attack","Attack",D,.1f,300,12,"ms");f("release","Release",D,10,2000,100,"ms");f("knee","Knee",D,0,24,6,"dB");f("makeup","Makeup",D,-6,18,2,"dB");f("compInput","Comp Input",D,-18,18,0,"dB");f("compOutput","Comp Output",D,-18,18,0,"dB");f("compMix","Comp Mix",D,0,100,100,"%");f("scHz","Detector HP",D,20,300,80,"Hz");b("autoGain","Auto makeup",D,false);b("autoRelease","Auto release",D,false);b("parallel","Parallel comp",D,false);f("parallelMix","Parallel Mix",D,0,100,15,"%");
 b("sat","Saturation",C,true);c("satType","Color model",C,{"Tape","Tube","Warm","Clean","Hard"},0);f("drive","Drive",C,0,24,3,"dB");f("satTone","Saturation Tone",C,0,100,50,"%");f("satAmount","Saturation Amount",C,0,100,100,"%");f("satMix","Saturation Mix",C,0,100,20,"%");f("satOut","Sat Output",C,-18,18,0,"dB");b("tone","Tonal EQ",C,true);f("body","Low Body",C,-12,12,0,"dB");f("presence","Presence",C,-12,12,1.5f,"dB");b("air","Exciter / Air",C,true);f("airHz","Air Frequency",C,4000,16000,9000,"Hz");f("airGain","Air Gain",C,-6,12,2,"dB");f("airMix","Air Mix",C,0,100,100,"%");
 b("width","Stereo Doubler",S,false);f("widthAmount","Width",S,0,100,40,"%");f("doublerMs","Doubler Delay",S,2,60,18,"ms");f("detune","Modulation depth",S,0,30,4,"");f("balance","Stereo Balance",S,-100,100,0,"%");f("widthMix","Doubler Mix",S,0,100,25,"%");
 b("reverb","Reverb",S,false);c("room","Room Type",S,{"Room","Plate","Hall"},1);f("reverbDecay","Decay",S,.15f,8,1.5f,"s");f("preDelay","Pre-delay",S,0,200,20,"ms");f("size","Size",S,0,100,60,"%");f("diffusion","Diffusion",S,0,100,65,"%");f("lowCut","Reverb Low Cut",S,20,1200,180,"Hz");f("highCut","Reverb High Cut",S,1000,18000,7500,"Hz");f("damping","Damping",S,0,100,55,"%");f("reverbMix","Reverb Mix",S,0,100,8,"%");
 b("delay","Delay",S,false);f("delayMs","Delay Time",S,10,1800,250,"ms");c("delaySync","Sync to BPM",S,{"Free","1/16","1/8","1/4","1/2","Dotted 1/8"},0);f("feedback","Feedback",S,0,90,20,"%");f("delayLow","Delay Low Cut",S,20,1500,180,"Hz");f("delayHigh","Delay High Cut",S,1000,18000,6500,"Hz");f("delayStereo","Stereo Offset",S,0,100,40,"%");f("delayMix","Delay Mix",S,0,100,8,"%");f("duck","Delay Duck",S,0,100,35,"%");b("pingpong","Ping-Pong",S,true);
 b("limiter","Peak limiter",O,true);f("limitInput","Limiter Input",O,-18,18,0,"dB");f("ceiling","Ceiling",O,-12,0,-1,"dB");f("limitRelease","Limiter Release",O,10,500,60,"ms");b("autogain","Output compensation",O,false);
 return v;}();return result;}
AudioProcessorValueTreeState::ParameterLayout layout(){AudioProcessorValueTreeState::ParameterLayout l;for(auto&s:specs()){if(s.flag)l.add(std::make_unique<AudioParameterBool>(ParameterID{s.id,1},s.name,s.def>.5));else if(!s.choices.isEmpty())l.add(std::make_unique<AudioParameterChoice>(ParameterID{s.id,1},s.name,s.choices,int(s.def)));else{NormalisableRange<float> r(s.lo,s.hi,(s.unit=="Hz"?1.f:0.01f));if(s.lo>0&&s.hi/s.lo>100)r.setSkewForCentre(std::sqrt(s.lo*s.hi));l.add(std::make_unique<AudioParameterFloat>(ParameterID{s.id,1},s.name,r,s.def,AudioParameterFloatAttributes().withLabel(s.unit)));}}return l;}
}
class VoxProcessor final : public AudioProcessor,private Timer {
public:
 AudioProcessorValueTreeState state{*this,nullptr,"VOX",layout()};
 std::atomic<float> inputPeak{0},outputPeak{0},gr{0},degr{0},progress{0},note{-1},confidence{0};
 std::array<std::atomic<float>,1024> spectrum{};std::atomic<unsigned> specHead{0};
 std::atomic<bool> analysing{false},requestAnalysis{false},resultReady{false};std::atomic<int> selectedPreset{0};std::atomic<float> rms{-20},peak{-5},low{.1},high{.03},noise{-65};
 std::vector<std::atomic<bool>> locks = std::vector<std::atomic<bool>>(specs().size());
 VoxProcessor():AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true).withOutput("Output",AudioChannelSet::stereo(),true)){for(auto& x:locks)x.store(false);for(auto&x:spectrum)x.store(0);for(auto&s:specs())raw[s.id.toStdString()]=state.getRawParameterValue(s.id);startTimerHz(5);}
 ~VoxProcessor()override{stopTimer();}
 const String getName()const override{return "VOX";} bool acceptsMidi()const override{return false;}bool producesMidi()const override{return false;}bool isMidiEffect()const override{return false;}double getTailLengthSeconds()const override{return 8;}
 int getNumPrograms()override{return presets.size();}int getCurrentProgram()override{return selectedPreset;}const String getProgramName(int i)override{return isPositiveAndBelow(i,presets.size())?presets[i]:"";}void changeProgramName(int,const String&)override{}
 void setCurrentProgram(int i)override{if(isPositiveAndBelow(i,presets.size()))applyPreset(i,false);}
 bool hasEditor()const override{return true;}AudioProcessorEditor* createEditor()override;
 bool isBusesLayoutSupported(const BusesLayout&l)const override{auto a=l.getMainInputChannelSet(),b=l.getMainOutputChannelSet();return a==b&&(a==AudioChannelSet::mono()||a==AudioChannelSet::stereo());}
 void prepareToPlay(double s,int)override{sr=jlimit(8000.0,192000.0,s);engine.prepare(sr,vybe::Mode::natural);chain.prepare(sr);for(auto&d:dry)d.prepare(size_t(sr*.1)+10);ana.reset(sr);setLatencySamples(engine.getLatency());analysing=false;requestAnalysis=false;progress=0;}
 void releaseResources()override{}
 float val(const char* id)const{auto it=raw.find(id);return it==raw.end()?0.f:it->second->load(std::memory_order_relaxed);}
 bool flag(const char* id)const{return val(id)>.5f;}
 void put(const String&id,float v,bool respectLocks=true){auto&p=specs();for(size_t i=0;i<p.size();i++)if(p[i].id==id){if(respectLocks&&locks[i].load())return;if(auto*x=state.getParameter(id))x->setValueNotifyingHost(x->convertTo0to1(jlimit(p[i].lo,p[i].hi,v)));return;}}
 void analyseStart(){requestAnalysis=true;progress=0;analysing=true;}
 void cancelAnalysis(){analysing=false;requestAnalysis=false;progress=0;}
 void getStateInformation(MemoryBlock&b)override{auto v=state.copyState();v.setProperty("selectedPreset",selectedPreset.load(),nullptr);String lockstr;for(auto&x:locks)lockstr+=x.load()?"1":"0";v.setProperty("locks",lockstr,nullptr);if(auto xml=v.createXml())copyXmlToBinary(*xml,b);}
 void setStateInformation(const void*d,int n)override{if(auto xml=getXmlFromBinary(d,n)){auto v=ValueTree::fromXml(*xml);if(v.hasType(state.state.getType())){selectedPreset=jlimit(0,presets.size()-1,int(v.getProperty("selectedPreset",0)));auto st=v.getProperty("locks").toString();for(size_t i=0;i<locks.size();i++)locks[i].store(i<size_t(st.length())&&st[int(i)]=='1');state.replaceState(v);}}}
 void compare(){if(!other.isValid()){other=state.copyState();return;}auto current=state.copyState();state.replaceState(other.createCopy());other=current;}
 void copyAB(){other=state.copyState();}
 void applyPreset(int i,bool adaptive){if(!isPositiveAndBelow(i,presets.size()))return;selectedPreset=i;const int group=i<9?0:i<15?1:i<22?2:i<27?3:4;const float strength[] = {75,67,48,35,55};const float ret[] = {8,16,32,55,24};const float rat[]={4,3.8f,3,2.4f,3.2f};float variant=float((i%5)-2);
  // Reset preset-controlled modules only; retain manual key, scale, locks and output identity.
  for(auto&s:specs())if(s.id!="key"&&s.id!="scale"&&s.id!="style"&&s.id!="bypass")put(s.id,s.def);
  put("amount",strength[group]+variant*4);put("retune",ret[group]+variant*2);put("ratio",rat[group]+variant*.22f);put("threshold",-21.f+variant*1.5f);put("attack",group==0?7+variant:16+variant*2);put("release",90+variant*12);put("drive",group==3?6+variant:3+variant*.6f);put("satMix",group==3?28+variant*3:17+variant*3);put("airGain",group==2?3+variant*.4f:2+variant*.4f);put("presence",1+variant*.35f);put("eq2gain",-1.4f+variant*.25f);put("eq3gain",-1.2f+variant*.2f);
  if(i==6||i==27){put("amount",100);put("retune",0);put("humanize",0);put("flex",0);}if(i==2||i==33){put("airGain",0);put("presence",-1);}if(i==28){put("eq1hz",400);put("eq8type",4);put("eq8hz",3500);put("drive",9);}if(i==29){put("eq1hz",120);put("eq8type",4);put("eq8hz",6800);put("satType",1);}if(i>=30&&i<=34){put("width",1);put("reverb",1);put("delay",1);put("widthMix",35);put("reverbMix",12+variant*2);put("delayMix",8+variant);}if(i==35||i==36||i==37||i==38){put("amount",i==36?30:45);put("retune",45);put("satMix",8);put("ratio",2);put("reverb",0);}if(i==39||i==10||i==19)put("airGain",4.4f);if(group==2&&i!=18){put("reverb",1);put("reverbMix",6+variant);}
  if(adaptive){float r=rms.load(),pk=peak.load(),lo=low.load(),hi=high.load();put("threshold",jlimit(-42.f,-8.f,r-5));put("ratio",jlimit(2.f,6.f,2.7f+(pk-r-10)*.17f));put("makeup",jlimit(0.f,8.f,-18-r*.6f));put("eq2gain",jlimit(-6.f,0.f,-lo*8));put("eq3gain",jlimit(-4.f,0.f,-lo*4));put("airGain",jlimit(0.f,4.f,3.4f-hi*16));put("deRange",jlimit(2.f,9.f,2.f+hi*35));put("deThreshold",jlimit(-50.f,-15.f,r-8));put("gateThreshold",jlimit(-78.f,-38.f,noise.load()+10));put("noiseFloor",jlimit(-85.f,-40.f,noise.load()+4));put("noise",noise.load()>-62?1:0);}
 }
 void processBlock(AudioBuffer<float>&b,MidiBuffer&)override{render(b,false);}void processBlockBypassed(AudioBuffer<float>&b,MidiBuffer&)override{render(b,true);}
private:
 std::map<std::string,std::atomic<float>*,std::less<>> raw;double sr=44100,bpm=120;vybe::VybeEngine engine;vox::Chain chain;vox::Analysis ana;std::array<vox::DelayLine,2>dry;ValueTree other;
 void timerCallback()override{if(resultReady.exchange(false)){int st=int(val("style"));int p=0;switch(st){case 1:p=peak.load()-rms.load()>14?3:0;break;case 2:p=high>.08f?9:10;break;case 3:p=high>.06f?18:19;break;case 4:p=low>.22f?24:22;break;case 5:p=32;break;default:p=high>.1f?18:low>.25f?8:15;break;}applyPreset(p,true);}}
 vox::Params params(){vox::Params p;
 #define F(id) p.id=val(#id)
 #define B(id) p.id=flag(#id)
 B(gate);B(noise);B(eq);B(deess);B(comp);B(sat);B(tone);B(parallel);B(air);B(width);B(reverb);B(delay);B(limiter);B(autogain);B(autoGain);B(autoRelease);B(pingpong);
 F(gateThreshold);F(gateRange);F(gateAttack);F(gateHold);F(gateRelease);F(noiseAmount);F(noiseFloor);F(deHz);F(deThreshold);F(deRange);F(deAttack);F(deRelease);F(deMix);F(threshold);F(ratio);F(attack);F(release);F(knee);F(makeup);F(compMix);F(compInput);F(compOutput);F(scHz);F(compType);F(drive);F(satTone);F(satAmount);F(satMix);F(satOut);F(satType);F(body);F(presence);F(airGain);F(airHz);F(airMix);F(parallelMix);F(widthAmount);F(doublerMs);F(detune);F(balance);F(widthMix);F(reverbDecay);F(preDelay);F(size);F(diffusion);F(lowCut);F(highCut);F(damping);F(reverbMix);F(room);F(delayMs);F(feedback);F(delayLow);F(delayHigh);F(delayStereo);F(delayMix);F(duck);F(ceiling);F(limitRelease);F(limitInput);F(output);F(overallMix);
 #undef F
 #undef B
 static const char* ids[8][5]={{"eq1hz","eq1gain","eq1q","eq1type","eq1on"},
{"eq2hz","eq2gain","eq2q","eq2type","eq2on"},
{"eq3hz","eq3gain","eq3q","eq3type","eq3on"},
{"eq4hz","eq4gain","eq4q","eq4type","eq4on"},
{"eq5hz","eq5gain","eq5q","eq5type","eq5on"},
{"eq6hz","eq6gain","eq6q","eq6type","eq6on"},
{"eq7hz","eq7gain","eq7q","eq7type","eq7on"},
{"eq8hz","eq8gain","eq8q","eq8type","eq8on"}};for(int i=0;i<8;i++){auto a=ids[i];p.bands[i]={val(a[0]),val(a[1]),val(a[2]),int(val(a[3])),flag(a[4])};}
 auto macro=[&](const char* id){return (val(id)-50)*.02f;};p.gateThreshold=jlimit(-85.f,-5.f,p.gateThreshold+macro("mClean")*10);p.body=jlimit(-12.f,12.f,p.body+macro("mBody")*5);p.presence=jlimit(-12.f,12.f,p.presence+macro("mClarity")*5);p.threshold=jlimit(-60.f,0.f,p.threshold-macro("mDyn")*9);p.drive=jlimit(0.f,24.f,p.drive+macro("mColor")*6);p.airGain=jlimit(-6.f,12.f,p.airGain+macro("mAir")*5);p.widthMix=jlimit(0.f,100.f,p.widthMix+macro("mWidth")*40);p.reverbMix=jlimit(0.f,100.f,p.reverbMix+macro("mSpace")*30);p.delayMix=jlimit(0.f,100.f,p.delayMix+macro("mSpace")*15);
 // Positive macro settings activate the corresponding effect; neutral preserves module bypass.
 if(macro("mWidth")>.1f)p.width=true;if(macro("mSpace")>.1f){p.reverb=true;p.delay=true;}int sync=int(val("delaySync"));if(sync>0){const float beats[]={0,.25f,.5f,1,2,.75f};p.delayMs=jlimit(10.f,1800.f,float(60000/bpm)*beats[sync]);}if(p.autogain)p.output=jlimit(-24.f,18.f,p.output+jlimit(-6.f,6.f,-18-rms.load()));return p;}
 void render(AudioBuffer<float>&b,bool bypass){ScopedNoDenormals no;int n=b.getNumSamples(),ch=b.getNumChannels();if(ch<1||n<1)return;if(requestAnalysis.exchange(false)){ana.reset(sr);analysing=true;}if(auto*h=getPlayHead())if(auto pos=h->getPosition())if(auto t=pos->getBpm())bpm=jlimit(30.,400.,*t);
 auto p=params();chain.set(p);vybe::EngineParams ep;ep.correction.retuneMs=val("retune");ep.correction.humanize=val("humanize")*.01f;ep.correction.flex=val("flex")*.01f;ep.correction.amount=jlimit(0.f,1.f,val("amount")*.01f+(val("mTune")-50)*.012f);ep.correction.transpose=val("transpose");ep.correction.scaleMask=vybe::ScaleEngine::maskFor(int(val("key")),int(val("scale")));ep.tracking=val("tracking")*.01f;ep.formant=val("formant");ep.preserveFormants=flag("preserve");ep.mix=flag("tune")?val("tuneMix")*.01f:0;
 const bool off=bypass||flag("bypass");float ip=0,op=0;auto*l=b.getWritePointer(0);auto*r=ch>1?b.getWritePointer(1):nullptr;
 // Fixed-size block scratch keeps the audio thread allocation-free; dry is latency aligned.
 for(int start=0;start<n;start+=256){const int count=jmin(256,n-start);std::array<float,256> wetL{},wetR{},dryL{},dryR{};for(int j=0;j<count;j++){float x=l[start+j],y=r?r[start+j]:x;ip=jmax(ip,std::abs(x),std::abs(y));float m=.5f*(x+y);if(analysing){ana.push(m);if(ana.progress()>=1){rms=ana.rmsDb();peak=ana.peakDb();low=ana.lowRatio();high=ana.highRatio();noise=ana.noiseDb();progress=1;analysing=false;resultReady=true;}}unsigned h=specHead.load(std::memory_order_relaxed);spectrum[h%1024].store(m,std::memory_order_relaxed);specHead.store(h+1,std::memory_order_release);dry[0].push(x);dry[1].push(y);dryL[j]=dry[0].get(float(engine.getLatency()+1));dryR[j]=dry[1].get(float(engine.getLatency()+1));chain.preProcess(x,y,p);wetL[j]=x;wetR[j]=y;}
 engine.process(wetL.data(),wetR.data(),count,ep);for(int j=0;j<engine.getNumFrames();j++){note=engine.getFrame(j).inputMidi;confidence=engine.getFrame(j).clarity;}
 for(int j=0;j<count;j++){float x=wetL[j],y=wetR[j];chain.process(x,y,p);float m=off?0:p.overallMix*.01f;x=dryL[j]+m*(x-dryL[j]);y=dryR[j]+m*(y-dryR[j]);if(!r)x=.5f*(x+y);l[start+j]=x;if(r)r[start+j]=y;op=jmax(op,std::abs(x),std::abs(y));}}
 if(analysing)progress=ana.progress();inputPeak=ip;outputPeak=op;gr=chain.reduction;degr=chain.deReduction;}
};
namespace {
using APVTS=AudioProcessorValueTreeState;
class Control final:public Component {
public:
 Control(VoxProcessor& p_,const Spec& s_,size_t i):p(p_),s(s_),index(i){
   addAndMakeVisible(name);name.setText(s.name,dontSendNotification);name.setJustificationType(Justification::centred);name.setFont(Font(13.f));name.setColour(Label::textColourId,muted);
   addAndMakeVisible(lock);lock.setClickingTogglesState(true);lock.setToggleState(p.locks[index],dontSendNotification);lock.setButtonText("Lock");lock.onClick=[this]{p.locks[index]=lock.getToggleState();};
   if(s.flag){addAndMakeVisible(toggle);toggle.setButtonText("Enabled");bt=std::make_unique<APVTS::ButtonAttachment>(p.state,s.id,toggle);}
   else if(!s.choices.isEmpty()){addAndMakeVisible(choice);choice.addItemList(s.choices,1);ct=std::make_unique<APVTS::ComboBoxAttachment>(p.state,s.id,choice);}
   else{addAndMakeVisible(knob);knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);knob.setTextBoxStyle(Slider::TextBoxBelow,false,78,20);knob.setTextValueSuffix(s.unit.isEmpty()?"":" "+s.unit);knob.setDoubleClickReturnValue(true,s.def);st=std::make_unique<APVTS::SliderAttachment>(p.state,s.id,knob);}
 }
 void resized()override{auto r=getLocalBounds().reduced(5);name.setBounds(r.removeFromTop(20));lock.setBounds(r.removeFromBottom(19).withSizeKeepingCentre(55,19));if(s.flag)toggle.setBounds(r.withSizeKeepingCentre(jmin(95,r.getWidth()),28));else if(!s.choices.isEmpty())choice.setBounds(r.withSizeKeepingCentre(r.getWidth(),28));else knob.setBounds(r);}
 void paint(Graphics&g)override{g.setColour(panel);g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(3),8);}
 void refresh(){lock.setToggleState(p.locks[index],dontSendNotification);}
private:
 VoxProcessor& p;const Spec&s;size_t index;Label name;TextButton lock;ToggleButton toggle;ComboBox choice;Slider knob;
 std::unique_ptr<APVTS::ButtonAttachment> bt;std::unique_ptr<APVTS::ComboBoxAttachment> ct;std::unique_ptr<APVTS::SliderAttachment> st;
};
class Spectrum final:public Component{
public:explicit Spectrum(VoxProcessor&x):p(x){}
 void paint(Graphics&g)override{auto r=getLocalBounds().toFloat().reduced(12);g.setColour(panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),8);g.setColour(muted);g.setFont(11);g.drawText("LIVE INPUT SPECTRUM",r.removeFromTop(16).toNearestInt(),Justification::centredLeft);for(float f:{20.f,100.f,500.f,1000.f,5000.f,10000.f,20000.f}){float x=r.getX()+r.getWidth()*std::log(f/20.f)/std::log(1000.f);g.setColour(muted.withAlpha(.15f));g.drawVerticalLine(int(x),r.getY(),r.getBottom());}
 unsigned h=p.specHead.load(std::memory_order_acquire);for(unsigned i=0;i<1024;i++)data[i]=p.spectrum[(h+i)%1024].load()*float(.5-.5*std::cos(6.2831853*i/1023));std::fill(data.begin()+1024,data.end(),0.f);fft.performFrequencyOnlyForwardTransform(data.data());Path trace;for(int i=1;i<512;i++){float f=float(i*p.getSampleRate()/1024.0);if(f<20||f>20000)continue;float x=r.getX()+r.getWidth()*std::log(f/20)/std::log(1000.f);float d=jlimit(-85.f,0.f,Decibels::gainToDecibels(data[i]/256.f,-85.f));float y=r.getBottom()-r.getHeight()*(d+85)/85;if(trace.isEmpty())trace.startNewSubPath(x,y);else trace.lineTo(x,y);}g.setColour(teal);g.strokePath(trace,PathStrokeType(1.5f));}
private:VoxProcessor&p;dsp::FFT fft{10};std::array<float,2048>data{};
};
}
class VoxEditor final:public AudioProcessorEditor,private Timer {
public:
 VoxEditor(VoxProcessor&x):AudioProcessorEditor(x),p(x),graph(x){
  look.setColour(Slider::rotarySliderFillColourId,teal);look.setColour(Slider::rotarySliderOutlineColourId,Colour(0xff333d50));look.setColour(Slider::thumbColourId,Colours::white);look.setColour(Slider::textBoxTextColourId,Colours::white);look.setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);look.setColour(ComboBox::backgroundColourId,panel);look.setColour(ComboBox::outlineColourId,Colour(0xff465068));look.setColour(TextButton::buttonColourId,panel);look.setColour(TextButton::buttonOnColourId,Colour(0xff2e746c));look.setColour(ToggleButton::tickColourId,teal);setLookAndFeel(&look);
  title.setText("VOX  /  NEXUS STUDIO",dontSendNotification);title.setFont(Font(25.f,Font::bold));title.setColour(Label::textColourId,teal);addAndMakeVisible(title);
  preset.addItemList(presets,1);preset.setSelectedId(p.selectedPreset.load()+1,dontSendNotification);preset.onChange=[this]{p.applyPreset(preset.getSelectedItemIndex(),false);};addAndMakeVisible(preset);
  autoButton.setButtonText("AUTO MIX · 10s");autoButton.onClick=[this]{p.analyseStart();};addAndMakeVisible(autoButton);cancel.setButtonText("Cancel");cancel.onClick=[this]{p.cancelAnalysis();};addAndMakeVisible(cancel);
  ab.setButtonText("A / B");ab.onClick=[this]{p.compare();};addAndMakeVisible(ab);copy.setButtonText("Copy A → B");copy.onClick=[this]{p.copyAB();};addAndMakeVisible(copy);
  original.setButtonText("Original");original.setClickingTogglesState(true);addAndMakeVisible(original);originalAttach=std::make_unique<APVTS::ButtonAttachment>(p.state,"bypass",original);
  pages.addItemList({"BASIC","TUNE","EQ","DYNAMICS","COLOR","SPACE","OUTPUT"},1);pages.setSelectedId(1,dontSendNotification);pages.onChange=[this]{rebuild();};addAndMakeVisible(pages);
  status.setColour(Label::textColourId,muted);status.setFont(Font(13.f));addAndMakeVisible(status);addAndMakeVisible(graph);viewport.setViewedComponent(&body,false);viewport.setScrollBarsShown(true,false);addAndMakeVisible(viewport);
  setResizable(true,true);setResizeLimits(1050,580,1600,1050);setSize(1280,820);rebuild();startTimerHz(20);
 }
 ~VoxEditor()override{stopTimer();viewport.setViewedComponent(nullptr,false);controls.clear();setLookAndFeel(nullptr);}
 void paint(Graphics&g)override{g.fillAll(bg);auto draw=[&](Rectangle<int> r,float gain,Colour c){g.setColour(panel);g.fillRoundedRectangle(r.toFloat(),3);g.setColour(c);g.fillRoundedRectangle(r.withWidth(int(r.getWidth()*jlimit(0.f,1.f,(Decibels::gainToDecibels(gain,-60.f)+60)/60))).toFloat(),3);};int x=getWidth()-246;g.setColour(muted);g.setFont(11);g.drawText("IN",x,65,23,14,Justification::centredLeft);g.drawText("OUT",x,83,27,14,Justification::centredLeft);draw({x+29,68,200,7},p.inputPeak.load(),teal);draw({x+29,86,200,7},p.outputPeak.load(),violet);}
 void resized()override{auto r=getLocalBounds().reduced(14);auto header=r.removeFromTop(40);title.setBounds(header.removeFromLeft(310));preset.setBounds(header.removeFromLeft(230).reduced(3));autoButton.setBounds(header.removeFromLeft(140).reduced(3));cancel.setBounds(header.removeFromLeft(65).reduced(3));ab.setBounds(header.removeFromLeft(58).reduced(3));copy.setBounds(header.removeFromLeft(90).reduced(3));original.setBounds(header.removeFromLeft(90).reduced(3));auto row=r.removeFromTop(45);pages.setBounds(row.removeFromLeft(170).reduced(3));status.setBounds(row.withTrimmedRight(245));r.removeFromTop(8);bool show=pages.getText()=="EQ";graph.setVisible(show);if(show){graph.setBounds(r.removeFromTop(180));r.removeFromTop(8);}viewport.setBounds(r);layoutControls();}
private:
 VoxProcessor&p;LookAndFeel_V4 look;Label title,status;ComboBox preset,pages;TextButton autoButton,cancel,ab,copy,original;Spectrum graph;Component body;Viewport viewport;std::vector<std::unique_ptr<Control>>controls;std::unique_ptr<APVTS::ButtonAttachment>originalAttach;
 void rebuild(){controls.clear();auto page=pages.getText();auto&ss=specs();for(size_t i=0;i<ss.size();i++)if(ss[i].group==page){auto c=std::make_unique<Control>(p,ss[i],i);body.addAndMakeVisible(*c);controls.push_back(std::move(c));}viewport.setViewPosition(0,0);resized();}
 void layoutControls(){int w=jmax(1,viewport.getWidth()-18),cols=jmax(4,w/125),cell=w/cols;int rows=(int(controls.size())+cols-1)/cols;body.setSize(w,jmax(viewport.getHeight(),rows*126));for(size_t i=0;i<controls.size();i++)controls[i]->setBounds(int(i)%cols*cell,int(i)/cols*126,cell,126);}
 void timerCallback()override{preset.setSelectedId(p.selectedPreset.load()+1,dontSendNotification);for(auto&c:controls)c->refresh();String text=p.analysing.load()?"Analyzing voice… "+String(int(p.progress.load()*100))+"%":p.progress.load()>=1?"Adaptive settings applied":"Play a vocal passage, then select Auto Mix";text+="   |   GR "+String(p.gr.load(),1)+" dB   ·   De-ess "+String(p.degr.load(),1)+" dB";if(p.note.load()>=0)text+="   ·   MIDI "+String(p.note.load(),1);status.setText(text,dontSendNotification);if(graph.isVisible())graph.repaint();repaint();}
};
AudioProcessorEditor* VoxProcessor::createEditor(){return new VoxEditor(*this);}
AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new VoxProcessor();}
