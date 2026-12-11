#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginAudioCpp.h"
#include "PluginRuntime.h"
#include "Diagnostics.h"
#include "PluginLook.h"
#include "RoleSelector.h"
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
        runtime.process(b.getWritePointer(0),b.getWritePointer(1),n,getTotalNumInputChannels(),dryParam->load(std::memory_order_relaxed),bypass||isNonRealtime());
    }
    void getStateInformation(juce::MemoryBlock& dest)override{
        auto s=getSettings();juce::XmlElement root("AIJAM_VST3");root.setAttribute("version",1);root.setAttribute("model",s.path);root.setAttribute("prompt",s.prompt);root.setAttribute("parts",static_cast<int>(s.parts));root.setAttribute("trim",s.trim);writeGeneration(root,s.generation);
        if(auto xml=params.copyState().createXml())root.addChildElement(xml.release());copyXmlToBinary(root,dest);
    }
    void setStateInformation(const void* data,int size)override{
        auto root=getXmlFromBinary(data,size);if(!root||!root->hasTagName("AIJAM_VST3"))return;
        runtime.resetHostState();Settings s;s.path=root->getStringAttribute("model");s.prompt=root->getStringAttribute("prompt",s.prompt);s.parts=jam::validRoleMask(root->getIntAttribute("parts",jam::defaultRoleMask));auto trim=root->getDoubleAttribute("trim");s.trim=std::isfinite(trim)?juce::jlimit(-80.,80.,trim):0.;s.generation=readGeneration(*root);setSettings(std::move(s));
        if(auto* p=root->getChildByName("PARAMETERS"))params.replaceState(juce::ValueTree::fromXml(*p));
    }
};
class Editor final:public juce::AudioProcessorEditor,private juce::Timer {
    Processor& p;JamLook look;
    juce::Label title,subtitle,modelLabel,styleLabel,presetLabel,partsLabel,wetLabel,dryLabel,trimLabel,status,diag,cache;
    juce::TextEditor path,prompt;
    RoleSelector roles;
    StylePicker styles{prompt};
    juce::TextButton advanced{"Advanced"};
    jam::GenerationSettings generation;
    juce::Slider wet,dry,trim;
    juce::TextButton browse{"Browse..."},start{"Start session"},unload{"Unload model"},copy{"Copy diagnostics"};
    juce::AudioProcessorValueTreeState::SliderAttachment wetAttach,dryAttach;
    std::unique_ptr<juce::FileChooser> chooser;
    unsigned previousBacklog=0;
    unsigned seen=0;bool restoring=false;juce::String localError;
    juce::Rectangle<int> card1,card2;
    void label(juce::Label& l,const juce::String& s,bool muted=false){l.setText(s,juce::dontSendNotification);l.setFont(juce::FontOptions(14.f));if(muted)l.setColour(juce::Label::textColourId,ui::muted);addAndMakeVisible(l);}
    void slider(juce::Slider& s){s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);addAndMakeVisible(s);}
    void load(){restoring=true;auto s=p.getSettings();path.setText(s.path,false);prompt.setText(s.prompt,false);roles.setMask(static_cast<int>(s.parts));trim.setValue(s.trim,juce::dontSendNotification);generation=s.generation;styles.restore();seen=p.revision();restoring=false;}
    void store(){
        if(restoring)return;
        localError.clear();
        if(seen!=p.revision()){load();return;}
        const bool changed=p.setSettings({path.getText(),prompt.getText(),roles.bits(),trim.getValue(),generation});
        seen=p.revision();
        if(changed)
            p.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
    }
    void openAdvanced(){
        const bool armed=p.runtime.armed();
        if(!armed&&!p.runtime.engine.finished.load())return;
        auto panel=std::make_unique<GenerationPanel>(generation,[safe=juce::Component::SafePointer<Editor>(this)](jam::GenerationSettings g){
            if(safe&&(safe->p.runtime.armed()||safe->p.runtime.engine.finished.load())&&safe->seen==safe->p.revision()){
                safe->generation=g;safe->store();
            }
        });
        juce::CallOutBox::launchAsynchronously(std::move(panel),advanced.getBounds(),this);
    }
    juce::String diagnostic()const{auto& e=p.runtime.engine;return "Compute avg / P95 / peak: "+juce::String(e.meanMs.load(),1)+" / "+juce::String(e.p95Ms.load(),1)+" / "+juce::String(e.peakMs.load(),1)+" ms\nGaps: "+juce::String((juce::int64)e.gapEvents.load())+"  |  Late: "+juce::String((juce::int64)e.late.load())+" samples  |  Queue: "+juce::String((int)e.inputBacklog.load())+" / "+juce::String((int)e.maxBacklog.load())+"\nWet clips: "+juce::String((juce::int64)e.clipped.load())+"  |  Model loads: "+juce::String((int)e.modelLoads.load());}
    void copyDiagnostics()const {
        const auto settings=p.getSettings();
        const auto hz=p.runtime.sampleRate();
        const auto& engine=p.runtime.engine;
        const auto file=settings.path.fromLastOccurrenceOf("\\",false,false).fromLastOccurrenceOf("/",false,false);
        const auto lead=hz ? juce::String(jam::pluginLead(hz,settings.trim)*1000.0/hz,2)+" ms" : juce::String("unavailable");
        const auto report=jam::reportHeader()+"\n"+status.getText()+"\n"+subtitle.getText()+
            "\nHost block (last / nominal): "+juce::String(p.lastHostBlock.load())+" / "+juce::String(p.getBlockSize())+" samples"+
            "\nSelected model (filename hint): "+jam::modelFormat(file)+" | Parts: "+juce::String(jam::roleToken(settings.parts).data())+
            "\nTiming trim: "+juce::String(settings.trim,1)+" ms | Scheduled lead: "+lead+
            "\n"+generationSummary(settings.generation)+"\n"+diagnostic()+
            "\nSteps over 40 ms / total: "+juce::String((juce::int64)engine.slow.load())+" / "+juce::String((juce::int64)engine.processed.load());
        juce::SystemClipboard::copyTextToClipboard(report);
    }
    void timerCallback()override{
        if(seen!=p.revision())load();auto& e=p.runtime.engine;bool busy=!e.finished.load();bool armed=p.runtime.armed();auto hz=p.runtime.sampleRate();
        for(auto* c:std::initializer_list<juce::Component*>{&path,&browse,&prompt,&trim,&styles})c->setEnabled(!busy);
        roles.setEnabled(!busy||armed);advanced.setEnabled(!busy||armed);
        start.setButtonText(armed?"Stop session":busy?"Stopping...":"Start session");start.setEnabled(armed||(!busy&&jam::supportedRate(hz)));
        unload.setEnabled(!busy&&e.retained.load());
        status.setText(localError.isNotEmpty()?localError:!jam::supportedRate(hz)?"Set the host to 44.1 or 48 kHz.":(!busy&&p.runtime.hostInterrupted.load())?"Host audio paused. Start again.":juce::String(e.getStatus()),juce::dontSendNotification);
        const auto load=jam::loadSummary(e,previousBacklog);
        subtitle.setText("MAGENTA REALTIME 3  /  VST3  /  "+(hz?juce::String(hz/1000.0,1)+" kHz":"No supported host rate")+
                         (load.isEmpty()?juce::String{}:"  /  "+load),juce::dontSendNotification);
        cache.setText(e.retained.load()?"Model retained in GPU memory":"Model not loaded",juce::dontSendNotification);diag.setText(diagnostic(),juce::dontSendNotification);
    }
public:
    explicit Editor(Processor& proc):AudioProcessorEditor(proc),p(proc),wetAttach(p.params,"wet",wet),dryAttach(p.params,"dry",dry){
        setLookAndFeel(&look);setSize(680,576);setResizable(true,false);setResizeLimits(620,576,1000,800);
        label(title,"AI Jam");title.setFont(juce::FontOptions(30.f,juce::Font::bold));label(subtitle,{},true);label(modelLabel,"GGUF model");label(styleLabel,"Style prompt");label(presetLabel,"Style");label(partsLabel,"AI parts");label(wetLabel,"AI level");label(dryLabel,"Dry level");label(trimLabel,"Timing trim");label(status,{});label(diag,{},true);diag.setJustificationType(juce::Justification::topLeft);label(cache,{},true);
        for(auto* c:std::initializer_list<juce::Component*>{&path,&prompt,&roles,&browse,&start,&unload,&copy,&styles,&advanced})addAndMakeVisible(c);
        path.setTextToShowWhenEmpty("Choose Q8_0 or F16 GGUF",ui::muted);slider(wet);slider(dry);slider(trim);wet.setNumDecimalPlacesToDisplay(2);dry.setNumDecimalPlacesToDisplay(2);dry.setTooltip("0 = AI accompaniment only. Keep at 0 for a separate SYNCROOM send path.");trim.setRange(-80,80,1);trim.setTextValueSuffix(" ms");
        path.onTextChange=[this]{store();};prompt.onTextChange=[this]{styles.syncPrompt();store();};roles.onChange=[this]{store();};trim.onValueChange=[this]{store();};
        styles.onChange=[this]{store();};styles.onMessage=[this](const juce::String& msg){localError=msg;};advanced.onClick=[this]{openAdvanced();};
        browse.onClick=[this]{chooser=std::make_unique<juce::FileChooser>("Select Magenta RealTime 3 GGUF",jam::downloadedModelsDirectory(),"*.gguf");auto safe=juce::Component::SafePointer<Editor>(this);chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& fc){if(safe&&safe->p.runtime.engine.finished.load()&&fc.getResult().existsAsFile())safe->path.setText(fc.getResult().getFullPathName());});};
        start.setColour(juce::TextButton::buttonColourId,ui::accent);start.setColour(juce::TextButton::textColourOffId,ui::bg);
        start.onClick=[this]{localError.clear();if(p.runtime.armed())p.runtime.stop();else if(p.runtime.engine.finished.load()){store();try{if(!p.start())localError="Choose a valid model and supported host sample rate.";}catch(const std::exception& ex){localError=juce::String(ex.what());}}timerCallback();};
        unload.onClick=[this]{localError.clear();p.runtime.unload();timerCallback();};copy.onClick=[this]{copyDiagnostics();};
        load();timerCallback();startTimerHz(5);
    }
    ~Editor()override{stopTimer();setLookAndFeel(nullptr);}
    void paint(juce::Graphics& g)override{g.fillAll(ui::bg);for(auto r:{card1,card2}){g.setColour(ui::card);g.fillRoundedRectangle(r.toFloat(),10);g.setColour(ui::edge);g.drawRoundedRectangle(r.toFloat().reduced(.5f),10,1);}}
    void resized()override{
        auto a=getLocalBounds().reduced(20);title.setBounds(a.removeFromTop(40));subtitle.setBounds(a.removeFromTop(22));a.removeFromTop(12);card1=a.removeFromTop(204);auto c=card1.reduced(12);auto row=[](juce::Rectangle<int>& r,juce::Label& l,juce::Component& x){auto line=r.removeFromTop(30);l.setBounds(line.removeFromLeft(110));x.setBounds(line);r.removeFromTop(6);};
        auto m=c.removeFromTop(30);modelLabel.setBounds(m.removeFromLeft(110));browse.setBounds(m.removeFromRight(90));m.removeFromRight(6);path.setBounds(m);c.removeFromTop(6);row(c,presetLabel,styles);row(c,styleLabel,prompt);auto parts=c.removeFromTop(30);partsLabel.setBounds(parts.removeFromLeft(110));advanced.setBounds(parts.removeFromRight(100));parts.removeFromRight(8);roles.setBounds(parts);c.removeFromTop(6);row(c,trimLabel,trim);a.removeFromTop(12);
        card2=a.removeFromTop(98);c=card2.reduced(12);row(c,wetLabel,wet);row(c,dryLabel,dry);a.removeFromTop(8);auto foot=a.removeFromBottom(42);start.setBounds(foot.removeFromRight(152));foot.removeFromRight(8);status.setBounds(foot);auto lower=a.removeFromBottom(28);unload.setBounds(lower.removeFromRight(110));lower.removeFromRight(8);cache.setBounds(lower);copy.setBounds(a.removeFromRight(136).removeFromTop(30));diag.setBounds(a);
    }
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
