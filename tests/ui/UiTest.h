#pragma once
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok,const char* reason) { if(!ok)throw std::runtime_error(reason); }
void pump(int ms){juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);}
template<class T> T& control(juce::Component& editor,const char* id) {
    auto* child=dynamic_cast<T*>(editor.findChildWithID(id));
    if(!child)if(auto* panel=editor.findChildWithID("Performance"))
        child=dynamic_cast<T*>(panel->findChildWithID(id));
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
void isolatedHome(){
    const auto home=juce::SystemStats::getEnvironmentVariable("AIJAM_TEST_HOME",{});
    require(home.isNotEmpty()&&juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .isAChildOf(juce::File(home)),"set isolated HOME with tests/ui/run-linux.sh");
}
}
