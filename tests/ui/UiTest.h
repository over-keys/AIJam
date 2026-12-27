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
void checkThresholdDrag(juce::Component& editor,juce::Slider& dial){
    auto& meter=control<performance::PeakMeters>(editor,"Level meters");
    const int width=meter.getWidth()-113, x=24+juce::roundToInt(width*.25), y=(meter.getHeight()-60)/2+9;
    auto* handle=meter.getComponentAt(x,y);
    require(handle && handle!=&meter && meter.getComponentAt(x-12,y)==handle &&
            meter.getComponentAt(x+12,y)==handle,"IN marker hit area");
    require(!meter.getComponentAt(x+13,y) && !meter.getComponentAt(x,y+22),"meter bars do not toggle metering");
    require(meter.getComponentAt(meter.getWidth()-18,meter.getHeight()/2)==&meter,"meter toggle target");
    const auto time=juce::Time::getCurrentTime();
    const juce::MouseEvent down(juce::Desktop::getInstance().getMainMouseSource(),{6,11},
        juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,handle,handle,time,{6,11},time,1,false);
    handle->mouseDown(down);
    handle->mouseDrag(down.withNewPosition(juce::Point<float>{float(width+6),11.f}));
    require(meter.threshold()==-20&&dial.getValue()==-50,"drag right clamps to -20");
    handle->mouseDrag(down.withNewPosition(juce::Point<float>{float(6-width),11.f}));
    require(meter.threshold()==-80&&dial.getValue()==100,"drag left clamps to -80");
    handle->mouseUp(down);
    require(meter.getToggleState(),"drag preserves metering");
    handle->mouseDoubleClick(down);
    require(meter.threshold()==-60&&dial.getValue()==50&&meter.getToggleState(),"double-click resets threshold");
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
