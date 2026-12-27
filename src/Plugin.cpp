#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#if defined(AIJAM_PLUGIN_DYNAMIC)
#include "PluginAudioCpp.h"
#endif
#include "PluginRuntime.h"
#include "Diagnostics.h"
#include "PluginLook.h"
#include "PerformanceEditor.h"
#include "GenerationPanel.h"
#include "StylePicker.h"
#include "ModelFiles.h"
#include <limits>

namespace {
using performance::Settings;
class Processor final : public juce::AudioProcessor, public performance::Host,
                        private performance::LiveAutomation, private juce::Timer,
                        private juce::AudioProcessorValueTreeState::Listener {
    static constexpr std::array<const char*,3> partIds{"bass","drums","other"};
    std::array<std::atomic<float>*,3> partParams{};
    std::array<std::atomic<float>*,7> dialParams{};
    std::atomic<float>* runParam=nullptr;
    unsigned appliedParts=0;
    jam::GenerationSettings appliedGeneration;
    std::atomic<bool> sessionStarted{false},bypassed{false};
    std::atomic<float>* wetParam=nullptr;
    std::atomic<float>* dryParam=nullptr;
public:
    static constexpr std::array<const char*,7> dialIds{
        "styleGuidance","audioGuidance","roleGuidance","temperature","topK","sensitivity","silence"};
    jam::PluginRuntime runtime;
    std::atomic<int> lastHostBlock{0};
    juce::AudioProcessorValueTreeState params;
    Processor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
        params(*this,nullptr,"PARAMETERS",makeParams()) {
        wetParam=params.getRawParameterValue("wet");
        dryParam=params.getRawParameterValue("dry");
        runParam=params.getRawParameterValue("run");
        for(size_t i=0;i<partIds.size();++i)partParams[i]=params.getRawParameterValue(partIds[i]);
        for(size_t i=0;i<dialIds.size();++i)dialParams[i]=params.getRawParameterValue(dialIds[i]);
        params.addParameterListener("aiMute",this);
        params.addParameterListener("inputMute",this);
        setLatencySamples(0);
        startTimerHz(40);
    }
    ~Processor() override {
        stopTimer();
        params.removeParameterListener("aiMute",this);
        params.removeParameterListener("inputMute",this);
    }
    // The host can automate either mute while the editor is closed.
    void parameterChanged(const juce::String& id,float value) override {
        auto& e=runtime.engine;
        (id=="inputMute"?e.inputMuted:e.aiMuted).store(value>=.5f,std::memory_order_relaxed);
    }
    void gesture(const char* id,float normalised) {
        auto* param=params.getParameter(id);
        if(juce::approximatelyEqual(param->getValue(),normalised))return;
        param->beginChangeGesture();
        param->setValueNotifyingHost(normalised);
        param->endChangeGesture();
    }
    void setMuted(bool input,bool muted) override {
        gesture(input?"inputMute":"aiMute",muted?1.f:0.f);
    }
    performance::LiveAutomation* automation() override {return this;}
    const performance::LiveAutomation* automation() const override {return this;}
    unsigned partMask() const override {
        unsigned mask=0;
        for(size_t i=0;i<partParams.size();++i)
            if(partParams[i]->load(std::memory_order_relaxed)>=.5f)mask|=1u<<i;
        return mask;
    }
    void setParts(unsigned mask) override {
        for(size_t i=0;i<partIds.size();++i)gesture(partIds[i],(mask&(1u<<i))?1.f:0.f);
    }
    jam::GenerationSettings generation() const override {
        jam::GenerationSettings g;
        for(size_t i=0;i<5;++i)g.set(i,dialParams[i]->load(std::memory_order_relaxed));
        g.inputSensitivity=jam::normaliseInputSensitivity(dialParams[5]->load(std::memory_order_relaxed));
        g.silenceSeconds=jam::normaliseSilenceSeconds(dialParams[6]->load(std::memory_order_relaxed));
        return g;
    }
    void resetDials() override {
        for(auto* id:dialIds)gesture(id,params.getParameter(id)->getDefaultValue());
    }
    static juce::AudioProcessorValueTreeState::ParameterLayout makeParams(){
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"wet",1},"AI level",juce::NormalisableRange<float>(0.f,1.f,.01f),performance::defaultMixLevel));
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"dry",1},"Input level",juce::NormalisableRange<float>(0.f,1.f,.01f),performance::defaultMixLevel));
        p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"aiMute",2},"AI mute",false));
        p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"inputMute",2},"Input mute",true));
        const char* names[]={"Bass","Drums","Other"};
        for(size_t i=0;i<partIds.size();++i)
            p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{partIds[i],2},names[i],(jam::defaultRoleMask&(1u<<i))!=0));
        for(size_t i=0;i<dialIds.size();++i){
            const auto d=jam::dialSpec(i);
            auto range=juce::NormalisableRange<float>(float(d.low),float(d.high),float(d.step));
            auto attributes=juce::AudioParameterFloatAttributes{}.withLabel(i==6?"s":"");
            if(i<5){
                // Match the on-screen knob, with its default at twelve o'clock.
                range=juce::NormalisableRange<float>(float(d.low),float(d.high),
                    [i](float,float,float pos){return float(jam::GenerationSettings::fromPosition(i,pos));},
                    [i](float,float,float v){return float(jam::GenerationSettings::toPosition(i,v));});
                range.interval=float(d.step);
            }else if(i==5){
                range=juce::NormalisableRange<float>(float(d.low),float(d.high),
                    [](float,float,float pos){return float(jam::sensitivityFromPosition(pos));},
                    [](float,float,float v){return float(jam::sensitivityToPosition(v));});
                range.interval=float(d.step);
                attributes=attributes.withLabel("dBFS")
                    .withStringFromValueFunction([](float value,int){
                        return juce::String(jam::thresholdDbFS(jam::normaliseInputSensitivity(value)),1);
                    })
                    .withValueFromStringFunction([](const juce::String& text){
                        return float(jam::sensitivityForDbFS(text.getDoubleValue()));
                    });
            }
            if(i==6)attributes=attributes.withStringFromValueFunction([](float value,int){return juce::String(value,1);});
            auto name=i<5?jam::generationSpecs[i].label:i==5?"Input sensitivity":"Silence timeout";
            p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{dialIds[i],2},name,range,float(d.initial),attributes));
        }
        p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"run",2},"Start / Stop",false));
        return p;
    }
    jam::Engine& getEngine() override {return runtime.engine;}
    bool armed() const override {return runtime.armed();}
    void stopSession() override {
        runtime.stop();sessionStarted=false;
        gesture("run",0.f);
    }
    void unload() override {runtime.unload();}
    int rateHz() const override {return runtime.sampleRate();}
    int blockSize() const override {const auto n=lastHostBlock.load();return n?n:getBlockSize();}
    bool callbackStalled() const override {return runtime.callbackStalled()&&!runtime.awaitingFirstBlock();}
    bool interrupted() const override {return runtime.hostInterrupted.load();}
    juce::String warning() const override {return interrupted()?"Host paused. Restart the session.":"";}
    void settingsChanged() override {
        updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
    }
    juce::String timingReport() const override {
        const auto hz=rateHz();
        const auto lead=hz?juce::String(jam::pluginLead(hz,getSettings().trim)*1000.0/hz,2)+" ms":juce::String("unavailable");
        return "Host block (last / nominal): "+juce::String(lastHostBlock.load())+" / "+juce::String(getBlockSize())+
               " samples | Scheduled lead: "+lead;
    }
    bool beginSession() {
        if(isNonRealtime()||bypassed.load()||!jam::supportedRate(rateHz()))return false;
        const auto s=getSettings();
        if(!validModel(s)||s.prompt.trim().isEmpty())return false;
        jam::Config cfg{s.path.toStdString(),s.prompt.toStdString(),std::string(jam::roleToken(s.parts))};
        cfg.generation=s.generation;
        if(!runtime.start(std::move(cfg),s.trim))return false;
        appliedParts=s.parts;
        appliedGeneration=s.generation;
        sessionStarted=true;
        return true;
    }
    bool start() override {
        if(!beginSession())return false;
        gesture("run",1.f);
        return true;
    }
    // DAW callbacks may run on the audio thread. Only the message thread
    // starts sessions or queues MRT3 changes, even with the editor closed.
    void timerCallback() override {
        // Observe host automation as one mask, even when stopped or the editor is closed.
        // Individual parameter callbacks would remember partial masks on the way to Auto.
        const auto mask=partMask();
        manualParts.remember(mask);
        if(runParam->load(std::memory_order_relaxed)<.5f){
            if(sessionStarted){runtime.stop();sessionStarted=false;}
            return;
        }
        if(!sessionStarted){
            if(!runtime.engine.finished.load())return; // previous session still draining
            try{if(beginSession())return;}catch(const std::exception&){}
        }else if(armed()){
            const auto g=generation();
            if(g.inputSensitivity!=appliedGeneration.inputSensitivity)runtime.engine.setInputSensitivity(g.inputSensitivity);
            if(g.silenceSeconds!=appliedGeneration.silenceSeconds)runtime.engine.setSilenceTimeout(g.silenceSeconds);
            if(mask!=appliedParts||g.units!=appliedGeneration.units)runtime.engine.updateLiveControls(mask,g);
            appliedParts=mask;
            appliedGeneration=g;
            return;
        }
        // Re-arm only on a fresh On after a failed start, bypass or host interruption.
        sessionStarted=false;
        params.getParameter("run")->setValueNotifyingHost(0.f);
    }
    const juce::String getName() const override{return "AI Jam";}
    bool acceptsMidi()const override{return false;}
    bool producesMidi()const override{return false;}
    bool isMidiEffect()const override{return false;}
    // Live accompaniment can continue through silent input; do not advertise
    // a zero tail to a host that can suspend processing based on silence.
    double getTailLengthSeconds()const override{return isNonRealtime()?0.0:std::numeric_limits<double>::infinity();}
    int getNumPrograms()override{return 1;}
    int getCurrentProgram()override{return 0;}
    void setCurrentProgram(int)override{}
    const juce::String getProgramName(int)override{return {};}
    void changeProgramName(int,const juce::String&)override{}
    bool hasEditor()const override{return true;}
    juce::AudioProcessorEditor* createEditor()override;
    bool isBusesLayoutSupported(const BusesLayout& l)const override{
        auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();
        return (in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo())&&out==juce::AudioChannelSet::stereo();
    }
    void prepareToPlay(double sr,int)override{
        lastHostBlock.store(0);bypassed=false;
        runtime.prepare(std::abs(sr-44100.0)<.5?44100:std::abs(sr-48000.0)<.5?48000:0);
    }
    void releaseResources()override{runtime.release();}
    void reset()override{runtime.resetHostState();}
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{process(b,false);}
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{process(b,true);}
    void process(juce::AudioBuffer<float>& b,bool bypass) noexcept {
        juce::ScopedNoDenormals guard;
        bypassed.store(bypass,std::memory_order_relaxed);
        auto n=b.getNumSamples();if(n<=0||b.getNumChannels()<2)return;
        lastHostBlock.store(n,std::memory_order_relaxed);
        // Gig Performer live audio is independent of the host transport.
        runtime.engine.wet.store(wetParam->load(std::memory_order_relaxed),std::memory_order_relaxed);
        const float dry=runtime.engine.inputMuted.load()?0.f:dryParam->load(std::memory_order_relaxed);
        runtime.process(b.getWritePointer(0),b.getWritePointer(1),n,getTotalNumInputChannels(),dry,bypass||isNonRealtime());
    }
    void getStateInformation(juce::MemoryBlock& dest)override{
        auto s=getSettings();juce::XmlElement root("AIJAM_VST3");root.setAttribute("version",1);root.setAttribute("model",s.path);root.setAttribute("prompt",s.prompt);writeParts(root,s.parts);root.setAttribute("trim",s.trim);writeGeneration(root,s.generation);
        performance::writeMutes(root,runtime.engine);
        root.setAttribute("metersEnabled",runtime.engine.metersEnabled.load());
        auto state=params.copyState();
        // A session is a live command. Reopening a project must not start CUDA.
        state.getChildWithProperty("id","run").setProperty("value",0.f,nullptr);
        if(auto xml=state.createXml())root.addChildElement(xml.release());
        copyXmlToBinary(root,dest);
    }
    void setStateInformation(const void* data,int size)override{
        auto root=getXmlFromBinary(data,size);if(!root||!root->hasTagName("AIJAM_VST3"))return;
        auto* p=root->getChildByName("PARAMETERS");
        if(!p)return;
        runtime.resetHostState();
        Settings s;s.path=root->getStringAttribute("model");s.prompt=root->getStringAttribute("prompt",s.prompt);s.parts=jam::validRoleMask(root->getIntAttribute("parts",jam::defaultRoleMask));auto trim=root->getDoubleAttribute("trim");s.trim=std::isfinite(trim)?juce::jlimit(-80.,80.,trim):0.;s.generation=readGeneration(*root);setSettings(s);
        {
            auto state=juce::ValueTree::fromXml(*p);
            // Older versions stored parts, generation and the input lock as XML attributes.
            // Insert missing parameters before replaceState to avoid inheriting
            // the previously loaded project's automation values.
            auto migrate=[&](const char* id,float value) {
                if(!state.getChildWithProperty("id",id).isValid())
                    state.addChild(juce::ValueTree("PARAM",{{"id",id},{"value",value}}),0,nullptr);
            };
            migrate("aiMute",root->getBoolAttribute("aiMuted",false));
            migrate("inputMute",root->getBoolAttribute("inputLocked",!state.getChildWithProperty("id","dry").isValid()));
            for(size_t i=0;i<partIds.size();++i)migrate(partIds[i],(s.parts&(1u<<i))?1.f:0.f);
            for(size_t i=0;i<5;++i)migrate(dialIds[i],float(s.generation.value(i)));
            migrate(dialIds[5],float(s.generation.inputSensitivity));
            migrate(dialIds[6],float(s.generation.silenceSeconds));
            migrate("run",0.f);
            state.getChildWithProperty("id","run").setProperty("value",0.f,nullptr);
            if(performance::legacyLock(*root)){
                auto dry=state.getChildWithProperty("id","dry");
                if(dry.isValid() && static_cast<float>(dry["value"])==0.f)
                    dry.setProperty("value",performance::defaultMixLevel,nullptr);
            }
            params.replaceState(state);
            restoreManualParts(*root,partMask());
            sessionStarted=false;
        }
        runtime.engine.metersEnabled=root->getBoolAttribute("metersEnabled",true);
    }
};
class Editor final : public juce::AudioProcessorEditor {
    Processor& owner;
    performance::Look look;
    PerformanceEditor panel;
    using Attachment=juce::AudioProcessorValueTreeState::SliderAttachment;
    Attachment wetAttach,dryAttach;
    std::array<std::unique_ptr<Attachment>,7> dialAttachments;
public:
    explicit Editor(Processor& proc):AudioProcessorEditor(proc),owner(proc),panel(proc,look),
        wetAttach(proc.params,"wet",panel.wetSlider()),dryAttach(proc.params,"dry",panel.drySlider()) {
        for(size_t i=0;i<dialAttachments.size();++i)
            dialAttachments[i]=std::make_unique<Attachment>(proc.params,Processor::dialIds[i],panel.liveDial(i));
        proc.runtime.previewEnabled=true;
        addAndMakeVisible(panel);
        panel.syncMix();
        setSize(PerformanceEditor::defaultWidth,PerformanceEditor::defaultHeight);setResizable(true,false);setResizeLimits(620,576,1000,800);
    }
    ~Editor() override {panel.endMeterDrag();owner.runtime.previewEnabled=false;}
    void resized() override {panel.setBounds(getLocalBounds());}
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
