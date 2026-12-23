#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PulseDSP.h"
#include <atomic>
#include <cstring>
#include <memory>
#include <vector>

using namespace juce;
using namespace pulse;
namespace {
const Colour bg(0xff141820), panel(0xff1d242e), border(0xff394452), teal(0xff50e6cf), purple(0xffa990ff), silver(0xffdce7ed);
String nodeId(int n) { return "node"+String(n); }
constexpr std::array<const char*,25> keys{{"mode","division","band","gate","mix","depth","rate","phase","offset","attack","release","threshold","sense","hold","filter","lowcut","highcut","low","mid","high","gain","note","channel","retrigger","bypass"}};
constexpr std::array<double,15> beats{{.125,.25,.5,1.,2.,4.,8.,16.,.375,.75,1.5,3.,1./6.,1./3.,2./3.}};
const StringArray divNames{"1/32","1/16","1/8","1/4","1/2","1/1","2 bars","4 bars","1/16 dotted","1/8 dotted","1/4 dotted","1/2 dotted","1/16 triplet","1/8 triplet","1/4 triplet"};
AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    auto f=[&](String id,String name,float lo,float hi,float d,float step=.1f) {l.add(std::make_unique<AudioParameterFloat>(ParameterID{id,1},name,NormalisableRange<float>(lo,hi,step),d));};
    auto c=[&](String id,String name,const StringArray& opts,int def){l.add(std::make_unique<AudioParameterChoice>(ParameterID{id,1},name,opts,def));};
    auto b=[&](String id,String name,bool def){l.add(std::make_unique<AudioParameterBool>(ParameterID{id,1},name,def));};
    c("mode","Trigger",{"Sync","MIDI","Audio sidechain"},0);
    c("division","Length",divNames,3);
    c("band","Bands",{"Full band","Low band","Custom"},0);
    c("gate","MIDI behavior",{"One-shot","Gate"},0);
    f("mix","Mix (%)",0,100,100);
    f("depth","Depth (%)",0,100,100);
    f("rate","Rate (x)",.25,4,1,.01);
    f("phase","Phase (%)",0,100,0);
    f("offset","Offset (%)",-50,50,0);
    f("attack","Attack smooth (ms)",.1,100,2,.1);
    f("release","Release smooth (ms)",.1,100,3,.1);
    f("threshold","Trigger threshold (dB)",-60,0,-24);
    f("sense","Sensitivity (%)",0,100,50);
    f("hold","Retrigger hold (ms)",0,500,40);
    f("filter","Trigger low-pass (Hz)",60,10000,500,1);
    f("lowcut","Low crossover (Hz)",40,1000,150,1);
    f("highcut","Upper crossover (Hz)",1000,12000,2200,1);
    f("low","Low depth (%)",0,100,100);
    f("mid","Mid depth (%)",0,100,50);
    f("high","High depth (%)",0,100,0);
    f("gain","Output (dB)",-24,12,0);
    f("note","MIDI note (-1=any)",-1,127,-1,1);
    f("channel","MIDI channel (0=any)",0,16,0,1);
    b("retrigger","Retrigger",true);
    b("bypass","Bypass",false);
    auto def=getCurve(0);
    for(int i=0;i<nodeCount;++i) f(nodeId(i),"Curve point "+String(i+1),0,1,def[(size_t)i],.001f);
    return l;
}
}

class Processor final: public AudioProcessor {
public:
    AudioProcessorValueTreeState params;
    std::atomic<float> currentPhase{0}, inPeak{0}, outPeak{0}, scPeak{0}, reduction{0};
    std::array<std::atomic<float>,128> scopeIn{},scopeOut{},scopeSc{};
    std::atomic<int> scopeHead{0};
    Processor(): AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true)
          .withOutput("Output",AudioChannelSet::stereo(),true).withInput("Sidechain",AudioChannelSet::stereo(),false)),
          params(*this,nullptr,"PULSE_STATE",layout()) {
        for(auto& n:scopeIn)n.store(0);for(auto& n:scopeOut)n.store(0);for(auto& n:scopeSc)n.store(0);
        for(size_t i=0;i<keys.size();++i) paramPointers[i]=params.getRawParameterValue(keys[i]);
        for(int i=0;i<nodeCount;++i) curvePointers[(size_t)i]=params.getRawParameterValue(nodeId(i));
    }
    const String getName() const override{return "PULSE";}
    bool acceptsMidi() const override{return true;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override{return 0;}
    bool hasEditor() const override{return true;}
    AudioProcessorEditor* createEditor() override;
    bool isBusesLayoutSupported(const BusesLayout& l)const override{
        if(l.getMainInputChannelSet()!=l.getMainOutputChannelSet())return false;
        auto m=l.getMainOutputChannelSet();
        if(m!=AudioChannelSet::mono()&&m!=AudioChannelSet::stereo())return false;
        if(l.inputBuses.size()>1){auto s=l.getChannelSet(true,1);if(s!=AudioChannelSet::disabled()&&s!=AudioChannelSet::mono()&&s!=AudioChannelSet::stereo())return false;}
        return true;
    }
    void prepareToPlay(double s,int)override{sr=std::isfinite(s)?std::max(s,8000.0):48000.0;gainDSP.reset();phase=1;freePhase=0;running=false;detectorLP=0;detectorFollower=0;nextAllowed=0;sampleCounter=0;scopeCountdown=0;highSignal=false;previousMode=-1;mixSmoothed=raw("bypass")>.5f?0.f:raw("mix")*.01f;outputSmoothed=raw("bypass")>.5f?1.f:ampDb(raw("gain"));}
    void releaseResources()override{}
    float raw(const char* id) const {for(size_t i=0;i<keys.size();++i)if(std::strcmp(keys[i],id)==0)return paramPointers[i]->load(std::memory_order_relaxed);return 0.f;}
    void set(String id,float val,bool gesture=true) {if(auto* p=params.getParameter(id)){if(gesture)p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(val));if(gesture)p->endChangeGesture();}}
    Curve readCurve()const {Curve c{};for(int i=0;i<nodeCount;++i)c[(size_t)i]=curvePointers[(size_t)i]->load(std::memory_order_relaxed);return c;}
    void setCurrentProgram(int n) override {
        n=jlimit(0,(int)presets.size()-1,n);prog.store(n);
        auto p=presets[(size_t)n];auto c=getCurve(n);
        for(int i=0;i<nodeCount;++i)set(nodeId(i),c[(size_t)i],false);
        set("mode",(float)p.mode,false);set("depth",p.depth,false);set("band",n==16?1.f:0.f,false);
        set("division",(n==5||n==14)?2.f:3.f,false);set("phase",0,false);set("offset",0,false);
        set("mix",100,false);set("rate",1,false);
    }
    int getNumPrograms()override{return (int)presets.size();}
    int getCurrentProgram()override{return prog.load();}
    const String getProgramName(int n)override{return presets[(size_t)jlimit(0,(int)presets.size()-1,n)].name;}
    void changeProgramName(int,const String&)override{}
    void getStateInformation(MemoryBlock& block)override{
        auto s=params.copyState();s.setProperty("program",prog.load(),nullptr);if(auto x=s.createXml())copyXmlToBinary(*x,block);
    }
    void setStateInformation(const void* data,int bytes)override{
        if(auto x=getXmlFromBinary(data,bytes)){auto s=ValueTree::fromXml(*x);if(s.hasType(params.state.getType())){prog.store(jlimit(0,(int)presets.size()-1,(int)s.getProperty("program",0)));params.replaceState(s);}}
    }
    void processBlock(AudioBuffer<float>& buffer,MidiBuffer& midi)override{
        ScopedNoDenormals no;
        auto main=getBusBuffer(buffer,false,0);
        const int n=main.getNumSamples(), ch=main.getNumChannels();
        if(n==0||ch==0)return;
        auto* left=main.getWritePointer(0);auto* right=ch>1?main.getWritePointer(1):nullptr;
        auto side=getBusBuffer(buffer,true,1);
        auto* sideL=side.getNumChannels()>0?side.getReadPointer(0):nullptr;
        auto* sideR=side.getNumChannels()>1?side.getReadPointer(1):nullptr;
        const int mode=(int)raw("mode"),band=(int)raw("band"),division=jlimit(0,(int)beats.size()-1,(int)raw("division"));
        if(mode!=previousMode){phase=1;running=false;highSignal=false;previousMode=mode;}
        const double length=beats[(size_t)division]/std::max(.25f,raw("rate"));
        double bpm=120,ppq=freePhase*length;bool synced=false;
        if(auto* ph=getPlayHead())if(auto pos=ph->getPosition()){
            if(auto b=pos->getBpm())if(std::isfinite(*b))bpm=std::clamp(*b,20.,400.);
            if(auto p=pos->getPpqPosition()){ppq=*p;synced=std::isfinite(ppq);}
        }
        const double increment=bpm/(60.*sr*length),start=synced?ppq/length:freePhase;
        const double shift=(raw("phase")+raw("offset"))*.01;
        auto curve=readCurve();
        const float depth=raw("depth")*.01f,mix=raw("bypass")>.5f?0.f:raw("mix")*.01f,
          attack=onePole(sr,raw("attack")),release=onePole(sr,raw("release")),
          gain=raw("bypass")>.5f?1.f:ampDb(raw("gain")),
          lowCoef=filterCoef(sr,raw("lowcut")),highCoef=filterCoef(sr,raw("highcut")),
          ld=raw("low")*.01f,md=raw("mid")*.01f,hd=raw("high")*.01f,
          th=ampDb(raw("threshold"))*std::pow(2.f,(50.f-raw("sense"))/25.f),
          detectorCoef=filterCoef(sr,raw("filter")),envAttack=onePole(sr,1),envRelease=onePole(sr,12),changeSmooth=onePole(sr,5);
        const long hold=(long)(raw("hold")*.001*sr);
        const int note=(int)raw("note"),channel=(int)raw("channel");
        const bool retrigger=raw("retrigger")>.5f,gate=raw("gate")>.5f;
        float pkIn=0,pkOut=0,pkSc=0;
        auto it=midi.begin();
        for(int k=0;k<n;++k,++sampleCounter){
            while(it!=midi.end()&&(*it).samplePosition<=k){
                auto meta=*it;
                if(mode==1&&meta.numBytes<=3){auto m=meta.getMessage();
                    if(channel==0||m.getChannel()==channel){
                        if(m.isAllNotesOff()||m.isAllSoundOff())running=false;
                        else if((m.isNoteOn()||m.isNoteOff())&&(note<0||m.getNoteNumber()==note)){
                            if(m.isNoteOn()&&(retrigger||!running)){phase=0;running=true;}
                            if(gate&&m.isNoteOff())running=false;
                        }
                    }
                }
                ++it;
            }
            float sc=sideL?std::abs(sideL[k]):0.f;
            if(sideR)sc=std::max(sc,std::abs(sideR[k]));
            const float scSigned=sideL?(sideR?(sideL[k]+sideR[k])*.5f:sideL[k]):0.f;
            detectorLP+=detectorCoef*(scSigned-detectorLP);
            float det=std::abs(detectorLP);
            detectorFollower+=(det-detectorFollower)*(det>detectorFollower?envAttack:envRelease);
            bool above=detectorFollower>th;
            if(mode==2&&above&&!highSignal&&sampleCounter>=nextAllowed&&(retrigger||!running)){
                phase=0;running=true;nextAllowed=sampleCounter+hold;
            }
            highSignal=above;
            double readPhase=1;
            if(mode==0)readPhase=wrap(start+increment*k+shift);
            else if(running)readPhase=std::clamp(phase+shift,0.,1.);
            else readPhase=1;
            const float c=(mode!=0&&!running)?1.f:curveValue(curve,readPhase);
            gainDSP.setTarget(1.f-(1.f-c)*depth,attack,release);
            if(mode!=0&&running){phase+=increment;if(phase>=1)running=false;}
            mixSmoothed+=(mix-mixSmoothed)*changeSmooth;outputSmoothed+=(gain-outputSmoothed)*changeSmooth;
            float x=left[k];left[k]=gainDSP.process(0,x,mixSmoothed,band,lowCoef,highCoef,ld,md,hd)*outputSmoothed;
            if(!std::isfinite(left[k]))left[k]=0;
            pkIn=std::max(pkIn,std::abs(x));pkOut=std::max(pkOut,std::abs(left[k]));pkSc=std::max(pkSc,sc);
            if(right){float y=right[k];right[k]=gainDSP.process(1,y,mixSmoothed,band,lowCoef,highCoef,ld,md,hd)*outputSmoothed;if(!std::isfinite(right[k]))right[k]=0;pkIn=std::max(pkIn,std::abs(y));pkOut=std::max(pkOut,std::abs(right[k]));}
            if(++scopeCountdown>=std::max(1,(int)(sr/2560.))){scopeCountdown=0;int h=scopeHead.load(std::memory_order_relaxed);
                scopeIn[(size_t)h].store(x,std::memory_order_relaxed);scopeOut[(size_t)h].store(left[k],std::memory_order_relaxed);scopeSc[(size_t)h].store(scSigned,std::memory_order_relaxed);scopeHead.store((h+1)%128,std::memory_order_relaxed);}
            if(k==n-1)currentPhase.store((float)readPhase,std::memory_order_relaxed);
        }
        freePhase=wrap(start+increment*n);
        inPeak.store(pkIn);outPeak.store(pkOut);scPeak.store(pkSc);reduction.store(1.f+(gainDSP.gain-1.f)*mixSmoothed);midi.clear();
    }
private:
    GainProcessor gainDSP;
    std::array<std::atomic<float>*,keys.size()> paramPointers{};
    std::array<std::atomic<float>*,nodeCount> curvePointers{};
    float mixSmoothed=1, outputSmoothed=1;
    int previousMode=-1;
    std::atomic<int> prog{0};
    double sr=48000,phase=1,freePhase=0;
    bool running=false,highSignal=false;
    float detectorLP=0,detectorFollower=0;
    int64_t sampleCounter=0,nextAllowed=0;
    int scopeCountdown=0;
};

class CurveView final: public Component {
public:
    explicit CurveView(Processor& p):proc(p){}
    Rectangle<float> chart()const {return getLocalBounds().toFloat().reduced(18,16);}
    void paint(Graphics& g)override {
        auto box=getLocalBounds().toFloat();
        g.setColour(panel);g.fillRoundedRectangle(box,9);
        g.setColour(border);g.drawRoundedRectangle(box.reduced(.5f),9,1);
        auto r=chart();
        g.setColour(border.withAlpha(.7f));
        for(int i=0;i<=16;++i){auto x=r.getX()+r.getWidth()*i/16.f;g.drawVerticalLine((int)x,r.getY(),r.getBottom());}
        for(int i=0;i<=4;++i){auto y=r.getY()+r.getHeight()*i/4.f;g.drawHorizontalLine((int)y,r.getX(),r.getRight());}
        auto samples=[&](auto& buf,Colour colour) {
            Path path;
            const int h=proc.scopeHead.load();
            for(int i=0;i<128;++i){float f=jlimit(-1.f,1.f,buf[(size_t)((h+i)%128)].load());
                const float x=r.getX()+r.getWidth()*i/127.f,y=r.getCentreY()-f*r.getHeight()*.36f;
                if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}
            g.setColour(colour);g.strokePath(path,PathStrokeType(1.f));
        };
        samples(proc.scopeIn,silver.withAlpha(.40f));samples(proc.scopeOut,teal.withAlpha(.75f));samples(proc.scopeSc,purple.withAlpha(.75f));
        auto curve=proc.readCurve();Path p;for(int i=0;i<nodeCount;++i){float x=r.getX()+r.getWidth()*i/(nodeCount-1),y=r.getBottom()-r.getHeight()*curve[(size_t)i];
            if(i==0)p.startNewSubPath(x,y);else p.lineTo(x,y);}
        Path fill=p;fill.lineTo(r.getRight(),r.getBottom());fill.lineTo(r.getX(),r.getBottom());fill.closeSubPath();
        g.setColour(teal.withAlpha(.12f));g.fillPath(fill);g.setColour(teal);g.strokePath(p,PathStrokeType(2.5f));
        for(int i=0;i<nodeCount;++i){float x=r.getX()+r.getWidth()*i/(nodeCount-1),y=r.getBottom()-r.getHeight()*curve[(size_t)i];g.fillEllipse(x-3.5f,y-3.5f,7,7);}
        const float phaseX=r.getX()+r.getWidth()*proc.currentPhase.load();g.setColour(purple);g.drawVerticalLine((int)phaseX,r.getY(),r.getBottom());
        g.setColour(silver);g.setFont(10.f);g.drawText("100%",(int)r.getX()+3,(int)r.getY()+2,42,12,Justification::centredLeft);
        g.drawText("0%",(int)r.getX()+3,(int)r.getBottom()-15,30,12,Justification::centredLeft);
    }
    void mouseDown(const MouseEvent& e)override{last=-1;drag(e);}
    void mouseDrag(const MouseEvent& e)override{drag(e);}
    void mouseUp(const MouseEvent&)override{last=-1;}
private:
    Processor& proc;int last=-1;float lastY=1;
    void drag(const MouseEvent& e){auto r=chart();int i=jlimit(0,nodeCount-1,roundToInt((e.position.x-r.getX())/std::max(1.f,r.getWidth())*(nodeCount-1)));float v=jlimit(0.f,1.f,1.f-(e.position.y-r.getY())/std::max(1.f,r.getHeight()));
        if(last>=0&&last!=i){int lo=std::min(last,i),hi=std::max(last,i);for(int k=lo;k<=hi;++k){float t=(float)(k-last)/(i-last);proc.set(nodeId(k),lastY+(v-lastY)*t);}}
        else proc.set(nodeId(i),v);last=i;lastY=v;repaint();}
};

class Editor final: public AudioProcessorEditor, private Timer {
public:
    explicit Editor(Processor& p):AudioProcessorEditor(p),proc(p),curve(p){
        setLookAndFeel(&look);
        look.setColour(Slider::rotarySliderFillColourId,teal);look.setColour(Slider::rotarySliderOutlineColourId,border);
        look.setColour(Slider::thumbColourId,purple);look.setColour(Slider::textBoxTextColourId,silver);
        look.setColour(Slider::textBoxBackgroundColourId,panel);look.setColour(Slider::textBoxOutlineColourId,border);
        look.setColour(ComboBox::backgroundColourId,panel);look.setColour(ComboBox::textColourId,silver);
        look.setColour(ComboBox::outlineColourId,border);look.setColour(PopupMenu::backgroundColourId,panel);
        look.setColour(PopupMenu::textColourId,silver);look.setColour(TextButton::buttonColourId,panel);
        look.setColour(TextButton::textColourOffId,silver);look.setColour(ToggleButton::textColourId,silver);
        addAndMakeVisible(curve);
        setupCombo(mode,"mode",{"SYNC","MIDI","AUDIO SIDECHAIN"});
        setupCombo(division,"division",divNames);
        setupCombo(band,"band",{"FULL BAND","LOW BAND","CUSTOM"});
        setupCombo(gate,"gate",{"ONE SHOT","GATE"});
        for(int i=0;i<(int)presets.size();++i) preset.addItem(presets[(size_t)i].name,i+1);
        preset.setSelectedId(proc.getCurrentProgram()+1,dontSendNotification);
        preset.onChange=[this]{if(preset.getSelectedId()>0)proc.setCurrentProgram(preset.getSelectedId()-1);};
        addAndMakeVisible(preset);
        for(auto spec:std::array<std::pair<const char*,const char*>,17>{{
           {"mix","MIX %"},{"depth","DEPTH %"},{"rate","RATE x"},{"phase","PHASE %"},{"offset","OFFSET %"},
           {"attack","ATTACK ms"},{"release","RELEASE ms"},{"gain","OUT dB"},{"threshold","TRIG dB"},
           {"sense","SENSE %"},{"hold","HOLD ms"},{"filter","DETECT Hz"},{"lowcut","LOW Hz"},
           {"highcut","HIGH Hz"},{"low","LOW %"},{"mid","MID %"},{"high","HIGH %"}}}) setupKnob(spec.first,spec.second);
        setupKnob("note","NOTE -1 ANY");setupKnob("channel","CH 0 ANY");
        bypass.setButtonText("BYPASS");retrigger.setButtonText("RETRIGGER");addAndMakeVisible(bypass);addAndMakeVisible(retrigger);
        ab.emplace_back(std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.params,"bypass",bypass));ab.emplace_back(std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.params,"retrigger",retrigger));
        reset.setButtonText("RESET CURVE");reset.onClick=[this]{auto c=getCurve(proc.getCurrentProgram());for(int i=0;i<nodeCount;++i)proc.set(nodeId(i),c[(size_t)i]);};addAndMakeVisible(reset);
        invert.setButtonText("INVERT");invert.onClick=[this]{auto c=proc.readCurve();for(int i=0;i<nodeCount;++i)proc.set(nodeId(i),1-c[(size_t)i]);};addAndMakeVisible(invert);
        a.setButtonText("A");b.setButtonText("B");abCopy.setButtonText("COPY");
        states[0]=proc.params.copyState();states[1]=states[0].createCopy();
        a.onClick=[this]{switchAB(0);};b.onClick=[this]{switchAB(1);};abCopy.onClick=[this]{states[1-active]=proc.params.copyState();};
        addAndMakeVisible(a);addAndMakeVisible(b);addAndMakeVisible(abCopy);
        setResizable(true,true);setResizeLimits(850,600,1400,950);setSize(1030,720);
        startTimerHz(30);
    }
    ~Editor()override{stopTimer();setLookAndFeel(nullptr);}
    void paint(Graphics& g)override{
        g.fillAll(bg);g.setColour(teal);g.setFont(Font(FontOptions(33.f,Font::bold)));g.drawText("PULSE",20,10,160,40,Justification::centredLeft);
        g.setColour(silver.withAlpha(.7f));g.setFont(11.f);g.drawText("NEXUS STUDIO  /  VOLUME SHAPER",20,47,260,16,Justification::centredLeft);
        g.setColour(silver.withAlpha(.75f));g.setFont(11.f);g.drawText("INPUT  /  OUTPUT  /  SIDECHAIN",20,getHeight()-38,215,16,Justification::centredLeft);
        float offs=237, w=std::max(50.f,(getWidth()-250.f)/4.f);
        auto bar=[&](float v,Colour c){Rectangle<float> r(offs,(float)getHeight()-34,w-7,8);g.setColour(border);g.fillRoundedRectangle(r,4);g.setColour(c);g.fillRoundedRectangle(r.withWidth(r.getWidth()*clamp01(v)),4);offs+=w;};
        bar(proc.inPeak.load(),silver);bar(proc.outPeak.load(),teal);bar(proc.scPeak.load(),purple);bar(1.f-proc.reduction.load(),Colour(0xffe5ad5d));
        g.setColour(silver.withAlpha(.75f));g.drawText("GR",getWidth()-43,getHeight()-24,27,15,Justification::centredRight);
    }
    void resized()override {
        auto content=getLocalBounds().reduced(18);content.removeFromTop(58);
        auto top=content.removeFromTop(34);
        const int base=std::max(90,(top.getWidth()-280)/4);
        preset.setBounds(top.removeFromLeft(base+35).reduced(3));mode.setBounds(top.removeFromLeft(base+15).reduced(3));division.setBounds(top.removeFromLeft(base-10).reduced(3));band.setBounds(top.removeFromLeft(base-15).reduced(3));
        gate.setBounds(top.removeFromLeft(95).reduced(3));bypass.setBounds(top.removeFromLeft(80));
        content.removeFromTop(8);auto sub=content.removeFromTop(30);
        reset.setBounds(sub.removeFromLeft(112).reduced(2));invert.setBounds(sub.removeFromLeft(76).reduced(2));retrigger.setBounds(sub.removeFromLeft(105));
        a.setBounds(sub.removeFromRight(35).reduced(2));b.setBounds(sub.removeFromRight(35).reduced(2));abCopy.setBounds(sub.removeFromRight(66).reduced(2));
        content.removeFromTop(5);
        const int graphH=std::max(125,(int)(content.getHeight()*.39));
        curve.setBounds(content.removeFromTop(graphH));content.removeFromTop(5);content.removeFromBottom(30);
        const int cols=10, rowH=std::max(70,content.getHeight()/2);
        for(int i=0;i<(int)knobs.size();++i){int row=i/cols,col=i%cols,w=content.getWidth()/cols;
            Rectangle<int> area(content.getX()+col*w,content.getY()+row*rowH,w,rowH);labels[(size_t)i]->setBounds(area.removeFromBottom(16));knobs[(size_t)i]->setBounds(area.reduced(3,0));}
    }
private:
    Processor& proc;LookAndFeel_V4 look;CurveView curve;
    ComboBox preset,mode,division,band,gate;ToggleButton bypass,retrigger;TextButton reset,invert,a,b,abCopy;
    std::vector<std::unique_ptr<Slider>> knobs;std::vector<std::unique_ptr<Label>> labels;
    std::vector<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>> sa;
    std::vector<std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment>> ca;
    std::vector<std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment>> ab;
    std::array<ValueTree,2> states;int active=0;
    void setupCombo(ComboBox& box,const String& id,const StringArray& names){
        box.addItemList(names,1);addAndMakeVisible(box);ca.emplace_back(std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(proc.params,id,box));
    }
    void setupKnob(const String& id,const String& title){
        auto slider=std::make_unique<Slider>();slider->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);slider->setTextBoxStyle(Slider::TextBoxBelow,false,64,16);slider->setTooltip(id);addAndMakeVisible(*slider);
        sa.emplace_back(std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.params,id,*slider));
        knobs.emplace_back(std::move(slider));
        auto label=std::make_unique<Label>();label->setText(title,dontSendNotification);label->setJustificationType(Justification::centred);label->setColour(Label::textColourId,silver);label->setFont(Font(FontOptions(10.f)));addAndMakeVisible(*label);labels.emplace_back(std::move(label));
    }
    void switchAB(int which){if(which==active)return;states[active]=proc.params.copyState();proc.params.replaceState(states[which].createCopy());active=which;}
    void timerCallback()override{
        curve.repaint();repaint(0,getHeight()-40,getWidth(),40);
        if(preset.getSelectedId()!=proc.getCurrentProgram()+1)preset.setSelectedId(proc.getCurrentProgram()+1,dontSendNotification);
    }
};
AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
