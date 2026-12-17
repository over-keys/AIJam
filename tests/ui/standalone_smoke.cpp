// Drive a JUCE AudioDeviceManager with a deterministic device, including the
// actual Standalone callback, monitoring and recorder. No physical device needed.
#define AIJAM_STANDALONE_TEST 1
#include "../../src/Main.cpp"
#include "UiTest.h"

namespace {
struct Device final : juce::AudioIODevice {
    Device():AudioIODevice("Studio I/O","Test"){}
    juce::AudioIODeviceCallback* callback=nullptr;
    bool opened=false;
    double hz=48000;
    float first=0,middle=0;
    juce::StringArray getOutputChannelNames() override {return {"Left","Right"};}
    juce::StringArray getInputChannelNames() override {return {"Left","Right"};}
    juce::Array<double> getAvailableSampleRates() override {return {48000.,44100.};}
    juce::Array<int> getAvailableBufferSizes() override {return {256};}
    int getDefaultBufferSize() override {return 256;}
    juce::String open(const juce::BigInteger&,const juce::BigInteger&,double rate,int) override {
        hz=rate;opened=true;return {};
    }
    void close() override {stop();opened=false;}
    bool isOpen() override {return opened;}
    void start(juce::AudioIODeviceCallback* c) override {callback=c;if(c)c->audioDeviceAboutToStart(this);}
    void stop() override {if(callback)callback->audioDeviceStopped();callback=nullptr;}
    bool isPlaying() override {return callback!=nullptr;}
    juce::String getLastError() override {return {};}
    int getCurrentBufferSizeSamples() override {return 256;}
    double getCurrentSampleRate() override {return hz;}
    int getCurrentBitDepth() override {return 32;}
    juce::BigInteger getActiveOutputChannels() const override {return juce::BigInteger(3);}
    juce::BigInteger getActiveInputChannels() const override {return juce::BigInteger(3);}
    int getOutputLatencyInSamples() override {return 256;}
    int getInputLatencyInSamples() override {return 128;}
    float play(int blocks,float value=.24f) {
        float in[256],left[256]{},right[256]{};
        std::fill_n(in,256,value);
        const float* inputs[]={in,in};float* outputs[]={left,right};
        for(int i=0;i<blocks;++i){
            require(callback,"callback");
            callback->audioDeviceIOCallbackWithContext(inputs,2,outputs,2,256,{});
            first=left[0];middle=left[120];pump(5);
        }
        return left[255];
    }
};
struct Type final : juce::AudioIODeviceType {
    Type():AudioIODeviceType("Test"){}
    Device* device=nullptr;
    void scanForDevices() override {}
    juce::StringArray getDeviceNames(bool) const override {return {"Studio I/O"};}
    int getDefaultDeviceIndex(bool) const override {return 0;}
    int getIndexOfDevice(juce::AudioIODevice*,bool) const override {return 0;}
    bool hasSeparateInputsAndOutputs() const override {return false;}
    Device* createDevice(const juce::String&,const juce::String&) override {return device=new Device;}
};

void run(){
    isolatedHome();
    const auto music=juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    const auto home=juce::File(juce::SystemStats::getEnvironmentVariable("AIJAM_TEST_HOME",{}));
    require(music==home||music.isAChildOf(home),"isolated music directory");
    auto model=home.getChildFile("test-q8.gguf");
    require(model.create().wasOk(),"temporary model");
    auto settings=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                     .getChildFile("AI Jam/settings.xml");
    std::unique_ptr<MainComponent> app;
    Type* type=nullptr;
    auto open=[&]{
        type=new Type;
        app=std::make_unique<MainComponent>(std::unique_ptr<Type>(type));
        app->addToDesktop(juce::ComponentPeer::windowIsTemporary);
        app->setVisible(true);pump(80);
        require(type->device&&type->device->isPlaying(),"test device");
    };
    auto dial=[&](const char* name)->juce::Slider&{return control<juce::Slider>(*app,name);};
    auto button=[&](const char* name)->juce::Button&{return control<juce::Button>(*app,name);};
    auto click=[&](const char* name){
        auto& b=button(name);require(b.isShowing()&&b.isEnabled(),name);
        if(b.getClickingTogglesState())b.setToggleState(!b.getToggleState(),juce::dontSendNotification);
        b.onClick();
    };
    auto status=[&]{return control<juce::Label>(*app,"Status").getText();};
    open();
    require(button("Mute original input").getToggleState()&&!button("Mute AI accompaniment").getToggleState()
            &&std::abs(dial("dry").getValue()-.8)<.001&&std::abs(dial("wet").getValue()-.8)<.001,"default mix");
    require(!button("Record mix").isEnabled(),"idle record");
    type->device->hz=96000;
    pump(320);
    require(button("Start").getButtonText()=="Audio...","route unsupported rate to setup");
    click("Start");require(control<juce::Viewport>(*app,"Device settings").isShowing(),"open audio");
    type->device->hz=48000;
    snapshot(*app,"standalone-audio");click("Done");
    click("Audio");click("Done");
    click("Model");
    control<juce::TextEditor>(*app,"Model path").setText(model.getFullPathName());
    pump(80);click("Close model");
    require(status()=="Ready","ready");
    auto& idleEngine=static_cast<performance::Host&>(*app).getEngine();
    require(type->device->play(3,.32f)==0.f&&idleEngine.inputPeak==.32f,"silent input preview");
    control<PerformanceEditor>(*app,"Performance").refreshStatus();
    snapshot(*app,"standalone-ready");
    auto& meters=button("Level meters");
    checkThresholdDrag(*app,dial("Sensitivity"));
    auto toggleMeters=[&]{
        meters.setToggleState(!meters.getToggleState(),juce::dontSendNotification);
        meters.onClick();
        control<PerformanceEditor>(*app,"Performance").refreshStatus();
    };
    toggleMeters();
    require(type->device->play(2,.47f)==0.f&&idleEngine.inputPeak==0.f,"silent with preview off");
    toggleMeters();
    require(type->device->play(2,.27f)==0.f&&idleEngine.inputPeak==.27f,"preview restored");
    auto bounds=dial("wet").getBounds();
    click("Parameters");dial("Trim").setValue(12,juce::sendNotificationSync);click("Style tab");
    click("Start");pump(280);
    const auto report=static_cast<performance::Host&>(*app).timingReport();
    require(report.contains("48000 Hz")&&report.contains("Scheduled lead: 244.00 ms"),"hardware latency and trim");
    require(status()=="Waiting"&&button("Start").getButtonText()=="Stop","waiting");
    require(!button("Audio").isEnabled()&&!dial("Trim").isEnabled(),"live locks");
    require(button("Record mix").isEnabled(),"record ready");
    click("Record mix");require(button("Record mix").getButtonText()=="Stop recording","recording");
    require(type->device->play(2)==0.f,"muted monitor");
    require(type->device->play(92)>.1f&&status()=="Live","live playback");
    snapshot(*app,"standalone-live");
    for(auto size:{std::pair{620,636},std::pair{1100,900},std::pair{PerformanceEditor::defaultWidth,PerformanceEditor::defaultHeight+60}}){
        app->setSize(size.first,size.second);
        const auto& panel=control<PerformanceEditor>(*app,"Performance");
        require(!panel.getBounds().intersects(button("Record mix").getBounds()),"recording strip");
        require(app->getLocalBounds().contains(button("Show file").getBounds()),"bottom controls");
        require(panel.getLocalBounds().contains(button("Start").getBounds()),"transport");
    }
    require(dial("wet").getBounds()==bounds,"fixed faders");
    click("Bass");click("Auto");click("Auto");
    require(app->getSettings().parts==3,"parts recall");
    dial("Sensitivity").setValue(85,juce::sendNotificationSync);
    require(app->getSettings().generation.inputSensitivity==85,"live sensitivity");
    require(control<performance::PeakMeters>(*app,"Level meters").threshold()==-74.,"threshold marker");
    click("Reset");require(app->getSettings().trim==12,"live trim retained");
    click("Diagnostics");
    snapshot(*app,"standalone-diagnostics");
    require(button("Start").isEnabled()&&button("Record mix").isEnabled(),"transport available");
    click("Close diagnostics");require(dial("Style").isShowing(),"parameters visible");
    click("Record mix");pump(300);
    auto& recording=control<juce::Label>(*app,"Recording status");
    require(button("Show file").isEnabled()&&recording.getText().startsWith("Saved"),"record saved");
    auto wav=music.getChildFile("AI Jam").findChildFiles(juce::File::findFiles,false,"*.wav");
    require(wav.size()==1&&wav[0].getSize()==56+94*256*8,"WAV length");
    auto in=wav[0].createInputStream();
    require(in&&in->setPosition(56)&&std::abs(in->readFloat()-.24f)<.0001f,"dry recorded during mute");
    dial("wet").setValue(.61,juce::sendNotificationSync);
    click("Mute AI accompaniment");
    require(!dial("wet").isEnabled()&&!dial("dry").isEnabled()&&
            control<juce::Label>(*app,"AI level").getText()=="0.00","silent faders");
    require(type->device->play(4)==0.f&&status()=="Live","silent mix while generating");
    click("Mute original input");require(std::abs(dial("dry").getValue()-.8)<.001,"unmute at saved level");
    require(std::abs(type->device->play(4)-.192f)<.001f,"monitor gain");
    click("Mute original input");require(type->device->play(3)==0.f,"monitor mute");
    click("Mute original input");dial("dry").setValue(.5,juce::sendNotificationSync);
    type->device->play(2);
    click("Start");
    require(type->device->play(1)==0.f&&std::abs(type->device->first-.12f)<.001f&&
            type->device->middle>.04f&&type->device->middle<.07f,"manual stop fade");
    pump(320);click("Mute original input");
    require(button("Audio").isEnabled()&&control<StylePicker>(*app,"Presets").isVisible(),"stop");
    pump(3000);
    require(!recording.isVisible()&&control<juce::Label>(*app,"Device name").isShowing()&&
            button("Show file").isEnabled(),"restore device name after saving");
    click("Auto");
    dial("Silence").setValue(3.1,juce::sendNotificationSync);
    dial("Sensitivity").setValue(-50,juce::sendNotificationSync);
    app.reset();
    open();
    require(app->getSettings().generation.inputSensitivity==-50&&
            control<performance::PeakMeters>(*app,"Level meters").threshold()==-20.,"stored extended sensitivity");
    require(app->getSettings().generation.silenceSeconds==3.1,"fractional hold restored");
    require(button("Auto").getToggleState(),"Auto survived restart");
    click("Auto");
    require(button("Mute original input").getToggleState()&&button("Mute AI accompaniment").getToggleState()&&app->getSettings().trim==12&&app->getSettings().parts==3,"settings");
    require(std::abs(dial("wet").getValue()-.61)<.001&&dial("dry").getValue()==.5,"stored muted gains");
    require(!dial("wet").isEnabled()&&control<juce::Label>(*app,"Input level").getText()=="0.00","reopen muted");
    click("Mute AI accompaniment");
    require(dial("wet").isEnabled()&&control<juce::Label>(*app,"AI level").getText()=="0.61","restored AI level");
    click("Mute AI accompaniment");
    type->device->hz=44100;
    click("Start");pump(250);type->device->play(84);
    require(status()=="Live"&&static_cast<performance::Host&>(*app).timingReport().contains("44100 Hz"),"restart 44100");
    click("Record mix");type->device->play(8);type->device->stop();pump(510);
    require(!static_cast<performance::Host&>(*app).armed()&&button("Show file").isEnabled(),"device loss");
    require(music.getChildFile("AI Jam").findChildFiles(juce::File::findFiles,false,"*.wav").size()==2,"two recordings");
    app.reset();
    auto xml=juce::XmlDocument::parse(settings);
    require(xml!=nullptr,"saved state");
    xml->removeAttribute("aiMuted");xml->removeAttribute("inputLocked");xml->setAttribute("dry",.35);xml->setAttribute("parts",5);
    xml->removeAttribute("manualParts");
    require(xml->writeTo(settings),"legacy settings");
    open();require(!button("Mute original input").getToggleState()&&std::abs(dial("dry").getValue()-.35)<.001&&app->getSettings().parts==5,"legacy mix");
}
}
int main(){
    juce::ScopedJuceInitialiser_GUI gui;
    try{run();std::cout<<"PASS Standalone UI, device, live controls, recording and settings\n";}
    catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
