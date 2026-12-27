#pragma once
#include "PerformanceHost.h"
#include "PerformanceControls.h"
#include "StylePicker.h"
#include "GenerationPanel.h"
#include "Diagnostics.h"

class PerformanceEditor final : public juce::Component, private juce::Timer {
    using Rect=performance::Rect;
    using Action=performance::Action;
    using View=jam::PerformanceState::View;
    performance::Host& p;
    performance::Look& look;
    jam::PerformanceState state;
    juce::TextEditor path,prompt;
    StylePicker styles{prompt,true};
    std::array<performance::PartButton,3> parts;
    std::array<performance::Dial,8> dials;
    performance::PeakMeters meters{dials[5]};
    performance::Fader wet,dry;
    Action appearance{"Light mode",Action::appearance}, start{"Start",Action::transport}, styleTab{"Style",Action::tab}, parameters{"Parameters",Action::tab},
           model{"Model",Action::gear}, resetDials{"Reset",Action::reset},
           automatic{"Auto",Action::compact}, aiMute{"Mute AI accompaniment",Action::mute},
           inputMute{"Mute original input",Action::mute},
           expand{"Expand",Action::resizePrompt}, health{"Diagnostics",Action::diagnostics},
           copy{"Copy report"}, closeModel{"Close model",Action::dismiss},
           closeStats{"Close diagnostics",Action::dismiss};
    juce::TextButton browse{"Browse..."},unload{"Unload"};
    juce::Label status,wetValue,dryValue,notice,context,current;
    std::unique_ptr<juce::FileChooser> chooser;
    Rect screen,strip,left,right,foot,modelLabel;
    std::array<Rect,4> headings;
    std::array<juce::Label,7> readings;
    unsigned previousBacklog=0,seen=0,seenDetections=0;
    bool restoring=false,expanded=false,armed=false,busy=false,usableModel=false;
    double noticeUntil=0,copiedUntil=0,detectedUntil=0;
    bool retained=false;
    jam::LoadMeter loadMeter;

    static void label(juce::Label& l,float size,juce::Colour colour,int align=juce::Justification::centredLeft) {
        l.setFont(juce::FontOptions(size));
        l.setColour(juce::Label::textColourId,colour);
        l.setJustificationType(align);
        l.setBorderSize(juce::BorderSize<int>(0));
    }
    static void tint(juce::Label& l,juce::Colour c) {
        if(l.findColour(juce::Label::textColourId)!=c)l.setColour(juce::Label::textColourId,c);
    }
    void message(const juce::String& msg) {
        noticeUntil=juce::Time::getMillisecondCounterHiRes()+3600;
        notice.setText(msg,juce::dontSendNotification);
        updateFooter();
    }
    void layoutHealthButton(){
        const int buttonWidth=juce::jmin(184,health.diagnosticWidth());
        health.setBounds(foot.withTrimmedLeft(foot.getWidth()-buttonWidth).reduced(0,3));
    }
    void updateFooter(){
        const bool stats=state.diagnosticsOpen;
        const bool hasNotice=notice.getText().isNotEmpty();
        context.setVisible(!stats&&!hasNotice);
        // Use the header if free. Otherwise temporarily replace just the readings.
        const bool readingsVisible=stats&&!(state.modelOpen&&hasNotice);
        if(readings.front().isVisible()!=readingsVisible)repaint(foot);
        notice.setVisible(hasNotice);
        current.setVisible(state.view==View::parameters&&!state.modelOpen&&!(stats&&hasNotice));
        health.setVisible(!stats);
        closeStats.setVisible(stats);copy.setVisible(stats);
        for(auto& v:readings)v.setVisible(readingsVisible);
    }
    void applyColours(){
        const auto& palette=look.palette;
        prompt.applyColourToAllText(palette.ink);
        path.applyColourToAllText(palette.ink);
        path.setTextToShowWhenEmpty("Choose a GGUF file",palette.muted);
        styles.applyColours(palette.ink,palette.muted);
        tint(context,palette.muted);
        tint(current,palette.muted);
        tint(notice,palette.amber);
        for(auto& reading:readings)tint(reading,palette.ink);
        aiMute.colour(palette.amber);
        inputMute.colour(palette.mint);
        repaint();
    }
    void syncSensitivity(){
        const auto value=jam::normaliseInputSensitivity(dials[5].getValue());
        meters.setSensitivity(value);
        // With the session stopped only the editor needs the detector.
        // During playback the host updates it even with the editor closed.
        if(!p.armed())p.getEngine().setInputSensitivity(value);
    }
    void load() {
        restoring=true;
        seen=p.revision();
        const auto s=p.getSettings();
        path.setText(s.path,false);prompt.setText(s.prompt,false);
        usableModel=p.validModel(s);
        state.setParts(s.parts);styles.restore();
        for(size_t i=0;i<5;++i)dials[i].setValue(s.generation.value(i),juce::dontSendNotification);
        dials[5].setValue(s.generation.inputSensitivity,juce::dontSendNotification);
        syncSensitivity();
        seenDetections=p.getEngine().inputDetections();
        detectedUntil=0;
        dials[6].setValue(s.generation.silenceSeconds,juce::dontSendNotification);
        dials[7].setValue(s.trim,juce::dontSendNotification);
        restoring=false;
    }
    void store() {
        if(restoring)return;
        if(seen!=p.revision()){load();refresh();return;}
        jam::GenerationSettings g;
        for(size_t i=0;i<5;++i)g.set(i,dials[i].getValue());
        g.inputSensitivity=(int)dials[5].getValue();
        g.silenceSeconds=jam::normaliseSilenceSeconds(dials[6].getValue());
        if(p.setSettings({path.getText(),prompt.getText(),state.parts,dials[7].getValue(),g})){
            seen=p.revision();
            p.settingsChanged();
        }
    }
    static void showLevel(Action& button,const performance::Fader& fader,juce::Label& value) {
        value.setText(juce::String(fader.displayedLevel(),2),juce::dontSendNotification);
        if(!fader.isEnabled())
            button.setTitle("Unmute "+fader.getTitle()+" at "+juce::String(fader.getValue(),2));
    }
    void updateMix() {
        auto sync=[this](Action& button,performance::Fader& fader,juce::Label& value,bool muted){
            button.setToggleState(muted,juce::dontSendNotification);
            fader.setEnabled(!muted);
            if(!muted)button.setTitle("Mute "+fader.getTitle());
            showLevel(button,fader,value);
            tint(value,muted?look.palette.muted:button.tone);
        };
        auto& e=p.getEngine();
        sync(aiMute,wet,wetValue,e.aiMuted.load());
        sync(inputMute,dry,dryValue,e.inputMuted.load());
        repaint(right);
    }
    void resetControls() {
        auto* a=p.automation();
        if(a)a->resetDials();
        for(size_t i=a?7:0;i<8;++i)
            if(dials[i].isEnabled())dials[i].setValue(jam::dialSpec(i).initial,juce::dontSendNotification);
        syncSensitivity();
        store();refresh();
    }
    void changeParts(unsigned bit) {
        auto* a=p.automation();
        if(a)state.setParts(a->partMask());
        state.setParts(p.manualParts.toggle(state.parts,bit));
        if(a)a->setParts(state.parts);else store();
        updateParts();
    }
    void updateParts() {
        for(size_t i=0;i<3;++i)parts[i].setToggleState((state.parts&(1u<<i))!=0,juce::dontSendNotification);
        automatic.setToggleState(state.parts==0,juce::dontSendNotification);
    }
    void refresh() {
        using namespace performance;
        const bool knobs=state.view==View::parameters,style=!knobs;
        const bool config=state.modelOpen;
        if(!style||busy||expanded)styles.cancelNaming();
        if(!style||busy)expanded=false;
        resetDials.setVisible(knobs);
        resetDials.setEnabled(!busy||armed);
        parameters.setToggleState(knobs,juce::dontSendNotification);
        styleTab.setToggleState(style,juce::dontSendNotification);
        styles.setVisible(style&&!expanded);styles.setEnabled(!busy);
        prompt.setVisible(style);prompt.setReadOnly(busy);
        expand.setVisible(style&&!busy);
        expand.setToggleState(expanded,juce::dontSendNotification);
        expand.setTitle(expanded?"Collapse prompt":"Expand prompt");
        current.setText(styles.currentName(),juce::dontSendNotification);
        model.setVisible(!config);
        path.setVisible(config);path.setReadOnly(busy);
        browse.setVisible(config);browse.setEnabled(!busy);
        unload.setVisible(config);unload.setEnabled(!busy&&p.getEngine().retained.load());
        closeModel.setVisible(config);
        updateFooter();
        if(state.diagnosticsOpen)updateReadings();
        for(size_t i=0;i<8;++i){
            dials[i].setVisible(knobs);
            dials[i].setEnabled(i==7?!busy:(!busy||armed));
        }
        dials[7].updateHint();
        for(auto& b:parts){b.setVisible(!expanded);b.setEnabled(!busy||armed);}
        automatic.setEnabled(!busy||armed);
        for(auto* c:std::initializer_list<juce::Component*>{&automatic,&wet,&dry,&aiMute,&inputMute,&wetValue,&dryValue})c->setVisible(!expanded);
        updateParts();updateMix();
        resized();repaint();
    }
    void changeView(View v) {
        state.view=v;
        refresh();
    }
    void selectModel() {
        if(busy||chooser)return;
        chooser=std::make_unique<juce::FileChooser>("Select Magenta RealTime 3 GGUF",jam::downloadedModelsDirectory(),"*.gguf");
        auto safe=juce::Component::SafePointer<PerformanceEditor>(this);
        const auto rev=seen;
        chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
            [safe,rev](const juce::FileChooser& fc){
                if(!safe)return;
                const auto f=fc.getResult();
                safe->chooser.reset();
                if(!f.existsAsFile()||!safe->p.getEngine().finished.load()||safe->p.revision()!=rev)return;
                safe->path.setText(f.getFullPathName(),false);
                safe->usableModel=true;safe->store();
                safe->state.modelOpen=false;safe->refresh();safe->timerCallback();
            });
    }
    void transport() {
        noticeUntil=0;
        if(p.armed())p.stopSession();
        else if(!p.draining()&&p.getEngine().finished.load()){
            if(seen!=p.revision()){load();refresh();return;}
            if(p.hasDeviceSettings()&&!jam::supportedRate(p.rateHz())){p.openDeviceSettings();return;}
            store();
            usableModel=p.validModel(p.getSettings());
            if(!usableModel){selectModel();return;}
            if(prompt.getText().trim().isEmpty()){
                changeView(View::style);prompt.grabKeyboardFocus();message("Enter a prompt or choose a style.");return;
            }
            try{if(!p.start())message(p.warning().isNotEmpty()?p.warning():"Check model and sample rate.");}
            catch(const std::exception& ex){message(juce::String(ex.what()));}
        }
        timerCallback();
    }
    void updateReadings() {
        const auto& e=p.getEngine();
        const auto ms=[&](float v){return e.processed.load()?juce::String(v,1)+" ms":juce::String("--");};
        const auto gaps=e.gapEvents.load(), late=e.late.load(), clips=e.clipped.load();
        const juce::String data[]={ms(e.meanMs.load()),ms(e.p95Ms.load()),ms(e.peakMs.load()),
            juce::String((juce::int64)gaps),juce::String((juce::int64)late),
            juce::String((int)e.inputBacklog.load())+" / "+juce::String((int)e.maxBacklog.load()),
            juce::String((juce::int64)clips)};
        for(size_t i=0;i<readings.size();++i)readings[i].setText(data[i],juce::dontSendNotification);
        tint(readings[0],health.tone);
        tint(readings[3],gaps?look.palette.amber:look.palette.ink);
        tint(readings[4],late?look.palette.amber:look.palette.ink);
        tint(readings[6],clips?look.palette.amber:look.palette.ink);
    }
    juce::String diagnostic() const {
        const auto& e=p.getEngine();
        const auto clips=p.hasDeviceSettings()?"\nMonitor clips: ":"\nWet clips: ";
        return "Compute avg / P95 / peak: "+juce::String(e.meanMs.load(),1)+" / "+
            juce::String(e.p95Ms.load(),1)+" / "+juce::String(e.peakMs.load(),1)+" ms"+
            "\nGaps: "+juce::String((juce::int64)e.gapEvents.load())+
            "  |  Late: "+juce::String((juce::int64)e.late.load())+" samples  |  Queue: "+
            juce::String((int)e.inputBacklog.load())+" / "+juce::String((int)e.maxBacklog.load())+
            clips+juce::String((juce::int64)e.clipped.load())+
            "  |  Model loads: "+juce::String((int)e.modelLoads.load());
    }
    void copyDiagnostics() {
        const auto settings=p.getSettings();
        auto& engine=p.getEngine();
        const auto file=settings.path.fromLastOccurrenceOf("\\",false,false).fromLastOccurrenceOf("/",false,false);
        const auto report=jam::reportHeader()+"\n"+status.getDescription()+"\n"+context.getText()+" | "+health.getButtonText()+
            "\n"+p.timingReport()+
            "\nSelected model (filename hint): "+jam::modelFormat(file)+" | Parts: "+juce::String(jam::roleToken(settings.parts).data())+
            "\nTiming trim: "+juce::String(settings.trim,1)+" ms"+
            "\n"+generationSummary(settings.generation)+"\n"+diagnostic()+
            "\nSteps over 40 ms / total: "+juce::String((juce::int64)engine.slow.load())+" / "+juce::String((juce::int64)engine.processed.load());
        juce::SystemClipboard::copyTextToClipboard(report);
    }
    void timerCallback() override {
        using namespace performance;
        p.service();
        auto& e=p.getEngine();
        const auto hz=p.rateHz();
        const bool wasBusy=busy,wasArmed=armed;
        busy=p.draining()||!e.finished.load();armed=p.armed();
        const bool changed=seen!=p.revision();
        if(changed)load();
        if(auto* a=p.automation();a&&state.parts!=a->partMask()){
            state.setParts(a->partMask());
            updateParts();
        }
        if(wasArmed!=armed)state.session(armed);
        const bool cached=e.retained.load();
        if(wasBusy!=busy||wasArmed!=armed||changed||cached!=retained){
            retained=cached;
            refresh();
        }else if(aiMute.getToggleState()!=e.aiMuted.load()||inputMute.getToggleState()!=e.inputMuted.load())updateMix();
        const bool showMeters=e.metersEnabled.load();
        const bool preview=showMeters&&state.view==View::parameters&&isShowing();
        const int interval=busy||preview?100:250;
        if(isTimerRunning()&&getTimerInterval()!=interval)startTimer(interval);
        if(wasBusy&&!busy)syncSensitivity();
        if(!isShowing()&&isTimerRunning()){
            seenDetections=e.inputDetections();detectedUntil=0;
            return;
        }
        const auto now=juce::Time::getMillisecondCounterHiRes();
        if(copiedUntil>0&&now>=copiedUntil){
            copiedUntil=0;copy.setButtonText("Copy report");
        }
        const bool ready=e.ready.load(), stalled=p.callbackStalled();
        const bool paused=armed&&ready&&stalled;
        const bool live=armed&&!paused&&e.playing.load();
        auto msg=juce::String(e.getStatus());
        const bool failure=!busy&&(msg.startsWith("Error:")||msg.startsWith("Input queue"));
        const bool interrupted=!busy&&p.interrupted();
        const bool unsupported=!jam::supportedRate(hz);
        const auto pending=e.inputBacklog.load();
        loadMeter=jam::LoadMeter::evaluate(e.processed.load(),e.meanMs.load(),e.p95Ms.load(),pending,previousBacklog);
        previousBacklog=armed?pending:0;
        const bool overload=live&&loadMeter.level==jam::LoadMeter::overloaded;
        const auto labelText=paused?"Paused":armed?(live?"Live":ready?"Waiting":"Loading"):
            busy?(msg.startsWith("Releasing")?"Unloading":"Stopping"):unsupported?(p.hasDeviceSettings()?"Audio":"Host rate"):
            failure?"Error":interrupted?"Paused":!usableModel?"Setup":"Ready";
        const bool pendingAction=(!armed&&(unsupported||interrupted||!usableModel))||(busy&&!live);
        // Transport reports playback state. Only the footer reports compute load.
        const auto lamp=failure?look.palette.coral:pendingAction?look.palette.amber:look.palette.mint;
        if(status.findColour(juce::Label::textColourId)!=lamp){
            tint(status,lamp);
            repaint(screen.withWidth(32));
        }
        status.setText(labelText,juce::dontSendNotification);
        status.setDescription(paused?"Host audio processing paused":msg);
        start.stopping=armed;
        start.setButtonText(armed?(ready?"Stop":"Cancel"):busy?"Wait":unsupported&&p.hasDeviceSettings()?"Audio...":!usableModel?"Model...":"Start");
        start.setEnabled(armed||(!busy&&(!unsupported||!usableModel||p.hasDeviceSettings())));
        if(now>=noticeUntil){
            auto problem=paused?juce::String("Host audio processing paused."):failure?msg:p.warning();
            if(problem.isEmpty()&&unsupported)problem=p.hasDeviceSettings()?"Select 44.1 or 48 kHz, input and stereo output.":"Set host to 44.1 or 48 kHz.";
            if(problem!=notice.getText()){
                notice.setText(problem,juce::dontSendNotification);
                updateFooter();
            }
        }
        juce::StringArray info;
        if(usableModel){
            const auto format=jam::modelFormat(path.getText().fromLastOccurrenceOf("\\",false,false).fromLastOccurrenceOf("/",false,false));
            info.add(format=="unknown"?"GGUF":format);
        }
        if(hz>0)info.add(juce::String(hz/1000.,hz==44100?1:0)+" kHz");
        const auto samples=p.blockSize();
        if(samples>0)info.add(juce::String(samples)+" samples");
        context.setText(info.joinIntoString("    |    "),juce::dontSendNotification);
        const bool measured=live&&loadMeter.level!=jam::LoadMeter::idle;
        health.colour(overload?look.palette.coral:measured?(loadMeter.level==jam::LoadMeter::high?look.palette.amber:look.palette.mint):look.palette.muted);
        const auto caption=measured?juce::String(loadMeter.label())+"   "+juce::String(loadMeter.percent)+"%":juce::String("Diagnostics");
        if(health.getButtonText()!=caption){
            health.setButtonText(caption);
            layoutHealthButton();
        }
        if(state.diagnosticsOpen)updateReadings();
        meters.setToggleState(showMeters,juce::dontSendNotification);
        if(showMeters)meters.setLevels(!unsupported&&!stalled?e.inputPeak.load():0.f,live?e.aiPeak.load():0.f);
        const auto hits=e.inputDetections();
        const bool listening=busy ? (armed&&ready) : showMeters;
        if(unsupported||stalled||!listening)detectedUntil=0;
        else if(hits!=seenDetections)detectedUntil=now+90;
        seenDetections=hits;
        dials[5].setInputDetected(now<detectedUntil);
    }
public:
    static constexpr int defaultWidth=748,defaultHeight=649;
    static constexpr int sideMargin(int width){return width<690?18:24;}
    juce::Slider& liveDial(size_t i){return dials.at(i);}
    juce::Slider& wetSlider(){return wet;}
    juce::Slider& drySlider(){return dry;}
    void syncMix(){updateMix();}
    void endMeterDrag(){meters.endDrag();}
    void refreshStatus(){timerCallback();}
    PerformanceEditor(performance::Host& host,performance::Look& theme):p(host),look(theme) {
        using namespace performance;
        setComponentID("Performance");
        setLookAndFeel(&look);
        for(auto* s:{&wet,&dry})s->setRange(0,1,.01);
        wet.setValue(p.getEngine().wet.load(),juce::dontSendNotification);
        dry.setValue(p.getEngine().dry.load(),juce::dontSendNotification);
        for(auto* s:{&wet,&dry})s->setDoubleClickReturnValue(true,performance::defaultMixLevel);
        for(auto* c:std::initializer_list<juce::Component*>{&path,&prompt,&styles,&appearance,&start,&model,&styleTab,&parameters,&resetDials,
                &current,&automatic,&aiMute,&inputMute,&expand,&health,&context,&copy,&closeModel,&closeStats,&browse,&unload,&status,
                &wetValue,&dryValue,&meters,&wet,&dry,&notice})addAndMakeVisible(c);
        p.getEngine().resetInputPreview();
        meters.setToggleState(p.getEngine().metersEnabled.load(),juce::dontSendNotification);
        meters.onClick=[this]{
            auto& e=p.getEngine();
            e.metersEnabled=meters.getToggleState();
            e.resetInputPreview();
            if(!meters.getToggleState()){e.inputPeak=0.f;e.aiPeak=0.f;meters.setLevels(0.f,0.f);}
            p.settingsChanged();
        };
        styleTab.setComponentID("Style tab");
        // Selection is driven by the view or host, including external automation.
        for(auto* button:{&styleTab,&parameters,&automatic})button->setToggleable(true);
        context.setComponentID("Engine");
        context.setInterceptsMouseClicks(false,false);
        notice.setComponentID("Notice");
        label(context,15,look.palette.muted);label(current,16,look.palette.muted);
        status.setComponentID("Status");
        label(status,23,look.palette.mint);status.setFont(juce::FontOptions(23.f,juce::Font::bold));
        wetValue.setComponentID("AI level");dryValue.setComponentID("Input level");
        label(wetValue,19,look.palette.amber,juce::Justification::centredRight);
        label(dryValue,19,look.palette.mint,juce::Justification::centredRight);label(notice,14,look.palette.amber);
        for(auto& v:readings){label(v,13,look.palette.ink,juce::Justification::centred);addChildComponent(v);}
        readings[3].setComponentID("Gaps");
        readings[4].setComponentID("Late");
        readings[6].setComponentID("Clips");
        for(size_t i=0;i<8;++i){
            auto& d=dials[i];d.setup(i);addChildComponent(d);
            if(i==7||!p.automation())d.onValueChange=[this]{store();};
        }
        dials[5].onValueChange=[this]{
            syncSensitivity();
            if(!p.automation())store();
        };
        for(size_t i=0;i<parts.size();++i){
            auto& b=parts[i];
            const char* names[]={"Bass","Drums","Other"};
            b.setButtonText(names[i]);b.setComponentID(names[i]);
            b.setToggleable(true);
            b.onClick=[this,i]{changeParts(1u<<i);};
            addAndMakeVisible(b);
        }
        automatic.onClick=[this]{changeParts(0);};
        automatic.setDescription("Automatic parts | Click again to restore your selection");
        prompt.setComponentID("Prompt");prompt.setTitle("Style prompt");
        prompt.setMultiLine(true,true);prompt.setReturnKeyStartsNewLine(true);
        prompt.setFont(juce::FontOptions(16.f));prompt.setIndents(10,9);
        prompt.setBorder(juce::BorderSize<int>(2,2,2,37));
        prompt.onEscapeKey=[this]{
            if(expanded){expanded=false;refresh();}
            else keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        };
        prompt.onTextChange=[this]{styles.syncPrompt();store();};
        path.setComponentID("Model path");
        path.setFont(juce::FontOptions(15.f));path.setIndents(9,8);
        path.setTitle("GGUF model");
        path.onEscapeKey=[this]{state.modelOpen=false;refresh();};
        path.onTextChange=[this]{store();usableModel=p.validModel(p.getSettings());timerCallback();};
        styles.setComponentID("Presets");
        styles.onChange=[this]{store();};
        styles.onMessage=[this](const juce::String& msg){message(msg);};
        parameters.onClick=[this]{changeView(View::parameters);};
        styleTab.onClick=[this]{changeView(View::style);};
        resetDials.onClick=[this]{resetControls();};
        resetDials.setDescription("Reset unlocked parameters to defaults");
        model.onClick=[this]{state.modelOpen=true;refresh();path.moveCaretToEnd();};
        closeModel.onClick=[this]{state.modelOpen=false;refresh();};
        closeModel.setTitle("Close model settings");
        expand.onClick=[this]{expanded=!expanded;refresh();prompt.grabKeyboardFocus();};
        health.setDescription("Average processing time as a percentage of 40 ms");
        health.onClick=[this]{state.diagnosticsOpen=true;refresh();};
        closeStats.onClick=[this]{state.diagnosticsOpen=false;refresh();};
        closeStats.setTitle("Close diagnostics");
        wet.setTitle("AI accompaniment");dry.setTitle("Original input");
        wet.setComponentID("wet");dry.setComponentID("dry");dry.input=true;
        wet.onValueChange=[this]{
            showLevel(aiMute,wet,wetValue);
            p.mixChanged(static_cast<float>(wet.getValue()),static_cast<float>(dry.getValue()));
        };
        dry.onValueChange=[this]{
            showLevel(inputMute,dry,dryValue);
            p.mixChanged(static_cast<float>(wet.getValue()),static_cast<float>(dry.getValue()));
        };
        appearance.setClickingTogglesState(true);
        appearance.setToggleState(look.lightMode,juce::dontSendNotification);
        appearance.setDescription("Switch between light and dark appearance");
        appearance.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        appearance.onClick=[this]{
            look.applyAppearance(appearance.getToggleState());
            if(auto* parent=getParentComponent())parent->sendLookAndFeelChange();
            else sendLookAndFeelChange();
            applyColours();
            updateMix();
            timerCallback();
            if(!look.saveAppearance())message("Couldn't save appearance.");
        };
        applyColours();
        for(auto* button:{&aiMute,&inputMute}){
            button->setClickingTogglesState(true);
            button->setMouseCursor(juce::MouseCursor::PointingHandCursor);
            button->onClick=[this,button]{
                p.setMuted(button==&inputMute,button->getToggleState());
                updateMix();
            };
        }
        start.onClick=[this]{transport();};
        browse.onClick=[this]{selectModel();};
        unload.onClick=[this]{p.unload();timerCallback();};
        copy.onClick=[this]{copyDiagnostics();copy.setButtonText("Copied");copiedUntil=juce::Time::getMillisecondCounterHiRes()+1600;};
        setSize(defaultWidth,defaultHeight);
        load();refresh();timerCallback();startTimerHz(busy?10:4);
    }
    ~PerformanceEditor() override {stopTimer();setLookAndFeel(nullptr);}
    bool keyPressed(const juce::KeyPress& k) override {
        if(k!=juce::KeyPress::escapeKey)return false;
        if(state.modelOpen&&(path.hasKeyboardFocus(true)||!state.diagnosticsOpen))state.modelOpen=false;
        else if(state.diagnosticsOpen)state.diagnosticsOpen=false;
        else if(expanded)expanded=false;
        else if(state.view!=View::style)state.view=View::style;
        else return false;
        refresh();return true;
    }
    void resized() override {
        const int extra=getHeight()-defaultHeight;
        const bool compact=getWidth()<690;
        auto area=getLocalBounds().reduced(sideMargin(getWidth()),0);
        auto head=area.removeFromTop(57+extra/12);
        head.removeFromLeft(132);
        appearance.setBounds(head.removeFromLeft(36).withSizeKeepingCentre(36,36));
        head.removeFromLeft(10);
        model.setBounds(head.withTrimmedLeft(head.getWidth()-74).withSizeKeepingCentre(74,34));
        current.setBounds(head.withTrimmedRight(92));
        auto config=head.withSizeKeepingCentre(head.getWidth(),34);
        modelLabel=config.removeFromLeft(compact?62:80);
        closeModel.setBounds(config.removeFromRight(32));
        unload.setBounds(config.removeFromRight(74));
        config.removeFromRight(7);
        browse.setBounds(config.removeFromRight(88));
        path.setBounds(config.withTrimmedRight(8));

        foot=area.removeFromBottom(40+juce::jmax(0,extra/24));
        auto normal=foot;
        normal.removeFromRight(188);
        layoutHealthButton();
        context.setBounds(normal);
        auto details=foot;
        closeStats.setBounds(details.removeFromRight(32).reduced(0,3));
        copy.setBounds(details.removeFromRight(compact?89:105).reduced(0,3));
        notice.setBounds(!state.diagnosticsOpen?normal:state.modelOpen?details:current.getBounds());
        for(size_t i=0;i<readings.size();++i){
            auto col=details.removeFromLeft(details.getWidth()/int(readings.size()-i));
            readings[i].setBounds(col.withTrimmedTop(17).withTrimmedBottom(3));
        }

        screen=area.removeFromTop(92+extra/7);
        auto bar=screen.reduced(18,0);
        start.setBounds(bar.removeFromRight(compact?112:126).withSizeKeepingCentre(compact?112:126,52+extra/20));
        bar.removeFromLeft(18);
        status.setBounds(bar.removeFromLeft(compact?96:106));
        meters.setBounds(bar.reduced(compact?8:14,0));

        auto tabs=area.removeFromTop(50+extra/12).withTrimmedTop(8);
        auto views=tabs.removeFromLeft(226).withSizeKeepingCentre(226,36).reduced(3);
        styleTab.setBounds(views.removeFromLeft(110));
        parameters.setBounds(views);
        resetDials.setBounds(tabs.removeFromRight(74).reduced(0,4));
        area.removeFromTop(14+extra/24);
        strip=area.removeFromTop(126+extra/4);
        auto field=strip.withTrimmedLeft(compact?80:90);
        styles.setBounds(field.removeFromTop(40+extra/24));field.removeFromTop(12);
        if(expanded)field=field.withTop(strip.getY()).withBottom(area.getBottom()-18);
        prompt.setBounds(field);
        expand.setBounds(field.getRight()-36,field.getY()+4,32,32);

        const int ends[]={0,3,5,7,8};
        const auto box=strip;
        for(int j=0;j<4;++j){
            const int a=ends[j],b=ends[j+1];
            auto edge=[&](int i){return box.getX()+i*box.getWidth()/8;};
            headings[j]={edge(a),strip.getY(),edge(b)-edge(a),17};
            for(int i=a;i<b;++i)dials[i].setBounds(edge(i),strip.getY()+22,edge(i+1)-edge(i),strip.getHeight()-22);
        }

        area.removeFromTop(30+extra/14);area.removeFromBottom(17+extra/16);
        left=area.removeFromLeft(area.getWidth()*35/100);
        right=area.withTrimmedLeft(compact?32:44);
        auto pads=left;
        automatic.setBounds(pads.removeFromTop(30).removeFromRight(78));pads.removeFromTop(10);
        const int gap=8;
        const int padHeight=(pads.getHeight()-2*gap)/3;
        for(auto& b:parts){b.setBounds(pads.removeFromTop(padHeight));pads.removeFromTop(gap);}
        auto mix=right.withTrimmedTop(40).withBottom(parts.back().getBottom());
        auto fader=[&](performance::Fader& control,juce::Label& value,Rect r){
            auto block=r.withSizeKeepingCentre(r.getWidth(),juce::jmin(80+extra/10,r.getHeight()));
            auto row=block.removeFromTop(32);
            value.setBounds(row.removeFromRight(58));
            (control.input?inputMute:aiMute).setBounds(row.removeFromLeft(42));
            control.setBounds(block);
        };
        fader(wet,wetValue,mix.removeFromTop((mix.getHeight()-gap)/2));
        mix.removeFromTop(gap);
        fader(dry,dryValue,mix);
    }
    void paint(juce::Graphics& g)override {
        using namespace performance;
        g.fillAll(look.palette.base);
        const int titleY=screen.getY()/2,x=screen.getX();
        g.setColour(look.palette.mint);
        const int lengths[]={8,17,26,12,22,10};
        for(int i=0;i<6;++i)g.fillRoundedRectangle(x+5.5f*i,titleY-lengths[i]*.5f,3.2f,float(lengths[i]),1.6f);
        text(g,{x+40,titleY-18,90,36},"AI Jam",26,look.palette.ink,juce::Justification::centredLeft,true);
        auto heading=[&](Rect r,const juce::String& s){text(g,r,s,14,look.palette.muted,juce::Justification::centredLeft,true);};
        if(state.modelOpen){
            g.setColour(look.palette.line);g.fillRect(modelLabel.getX(),modelLabel.getY(),1,modelLabel.getHeight());
            heading(modelLabel.withTrimmedLeft(12),"Model");
        }
        panel(g,screen,look.palette.transportWell,look.palette.transportEdge,15);
        g.setColour(status.findColour(juce::Label::textColourId));
        g.fillEllipse(x+18.f,screen.getCentreY()-4.f,8,8);
        g.setColour(look.palette.well);g.fillRect(0,foot.getY(),getWidth(),foot.getHeight());
        g.setColour(look.palette.line);g.fillRect(0,foot.getY(),getWidth(),1);
        const auto views=styleTab.getBounds().getUnion(parameters.getBounds()).expanded(3);
        panel(g,views,look.palette.well,look.palette.line,11);
        if(readings.front().isVisible()){
            const char* names[]={"Average","P95","Peak","Gaps","Late","Queue / max","Clips"};
            for(size_t i=0;i<readings.size();++i)
                text(g,readings[i].getBounds().withY(foot.getY()+2).withHeight(16),names[i],12,look.palette.muted,juce::Justification::centred);
        }
        if(state.view==View::style){
            if(!expanded)heading(strip.withHeight(styles.getHeight()),"Preset");
            heading({x,prompt.getY(),76,38},"Prompt");
        }else{
            const int first[]={0,3,5,7};
            for(int i=0;i<4;++i){
                if(i){g.setColour(look.palette.line);g.fillRect(headings[i].getX(),strip.getY(),1,strip.getHeight()-20);}
                text(g,headings[i],jam::dialSpec(first[i]).group,14,look.palette.muted,juce::Justification::centred,true);
            }
        }
        if(expanded)return;
        g.setColour(look.palette.line);
        g.fillRect(x,strip.getBottom()+14,strip.getWidth(),1);
        g.fillRect((left.getRight()+right.getX())/2,left.getY(),1,left.getHeight());
        heading(left.withHeight(30),"Parts");heading(right.withHeight(30),"Output mix");
        auto mixLabel=[&](const Action& button,const juce::Label& value,const char* title){
            text(g,{button.getRight()+10,button.getY(),value.getX()-button.getRight()-16,button.getHeight()},title,18,button.getToggleState()?look.palette.muted:look.palette.ink);
        };
        mixLabel(aiMute,wetValue,"AI accompaniment");
        mixLabel(inputMute,dryValue,"Original input");
    }
};
