// Portable JUCE editor and processor integration test. Link with the same JUCE
// modules as the plugin, tests/mock first on the include path, without CUDA.
#include "../../src/Plugin.cpp"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok,const char* reason) { if(!ok)throw std::runtime_error(reason); }
void pump(int ms){juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);}
template<class T> T& control(juce::Component& editor,const char* id) {
    auto* child=dynamic_cast<T*>(editor.findChildWithID(id));
    require(child!=nullptr,id);
    return *child;
}
void snapshot(juce::Component& editor,const juce::String& name){
    auto dir=juce::SystemStats::getEnvironmentVariable("AIJAM_SNAPSHOTS",{});
    if(dir.isEmpty())return;
    auto file=juce::File(dir).getChildFile(name+".png");
    juce::FileOutputStream out(file);
    require(out.openedOk(),"output");
    out.setPosition(0);out.truncate();
    auto image=editor.createComponentSnapshot(editor.getLocalBounds());
    require(juce::PNGImageFormat{}.writeImageToStream(image,out),"snapshot");
}
void run(){
    const auto home=juce::SystemStats::getEnvironmentVariable("AIJAM_TEST_HOME",{});
    require(home.isNotEmpty()&&juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .isAChildOf(juce::File(home)),"set isolated HOME with tests/ui/run-linux.sh");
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
    auto dry=p->params.getParameter("dry");
    require(dry&&p->inputLocked,"new project lock");
    dry->setValueNotifyingHost(.6f);
    require(process(.25f)==0.f,"automation must not leak through lock");
    p->lockInput(false);
    require(process(.25f)==0.f && dry->getValue()==0.f,"unlock at zero");
    dry->setValueNotifyingHost(.5f);
    process(.25f);
    require(std::abs(process(.25f)-.125f)<.0001f,"dry gain");
    juce::MemoryBlock legacy;
    p->getStateInformation(legacy);
    auto xml=juce::AudioProcessor::getXmlFromBinary(legacy.getData(),(int)legacy.getSize());
    require(xml!=nullptr,"state");
    xml->removeAttribute("inputLocked");
    juce::AudioProcessor::copyXmlToBinary(*xml,legacy);
    p->lockInput(true);
    p->setStateInformation(legacy.getData(),(int)legacy.getSize());
    require(!p->inputLocked && std::abs(process(.25f)-.125f)<.0001f,"legacy automation");
    p->lockInput(true);
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    auto open=[&]{editor.reset(p->createEditor());editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);editor->setVisible(true);pump(40);};
    auto click=[&](const char* id){
        auto& b=control<juce::Button>(*editor,id);
        require(b.isVisible()&&b.isEnabled(),id);
        b.onClick();
    };
    auto dial=[&](const char* id)->juce::Slider&{return control<juce::Slider>(*editor,id);};
    open();
    auto& prompt=control<juce::TextEditor>(*editor,"Prompt");
    require(prompt.isVisible()&&!prompt.isReadOnly(),"editable prompt");
    auto status=[&]{return control<juce::Label>(*editor,"Status").getText();};
    require(status()=="Ready","ready display");
    snapshot(*editor,"ready");
    auto& presets=control<StylePicker>(*editor,"Presets");
    auto& save=control<juce::Button>(presets,"Save");
    auto& remove=control<juce::Button>(presets,"Delete");
    auto& name=control<juce::TextEditor>(presets,"Preset name");
    require(!remove.isEnabled(),"built-in protected");
    click("Expand");require(!dial("wet").isVisible(),"expanded prompt");click("Expand");
    prompt.setText("Quiet piano");pump(20);
    require(presets.currentName()=="Custom"&&p->getSettings().prompt=="Quiet piano","custom prompt");
    save.onClick();require(name.isVisible()&&remove.getButtonText()=="Cancel","naming");
    remove.onClick();require(!name.isVisible(),"cancel save");
    save.onClick();name.setText("Test style");save.onClick();
    require(presets.currentName()=="Test style"&&remove.isEnabled(),"save preset");
    auto& list=control<juce::ComboBox>(presets,"Style list");
    list.setSelectedId(2,juce::sendNotificationSync);
    require(presets.currentName()=="Jazz / Swing"&&!remove.isEnabled(),"restore built-in");
    click("Original input lock");
    require(dial("dry").isEnabled()&&dial("dry").getValue()==0.,"unlock");
    dial("dry").setValue(.66,juce::sendNotificationSync);
    require(std::abs(dry->getValue()-.66)<.001,"dry attachment");
    click("Original input lock");
    require(!dial("dry").isEnabled()&&dry->getValue()==0.f,"lock at zero");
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
    click("Model");snapshot(*editor,"model");click("Close");
    click("Advanced");
    dial("Trim").setValue(12,juce::sendNotificationSync);
    require(p->getSettings().trim==12,"trim edit");
    snapshot(*editor,"advanced");click("Advanced");
    click("Start");
    for(int i=0;!p->runtime.engine.ready&&i<150;++i)pump(10);
    require(p->runtime.engine.ready,"start");
    pump(150);
    require(status()=="Waiting"&&transport.getButtonText()=="Stop","wait display");
    require(dial("Style").isVisible()&&!dial("Trim").isEnabled(),"live controls");
    auto play=[&](int blocks,float v){
        for(int i=0;i<blocks;++i){process(v);pump(5);}
    };
    play(100,.24f);require(p->runtime.engine.playing,"live");
    require(audio.getSample(0,255)>.1f,"AI playback");
    require(status()=="Live"&&transport.getBounds()==startBounds&&dial("wet").getBounds()==wetBounds,"live display");
    snapshot(*editor,"live");
    click("Model");
    require(transport.isEnabled()&&control<juce::TextEditor>(*editor,"Model path").isReadOnly(),"live model view");
    click("Close");
    click("Current style");require(prompt.isReadOnly()&&!presets.isEnabled(),"read-only live style");
    click("Advanced");
    dial("wet").setValue(.37,juce::sendNotificationSync);
    require(std::abs(p->params.getParameter("wet")->getValue()-.37)<.001,"wet attachment");
    dial("wet").setValue(.8,juce::sendNotificationSync);
    click("Bass");require(p->getSettings().parts==3,"combined parts");
    click("Auto");require(!p->getSettings().parts,"auto");
    click("Auto");require(p->getSettings().parts==3,"recall");
    for(size_t i=0;i<7;++i){
        auto d=jam::dialSpec(i);
        dial(d.name).setValue(d.high,juce::sendNotificationSync);
    }
    play(14,.2f);
    require(p->getSettings().generation.inputSensitivity==100,"sensitivity");
    require(p->getSettings().generation.silenceSeconds==10,"silence");
    click("Reset");require(p->getSettings().generation.inputSensitivity==100,"reset confirmation");
    click("Reset");
    require(p->getSettings().generation==jam::GenerationSettings{}&&p->getSettings().trim==12,"safe reset");
    click("Diagnostics");snapshot(*editor,"diagnostics");click("Close");
    require(dial("Style").isVisible(),"restore knobs");
    for(auto size:{std::pair{620,576},std::pair{1000,800},std::pair{680,576}}){
        editor->setSize(size.first,size.second);
        for(int i=0;i<editor->getNumChildComponents();++i){
            auto* c=editor->getChildComponent(i);
            if(c->isVisible())require(editor->getLocalBounds().contains(c->getBounds()),"bounds");
        }
        snapshot(*editor,"size"+juce::String(size.first));
    }
    editor.reset();play(8,.18f);require(p->runtime.armed(),"close keeps session");
    open();require(dial("Style").isVisible()&&!dial("Trim").isEnabled(),"reopen live");
    click("Start");pump(340);require(p->runtime.engine.finished,"stop");
    require(control<juce::TextEditor>(*editor,"Prompt").isVisible(),"restore editor");
    juce::MemoryBlock current;
    p->getStateInformation(current);
    p->lockInput(false);
    p->setStateInformation(current.getData(),(int)current.getSize());
    require(p->inputLocked&&p->getSettings().trim==12&&p->getSettings().parts==3,"state round trip");
    pump(320);
    require(!dial("dry").isEnabled(),"restored lock");
    p->releaseResources();
    p->setRateAndBufferSizeDetails(44100,128);
    p->prepareToPlay(44100,128);pump(320);
    require(control<juce::Button>(*editor,"Engine").getButtonText().contains("44.1 kHz"),"rate change");
    click("Start");pump(200);
    play(65,.25f);
    require(status()=="Live","44100 restart");
    click("Start");pump(320);
    editor.reset();p->releaseResources();
}
}
int main(){
    juce::ScopedJuceInitialiser_GUI gui;
    try{run();std::cout<<"PASS JUCE editor, audio routing, live controls, restore, layout\n";}
    catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
