#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "MixRecorder.h"
#include "PerformanceEditor.h"

class MainComponent final : public juce::Component, public performance::Host,
                            private juce::AudioIODeviceCallback {
    performance::Look look;
    juce::AudioDeviceManager devices;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::Viewport selectorView;
    juce::TextButton audio{"Audio"}, done{"Done"};
    juce::Label deviceName;
    std::unique_ptr<PerformanceEditor> panel;
    jam::Engine engine;
    // A separate input-only callback keeps the session callback detached
    // until the model is ready. JUCE serialises callback removal with I/O.
    struct Preview final : juce::AudioIODeviceCallback {
        jam::Engine& engine;
        int hz=0;
        explicit Preview(jam::Engine& e):engine(e){}
        void audioDeviceAboutToStart(juce::AudioIODevice* d) override {
            hz=juce::roundToInt(d->getCurrentSampleRate());
            engine.resetInputPreview();
            engine.inputPeak=0.f;
        }
        void audioDeviceStopped() override {engine.inputPeak=0.f;}
        void audioDeviceIOCallbackWithContext(const float* const* in,int ni,float* const* out,int no,
                                              int n,const juce::AudioIODeviceCallbackContext&) override {
            engine.previewInput(in,ni,n,hz);
            for(int c=0;c<no;++c)if(out[c])juce::FloatVectorOperations::clear(out[c],n);
        }
    } preview{engine};
    bool previewAttached=false;
    void setPreview(bool enabled) {
        if(previewAttached==enabled)return;
        if(enabled)devices.addAudioCallback(&preview);
        else devices.removeAudioCallback(&preview);
        previewAttached=enabled;
    }
    jam::MixRecorder recorder;
    juce::TextButton recordMix{"Record mix"}, showRecording{"Show file"};
    juce::Label recordingStatus;
    juce::File lastRecording;
    juce::String recordingError;
    int recordingRate=jam::rate;
    bool dirty=false,active=false,attached=false,configuring=false;
    using UiClock=std::chrono::steady_clock;
    UiClock::time_point saveAt{},audioPollAt{},savedUntil{};
    jam::MixRecorder::State previousRecordingState{};
    juce::String savedAudioXml,settingsWarning,sessionWarning;
    juce::File settingsFile=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("AI Jam").getChildFile("settings.xml");
    std::atomic<bool> deviceChanged{false},fadeRequested{false},fadeDone{false};
    UiClock::time_point detachDeadline{};
    // Callback-owned between attach and detach. The recorder never sees this tail.
    std::array<float,2> lastOutput{};
    int fadeLeft=0,fadeLength=1;
    juce::String deviceAtStart;
    performance::Settings session;
    int hardwareSamples=0,leadSamples=0,deviceRate=jam::rate;
    static juce::String describeDevice(juce::AudioIODevice* d) {
        if(!d)return {};
        return d->getTypeName()+" | "+d->getName()+" | "+juce::String(d->getCurrentSampleRate(),0)+" Hz | "+
            juce::String(d->getCurrentBufferSizeSamples())+" samples | in "+d->getActiveInputChannels().toString(2)+
            " / out "+d->getActiveOutputChannels().toString(2)+" | driver I/O "+
            juce::String(d->getInputLatencyInSamples())+"/"+juce::String(d->getOutputLatencyInSamples())+" samples";
    }
    static juce::String levelText(float peak) {
        return peak>0.00001f?juce::String(20.0f*std::log10(peak),1)+" dBFS":juce::String("-inf dBFS");
    }
    juce::String meterText() const {
        const auto levels=engine.metersEnabled.load()
            ? "In: "+levelText(engine.inputPeak.load())+"  |  AI: "+levelText(engine.aiPeak.load())
            : juce::String("Meters off");
        return levels+
            "  |  Clipped: "+juce::String(static_cast<juce::int64>(engine.clipped.load()));
    }

    void markDirty() {dirty=true;saveAt=UiClock::now()+std::chrono::milliseconds(500);}
    juce::String audioState() const {if(auto x=devices.createStateXml())return x->toString();return {};}
    bool saveSettings() {
        const auto s=getSettings();
        juce::XmlElement root("AIJAM_SETTINGS");
        root.setAttribute("model",s.path);root.setAttribute("prompt",s.prompt);
        writeParts(root,s.parts);
        root.setAttribute("wet",static_cast<double>(engine.wet.load()));
        root.setAttribute("dry",static_cast<double>(engine.dry.load()));
        performance::writeMutes(root,engine);
        root.setAttribute("metersEnabled",engine.metersEnabled.load());
        root.setAttribute("offset",s.trim);
        writeGeneration(root,s.generation);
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
        engine.dry=performance::defaultMixLevel;
        auto root=juce::XmlDocument::parse(settingsFile);
        const bool valid=root && root->hasTagName("AIJAM_SETTINGS");
        if(valid) {
            auto number=[&](const char* key,double fallback){const auto v=root->getDoubleAttribute(key,fallback);return std::isfinite(v)?v:fallback;};
            performance::Settings s;
            s.path=root->getStringAttribute("model",s.path);
            if(s.path.isEmpty())s.path=jam::defaultDownloadedModel();
            s.prompt=root->getStringAttribute("prompt",s.prompt);
            s.parts=jam::validRoleMask(root->getIntAttribute("parts",jam::defaultRoleMask));
            restoreManualParts(*root,s.parts);
            s.trim=std::round(juce::jlimit(-80.,80.,number("offset",0)));
            s.generation=readGeneration(*root);
            setSettings(std::move(s));
            // Preserve the monitor mix of older installations.
            performance::readMutes(*root,engine);
            engine.metersEnabled=root->getBoolAttribute("metersEnabled",true);
            engine.wet=static_cast<float>(juce::jlimit(0.,1.,number("wet",performance::defaultMixLevel)));
            const auto dry=static_cast<float>(juce::jlimit(0.,1.,number("dry",0)));
            engine.dry=performance::legacyLock(*root)&&dry==0.f?performance::defaultMixLevel:dry;
        }
        auto err=devices.initialise(2,2,valid?root->getChildByName("DEVICESETUP"):nullptr,true);
        if(err.isNotEmpty())sessionWarning=err;
        if(settingsFile.existsAsFile()&&!valid)settingsWarning="Settings unreadable. Using defaults.";
        savedAudioXml=audioState();
    }
    jam::Engine& getEngine() override {return engine;}
    bool armed() const override {return active&&!deviceChanged.load()&&!engine.finished.load();}
    bool hasDeviceSettings() const override {return true;}
    void settingsChanged() override {
        if(active)session=getSettings();
        markDirty();
    }
    void mixChanged(float wet,float dry) override {
        engine.wet=wet;
        engine.dry=dry;
        markDirty();
    }
    int rateHz() const override {
        auto* d=devices.getCurrentAudioDevice();
        if(!d||!d->isOpen()||!d->isPlaying())return 0;
        const auto inputs=d->getActiveInputChannels().countNumberOfSetBits();
        if(inputs<1||inputs>2||d->getActiveOutputChannels().countNumberOfSetBits()!=2)return 0;
        const auto sr=d->getCurrentSampleRate();
        return std::abs(sr-44100.)<.5?44100:std::abs(sr-48000.)<.5?48000:0;
    }
    int blockSize() const override {
        auto* d=devices.getCurrentAudioDevice();
        return d?d->getCurrentBufferSizeSamples():0;
    }
    bool interrupted() const override {return deviceChanged.load()&&sessionWarning.isNotEmpty();}
    juce::String warning() const override {return sessionWarning.isNotEmpty()?sessionWarning:settingsWarning;}
    juce::String timingReport() const override {
        if(deviceAtStart.isEmpty())return "Device: "+describeDevice(devices.getCurrentAudioDevice());
        const auto perMs=deviceRate/1000.;
        return "Session device: "+deviceAtStart+"\nDriver I/O: "+juce::String(hardwareSamples/perMs,2)+
            " ms | SRC delay: "+juce::String(jam::conversionDelay(deviceRate)/perMs,2)+
            " ms | Scheduled lead: "+juce::String(leadSamples/perMs,2)+" ms"+
            "\nSession model: "+jam::modelFormat(juce::File(session.path).getFileName())+
            " | Trim: "+juce::String(session.trim,1)+" ms | Parts: "+juce::String(jam::roleToken(session.parts).data())+
            "\n"+generationSummary(session.generation)+"\n"+meterText()+
            "\nLast step: "+juce::String(engine.lastMs.load(),1)+" ms | Missing: "+
            juce::String(engine.missing.load()/perMs,1)+" ms | Late: "+juce::String(engine.late.load()/perMs,1)+
            " ms | Model retained: "+(engine.retained.load()?"yes":"no")+"\n"+sessionWarning;
    }
    void openDeviceSettings() override {
        if(!engine.finished.load()||active||attached)return;
        setPreview(false);
        configuring=true;
        panel->setVisible(false);
        selectorView.setVisible(true);done.setVisible(true);
        audio.setVisible(false);recordMix.setVisible(false);showRecording.setVisible(false);
        recordingStatus.setVisible(false);deviceName.setVisible(false);
        resized();repaint();
    }
    void closeSettings() {
        configuring=false;
        selectorView.setVisible(false);done.setVisible(false);
        audio.setVisible(true);recordMix.setVisible(true);showRecording.setVisible(true);
        recordingStatus.setVisible(true);deviceName.setVisible(true);
        if(rateHz()){sessionWarning.clear();deviceChanged=false;}
        panel->setVisible(true);panel->refreshStatus();
        resized();repaint();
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
        if(r==S::saved && previousRecordingState!=S::saved)
            savedUntil=UiClock::now()+std::chrono::seconds(3);
        previousRecordingState=r;
        const bool recording=r==S::recording, finishing=r==S::finishing;
        recordMix.setButtonText(recording?"Stop recording":finishing?"Saving...":"Record mix");
        recordMix.setEnabled(recording||(live&&!finishing));
        showRecording.setEnabled(!recording&&!finishing&&lastRecording!=juce::File{});
        juce::String text;
        if(recordingError.isNotEmpty())text=recordingError;
        else if(recording)text="Recording  "+elapsedRecording(recorder.frames(),recordingRate);
        else if(finishing)text="Finalizing WAV...";
        else if(r==S::saved&&UiClock::now()<savedUntil)text="Saved  "+elapsedRecording(recorder.frames(),recordingRate);
        else if(r==S::overflow)text="Disk too slow - partial WAV saved";
        else if(r==S::sizeLimit)text="WAV size limit - recording saved";
        else if(r==S::ioError)text="Recording error - check file";
        const bool warn=recordingError.isNotEmpty()||r==S::overflow||r==S::sizeLimit||r==S::ioError;
        const auto colour=recording||warn?look.palette.amber:look.palette.muted;
        if(recordingStatus.findColour(juce::Label::textColourId)!=colour)recordingStatus.setColour(juce::Label::textColourId,colour);
        recordingStatus.setText(text,juce::dontSendNotification);
        recordingStatus.setVisible(!configuring&&text.isNotEmpty());
        deviceName.setVisible(!configuring&&text.isEmpty());
        const auto buttonColour=recording?look.palette.recording:look.palette.controlFill;
        if(recordMix.findColour(juce::TextButton::buttonColourId)!=buttonColour)recordMix.setColour(juce::TextButton::buttonColourId,buttonColour);
    }
    void toggleRecording() {
        using S=jam::MixRecorder::State;
        if(recorder.state()==S::recording){recorder.stop();updateRecordingUI(false);return;}
        if(recorder.state()==S::finishing||!active||!attached||!engine.ready.load()||deviceChanged.load())return;
        const auto folder=juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("AI Jam");
        recordingError.clear();
        if(folder.createDirectory().failed())recordingError="Cannot create recording folder";
        else {
            auto file=folder.getNonexistentChildFile("AI Jam "+juce::Time::getCurrentTime().formatted("%Y-%m-%d %H-%M-%S"),".wav",false);
            if(recorder.start(std::filesystem::u8path(file.getFullPathName().toStdString()),deviceRate)) {
                lastRecording=file;recordingRate=deviceRate;
                recordingStatus.setDescription(file.getFullPathName());
            } else recordingError="Cannot start WAV recording";
        }
        updateRecordingUI(true);
    }

    bool draining() const override {return attached&&!active;}
    void stopSession() override {
        active=false;
        recorder.stop();
        if(attached&&!deviceChanged.load()){
            fadeRequested=true;
            detachDeadline=UiClock::now()+std::chrono::milliseconds(200);
        }else detach();
        engine.stop();
    }
    void unload() override {
        if(!active&&!attached&&engine.finished.load())engine.releaseModel();
    }
    bool start() override {
        if(configuring||draining()||!engine.finished.load())return false;
        if(active){detach();active=false;}
        auto* d=devices.getCurrentAudioDevice();
        const int hz=rateHz();
        auto s=getSettings();
        if(!d||!hz||!validModel(s))return false;
        const int hw=std::max(0,d->getInputLatencyInSamples())+std::max(0,d->getOutputLatencyInSamples());
        const int lead=hz*240/1000-hw-jam::conversionDelay(hz)+static_cast<int>(std::lround(s.trim*hz/1000.0));
        if(lead<=jam::deviceChunk(hz)){
            sessionWarning="Audio latency too high. Check buffer size and Trim.";
            return false;
        }
        if(dirty||audioState()!=savedAudioXml)saveSettings();
        sessionWarning.clear();deviceChanged=false;
        hardwareSamples=hw;leadSamples=lead;deviceRate=hz;
        session=s;deviceAtStart=describeDevice(d);
        engine.start({s.path.toStdString(),s.prompt.toStdString(),std::string(jam::roleToken(s.parts)),lead,hz,s.generation});
        active=true;
        return true;
    }
    // Serviced on the shared GUI timer, including while the window is hidden.
    void service() override {
        auto* d=devices.getCurrentAudioDevice();
        const auto description=describeDevice(d);
        if(active){
            if(deviceChanged.load()||!rateHz()||description!=deviceAtStart){
                deviceChanged=true;
                stopSession();
                sessionWarning="Audio device changed. Check Audio and restart.";
            }else if(engine.finished.load()){
                active=false;detach();
            }else if(!attached&&engine.ready.load()){
                setPreview(false);
                lastOutput={};
                fadeLeft=fadeLength=std::max(1,deviceRate/200);
                fadeRequested=false;fadeDone=false;
                attached=true;
                devices.addAudioCallback(this);
            }
        }
        if(draining()&&(deviceChanged.load()||fadeDone.load()||UiClock::now()>=detachDeadline))detach();
        setPreview(!attached&&!configuring&&engine.metersEnabled.load()&&rateHz()!=0);
        const bool idle=!active&&!attached&&engine.finished.load();
        audio.setEnabled(idle);
        updateRecordingUI(armed()&&attached&&engine.ready.load());
        deviceName.setText(d?d->getName():juce::String("No audio device"),juce::dontSendNotification);
        deviceName.setDescription(description);
        if(idle){
            const auto now=UiClock::now();
            if(now>=audioPollAt){
                audioPollAt=now+std::chrono::seconds(1);
                if(!dirty&&audioState()!=savedAudioXml)markDirty();
            }
            if(dirty&&now>=saveAt)saveSettings();
        }
    }
    void audioDeviceAboutToStart(juce::AudioIODevice* d) override { if(std::abs(d->getCurrentSampleRate()-deviceRate)>0.5)deviceChanged=true; }
    void audioDeviceStopped() override { deviceChanged=true; }
    void audioDeviceError(const juce::String&) override { deviceChanged=true; }
    void audioDeviceIOCallbackWithContext(const float* const* in,int ni,float* const* out,int no,int n,const juce::AudioIODeviceCallbackContext&) override {
        if(deviceChanged.load(std::memory_order_relaxed)){for(int i=0;i<no;++i)if(out[i])juce::FloatVectorOperations::clear(out[i],n);return;}
        if(fadeRequested.load()){
            for(int i=0;i<n;++i){
                const float gain=fadeLeft>0?float(fadeLeft--)/fadeLength:0.f;
                for(int c=0;c<no;++c)if(out[c])out[c][i]=c<2?lastOutput[c]*gain:0.f;
            }
            if(fadeLeft==0)fadeDone=true;
            return;
        }
        if(recorder.beginBlock()) {
            engine.processWithMix(in,ni,out,no,n,[this](float l,float r,float wl,float wr) noexcept {recorder.add(l,r,wl,wr);});
            recorder.endBlock();
        } else engine.process(in,ni,out,no,n);
        if(n>0)for(int c=0;c<2;++c)lastOutput[c]=c<no&&out[c]?out[c][n-1]:0.f;
    }
public:
    explicit MainComponent(std::unique_ptr<juce::AudioIODeviceType> deviceType={}) {
        setLookAndFeel(&look);
        if(deviceType)devices.addAudioDeviceType(std::move(deviceType));
        loadSettings();
        selector=std::make_unique<juce::AudioDeviceSelectorComponent>(devices,1,2,2,2,false,false,false,false);
        selectorView.setViewedComponent(selector.get(),false);
        selectorView.setScrollBarsShown(true,false);selector->setItemHeight(28);
        selectorView.setComponentID("Device settings");
        addChildComponent(selectorView);addChildComponent(done);
        for(auto* b:{&audio,&done,&recordMix,&showRecording})b->setComponentID(b->getButtonText());
        for(auto* c:std::initializer_list<juce::Component*>{&deviceName,&audio,&recordMix,&showRecording,&recordingStatus})
            addAndMakeVisible(c);
        deviceName.setComponentID("Device name");
        deviceName.setMinimumHorizontalScale(1.f);
        recordingStatus.setComponentID("Recording status");
        recordingStatus.setMinimumHorizontalScale(.85f);
        audio.onClick=[this]{openDeviceSettings();};
        audio.setDescription("Audio device and channels | Stop to change");
        done.onClick=[this]{closeSettings();};
        recordMix.setDescription("Record original input + AI to Music/AI Jam. The input monitor does not affect recording.");
        showRecording.setDescription("Show the last WAV file.");
        recordMix.onClick=[this]{toggleRecording();};
        showRecording.onClick=[this]{if(lastRecording.existsAsFile())lastRecording.revealToUser();};
        panel=std::make_unique<PerformanceEditor>(*this,look);
        addAndMakeVisible(*panel);
        setSize(PerformanceEditor::defaultWidth,PerformanceEditor::defaultHeight+60);
    }
    ~MainComponent() override {
        panel.reset();
        setPreview(false);
        detach();engine.stop();
        if(dirty||audioState()!=savedAudioXml)saveSettings();
        engine.shutdown();devices.closeAudioDevice();setLookAndFeel(nullptr);
    }
    bool keyPressed(const juce::KeyPress& k) override {
        if(configuring&&k==juce::KeyPress::escapeKey){closeSettings();return true;}
        return false;
    }
    void lookAndFeelChanged() override {
        deviceName.setColour(juce::Label::textColourId,look.palette.muted);
    }
    void paint(juce::Graphics& g) override {
        using namespace performance;
        g.fillAll(look.palette.base);
        if(configuring){
            text(g,{22,10,getWidth()-140,38},"Audio",23,look.palette.ink,juce::Justification::centredLeft,true);
            g.setColour(look.palette.line);g.fillRect(0,57,getWidth(),1);
        }
    }
    void resized() override {
        auto area=getLocalBounds();
        auto row=area.removeFromBottom(60).reduced(PerformanceEditor::sideMargin(getWidth()),13);
        panel->setBounds(area);
        audio.setBounds(row.removeFromLeft(76));row.removeFromLeft(10);
        showRecording.setBounds(row.removeFromRight(90));row.removeFromRight(8);
        recordMix.setBounds(row.removeFromRight(138));row.removeFromRight(10);
        recordingStatus.setBounds(row);deviceName.setBounds(row);
        done.setBounds(getWidth()-102,12,80,34);
        selectorView.setBounds(getLocalBounds().reduced(22,12).withTrimmedTop(56));
        selector->setSize(juce::jmax(1,selectorView.getWidth()-selectorView.getScrollBarThickness()-2),
                          juce::jmax(1,selector->getHeight()));
    }
};
#ifndef AIJAM_STANDALONE_TEST
class App final : public juce::JUCEApplication {
    struct Window final : juce::DocumentWindow {
        Window():DocumentWindow("AI Jam",ui::bg,allButtons){setUsingNativeTitleBar(true);setContentOwned(new MainComponent,true);setResizable(true,false);setResizeLimits(650,690,1200,1000);centreWithSize(PerformanceEditor::defaultWidth,PerformanceEditor::defaultHeight+60);setVisible(true);}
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

#endif
