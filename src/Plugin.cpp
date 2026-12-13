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
class Processor final : public juce::AudioProcessor, public performance::Host {
    std::atomic<float>* wetParam=nullptr;
    std::atomic<float>* dryParam=nullptr;
public:
    jam::PluginRuntime runtime;
    std::atomic<int> lastHostBlock{0};
    // Separate from the host's automated gain. A locked send must stay silent
    // even while the editor is closed. Legacy states have no lock.
    void lockInput(bool lock) override {
        if(lock)inputLocked.store(true);
        auto* gain=params.getParameter("dry");
        gain->beginChangeGesture();
        gain->setValueNotifyingHost(0.f);
        gain->endChangeGesture();
        if(!lock)inputLocked.store(false);
        updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
    }
    juce::AudioProcessorValueTreeState params;
    Processor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
        params(*this,nullptr,"PARAMETERS",makeParams()) {wetParam=params.getRawParameterValue("wet");dryParam=params.getRawParameterValue("dry");setLatencySamples(0); }
    static juce::AudioProcessorValueTreeState::ParameterLayout makeParams(){
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"wet",1},"AI level",juce::NormalisableRange<float>(0.f,1.f,.01f),.8f));
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"dry",1},"Input level",juce::NormalisableRange<float>(0.f,1.f,.01f),jam::pluginDefaultDry));
        return p;
    }
    jam::Engine& getEngine() override {return runtime.engine;}
    bool armed() const override {return runtime.armed();}
    void stopSession() override {runtime.stop();}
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
    bool start() override {auto s=getSettings();if(!validModel(s))return false;jam::Config cfg{s.path.toStdString(),s.prompt.toStdString(),std::string(jam::roleToken(s.parts))};cfg.generation=s.generation;return runtime.start(std::move(cfg),s.trim);}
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
        lastHostBlock.store(0);
        runtime.prepare(std::abs(sr-44100.0)<.5?44100:std::abs(sr-48000.0)<.5?48000:0);
    }
    void releaseResources()override{runtime.release();}
    void reset()override{runtime.resetHostState();}
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{process(b,false);}
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer&)override{process(b,true);}
    void process(juce::AudioBuffer<float>& b,bool bypass) noexcept {
        juce::ScopedNoDenormals guard;
        auto n=b.getNumSamples();if(n<=0||b.getNumChannels()<2)return;
        lastHostBlock.store(n,std::memory_order_relaxed);
        // Gig Performer live audio is independent of the host transport.
        runtime.engine.wet.store(wetParam->load(std::memory_order_relaxed),std::memory_order_relaxed);
        const float dry=inputLocked.load()?0.f:dryParam->load(std::memory_order_relaxed);
        runtime.process(b.getWritePointer(0),b.getWritePointer(1),n,getTotalNumInputChannels(),dry,bypass||isNonRealtime());
    }
    void getStateInformation(juce::MemoryBlock& dest)override{
        auto s=getSettings();juce::XmlElement root("AIJAM_VST3");root.setAttribute("version",1);root.setAttribute("model",s.path);root.setAttribute("prompt",s.prompt);root.setAttribute("parts",static_cast<int>(s.parts));root.setAttribute("trim",s.trim);writeGeneration(root,s.generation);
        root.setAttribute("inputLocked",inputLocked.load());
        root.setAttribute("metersEnabled",runtime.engine.metersEnabled.load());
        if(auto xml=params.copyState().createXml())root.addChildElement(xml.release());
        copyXmlToBinary(root,dest);
    }
    void setStateInformation(const void* data,int size)override{
        auto root=getXmlFromBinary(data,size);if(!root||!root->hasTagName("AIJAM_VST3"))return;
        inputLocked=true;
        runtime.resetHostState();Settings s;s.path=root->getStringAttribute("model");s.prompt=root->getStringAttribute("prompt",s.prompt);s.parts=jam::validRoleMask(root->getIntAttribute("parts",jam::defaultRoleMask));auto trim=root->getDoubleAttribute("trim");s.trim=std::isfinite(trim)?juce::jlimit(-80.,80.,trim):0.;s.generation=readGeneration(*root);setSettings(std::move(s));
        if(auto* p=root->getChildByName("PARAMETERS"))params.replaceState(juce::ValueTree::fromXml(*p));
        inputLocked=root->getBoolAttribute("inputLocked",false);
        runtime.engine.metersEnabled=root->getBoolAttribute("metersEnabled",true);
    }
};
class Editor final : public juce::AudioProcessorEditor {
    Processor& owner;
    PerformanceEditor panel;
    juce::AudioProcessorValueTreeState::SliderAttachment wetAttach,dryAttach;
public:
    explicit Editor(Processor& proc):AudioProcessorEditor(proc),owner(proc),panel(proc),
        wetAttach(proc.params,"wet",panel.wetSlider()),dryAttach(proc.params,"dry",panel.drySlider()) {
        proc.runtime.previewEnabled=true;
        addAndMakeVisible(panel);
        panel.syncMix();
        setSize(PerformanceEditor::defaultWidth,PerformanceEditor::defaultHeight);setResizable(true,false);setResizeLimits(620,576,1000,800);
    }
    ~Editor() override {owner.runtime.previewEnabled=false;}
    void resized() override {panel.setBounds(getLocalBounds());}
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
