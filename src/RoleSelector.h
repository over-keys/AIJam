#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Roles.h"
class RoleSelector final : public juce::Component {
    juce::ToggleButton bass{"Bass"}, drums{"Drums"}, other{"Other"};
    juce::Label hint;
public:
    unsigned bits() const noexcept {return (bass.getToggleState()?1u:0u)|(drums.getToggleState()?2u:0u)|(other.getToggleState()?4u:0u);}
private:
    void updateHint(){hint.setText(bits()==0?"Auto":juce::String{},juce::dontSendNotification);}
public:
    std::function<void()> onChange;
    RoleSelector(){
        int i=1;for(auto* b:{&bass,&drums,&other}){addAndMakeVisible(*b);b->setExplicitFocusOrder(i++);b->setDescription("Select one or more parts. All off = automatic part selection.");b->onClick=[this]{updateHint();if(onChange)onChange();};}
        hint.setFont(juce::FontOptions(12.f));hint.setColour(juce::Label::textColourId,juce::Colour(0xff9fb0c1));addAndMakeVisible(hint);setMask(jam::defaultRoleMask);
    }
    juce::String token() const {auto s=jam::roleToken(bits());return juce::String::fromUTF8(s.data(),static_cast<int>(s.size()));}
    void setMask(int value){auto mask=jam::validRoleMask(value);bass.setToggleState(mask&1u,juce::dontSendNotification);drums.setToggleState(mask&2u,juce::dontSendNotification);other.setToggleState(mask&4u,juce::dontSendNotification);updateHint();}
    void resized() override {auto a=getLocalBounds();int w=juce::jmin(100,a.getWidth()/4);bass.setBounds(a.removeFromLeft(w));drums.setBounds(a.removeFromLeft(w));other.setBounds(a.removeFromLeft(w));hint.setBounds(a);}
};
