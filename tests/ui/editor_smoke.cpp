// Portable JUCE editor and processor integration test. Link with the same JUCE
// modules as the plugin, tests/mock first on the include path, without CUDA.
#include "../../src/Plugin.cpp"
#include "UiTest.h"

namespace {
void run(){
    isolatedHome();
    auto p=std::make_unique<Processor>();
    p->setRateAndBufferSizeDetails(48000,256);
    p->prepareToPlay(48000,256);
    auto settings=p->getSettings();
    juce::TemporaryFile mockFile(juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("test-q8",".gguf"));
    require(mockFile.getFile().create().wasOk(),"temporary model");
    settings.path=mockFile.getFile().getFullPathName();
    p->setSettings(settings);
    juce::AudioBuffer<float> audio(2,256);
    juce::MidiBuffer midi;
    const auto process=[&](float v){
        for(int c=0;c<2;++c)std::fill_n(audio.getWritePointer(c),256,v);
        p->processBlock(audio,midi);
        return audio.getSample(0,255);
    };
    auto parameter=[&](const char* id){
        auto* param=p->params.getParameter(id);
        require(param&&param->isAutomatable(),id);
        return param;
    };
    auto* run=parameter("run");
    auto* sensitivity=parameter("sensitivity");
    require(sensitivity->getLabel()=="dBFS"&&sensitivity->getDefaultValue()==.5f,"sensitivity default");
    for(float pos:{0.f,.25f,.5f,.75f,1.f}){
        const auto text=sensitivity->getText(pos,12);
        require(std::abs(sensitivity->getValueForText(text)-pos)<.001f,"dBFS parameter round trip");
    }
    require(p->getParameters().size()==15&&run->isBoolean()&&run->getValue()==0.f,"15 live parameters");
    auto dry=parameter("dry");
    auto& engine=p->runtime.engine;
    auto* aiMute=p->params.getParameter("aiMute");
    auto* inputMute=p->params.getParameter("inputMute");
    for(auto* param:{aiMute,inputMute})
        require(param&&param->isBoolean()&&param->isAutomatable(),"host mute parameters");
    require(dry&&engine.inputMuted&&!engine.aiMuted&&std::abs(dry->getValue()-.8f)<.001f
            &&std::abs(p->params.getParameter("wet")->getValue()-.8f)<.001f,"default mutes and gain");
    dry->setValueNotifyingHost(.6f);
    require(process(.25f)==0.f,"automation must not leak through mute");
    inputMute->setValueNotifyingHost(0.f);
    require(std::abs(process(.25f)-.15f)<.0001f,"unmute uses current gain");
    dry->setValueNotifyingHost(.5f);
    process(.25f);
    require(std::abs(process(.25f)-.125f)<.0001f,"dry gain");
    juce::MemoryBlock legacy;
    p->getStateInformation(legacy);
    auto xml=juce::AudioProcessor::getXmlFromBinary(legacy.getData(),(int)legacy.getSize());
    require(xml!=nullptr,"state");
    xml->removeAttribute("inputLocked");
    xml->removeAttribute("aiMuted");
    xml->removeAttribute("manualParts");
    auto* values=xml->getChildByName("PARAMETERS");
    for(int i=values->getNumChildElements();--i>=0;){
        auto* child=values->getChildElement(i);
        const auto id=child->getStringAttribute("id");
        if(id!="wet"&&id!="dry")values->removeChildElement(child,true);
    }
    xml->setAttribute("parts",5);
    xml->setAttribute("temperature",1.3);
    juce::AudioProcessor::copyXmlToBinary(*xml,legacy);
    inputMute->setValueNotifyingHost(1.f);
    aiMute->setValueNotifyingHost(1.f);
    p->setStateInformation(legacy.getData(),(int)legacy.getSize());
    require(!engine.aiMuted&&!engine.inputMuted && std::abs(process(.25f)-.125f)<.0001f,"legacy automation");
    require(p->getSettings().parts==5&&p->getSettings().generation.units[3]==13,"legacy parts and generation");
    xml->setAttribute("parts",2);xml->setAttribute("temperature",1.);
    xml->setAttribute("inputLocked",true);
    xml->getChildByName("PARAMETERS")->getChildByAttribute("id","dry")->setAttribute("value",0.);
    juce::AudioProcessor::copyXmlToBinary(*xml,legacy);
    p->setStateInformation(legacy.getData(),(int)legacy.getSize());
    require(engine.inputMuted&&std::abs(dry->getValue()-.8f)<.001f&&process(.25f)==0.f,"legacy locked input");
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    auto open=[&]{editor.reset(p->createEditor());editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);editor->setVisible(true);pump(40);};
    auto click=[&](const char* id){
        auto& b=control<juce::Button>(*editor,id);
        require(b.isVisible()&&b.isEnabled(),id);
        if(b.getClickingTogglesState())b.setToggleState(!b.getToggleState(),juce::dontSendNotification);
        b.onClick();
    };
    auto dial=[&](const char* id)->juce::Slider&{return control<juce::Slider>(*editor,id);};
    open();
    auto& prompt=control<juce::TextEditor>(*editor,"Prompt");
    require(prompt.isVisible()&&!prompt.isReadOnly(),"editable prompt");
    auto status=[&]{return control<juce::Label>(*editor,"Status").getText();};
    require(status()=="Ready","ready display");
    require(process(.25f)==0.f && p->runtime.engine.inputPeak==.25f && !p->runtime.armed(),"silent input preview");
    auto& meters=control<juce::Button>(*editor,"Level meters");
    auto toggleMeters=[&]{meters.setToggleState(!meters.getToggleState(),juce::dontSendNotification);meters.onClick();};
    control<PerformanceEditor>(*editor,"Performance").refreshStatus();
    auto& thresholdMeter=control<performance::PeakMeters>(*editor,"Level meters");
    auto& inputDial=control<performance::Dial>(*editor,"Sensitivity");
    require(thresholdMeter.threshold()==-60.,"default threshold");
    checkThresholdDrag(*editor,inputDial);
    require(sensitivity->getValue()==.5f,"Style view marker follows host gesture");
    sensitivity->setValueNotifyingHost(0.f);
    require(thresholdMeter.threshold()==-20.&&inputDial.getValue()==-50.,"lower sensitivity via host");
    for(int i=0;i<16;++i)process(.02f);
    auto& previewPanel=control<PerformanceEditor>(*editor,"Performance");
    previewPanel.refreshStatus();
    require(!inputDial.inputDetected(),"preview below threshold");
    inputDial.setValue(0,juce::sendNotificationSync);
    require(thresholdMeter.threshold()==-40.&&sensitivity->getValue()==.25f,"marker follows knob");
    for(int i=0;i<9;++i)process(.02f);
    previewPanel.refreshStatus();
    require(inputDial.inputDetected()&&!p->armed(),"40 ms preview detection without Start");
    sensitivity->setValueNotifyingHost(.5f);
    auto level=[&](const char* id){return control<juce::Label>(*editor,id).getText();};
    require(!dial("dry").isEnabled()&&level("Input level")=="0.00"&&
            dial("wet").isEnabled()&&level("AI level")=="0.80","default displayed levels");
    auto& styleTab=control<performance::Action>(*editor,"Style tab");
    auto& parameters=control<performance::Action>(*editor,"Parameters");
    for(auto* button:{&parameters,&styleTab,&control<performance::Action>(*editor,"Model")}){
        button->grabKeyboardFocus();
        require(!button->showFocus(),"host focus must not draw a border");
    }
    snapshot(*editor,"ready");
    styleTab.grabKeyboardFocus();
    styleTab.moveKeyboardFocusToSibling(true);
    require(parameters.showFocus(),"Tab focus on Parameters");
    const auto now=juce::Time::getCurrentTime();
    const juce::MouseEvent down(juce::Desktop::getInstance().getMainMouseSource(),{5,5},
        juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,&parameters,&parameters,now,{5,5},now,1,false);
    parameters.mouseDown(down);
    static_cast<juce::Component&>(parameters).mouseUp(down.withNewPosition(juce::Point<int>{-1,-1}));
    require(!parameters.showFocus(),"mouse clears the Tab outline even on the same button");
    click("Style tab");
    toggleMeters();process(.7f);require(p->runtime.engine.inputPeak==0.f,"idle meter off");
    toggleMeters();process(.1f);require(p->runtime.engine.inputPeak==.1f,"idle meter on");
    auto& presets=control<StylePicker>(*editor,"Presets");
    auto& save=control<juce::Button>(presets,"Save");
    auto& remove=control<juce::Button>(presets,"Delete");
    auto& name=control<juce::TextEditor>(presets,"Preset name");
    require(!remove.isEnabled(),"built-in protected");
    click("Expand");require(!dial("wet").isVisible(),"expanded prompt");
    const juce::KeyPress esc(juce::KeyPress::escapeKey);
    auto original=prompt.getText();
    prompt.keyPressed(esc);pump(35);
    require(dial("wet").isVisible()&&prompt.getText()==original,"Escape collapses without discarding");
    prompt.setText("Quiet piano");pump(20);
    require(presets.currentName()=="Custom"&&p->getSettings().prompt=="Quiet piano","custom prompt");
    save.onClick();require(name.isVisible()&&remove.getButtonText()=="Cancel","naming");
    remove.onClick();require(!name.isVisible(),"cancel save");
    save.onClick();name.setText("Test style");save.onClick();
    require(presets.currentName()=="Test style"&&remove.isEnabled(),"save preset");
    auto& list=control<juce::ComboBox>(presets,"Style list");
    list.setSelectedId(2,juce::sendNotificationSync);
    require(presets.currentName()=="Jazz / Swing"&&!remove.isEnabled(),"restore built-in");
    click("Mute original input");
    require(inputMute->getValue()==0.f&&!engine.inputMuted&&dial("dry").isEnabled()&&level("Input level")=="0.80","unmute");
    dial("dry").setValue(.66,juce::sendNotificationSync);
    require(std::abs(dry->getValue()-.66)<.001,"dry attachment");
    click("Mute original input");
    require(!dial("dry").isEnabled()&&engine.inputMuted&&std::abs(dry->getValue()-.66f)<.001f,"mute retains level");
    dry->setValueNotifyingHost(.5f);
    require(process(.25f)==0.f&&level("Input level")=="0.00"&&
            control<juce::Button>(*editor,"Mute original input").getTooltip().isEmpty(),"muted automation");
    click("Mute original input");require(level("Input level")=="0.50","restore automated level");
    click("Mute original input");
    const auto wetBounds=dial("wet").getBounds();
    auto& transport=control<juce::Button>(*editor,"Start");
    const auto startBounds=transport.getBounds();
    list.setSelectedId(1,juce::sendNotificationSync);
    require(prompt.getText()=="Quiet piano","recall saved prompt");
    auto confirm=[&](int result){
        pump(40);
        auto* dialog=juce::ModalComponentManager::getInstance()->getModalComponent(0);
        require(dialog!=nullptr,"confirmation required");
        dialog->exitModalState(result);
        pump(40);
    };
    remove.onClick();confirm(0);
    require(remove.isEnabled()&&presets.currentName()=="Test style","cancel delete");
    remove.onClick();confirm(1);
    require(!remove.isEnabled()&&prompt.getText()=="Quiet piano","delete keeps prompt");
    list.setSelectedId(1,juce::sendNotificationSync);
    confirm(0);
    require(prompt.getText()=="Quiet piano","cancel prompt replacement");
    list.setSelectedId(1,juce::sendNotificationSync);
    confirm(1);
    require(presets.currentName()=="Jazz / Swing","restore style");
    editor->giveAwayKeyboardFocus();
    click("Model");snapshot(*editor,"model");
    require(prompt.isVisible()&&presets.isVisible(),"model leaves style visible");
    click("Diagnostics");
    require(prompt.isVisible()&&control<juce::TextEditor>(*editor,"Model path").isVisible(),"independent panels");
    prompt.setText("");pump(35);click("Start");
    auto& notice=control<juce::Label>(*editor,"Notice");
    require(notice.isShowing()&&notice.getText().contains("Enter a prompt")&&
            !notice.getBounds().intersects(control<juce::Button>(*editor,"Copy report").getBounds()),"visible warning with both panels");
    snapshot(*editor,"notice");
    auto& path=control<juce::TextEditor>(*editor,"Model path");
    path.keyPressed(esc);pump(35);
    require(!path.isVisible()&&notice.isShowing(),"Escape closes model");
    click("Close diagnostics");
    prompt.setText(original);pump(35);
    click("Parameters");
    require(dial("Style").getTooltip().isEmpty()&&dial("Trim").getTooltip().isEmpty()&&
            dial("Style").getDescription().contains("prompt"),"accessible knobs without popups");
    dial("Trim").setValue(12,juce::sendNotificationSync);
    require(p->getSettings().trim==12,"trim edit");
    snapshot(*editor,"parameters");click("Style tab");
    click("Start");
    for(int i=0;!p->runtime.engine.ready&&i<150;++i)pump(10);
    require(p->runtime.engine.ready&&run->getValue()==1.f,"start automation");
    pump(150);
    require(status()=="Waiting"&&transport.getButtonText()=="Stop","wait display");
    require(dial("Style").isVisible()&&!dial("Trim").isEnabled(),"live controls");
    auto play=[&](int blocks,float v){
        for(int i=0;i<blocks;++i){process(v);pump(5);}
    };
    play(100,.24f);require(p->runtime.engine.playing,"live");
    require(inputDial.inputDetected(),"live detection");
    require(audio.getSample(0,255)>.1f,"AI playback");
    require(status()=="Live"&&transport.getBounds()==startBounds&&dial("wet").getBounds()==wetBounds,"live display");
    snapshot(*editor,"live");
    checkThresholdDrag(*editor,inputDial);
    play(55,0.f);
    require(!inputDial.inputDetected()&&status()=="Live","silence hold is not input");
    play(65,.24f);
    click("Mute AI accompaniment");play(4,.24f);
    require(!dial("wet").isEnabled()&&!dial("dry").isEnabled()&&
            level("AI level")=="0.00"&&level("Input level")=="0.00","both faders pinned at zero");
    require(engine.playing&&aiMute->getValue()==1.f&&engine.aiMuted&&audio.getSample(0,255)==0.f,"mute both without stopping");
    click("Mute original input");play(4,.24f);
    require(std::abs(audio.getSample(0,255)-.12f)<.001f,"input only");
    snapshot(*editor,"input-only");
    click("Mute original input");click("Mute AI accompaniment");play(4,.24f);
    require(audio.getSample(0,255)>.1f&&!engine.aiMuted,"restore AI");
    auto& ui=control<PerformanceEditor>(*editor,"Performance");
    auto& health=control<performance::Action>(*editor,"Diagnostics");
    auto oldMean=engine.meanMs.load();
    for(float ms:{34.f,45.f}){
        engine.meanMs=ms;
        ui.refreshStatus();
        require(control<juce::Label>(*editor,"Status").findColour(juce::Label::textColourId)==performance::dark.mint,"green live");
        require(health.tone==(ms<40?performance::dark.amber:performance::dark.coral),"footer load colour");
    }
    engine.meanMs=oldMean;engine.gapEvents=1;engine.late=2;engine.clipped=3;ui.refreshStatus();
    require(health.tone==performance::dark.mint&&health.getButtonText().startsWith("Stable"),"past errors do not change load");
    click("Diagnostics");
    for(auto* field:{"Gaps","Late","Clips"})
        require(control<juce::Label>(*editor,field).findColour(juce::Label::textColourId)==performance::dark.amber,"diagnostic highlight");
    snapshot(*editor,"history");click("Close diagnostics");
    engine.gapEvents=0;engine.late=0;engine.clipped=0;
    click("Model");
    require(transport.isEnabled()&&control<juce::TextEditor>(*editor,"Model path").isReadOnly(),"live model view");
    click("Close model");
    click("Style tab");require(prompt.isReadOnly()&&!presets.isEnabled(),"read-only live style");
    click("Parameters");
    dial("wet").setValue(.37,juce::sendNotificationSync);
    require(std::abs(p->params.getParameter("wet")->getValue()-.37)<.001,"wet attachment");
    dial("wet").setValue(.8,juce::sendNotificationSync);
    click("Bass");require(p->getSettings().parts==3,"combined parts");
    click("Auto");require(!p->getSettings().parts,"auto");
    click("Auto");require(p->getSettings().parts==3,"recall");
    for(size_t i=0;i<7;++i){
        auto d=jam::dialSpec(i);
        dial(d.name).setValue(d.high,juce::sendNotificationSync);
        require(std::abs(parameter(Processor::dialIds[i])->getValue()-1.f)<.001f,"knob to host");
    }
    play(14,.2f);
    require(p->getSettings().generation.inputSensitivity==100,"sensitivity");
    require(p->getSettings().generation.silenceSeconds==10,"silence");
    click("Reset");
    require(thresholdMeter.threshold()==-60.,"reset threshold");
    require(p->getSettings().generation==jam::GenerationSettings{}&&p->getSettings().trim==12,"safe reset");
    click("Diagnostics");
    require(dial("Style").isVisible()&&dial("wet").getBounds()==wetBounds,"diagnostics leaves controls in place");
    snapshot(*editor,"diagnostics");click("Close diagnostics");
    require(dial("Style").isVisible(),"restore knobs");
    for(auto size:{std::pair{620,576},std::pair{1000,800},std::pair{680,576}}){
        // This test drives the host synchronously. Keep delivering blocks between
        // PNG captures so a slow series of captures cannot mimic a host pause.
        process(.2f);
        require(!p->runtime.hostInterrupted.load(),"host paused during capture");
        editor->setSize(size.first,size.second);
        auto& panel=control<PerformanceEditor>(*editor,"Performance");
        require(panel.getBounds()==editor->getLocalBounds(),"panel size");
        const auto& footer=control<juce::Label>(panel,"Engine");
        require(footer.getWidth()>=300&&!footer.getBounds().intersects(control<juce::Button>(panel,"Diagnostics").getBounds()),
                "room for model, sample rate and block size");
        for(int i=0;i<panel.getNumChildComponents();++i){
            auto* c=panel.getChildComponent(i);
            if(c->isVisible())require(editor->getLocalBounds().contains(c->getBounds()),"bounds");
        }
        snapshot(*editor,"size"+juce::String(size.first));
    }
    process(.18f);
    require(p->runtime.armed(),"active before editor close");
    click("Mute AI accompaniment");editor.reset();play(8,.18f);require(p->runtime.armed(),"close keeps session");
    p->params.getParameter("wet")->setValueNotifyingHost(.43f);
    dry->setValueNotifyingHost(.72f);
    play(4,.18f);require(audio.getSample(0,255)==0.f,"both mutes survive automation and editor close");
    inputMute->setValueNotifyingHost(0.f);play(4,.18f);
    require(std::abs(audio.getSample(0,255)-.1296f)<.001f,"host unmutes input with editor closed");
    inputMute->setValueNotifyingHost(1.f);
    aiMute->setValueNotifyingHost(0.f);play(4,.18f);
    require(audio.getSample(0,255)>.01f,"host unmutes AI with editor closed");
    aiMute->setValueNotifyingHost(1.f);play(4,.18f);
    require(audio.getSample(0,255)==0.f,"host mutes AI with editor closed");
    open();require(dial("Style").isVisible()&&!dial("Trim").isEnabled(),"reopen live");
    require(level("AI level")=="0.00"&&level("Input level")=="0.00","reopen muted levels");
    require(std::abs(dial("wet").getValue()-.43)<.001&&std::abs(dial("dry").getValue()-.72)<.001,"automation while editor closed");
    click("Mute original input");
    require(std::abs(process(.25f)-.18f)<.001f,"current automated gain after unmute");
    click("Mute original input");
    click("Start");pump(340);require(p->runtime.engine.finished,"stop");
    require(control<juce::TextEditor>(*editor,"Prompt").isVisible(),"restore editor");
    auto* silence=parameter("silence");
    silence->setValueNotifyingHost(silence->getValueForText("2.7"));
    require(silence->getText(silence->getValue(),8)=="2.7"&&p->getSettings().generation.silenceSeconds==2.7,"fractional DAW hold");
    juce::MemoryBlock current;
    sensitivity->setValueNotifyingHost(0.f);
    p->getStateInformation(current);
    silence->setValueNotifyingHost(silence->getDefaultValue());
    sensitivity->setValueNotifyingHost(.5f);
    inputMute->setValueNotifyingHost(0.f);aiMute->setValueNotifyingHost(0.f);
    p->setStateInformation(current.getData(),(int)current.getSize());
    require(p->getSettings().generation.silenceSeconds==2.7,"fractional hold restored");
    require(p->getSettings().generation.inputSensitivity==-50,"extended sensitivity state");
    sensitivity->setValueNotifyingHost(.5f);
    require(engine.aiMuted&&engine.inputMuted&&p->getSettings().trim==12&&p->getSettings().parts==3,"state round trip");
    pump(320);
    require(control<juce::Button>(*editor,"Mute original input").getToggleState()&&
            control<juce::Button>(*editor,"Mute AI accompaniment").getToggleState(),"restored mutes");
    click("Mute AI accompaniment");
    p->releaseResources();
    p->setRateAndBufferSizeDetails(44100,128);
    p->prepareToPlay(44100,128);pump(320);
    require(control<juce::Label>(*editor,"Engine").getText().contains("44.1 kHz"),"rate change");
    click("Start");pump(200);
    play(65,.25f);
    require(status()=="Live","44100 restart");
    pump(710);
    require(status()=="Paused"&&p->runtime.armed(),"pause visible before next callback");
    snapshot(*editor,"paused");
    process(.25f);pump(320);
    require(status()=="Paused"&&!p->runtime.armed()&&p->runtime.hostInterrupted,"resume requires restart");
    editor.reset();
    require(run->getValue()==0.f,"interruption disarms automation");
    run->setValueNotifyingHost(1.f);pump(100);
    require(p->armed()&&engine.ready,"host starts without editor");
    play(65,.25f);
    auto starts=mockStarts;
    parameter("bass")->setValueNotifyingHost(0.f);
    parameter("drums")->setValueNotifyingHost(0.f);
    parameter("other")->setValueNotifyingHost(1.f);
    for(auto* id:Processor::dialIds)parameter(id)->setValueNotifyingHost(1.f);
    play(35,.25f);
    require(engine.playing&&mockRole=="other"&&mockStarts==starts,"live part automation without restart");
    const auto generation=p->getSettings().generation;
    for(size_t i=0;i<5;++i)
        require(generation.units[i]==jam::generationSpecs[i].max&&
                mockOptions.at(jam::generationSpecs[i].key)==generation.option(i),"live knob automation");
    require(generation.inputSensitivity==100&&generation.silenceSeconds==10,"gate automation");
    juce::MemoryBlock live;
    p->getStateInformation(live);
    require(p->armed()&&run->getValue()==1.f,"saving preserves the current performance");
    run->setValueNotifyingHost(0.f);pump(150);
    require(!p->armed()&&engine.finished,"host stops without editor");
    parameter("other")->setValueNotifyingHost(0.f);
    require(!p->getSettings().parts,"all parts off selects Auto");
    parameter("topK")->setValueNotifyingHost(0.f);
    p->setStateInformation(live.getData(),(int)live.getSize());pump(100);
    require(!p->armed()&&run->getValue()==0.f&&p->getSettings().parts==4&&
            p->getSettings().generation==generation,"restores controls without starting");
    open();
    require(control<juce::Button>(*editor,"Other").getToggleState()&&dial("Top-K").getValue()==100,"host to UI");
    parameter("other")->setValueNotifyingHost(0.f);pump(300);
    require(control<juce::Button>(*editor,"Auto").getToggleState(),"Auto indicator tracks host");
    editor.reset();
    open();click("Auto");
    require(p->getSettings().parts==4,"Auto restores previous host selection after reopening");
    click("Bass");click("Auto");editor.reset();
    open();click("Auto");
    require(p->getSettings().parts==5,"Auto restores a multi-part selection after reopening");
    editor.reset();
    parameter("drums")->setValueNotifyingHost(1.f);pump(80);
    for(auto id:{"bass","drums","other"})parameter(id)->setValueNotifyingHost(0.f);
    pump(80);
    juce::MemoryBlock autoState;
    p->getStateInformation(autoState);
    p->setStateInformation(legacy.getData(),(int)legacy.getSize());
    require(p->getSettings().parts==2,"legacy state remains independent");
    p->setStateInformation(autoState.getData(),(int)autoState.getSize());
    open();require(control<juce::Button>(*editor,"Auto").getToggleState(),"saved Auto");
    click("Auto");require(p->getSettings().parts==7,"closed-editor automation and saved manual parts");
    editor.reset();
    p->setNonRealtime(true);
    run->setValueNotifyingHost(1.f);pump(100);
    require(!p->armed()&&run->getValue()==0.f,"offline rendering cannot start session");
    p->releaseResources();
}
}
int main(){
    juce::ScopedJuceInitialiser_GUI gui;
    try{run();std::cout<<"PASS JUCE editor, audio routing, live controls, restore, layout\n";}
    catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
