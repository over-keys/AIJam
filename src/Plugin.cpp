#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#if defined(AIJAM_PLUGIN_DYNAMIC)
#include "PluginAudioCpp.h"
#endif
#include "PluginRuntime.h"
#include "Diagnostics.h"
#include "PluginLook.h"
#include "PerformanceControls.h"
#include "GenerationPanel.h"
#include "StylePicker.h"
#include "ModelFiles.h"
#include <limits>

namespace {
struct Settings {
    juce::String path{jam::defaultDownloadedModel()}, prompt{jam::builtinStyles[0].prompt};
    unsigned parts=jam::defaultRoleMask;
    double trim=0;
    jam::GenerationSettings generation;
};
class Processor final : public juce::AudioProcessor {
    mutable std::mutex stateMutex;
    Settings settings;
    std::atomic<unsigned> stateRevision{0};
    std::atomic<float>* wetParam=nullptr;
    std::atomic<float>* dryParam=nullptr;
public:
    jam::PluginRuntime runtime;
    std::atomic<int> lastHostBlock{0};
    // Separate from the host's automated gain. A locked send must stay silent
    // even while the editor is closed. Legacy states have no lock.
    std::atomic<bool> inputLocked{true};
    void lockInput(bool lock) {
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
    Settings getSettings() const {std::lock_guard<std::mutex> l(stateMutex);return settings;}
    unsigned revision()const noexcept{return stateRevision.load();}
    bool setSettings(Settings s){
        // Return true only for a real change. Never call a host while holding
        // stateMutex, as it may immediately request a copy of the state.
        std::lock_guard<std::mutex> l(stateMutex);
        if(s.path==settings.path && s.prompt==settings.prompt && s.parts==settings.parts &&
           s.trim==settings.trim && s.generation==settings.generation) return false;
        if(runtime.armed()){
            if(s.generation.silenceSeconds!=settings.generation.silenceSeconds)
                runtime.engine.setSilenceTimeout(s.generation.silenceSeconds);
            if(s.generation.inputSensitivity!=settings.generation.inputSensitivity)
                runtime.engine.setInputSensitivity(s.generation.inputSensitivity);
            if(s.parts!=settings.parts||s.generation.units!=settings.generation.units)
                runtime.engine.updateLiveControls(s.parts,s.generation);
        }
        settings=std::move(s);++stateRevision;return true;
    }
    bool validModel(const Settings& s)const {return juce::File::isAbsolutePath(s.path)&&juce::File(s.path).existsAsFile();}
    bool start(){auto s=getSettings();if(!validModel(s))return false;jam::Config cfg{s.path.toStdString(),s.prompt.toStdString(),std::string(jam::roleToken(s.parts))};cfg.generation=s.generation;return runtime.start(std::move(cfg),s.trim);}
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
        if(auto xml=params.copyState().createXml())root.addChildElement(xml.release());
        copyXmlToBinary(root,dest);
    }
    void setStateInformation(const void* data,int size)override{
        auto root=getXmlFromBinary(data,size);if(!root||!root->hasTagName("AIJAM_VST3"))return;
        inputLocked=true;
        runtime.resetHostState();Settings s;s.path=root->getStringAttribute("model");s.prompt=root->getStringAttribute("prompt",s.prompt);s.parts=jam::validRoleMask(root->getIntAttribute("parts",jam::defaultRoleMask));auto trim=root->getDoubleAttribute("trim");s.trim=std::isfinite(trim)?juce::jlimit(-80.,80.,trim):0.;s.generation=readGeneration(*root);setSettings(std::move(s));
        if(auto* p=root->getChildByName("PARAMETERS"))params.replaceState(juce::ValueTree::fromXml(*p));
        inputLocked=root->getBoolAttribute("inputLocked",false);
    }
};
#include "PerformanceEditor.h"
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
