#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "GenerationSettings.h"
#include "PluginLook.h"

inline void writeGeneration(juce::XmlElement& xml,const jam::GenerationSettings& g) {
    for(size_t i=0;i<jam::generationSpecs.size();++i)xml.setAttribute(jam::generationSpecs[i].key,g.value(i));
}
inline jam::GenerationSettings readGeneration(const juce::XmlElement& xml) {
    jam::GenerationSettings g;
    for(size_t i=0;i<jam::generationSpecs.size();++i)g.set(i,xml.getDoubleAttribute(jam::generationSpecs[i].key,g.value(i)));
    return g;
}
inline juce::String generationSummary(const jam::GenerationSettings& g) {
    juce::String result;
    for(size_t i=0;i<jam::generationSpecs.size();++i){if(i)result+=" | ";result+=juce::String(jam::generationSpecs[i].label)+": "+juce::String(g.option(i));}
    return result;
}
class GenerationPanel final : public juce::Component {
    class CenteredSlider final : public juce::Slider {
    public:
        size_t index=0;
        double proportionOfLengthToValue(double p) override {return jam::GenerationSettings::fromPosition(index,p);}
        double valueToProportionOfLength(double v) override {return jam::GenerationSettings::toPosition(index,v);}
    };
    JamLook look;
    juce::Label title;
    juce::TextButton reset{"Reset"};
    std::array<juce::Label,5> labels;
    std::array<CenteredSlider,5> sliders;
    std::function<void(jam::GenerationSettings)> changed;
    void publish(){jam::GenerationSettings g;for(size_t i=0;i<sliders.size();++i)g.set(i,sliders[i].getValue());changed(g);}
public:
    GenerationPanel(jam::GenerationSettings settings,std::function<void(jam::GenerationSettings)> callback):changed(std::move(callback)) {
        setLookAndFeel(&look);setSize(422,244);
        title.setText("Generation controls",juce::dontSendNotification);title.setFont(juce::FontOptions(17.f,juce::Font::bold));addAndMakeVisible(title);addAndMakeVisible(reset);
        for(size_t i=0;i<sliders.size();++i) {
            const auto& s=jam::generationSpecs[i];auto& v=sliders[i];auto& l=labels[i];
            l.setText(s.label,juce::dontSendNotification);l.setFont(juce::FontOptions(14.f));addAndMakeVisible(l);
            v.index=i;v.setRange(double(s.min)/s.divisor,double(s.max)/s.divisor,double(s.step)/s.divisor);
            v.setSliderStyle(juce::Slider::LinearHorizontal);v.setTextBoxStyle(juce::Slider::TextBoxRight,true,48,24);
            v.setValue(settings.value(i),juce::dontSendNotification);
            v.setDoubleClickReturnValue(true,double(s.initial)/s.divisor);
            v.setTooltip("Double-click to restore the default.");v.onValueChange=[this]{publish();};addAndMakeVisible(v);
        }
        reset.onClick=[this]{for(size_t i=0;i<sliders.size();++i)sliders[i].setValue(jam::GenerationSettings{}.value(i),juce::dontSendNotification);publish();};
    }
    ~GenerationPanel() override {setLookAndFeel(nullptr);}
    void resized() override {
        auto a=getLocalBounds().reduced(12);auto head=a.removeFromTop(30);reset.setBounds(head.removeFromRight(65));title.setBounds(head);a.removeFromTop(8);
        for(size_t i=0;i<sliders.size();++i){auto r=a.removeFromTop(34);labels[i].setBounds(r.removeFromLeft(128));sliders[i].setBounds(r);}
    }
    void paint(juce::Graphics& g) override {g.fillAll(ui::card);}
};
