#include <juce_audio_processors/juce_audio_processors.h>
#include "Compressor.h"
#include <atomic>
#include <memory>

namespace {
using APVTS=juce::AudioProcessorValueTreeState;
enum Param { th, ra, at, re, kn, ma, in, out, mx, la, hp, li, dr, mo, de, ag, ar, ex, by, count };
constexpr const char* ids[count]={"threshold","ratio","attack","release","knee","makeup","input","output","mix","lookahead","sidechainHP","stereoLink","drive","mode","detector","autoGain","autoRelease","external","bypass"};
APVTS::ParameterLayout layout(){
    APVTS::ParameterLayout p;
    auto f=[&](int i,const char* name,float lo,float hi,float d,float step=0.1f,float skew=1.f){
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ids[i],1},name,juce::NormalisableRange<float>(lo,hi,step,skew),d));
    };
    f(th,"Threshold",-60,0,-18); f(ra,"Ratio",1,100,4,.1f,.30f); f(at,"Attack ms",.01f,500,10,.01f,.25f);
    f(re,"Release ms",5,5000,100,1,.25f); f(kn,"Knee dB",0,24,6);f(ma,"Makeup dB",0,30,0);
    f(in,"Input dB",-24,24,0);f(out,"Output dB",-30,12,0);f(mx,"Mix %",0,100,100,1);f(la,"Lookahead ms",0,10,0);
    f(hp,"Sidechain HP Hz",0,500,70,1,.5f);f(li,"Stereo Link %",0,100,100,1);f(dr,"Saturation %",0,100,0,1);
    p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids[mo],1},"Mode",juce::StringArray{"CLEAN","FET STYLE","OPTICAL STYLE","BUS"},0));
    p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{ids[de],1},"Detector",juce::StringArray{"Peak","RMS"},0));
    for(auto i:{ag,ar,ex,by})p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ids[i],1},i==ag?"Auto Gain":i==ar?"Auto Release":i==ex?"External SC":"Bypass",false));
    return p;
}
struct Preset{const char* name;float threshold,ratio,attack,release,knee,mix,makeup,drive,hp;int mode,detector;};
constexpr Preset presets[]={
  {"Modern Rap Lead",-20,5,5,110,5,100,2,7,90,1,0},
  {"Trap Vocal",-24,6,3,95,5,100,4,10,110,1,0},
  {"Drill Vocal",-22,5,2,75,3,100,4,12,120,1,0},
  {"Reggaeton Lead",-19,4,10,100,8,90,3,4,80,0,0},
  {"Smooth R&B",-22,3,25,220,12,100,2,2,70,2,1},
  {"Aggressive Vocal",-32,10,.5,90,2,100,6,18,120,1,0},
  {"Transparent Vocal",-16,3,12,130,10,100,2,0,80,0,1},
  {"Natural Vocal",-18,2,30,200,12,100,2,0,50,2,1},
  {"Vocal Leveler",-21,4,40,300,12,100,3,2,60,2,1},
  {"Parallel Vocal",-30,12,1,100,3,35,5,6,100,1,0},
  {"Backing Vocals",-25,5,12,140,8,80,4,0,100,0,1},
  {"Pop Vocal",-18,3.5f,15,140,8,100,3,3,80,0,1},
  {"Rock Vocal",-20,6,4,100,5,100,4,10,90,1,0},
  {"Punchy Drums",-16,4,30,55,4,90,2,6,100,1,0},
  {"Drum Bus",-13,3,25,110,6,80,2,3,70,3,0},
  {"Kick Control",-12,5,8,65,3,100,1,2,30,0,0},
  {"Snare Punch",-16,5,22,55,4,100,2,10,150,1,0},
  {"808 Control",-16,3,20,180,8,100,2,0,0,0,1},
  {"Bass Guitar",-20,4,12,140,8,100,3,3,20,2,1},
  {"Acoustic Guitar",-18,2.5f,25,150,10,100,1,0,80,0,1},
  {"Electric Guitar",-22,4,8,120,6,100,2,8,90,1,0},
  {"Synth Control",-17,3,10,120,9,100,2,0,60,0,1},
  {"Master Glue",-12,2,30,150,8,80,0,0,100,3,1},
  {"Soft Master",-10,1.5f,45,250,12,100,0,0,100,3,1},
  {"Clean Limiting",-4,100,.05f,45,0,100,0,0,0,0,0}
};
constexpr int numPresets=(int)(sizeof(presets)/sizeof(presets[0]));
}
class KnockProcessor final: public juce::AudioProcessor{
    knock::Engine engine;
    std::array<std::atomic<float>*,count> v{};
    std::atomic<int> program{0};
public:
    APVTS state;
    std::atomic<float> inputPeak{0},outputPeak{0},gainReduction{0};
    KnockProcessor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true).withInput("Sidechain",juce::AudioChannelSet::stereo(),false)),state(*this,nullptr,"KNOCK_STATE",layout()){
        for(int i=0;i<count;++i)v[(size_t)i]=state.getRawParameterValue(ids[i]);
        setCurrentProgram(0);
    }
    const juce::String getName() const override{return "KNOCK";}
    void prepareToPlay(double sr,int) override{engine.prepare(sr);setLatencySamples(engine.latency());}
    void releaseResources() override{engine.reset();}
    bool isBusesLayoutSupported(const BusesLayout& l)const override{
        const auto m=l.getMainInputChannelSet(),o=l.getMainOutputChannelSet();
        if(m!=o||!(m==juce::AudioChannelSet::mono()||m==juce::AudioChannelSet::stereo()))return false;
        const auto sc=l.getChannelSet(true,1);
        return sc.isDisabled()||sc==juce::AudioChannelSet::mono()||sc==juce::AudioChannelSet::stereo();
    }
    knock::Settings settings()const{
        auto get=[this](int i){return v[(size_t)i]->load();};knock::Settings p;
        p.threshold=get(th);p.ratio=get(ra);p.attack=get(at);p.release=get(re);p.knee=get(kn);p.makeup=get(ma);
        p.input=get(in);p.output=get(out);p.mix=get(mx);p.lookahead=get(la);p.sidechainHP=get(hp);p.link=get(li);p.drive=get(dr);
        p.mode=(int)get(mo);p.detector=(int)get(de);p.autoGain=get(ag)>.5f;p.autoRelease=get(ar)>.5f;p.external=get(ex)>.5f;p.bypass=get(by)>.5f;return p;
    }
    void applyProcessing(juce::AudioBuffer<float>& b,bool bypass){
        juce::ScopedNoDenormals nd;
        auto p=settings();if(bypass)p.bypass=true;
        const int mainChannels=getChannelCountOfBus(true,0);
        if(mainChannels<1||mainChannels>b.getNumChannels())return;
        auto main=getBusBuffer(b,true,0);
        float* m[2]{};const float* sc[2]{};
        int ch=std::min(main.getNumChannels(),2),sch=std::min(getChannelCountOfBus(true,1),2);
        if(mainChannels+getChannelCountOfBus(true,1)>b.getNumChannels())sch=0;
        for(int c=0;c<ch;++c)m[c]=main.getWritePointer(c);
        if(sch>0){auto side=getBusBuffer(b,true,1);for(int c=0;c<sch;++c)sc[c]=side.getReadPointer(c);}
        engine.process(m,ch,b.getNumSamples(),sc,sch,p);
        inputPeak.store(engine.inPeak);outputPeak.store(engine.outPeak);gainReduction.store(engine.reduction);
    }
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{applyProcessing(b,false);}
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{applyProcessing(b,true);}
    bool hasEditor() const override {return true;}
    juce::AudioProcessorEditor* createEditor() override;
    bool acceptsMidi()const override{return false;}
    bool producesMidi()const override{return false;}
    double getTailLengthSeconds()const override{return .01;}
    int getNumPrograms()override{return numPresets;}
    int getCurrentProgram()override{return program.load();}
    const juce::String getProgramName(int i)override{return i>=0&&i<numPresets?juce::String(presets[i].name):juce::String();}
    void changeProgramName(int,const juce::String&)override{}
    void setCurrentProgram(int i)override{
        if(i<0||i>=numPresets)return;
        program=i; const auto& p=presets[i];
        const float values[count]={p.threshold,p.ratio,p.attack,p.release,p.knee,p.makeup,0,0,p.mix,0,p.hp,100,p.drive,(float)p.mode,(float)p.detector,0,0,0,0};
        for(int k=0;k<count;++k){auto* param=state.getParameter(ids[k]);if(param)param->setValueNotifyingHost(param->convertTo0to1(values[k]));}
    }
    void getStateInformation(juce::MemoryBlock& b)override{
        auto tree=state.copyState();tree.setProperty("program",program.load(),nullptr);if(auto xml=tree.createXml())copyXmlToBinary(*xml,b);
    }
    void setStateInformation(const void* d,int n)override{
        if(auto xml=getXmlFromBinary(d,n)){
            auto tree=juce::ValueTree::fromXml(*xml);if(tree.hasType(state.state.getType())){
                program.store(std::clamp((int)tree.getProperty("program",0),0,numPresets-1));state.replaceState(tree);
            }
        }
    }
};

namespace {
const auto bg=juce::Colour::fromRGB(13,17,25),panel=juce::Colour::fromRGB(25,32,45),gridColour=juce::Colour::fromRGB(55,64,80);
const auto teal=juce::Colour::fromRGB(65,235,209),violet=juce::Colour::fromRGB(176,143,255),muted=juce::Colour::fromRGB(170,184,205);
class Knob final:public juce::Component{
    juce::Label lab;juce::Slider slider;std::unique_ptr<APVTS::SliderAttachment> attachment;
public:
    Knob(APVTS& s,int i,const juce::String& name,const juce::String& unit={}){
        lab.setText(name,juce::dontSendNotification);lab.setJustificationType(juce::Justification::centred);lab.setColour(juce::Label::textColourId,muted);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,20);
        slider.setColour(juce::Slider::rotarySliderFillColourId,teal);slider.setColour(juce::Slider::rotarySliderOutlineColourId,gridColour);
        slider.setColour(juce::Slider::thumbColourId,violet);slider.setColour(juce::Slider::textBoxTextColourId,juce::Colours::white);
        slider.setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
        slider.setTextValueSuffix(unit);addAndMakeVisible(lab);addAndMakeVisible(slider);
        attachment=std::make_unique<APVTS::SliderAttachment>(s,ids[i],slider);
    }
    void resized() override{auto b=getLocalBounds();lab.setBounds(b.removeFromTop(20));slider.setBounds(b.reduced(2));}
};
class Graph final:public juce::Component{
    KnockProcessor& proc;
public:
    explicit Graph(KnockProcessor& p):proc(p){}
    void paint(juce::Graphics& g)override{
        g.setColour(panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),12);
        auto inner=getLocalBounds().reduced(18);auto chart=inner.removeFromLeft(inner.getWidth()*2/3).toFloat().reduced(4);
        const auto p=proc.settings();
        g.setColour(gridColour);
        for(int i=0;i<=6;++i){const float f=i/6.f;g.drawVerticalLine((int)(chart.getX()+f*chart.getWidth()),chart.getY(),chart.getBottom());g.drawHorizontalLine((int)(chart.getY()+f*chart.getHeight()),chart.getX(),chart.getRight());}
        juce::Path unity,curvePath;unity.startNewSubPath(chart.getX(),chart.getBottom());unity.lineTo(chart.getRight(),chart.getY());
        g.setColour(muted.withAlpha(.35f));g.strokePath(unity,juce::PathStrokeType(1.f));
        const float knee=p.knee+(p.mode==2?6.f:p.mode==3?3.f:0.f);
        for(int i=0;i<=160;++i){float f=i/160.f,db=-60+60*f;float y=std::clamp((db-knock::curve(db,p.threshold,p.ratio,knee)+p.makeup+60)/60,0.f,1.f);
            float x=chart.getX()+f*chart.getWidth(),yy=chart.getBottom()-y*chart.getHeight();if(i)curvePath.lineTo(x,yy);else curvePath.startNewSubPath(x,yy);}
        g.setColour(teal);g.strokePath(curvePath,juce::PathStrokeType(2.5f));
        auto meter=inner.reduced(15,0);g.setColour(muted);g.setFont(13.f);
        const float vals[]={std::clamp((knock::ampToDb(proc.inputPeak.load())+60)/60,0.f,1.f),std::clamp(proc.gainReduction.load()/32.f,0.f,1.f),std::clamp((knock::ampToDb(proc.outputPeak.load())+60)/60,0.f,1.f)};
        const char* tags[]={"IN","GR","OUT"};
        for(int i=0;i<3;++i){
            auto row=meter.removeFromTop(std::max(40,meter.getHeight()/(3-i)));auto top=row.removeFromTop(18);
            g.setColour(muted);g.drawText(tags[i],top,juce::Justification::centredLeft);
            float d=i==0?knock::ampToDb(proc.inputPeak.load()):i==1?-proc.gainReduction.load():knock::ampToDb(proc.outputPeak.load());
            g.drawText(juce::String(d,1)+" dB",top,juce::Justification::centredRight);
            auto track=row.removeFromTop(12).toFloat();g.setColour(bg);g.fillRoundedRectangle(track,4);track.setWidth(track.getWidth()*vals[i]);g.setColour(i==1?violet:teal);g.fillRoundedRectangle(track,4);
        }
    }
};
class KnockEditor final:public juce::AudioProcessorEditor,private juce::Timer{
    KnockProcessor& proc; Graph graph;
    juce::ComboBox mode,detector,preset;
    juce::ToggleButton autoGain{"AUTO GAIN"},autoRelease{"AUTO RELEASE"},external{"EXT SC"},bypass{"BYPASS"};
    juce::TextButton a{"A"},b{"B"},copyA{"COPY A→B"};
    juce::ValueTree savedA,savedB;bool currentA=true;
    std::array<std::unique_ptr<Knob>,13> knobs;
    std::unique_ptr<APVTS::ComboBoxAttachment> modeLink,detectorLink;
    std::array<std::unique_ptr<APVTS::ButtonAttachment>,4> buttons;
public:
    explicit KnockEditor(KnockProcessor& p):AudioProcessorEditor(p),proc(p),graph(p){
        addAndMakeVisible(graph);const char* names[]={"THRESHOLD","RATIO","ATTACK","RELEASE","KNEE","MAKEUP","INPUT","OUTPUT","MIX","LOOKAHEAD","SC HP","STEREO LINK","SATURATION"};
        const char* units[]={" dB",":1"," ms"," ms"," dB"," dB"," dB"," dB"," %"," ms"," Hz"," %"," %"};
        for(int i=0;i<13;++i){knobs[(size_t)i]=std::make_unique<Knob>(p.state,i,names[i],units[i]);addAndMakeVisible(*knobs[(size_t)i]);}
        mode.addItemList({"CLEAN","FET STYLE","OPTICAL STYLE","BUS"},1);
        detector.addItemList({"PEAK","RMS"},1);
        for(int i=0;i<numPresets;++i)preset.addItem(p.getProgramName(i),i+1);
        preset.setTextWhenNothingSelected("Choose preset");
        preset.onChange=[this]{const int i=preset.getSelectedId()-1;if(i>=0)proc.setCurrentProgram(i);};
        modeLink=std::make_unique<APVTS::ComboBoxAttachment>(p.state,ids[mo],mode);
        detectorLink=std::make_unique<APVTS::ComboBoxAttachment>(p.state,ids[de],detector);
        for(auto* c:{&mode,&detector,&preset}){addAndMakeVisible(*c);c->setColour(juce::ComboBox::backgroundColourId,panel);c->setColour(juce::ComboBox::outlineColourId,gridColour);}
        juce::ToggleButton* toggles[]={&autoGain,&autoRelease,&external,&bypass};const int idx[]={ag,ar,ex,by};
        for(int i=0;i<4;++i){auto& t=*toggles[i];addAndMakeVisible(t);t.setColour(juce::ToggleButton::tickColourId,teal);t.setColour(juce::ToggleButton::textColourId,muted);buttons[(size_t)i]=std::make_unique<APVTS::ButtonAttachment>(p.state,ids[idx[i]],t);}
        savedA=p.state.copyState();savedB=savedA.createCopy();
        for(auto* t:{&a,&b,&copyA}){addAndMakeVisible(*t);t->setColour(juce::TextButton::buttonColourId,panel);}
        a.onClick=[this]{if(!currentA){savedB=proc.state.copyState();proc.state.replaceState(savedA.createCopy());currentA=true;updateAB();}};
        b.onClick=[this]{if(currentA){savedA=proc.state.copyState();proc.state.replaceState(savedB.createCopy());currentA=false;updateAB();}};
        copyA.onClick=[this]{if(currentA){savedA=proc.state.copyState();savedB=savedA.createCopy();}else{savedB=proc.state.copyState();savedA=savedB.createCopy();}};
        updateAB();setResizable(true,true);setResizeLimits(720,520,1320,900);setSize(920,620);startTimerHz(15);
    }
    ~KnockEditor() override{stopTimer();}
    void updateAB(){a.setColour(juce::TextButton::buttonColourId,currentA?teal.withAlpha(.55f):panel);b.setColour(juce::TextButton::buttonColourId,!currentA?teal.withAlpha(.55f):panel);copyA.setButtonText(currentA?"COPY A→B":"COPY B→A");}
    void timerCallback()override{if(isShowing())graph.repaint();int i=proc.getCurrentProgram();if(preset.getSelectedId()!=i+1)preset.setSelectedId(i+1,juce::dontSendNotification);}
    void paint(juce::Graphics& g)override{
        g.fillAll(bg);g.setGradientFill(juce::ColourGradient(panel,0,0,bg,(float)getWidth(),130,false));g.fillRect(0,0,getWidth(),72);
        g.setColour(teal);g.setFont(juce::Font(31.f,juce::Font::bold));g.drawText("KNOCK",18,9,150,38,juce::Justification::centredLeft);
        g.setColour(violet);g.setFont(12.f);g.drawText("NEXUS STUDIO / DYNAMICS",20,46,220,18,juce::Justification::centredLeft);
        g.setColour(muted);g.drawText("COMPRESSOR    •    FIXED 10 MS LATENCY",18,getHeight()-20,getWidth()-36,16,juce::Justification::centredLeft);
    }
    void resized()override{
        if (getWidth() <= 0 || getHeight() <= 0) return;
        auto r=getLocalBounds().reduced(16);auto head=r.removeFromTop(60);head.removeFromLeft(225);
        const int pw=std::max(100,head.getWidth()-250);
        preset.setBounds(head.removeFromLeft(pw).reduced(2,12));mode.setBounds(head.removeFromLeft(122).reduced(3,12));detector.setBounds(head.removeFromLeft(100).reduced(3,12));
        graph.setBounds(r.removeFromTop((int)(r.getHeight()*.36f)).reduced(2,3));
        auto bottom=r.removeFromBottom(52);auto footer=bottom.removeFromTop(31);
        for(auto* t:{&autoGain,&autoRelease,&external,&bypass})t->setBounds(footer.removeFromLeft(std::max(92,footer.getWidth()/7)).reduced(2));
        a.setBounds(footer.removeFromLeft(35).reduced(2));b.setBounds(footer.removeFromLeft(35).reduced(2));copyA.setBounds(footer.removeFromLeft(105).reduced(2));
        for(int row=0;row<2;++row){
            auto line=r.removeFromTop(r.getHeight()/(2-row));int cols=row?6:7;
            for(int c=0;c<cols;++c){auto bounds=line.removeFromLeft(line.getWidth()/(cols-c)).reduced(3);if(auto* k=knobs[(size_t)(row*7+c)].get())k->setBounds(bounds);}
        }
    }
};
}
juce::AudioProcessorEditor* KnockProcessor::createEditor(){return new KnockEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new KnockProcessor();}
