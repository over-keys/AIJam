#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "JamEngine.h"
#include "MixRecorder.h"
#include "Diagnostics.h"
#include "RoleSelector.h"
#include "GenerationPanel.h"
#include "StylePicker.h"
#include "ModelFiles.h"
#include <initializer_list>

#include "PluginLook.h"

class MainComponent final : public juce::Component, private juce::AudioIODeviceCallback, private juce::Timer {
    JamLook look;
    juce::AudioDeviceManager devices;
    juce::AudioDeviceSelectorComponent selector{devices,1,2,2,2,false,false,false,false};
    juce::Viewport selectorView;
    jam::Engine engine;
    jam::MixRecorder recorder;
    juce::TextButton recordMix{"Record mix"}, showRecording{"Show file"};
    juce::Label recordingStatus;
    juce::File lastRecording;
    juce::String recordingError;
    int recordingRate=jam::rate;
    juce::Label title, modelLabel, promptLabel, roleLabel, wetLabel, dryLabel, offsetLabel, state, timing, health, meters;
    juce::TextEditor model, prompt;
    juce::TextButton browse{"Browse..."}, start{"Start session"}, copyDiag{"Copy diagnostics"}, release{"Unload model"};
    juce::TextButton performanceTab{"Performance"}, setupTab{"Audio & model"}, diagnosticsTab{"Diagnostics"};
    juce::Label subtitle, deviceSummary, modelSummary, sessionHeading, mixHeading, setupHeading, diagHeading, cacheLabel, persistence, detail;
    juce::Rectangle<int> firstCard, secondCard, inputMeter, aiMeter;
    enum class Page { performance, setup, diagnostics };
    Page page=Page::performance;
    bool dirty=false, restoring=true;
    using UiClock=std::chrono::steady_clock;
    UiClock::time_point saveAt{}, audioPollAt{};
    juce::String savedAudioXml, settingsWarning, lastSessionStatus;

    RoleSelector role;
    StylePicker styles{prompt};
    juce::Label presetLabel;
    juce::TextButton advanced{"Advanced"};
    jam::GenerationSettings generation, sessionGeneration;
    juce::File settingsFile=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("AI Jam").getChildFile("settings.xml");
    juce::Slider wet,dry,offset;
    std::unique_ptr<juce::FileChooser> chooser;
    bool attached=false,active=false,stopPending=false,releasing=false,wasLive=false;
    std::atomic<bool> deviceChanged{false};
    juce::String deviceAtStart, modelAtStart, sessionRole, stopReason;
    unsigned previousBacklog=0;
    double sessionTrim=0;
    int hardwareSamples=0, leadSamples=0, deviceRate=jam::rate;
    static juce::String describeDevice(juce::AudioIODevice* d) {
        if(!d)return {};
        return d->getTypeName()+" | "+d->getName()+" | "+juce::String(d->getCurrentSampleRate(),0)+" Hz | "+
            juce::String(d->getCurrentBufferSizeSamples())+" samples | in "+d->getActiveInputChannels().toString(2)+
            " / out "+d->getActiveOutputChannels().toString(2)+" | driver I/O "+
            juce::String(d->getInputLatencyInSamples())+"/"+juce::String(d->getOutputLatencyInSamples())+" samples";
    }
    juce::String computeText() const {
        return "Compute: "+juce::String(engine.lastMs.load(),1)+"  |  Avg: "+juce::String(engine.meanMs.load(),1)+
            "  |  P95: "+juce::String(engine.p95Ms.load(),1)+"  |  Peak: "+juce::String(engine.peakMs.load(),1)+" ms";
    }
    juce::String healthText() const {
        return "Gaps: "+juce::String(static_cast<juce::int64>(engine.gapEvents.load()))+" ("+
            juce::String(static_cast<double>(engine.missing.load())/(deviceRate/1000.0),1)+" ms)  |  Late: "+
            juce::String(static_cast<double>(engine.late.load())/(deviceRate/1000.0),1)+" ms  |  Queue: "+
            juce::String(static_cast<int>(engine.inputBacklog.load()))+" / max "+juce::String(static_cast<int>(engine.maxBacklog.load()));
    }
    static juce::String levelText(float peak) {
        return peak>0.00001f?juce::String(20.0f*std::log10(peak),1)+" dBFS":juce::String("-inf dBFS");
    }
    juce::String meterText() const {
        return "In: "+levelText(engine.inputPeak.load())+"  |  AI: "+levelText(engine.aiPeak.load())+
            "  |  Clipped: "+juce::String(static_cast<juce::int64>(engine.clipped.load()));
    }
    void markDirty() { if(!restoring){dirty=true;saveAt=UiClock::now()+std::chrono::milliseconds(500);} }
    juce::String audioState() const { if(auto x=devices.createStateXml())return x->toString();return {}; }
    bool validModel() const { auto p=model.getText();return juce::File::isAbsolutePath(p)&&juce::File(p).existsAsFile(); }
    void updateModelSummary() { modelSummary.setText(validModel()?juce::File(model.getText()).getFileName():"No model selected - open Audio & model",juce::dontSendNotification); }
    juce::String roleToken() const { return role.token(); }
    void conditionsChanged() { styles.syncPrompt();markDirty(); }
    bool canEditLiveControls() const noexcept {
        return !releasing&&!stopPending&&(!active||(!engine.finished.load()&&!deviceChanged.load()));
    }
    void partsChanged() {
        if(!canEditLiveControls())return;
        if(active){engine.updateLiveControls(role.bits(),generation);sessionRole=roleToken();}
        conditionsChanged();
    }
    void openAdvanced() {
        if(!canEditLiveControls())return;
        auto panel=std::make_unique<GenerationPanel>(generation,[safe=juce::Component::SafePointer<MainComponent>(this)](jam::GenerationSettings g){
            if(!safe||!safe->canEditLiveControls())return;
            if(safe->active){
                if(g.silenceSeconds!=safe->generation.silenceSeconds)
                    safe->engine.setSilenceTimeout(g.silenceSeconds);
                if(g.inputSensitivity!=safe->generation.inputSensitivity)
                    safe->engine.setInputSensitivity(g.inputSensitivity);
                if(g.units!=safe->generation.units)
                    safe->engine.updateLiveControls(safe->role.bits(),g);
                safe->sessionGeneration=g;
            }
            safe->generation=g;safe->markDirty();
        });
        juce::CallOutBox::launchAsynchronously(std::move(panel),advanced.getBounds(),this);
    }
    void copyDiagnostics() {
        juce::String report=jam::reportHeader()+"\nDevice: "+deviceAtStart+"\nModel (filename hint): "+jam::modelFormat(modelAtStart)+
            "\nTiming trim: "+juce::String(sessionTrim,1)+" ms"+
            "\nRequested role: "+sessionRole+"\n"+generationSummary(sessionGeneration)+"\nStatus: "+(active?state.getText():lastSessionStatus)+"\nDriver I/O: "+juce::String(hardwareSamples/(deviceRate/1000.0),1)+
            " ms; SRC delay: "+juce::String(jam::conversionDelay(deviceRate)/(deviceRate/1000.0),2)+" ms; scheduled lead: "+juce::String(leadSamples/(deviceRate/1000.0),1)+" ms\n"+computeText()+"\n"+healthText()+"\n"+meterText()+
            "\nModel loads: "+juce::String(static_cast<int>(engine.modelLoads.load()))+"; model retained: "+(engine.retained.load()?"yes":"no")+"\nProcessed blocks: "+juce::String(static_cast<juce::int64>(engine.processed.load()))+
            "; >40 ms: "+juce::String(static_cast<juce::int64>(engine.slow.load()));
        juce::SystemClipboard::copyTextToClipboard(report);
        copyDiag.setButtonText("Copied");
    }
    bool saveSettings() {
        juce::XmlElement root("AIJAM_SETTINGS");
        root.setAttribute("model",model.getText());root.setAttribute("prompt",prompt.getText());
        root.setAttribute("parts",static_cast<int>(role.bits()));root.setAttribute("wet",wet.getValue());
        writeGeneration(root,generation);
        root.setAttribute("dry",dry.getValue());root.setAttribute("offset",offset.getValue());
        juce::String currentAudioXml;
        if(auto audio=devices.createStateXml()){currentAudioXml=audio->toString();root.addChildElement(audio.release());}
        if(settingsFile.getParentDirectory().createDirectory().failed()) {
            settingsWarning="Settings could not be saved.";dirty=true;saveAt=UiClock::now()+std::chrono::seconds(5);return false;
        }
        juce::TemporaryFile temporary(settingsFile);
        if(!root.writeTo(temporary.getFile()) || !temporary.overwriteTargetFileWithTemporary()) {
            settingsWarning="Settings could not be saved.";dirty=true;saveAt=UiClock::now()+std::chrono::seconds(5);return false;
        }
        settingsWarning.clear();dirty=false;savedAudioXml=currentAudioXml;return true;
    }
    void loadSettings() {
        auto root=juce::XmlDocument::parse(settingsFile);
        const bool valid=root && root->hasTagName("AIJAM_SETTINGS");
        if(valid) {
            auto number=[&](const char* key,double fallback){const auto v=root->getDoubleAttribute(key,fallback);return std::isfinite(v)?v:fallback;};
            model.setText(root->getStringAttribute("model"),false);
            prompt.setText(root->getStringAttribute("prompt",prompt.getText()),false);
            role.setMask(root->getIntAttribute("parts",jam::defaultRoleMask));
            wet.setValue(number("wet",0.8),juce::dontSendNotification);
            dry.setValue(number("dry",0),juce::dontSendNotification);
            offset.setValue(number("offset",0),juce::dontSendNotification);
            generation=readGeneration(*root);
        }
        if (model.getText().isEmpty()) model.setText(jam::defaultDownloadedModel(), false);
        engine.wet=static_cast<float>(wet.getValue());engine.dry=static_cast<float>(dry.getValue());
        styles.restore();
        conditionsChanged();
        auto err=devices.initialise(2,2,valid?root->getChildByName("DEVICESETUP"):nullptr,true);
        if(err.isNotEmpty())state.setText(err,juce::dontSendNotification);
        else if(settingsFile.existsAsFile() && !valid)settingsWarning="Settings unreadable; using defaults.";
        savedAudioXml=audioState();restoring=false;
    }
    void label(juce::Label& l,const juce::String& text) { l.setText(text,juce::dontSendNotification);l.setFont(juce::FontOptions(14.f)); addAndMakeVisible(l); }
    void heading(juce::Label& l,const juce::String& text) { label(l,text);l.setFont(juce::FontOptions(18.f,juce::Font::bold)); }
    void muted(juce::Label& l){l.setColour(juce::Label::textColourId,ui::muted);}
    void showPage(Page p) {
        page=p;
        auto show=[&](bool yes,std::initializer_list<juce::Component*> cs){for(auto* c:cs)c->setVisible(yes);};
        show(p==Page::performance,{&sessionHeading,&mixHeading,&modelSummary,&deviceSummary,&promptLabel,&prompt,&roleLabel,&role,&presetLabel,&styles,&advanced,&wetLabel,&dryLabel,&wet,&dry,&meters});
        show(p==Page::setup,{&setupHeading,&modelLabel,&model,&browse,&offsetLabel,&offset,&selectorView});
        show(p==Page::diagnostics,{&diagHeading,&timing,&health,&detail,&copyDiag});
        for(auto* b:{&performanceTab,&setupTab,&diagnosticsTab})b->setToggleState((b==&performanceTab&&p==Page::performance)||(b==&setupTab&&p==Page::setup)||(b==&diagnosticsTab&&p==Page::diagnostics),juce::dontSendNotification);
        resized();repaint();
    }
    void slider(juce::Slider& s,double lo,double hi,double step,double value) {
        s.setRange(lo,hi,step);s.setValue(value);s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::TextBoxRight,false,70,24);addAndMakeVisible(s);
    }
    void setConfigEnabled(bool e,bool liveControls=false) {
        for(auto* c:std::initializer_list<juce::Component*>{&model,&browse,&prompt,&offset,&selector,&styles})c->setEnabled(e);
        role.setEnabled(e||liveControls);advanced.setEnabled(e||liveControls);
    }
    void detach() {
        if(attached){devices.removeAudioCallback(this);attached=false;}
        recorder.stop();
    }
    static juce::String elapsedRecording(std::uint64_t frames,int hz) {
        const auto seconds=static_cast<juce::int64>(frames/static_cast<unsigned>(hz));
        return juce::String(seconds/60).paddedLeft('0',2)+":"+juce::String(seconds%60).paddedLeft('0',2);
    }
    void updateRecordingUI(bool live) {
        using S=jam::MixRecorder::State;
        const auto r=recorder.state();
        const bool recording=r==S::recording, finishing=r==S::finishing;
        recordMix.setButtonText(recording?"Stop recording":finishing?"Saving...":"Record mix");
        recordMix.setEnabled(recording||(live&&!finishing));
        showRecording.setEnabled(!recording&&!finishing&&lastRecording!=juce::File{});
        juce::String text;
        if(recordingError.isNotEmpty())text=recordingError;
        else if(recording)text="Recording  "+elapsedRecording(recorder.frames(),recordingRate);
        else if(finishing)text="Finalizing WAV...";
        else if(r==S::saved)text="Saved  "+elapsedRecording(recorder.frames(),recordingRate);
        else if(r==S::overflow)text="Disk too slow - partial WAV saved";
        else if(r==S::sizeLimit)text="WAV size limit - recording saved";
        else if(r==S::ioError)text="Recording error - check file";
        else text="Input + AI  /  Stereo WAV";
        const bool warn=recordingError.isNotEmpty()||r==S::overflow||r==S::sizeLimit||r==S::ioError;
        const auto colour=recording||warn?ui::warn:ui::muted;
        if(recordingStatus.findColour(juce::Label::textColourId)!=colour)recordingStatus.setColour(juce::Label::textColourId,colour);
        recordingStatus.setText(text,juce::dontSendNotification);
        const auto buttonColour=recording?juce::Colour(0xffb94c54):ui::edge;
        if(recordMix.findColour(juce::TextButton::buttonColourId)!=buttonColour)recordMix.setColour(juce::TextButton::buttonColourId,buttonColour);
    }
    void toggleRecording() {
        using S=jam::MixRecorder::State;
        if(recorder.state()==S::recording){recorder.stop();updateRecordingUI(false);return;}
        if(recorder.state()==S::finishing||!active||!attached||stopPending||!engine.ready.load()||deviceChanged.load())return;
        const auto folder=juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("AI Jam");
        recordingError.clear();
        if(folder.createDirectory().failed())recordingError="Cannot create recording folder";
        else {
            auto file=folder.getNonexistentChildFile("AI Jam "+juce::Time::getCurrentTime().formatted("%Y-%m-%d %H-%M-%S"),".wav",false);
            if(recorder.start(std::filesystem::path(file.getFullPathName().toWideCharPointer()),deviceRate)) {
                lastRecording=file;recordingRate=deviceRate;
                recordingStatus.setTooltip(file.getFullPathName());
            } else recordingError="Cannot start WAV recording";
        }
        updateRecordingUI(true);
    }
    void requestStop(juce::String reason={}) { stopReason=reason;detach();engine.stop();stopPending=true;setConfigEnabled(false);start.setEnabled(false);start.setButtonText("Stopping...");state.setText("Stopping session...",juce::dontSendNotification); }
    void startOrStop() {
        if(releasing)return;
        if(active){ requestStop();return; }
        auto* d=devices.getCurrentAudioDevice();
        const double sr=d?d->getCurrentSampleRate():0.0;
        const int hz=(std::abs(sr-44100.0)<0.5)?44100:(std::abs(sr-48000.0)<0.5)?48000:0;
        if(!d || !jam::supportedRate(hz) || d->getActiveInputChannels().countNumberOfSetBits()<1 || d->getActiveOutputChannels().countNumberOfSetBits()!=2) {
            showPage(Page::setup);state.setText("Select 44.1 or 48 kHz, mono/stereo input and stereo output.",juce::dontSendNotification);return;
        }
        if(!validModel()){showPage(Page::setup);state.setText("Choose a Magenta RealTime 3 GGUF file.",juce::dontSendNotification);return;}
        const int hw=std::max(0,d->getInputLatencyInSamples())+std::max(0,d->getOutputLatencyInSamples());
        const int lead=hz*240/1000-hw-jam::conversionDelay(hz)+static_cast<int>(std::lround(offset.getValue()*hz/1000.0));
        if(lead<=jam::deviceChunk(hz)){state.setText("Audio latency too high for the selected offset.",juce::dontSendNotification);return;}
        deviceAtStart=describeDevice(d);modelAtStart=juce::File(model.getText()).getFileName();
        sessionTrim=offset.getValue();sessionRole=roleToken();sessionGeneration=generation;hardwareSamples=hw;leadSamples=lead;deviceRate=hz;stopReason.clear();lastSessionStatus.clear();
        if(dirty || audioState()!=savedAudioXml)saveSettings();
        deviceChanged=false;setConfigEnabled(false,true);active=true;stopPending=false;start.setButtonText("Cancel");
        if(page==Page::setup)showPage(Page::performance);
        startTimerHz(10);
        try{engine.start({model.getText().toStdString(),prompt.getText().toStdString(),roleToken().toStdString(),lead,hz,generation});}
        catch(const std::exception& e){active=false;startTimerHz(5);setConfigEnabled(true);start.setButtonText("Start session");lastSessionStatus="Error: "+juce::String(e.what());state.setText(lastSessionStatus,juce::dontSendNotification);}
    }
    void unloadModel() {
        if(active || releasing || !engine.releaseModel())return;
        releasing=true;startTimerHz(10);setConfigEnabled(false);start.setEnabled(false);release.setEnabled(false);
        state.setText("Releasing model...",juce::dontSendNotification);
    }
    void timerCallback() override {
        if(releasing && engine.finished.load(std::memory_order_acquire)) {
            releasing=false;startTimerHz(5);setConfigEnabled(true);start.setEnabled(true);
            state.setText(juce::String(engine.getStatus()),juce::dontSendNotification);
        }
        if(active) {
            if(!stopPending && (deviceChanged.load() || describeDevice(devices.getCurrentAudioDevice())!=deviceAtStart))
                requestStop("Audio device changed or stopped; check settings and restart.");
            if(engine.finished.load()) {
                detach();active=false;stopPending=false;startTimerHz(5);setConfigEnabled(true);start.setButtonText("Start session");start.setEnabled(true);
                lastSessionStatus=stopReason.isNotEmpty()?stopReason:juce::String(engine.getStatus());state.setText(lastSessionStatus,juce::dontSendNotification);
            } else if(!stopPending) {
                if(!attached && engine.ready.load()) {attached=true;devices.addAudioCallback(this);start.setButtonText("Stop session");}
                state.setText(juce::String(engine.getStatus()),juce::dontSendNotification);
            }
        }
        const bool live=active && attached && engine.ready.load() && !stopPending;
        updateRecordingUI(live);
        auto colourIfChanged=[](juce::Component& c,int id,juce::Colour value){if(c.findColour(id)!=value)c.setColour(id,value);};
        colourIfChanged(start,juce::TextButton::buttonColourId,active?ui::edge:ui::accent);
        colourIfChanged(start,juce::TextButton::textColourOffId,active?ui::text:ui::bg);
        const bool problem=engine.gapEvents.load()!=0 || engine.late.load()!=0 || engine.clipped.load()!=0;
        const auto load=jam::loadSummary(engine,previousBacklog);
        if(live && load.isNotEmpty())state.setText("Live / CUDA | "+load+(problem?" | Check diagnostics":""),juce::dontSendNotification);
        colourIfChanged(state,juce::Label::textColourId,live?(problem?ui::warn:ui::accent):(state.getText().startsWith("Error")||state.getText().startsWith("Input queue overflow")?ui::warn:ui::text));
        const auto now=UiClock::now();
        if(!active && !releasing && now>=audioPollAt) {
            audioPollAt=now+std::chrono::seconds(1);
            // Compare against the last successful save; don't postpone retries
            // repeatedly if the settings directory is temporarily unwritable.
            if(!dirty && audioState()!=savedAudioXml)markDirty();
        }
        if(!active && !releasing && dirty && now>=saveAt)saveSettings();
        persistence.setText(settingsWarning,juce::dontSendNotification);
        release.setEnabled(!active&&!releasing&&engine.retained.load());
        cacheLabel.setText(engine.retained.load()?"CUDA model in memory":"CUDA model not loaded",juce::dontSendNotification);
        // Only format visible diagnostics and repaint visible, changing meters.
        if(page==Page::performance) {
            auto* d=devices.getCurrentAudioDevice();
            deviceSummary.setText(d?d->getName()+"  |  "+juce::String(d->getCurrentSampleRate()/1000.0,1)+" kHz  |  "+juce::String(d->getCurrentBufferSizeSamples())+" samples":"No audio device - open Audio & model",juce::dontSendNotification);
            meters.setText(live?meterText():"In: --  |  AI: --",juce::dontSendNotification);
            if(live || wasLive){repaint(inputMeter);repaint(aiMeter);}
        } else if(page==Page::diagnostics) {
            timing.setText(computeText(),juce::dontSendNotification);
            health.setText(healthText(),juce::dontSendNotification);
            detail.setText("Last session device: "+deviceAtStart+"\nModel: "+modelAtStart+"  |  Requested role: "+sessionRole+"\n"+meterText()+"\nDriver I/O: "+juce::String(hardwareSamples/(deviceRate/1000.0),2)+" ms  |  SRC: "+juce::String(jam::conversionDelay(deviceRate)/(deviceRate/1000.0),2)+" ms\nScheduled lead: "+juce::String(leadSamples/(deviceRate/1000.0),2)+" ms (240 ms content lead before compensation)\nModel loads: "+juce::String(static_cast<int>(engine.modelLoads.load()))+"  |  Blocks: "+juce::String(static_cast<juce::int64>(engine.processed.load()))+"  |  >40 ms: "+juce::String(static_cast<juce::int64>(engine.slow.load())),juce::dontSendNotification);
        }
        wasLive=live;
    }
    void audioDeviceAboutToStart(juce::AudioIODevice* d) override { if(std::abs(d->getCurrentSampleRate()-deviceRate)>0.5)deviceChanged=true; }
    void audioDeviceStopped() override { deviceChanged=true; }
    void audioDeviceError(const juce::String&) override { deviceChanged=true; }
    void audioDeviceIOCallbackWithContext(const float* const* in,int ni,float* const* out,int no,int n,const juce::AudioIODeviceCallbackContext&) override {
        if(deviceChanged.load(std::memory_order_relaxed)){for(int i=0;i<no;++i)if(out[i])juce::FloatVectorOperations::clear(out[i],n);return;}
        if(recorder.beginBlock()) {
            engine.processWithMix(in,ni,out,no,n,[this](float l,float r,float wl,float wr) noexcept {recorder.add(l,r,wl,wr);});
            recorder.endBlock();
        } else engine.process(in,ni,out,no,n);
    }
public:
    MainComponent() {
        setLookAndFeel(&look);
        setSize(780,710);
        label(title,"AI Jam");title.setFont(juce::FontOptions(30.0f,juce::Font::bold));
        label(subtitle,"MAGENTA REALTIME 3  /  LIVE ACCOMPANIMENT");muted(subtitle);
        label(recordingStatus,"Input + AI  /  Stereo WAV");muted(recordingStatus);
        recordingStatus.setJustificationType(juce::Justification::centredRight);
        recordMix.setTooltip("Record input + AI as a stereo WAV in Music/AI Jam. Input monitor does not affect recording.");
        showRecording.setTooltip("Show the last recording in Explorer.");
        recordMix.onClick=[this]{toggleRecording();};
        showRecording.onClick=[this]{if(lastRecording.existsAsFile())lastRecording.revealToUser();};
        addAndMakeVisible(recordMix);addAndMakeVisible(showRecording);
        heading(sessionHeading,"Accompaniment");heading(mixHeading,"Monitor mix");heading(setupHeading,"Audio & model setup");heading(diagHeading,"Session diagnostics");
        label(modelSummary,{});muted(modelSummary);label(deviceSummary,{});muted(deviceSummary);label(cacheLabel,{});muted(cacheLabel);
        label(persistence,{});persistence.setColour(juce::Label::textColourId,ui::warn);label(detail,{});detail.setJustificationType(juce::Justification::topLeft);detail.setFont(juce::FontOptions(14.f));
        label(modelLabel,"GGUF model");label(promptLabel,"Style prompt");label(presetLabel,"Style");label(roleLabel,"AI parts");label(wetLabel,"AI level");label(dryLabel,"Input monitor");label(offsetLabel,"Timing trim (ms)");label(state,"Ready to configure");label(timing,"Compute: --");label(health,"Gaps: --");label(meters,"In: --");
        model.setTextToShowWhenEmpty("Choose Q8_0 or F16 GGUF",juce::Colours::grey);prompt.setText(jam::builtinStyles[0].prompt);
        for(auto* c:std::initializer_list<juce::Component*>{&model,&prompt,&browse,&role,&start,&copyDiag,&release,&selectorView,&styles,&advanced,&performanceTab,&setupTab,&diagnosticsTab})addAndMakeVisible(c);
        role.setMask(3);
        selectorView.setViewedComponent(&selector,false);selectorView.setScrollBarsShown(true,false);selector.setItemHeight(28);
        slider(wet,0,1,0.01,0.8);slider(dry,0,1,0.01,0);slider(offset,-80,80,1,0);
        wet.setNumDecimalPlacesToDisplay(2);dry.setNumDecimalPlacesToDisplay(2);
        wet.onValueChange=[this]{engine.wet=static_cast<float>(wet.getValue());markDirty();};dry.onValueChange=[this]{engine.dry=static_cast<float>(dry.getValue());markDirty();};
        offset.onValueChange=[this]{markDirty();};model.onTextChange=[this]{updateModelSummary();markDirty();};prompt.onTextChange=[this]{conditionsChanged();};role.onChange=[this]{partsChanged();};
        performanceTab.onClick=[this]{showPage(Page::performance);};setupTab.onClick=[this]{showPage(Page::setup);};diagnosticsTab.onClick=[this]{copyDiag.setButtonText("Copy diagnostics");showPage(Page::diagnostics);};
        start.setColour(juce::TextButton::buttonColourId,ui::accent);start.setColour(juce::TextButton::textColourOffId,ui::bg);
        wet.setTextValueSuffix("");dry.setTextValueSuffix("");offset.setTextValueSuffix(" ms");
        browse.onClick=[this]{chooser=std::make_unique<juce::FileChooser>("Select Magenta RealTime 3 GGUF",jam::downloadedModelsDirectory(),"*.gguf");auto safe=juce::Component::SafePointer<MainComponent>(this);chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& fc){if(safe&&!safe->active&&!safe->releasing&&fc.getResult().existsAsFile())safe->model.setText(fc.getResult().getFullPathName());});};
        start.onClick=[this]{startOrStop();};copyDiag.onClick=[this]{copyDiagnostics();};release.onClick=[this]{unloadModel();};
        release.setTooltip("Free the retained CUDA model while stopped. Next Start will reload it.");
        styles.onChange=[this]{conditionsChanged();};
        styles.onMessage=[this](const juce::String& msg){state.setText(msg,juce::dontSendNotification);};
        advanced.onClick=[this]{openAdvanced();};
        int focus=1;
        for(auto* c:std::initializer_list<juce::Component*>{&performanceTab,&setupTab,&diagnosticsTab,&model,&browse,&prompt,&role,&styles,&advanced,&wet,&dry,&offset,&selectorView,&copyDiag,&release,&recordMix,&showRecording,&start})c->setExplicitFocusOrder(focus++);
        loadSettings();updateModelSummary();
        if(state.getText()=="Ready to configure"&&validModel()&&devices.getCurrentAudioDevice())state.setText("Ready to start",juce::dontSendNotification);
        showPage(validModel() && devices.getCurrentAudioDevice()?Page::performance:Page::setup);
        timerCallback();startTimerHz(5);
    }
    ~MainComponent() override { stopTimer();detach();engine.stop();if(dirty || audioState()!=savedAudioXml)saveSettings();engine.shutdown();devices.closeAudioDevice();setLookAndFeel(nullptr); }
    void paint(juce::Graphics& g) override {
        g.fillAll(ui::bg);
        for(auto r:{firstCard,secondCard})if(!r.isEmpty()) {
            g.setColour(ui::card);g.fillRoundedRectangle(r.toFloat(),12.f);
            g.setColour(ui::edge);g.drawRoundedRectangle(r.toFloat().reduced(.5f),12.f,1.f);
        }
        if(page==Page::performance) {
            auto meter=[&](juce::Rectangle<int> bounds,float peak){
                const auto r=bounds.toFloat();
                g.setColour(ui::bg);g.fillRoundedRectangle(r,3.f);
                const float db=20.f*std::log10(std::max(peak,0.001f));
                const float fraction=juce::jlimit(0.f,1.f,(db+60.f)/60.f);
                if(fraction>0) {g.setColour(peak>=1.f?ui::warn:ui::accent);g.fillRoundedRectangle(r.withWidth(r.getWidth()*fraction),3.f);}
            };
            const bool live=active && attached && engine.ready.load() && !stopPending;
            meter(inputMeter,live?engine.inputPeak.load():0.f);meter(aiMeter,live?engine.aiPeak.load():0.f);
        }
    }
    void resized() override {
        auto a=getLocalBounds().reduced(22);
        auto header=a.removeFromTop(39);
        showRecording.setBounds(header.removeFromRight(90).reduced(0,3));header.removeFromRight(8);
        recordMix.setBounds(header.removeFromRight(144).reduced(0,3));header.removeFromRight(12);title.setBounds(header);
        auto subheader=a.removeFromTop(24);
        recordingStatus.setBounds(subheader.removeFromRight(juce::jmin(360,subheader.getWidth()/2)));
        subtitle.setBounds(subheader);a.removeFromTop(14);
        auto nav=a.removeFromTop(35);performanceTab.setBounds(nav.removeFromLeft(142));nav.removeFromLeft(6);setupTab.setBounds(nav.removeFromLeft(142));nav.removeFromLeft(6);diagnosticsTab.setBounds(nav.removeFromLeft(130));a.removeFromTop(14);
        auto footer=a.removeFromBottom(76);a.removeFromBottom(12);
        auto controls=footer.removeFromTop(44);start.setBounds(controls.removeFromRight(164));controls.removeFromRight(12);state.setBounds(controls);
        auto sub=footer.removeFromTop(26);cacheLabel.setBounds(sub.removeFromLeft(225));release.setBounds(sub.removeFromLeft(115));sub.removeFromLeft(8);persistence.setBounds(sub);
        firstCard=secondCard=inputMeter=aiMeter={};
        auto row=[](juce::Rectangle<int>& box,juce::Label& label,juce::Component& control){auto r=box.removeFromTop(34);label.setBounds(r.removeFromLeft(122));control.setBounds(r);box.removeFromTop(6);};
        if(page==Page::performance) {
            firstCard=a.removeFromTop(224);auto c=firstCard.reduced(16,12);sessionHeading.setBounds(c.removeFromTop(28));
            modelSummary.setBounds(c.removeFromTop(22));deviceSummary.setBounds(c.removeFromTop(22));c.removeFromTop(5);
            row(c,presetLabel,styles);row(c,promptLabel,prompt);
            auto parts=c.removeFromTop(34);roleLabel.setBounds(parts.removeFromLeft(122));advanced.setBounds(parts.removeFromRight(110));parts.removeFromRight(8);role.setBounds(parts);
            a.removeFromTop(12);secondCard=a;auto mix=secondCard.reduced(16,12);mixHeading.setBounds(mix.removeFromTop(28));
            row(mix,wetLabel,wet);aiMeter=mix.removeFromTop(6).withTrimmedLeft(122);mix.removeFromTop(4);
            row(mix,dryLabel,dry);inputMeter=mix.removeFromTop(6).withTrimmedLeft(122);mix.removeFromTop(4);
            meters.setBounds(mix.removeFromTop(24));
        } else if(page==Page::setup) {
            firstCard=a.removeFromTop(142);auto c=firstCard.reduced(16,12);setupHeading.setBounds(c.removeFromTop(28));
            auto r=c.removeFromTop(34);modelLabel.setBounds(r.removeFromLeft(122));browse.setBounds(r.removeFromRight(94));r.removeFromRight(6);model.setBounds(r);c.removeFromTop(6);row(c,offsetLabel,offset);
            a.removeFromTop(12);secondCard=a;selectorView.setBounds(secondCard.reduced(12));selector.setSize(juce::jmax(1,selectorView.getWidth()-selectorView.getScrollBarThickness()-2),juce::jmax(1,selector.getHeight()));
        } else {
            firstCard=a;auto c=firstCard.reduced(16,14);diagHeading.setBounds(c.removeFromTop(36));timing.setBounds(c.removeFromTop(32));health.setBounds(c.removeFromTop(32));c.removeFromTop(12);
            detail.setBounds(c.removeFromTop(164));c.removeFromTop(10);copyDiag.setBounds(c.removeFromTop(36).removeFromLeft(164));
        }
    }
};
class App final : public juce::JUCEApplication {
    struct Window final : juce::DocumentWindow {
        Window():DocumentWindow("AI Jam",ui::bg,allButtons){setUsingNativeTitleBar(true);setContentOwned(new MainComponent,true);setResizable(true,false);setResizeLimits(780,720,1200,1000);centreWithSize(820,760);setVisible(true);}
        void closeButtonPressed() override {juce::JUCEApplication::getInstance()->systemRequestedQuit();}
    };
    std::unique_ptr<Window> window;
public:
    const juce::String getApplicationName() override{return "AI Jam";}
    const juce::String getApplicationVersion() override{return AIJAM_VERSION_STRING;}
    bool moreThanOneInstanceAllowed() override{return false;}
    void anotherInstanceStarted(const juce::String&) override{if(window)window->toFront(true);}
    void initialise(const juce::String&) override{window=std::make_unique<Window>();}
    void shutdown() override{window.reset();}
};
START_JUCE_APPLICATION(App)
