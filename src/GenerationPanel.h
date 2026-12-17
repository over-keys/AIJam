#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "GenerationSettings.h"
#include "PluginLook.h"

inline void writeGeneration(juce::XmlElement& xml,const jam::GenerationSettings& g) {
    for(size_t i=0;i<jam::generationSpecs.size();++i)xml.setAttribute(jam::generationSpecs[i].key,g.value(i));
    xml.setAttribute("silence_seconds",g.silenceSeconds);
    xml.setAttribute("input_sensitivity",g.inputSensitivity);
}
inline jam::GenerationSettings readGeneration(const juce::XmlElement& xml) {
    jam::GenerationSettings g;
    for(size_t i=0;i<jam::generationSpecs.size();++i)g.set(i,xml.getDoubleAttribute(jam::generationSpecs[i].key,g.value(i)));
    g.inputSensitivity=jam::normaliseInputSensitivity(xml.getDoubleAttribute("input_sensitivity",jam::defaultInputSensitivity));
    g.silenceSeconds=jam::normaliseSilenceSeconds(xml.getDoubleAttribute("silence_seconds",jam::defaultSilenceSeconds));
    return g;
}
inline juce::String generationSummary(const jam::GenerationSettings& g) {
    juce::String result;
    for(size_t i=0;i<jam::generationSpecs.size();++i){if(i)result+=" | ";result+=juce::String(jam::generationSpecs[i].label)+": "+juce::String(g.option(i));}
    return result+" | Sensitivity: "+juce::String(jam::thresholdDbFS(g.inputSensitivity),1)+" dBFS RMS | Silence: "+juce::String(g.silenceSeconds,1)+" s";
}
class GenerationPanel final : public juce::Component {
    class CenteredSlider final : public juce::Slider {
    public:
        size_t index=0;
        double proportionOfLengthToValue(double p) override {return jam::GenerationSettings::fromPosition(index,p);}
        double valueToProportionOfLength(double v) override {return jam::GenerationSettings::toPosition(index,v);}
    };
    JamLook look;
    juce::Label title,sensitivityLabel,timeoutLabel;
    juce::Slider sensitivity,timeout;
    juce::TextButton reset{"Reset"};
    std::array<juce::Label,5> labels;
    std::array<CenteredSlider,5> sliders;
    std::function<void(jam::GenerationSettings)> changed;
    void publish(){jam::GenerationSettings g;for(size_t i=0;i<sliders.size();++i)g.set(i,sliders[i].getValue());g.inputSensitivity=jam::normaliseInputSensitivity(sensitivity.getValue());g.silenceSeconds=jam::normaliseSilenceSeconds(timeout.getValue());changed(g);}
public:
    GenerationPanel(jam::GenerationSettings settings,std::function<void(jam::GenerationSettings)> callback):changed(std::move(callback)) {
        setLookAndFeel(&look);setSize(422,312);
        title.setText("Advanced controls",juce::dontSendNotification);title.setFont(juce::FontOptions(17.f,juce::Font::bold));addAndMakeVisible(title);addAndMakeVisible(reset);
        for(size_t i=0;i<sliders.size();++i) {
            const auto& s=jam::generationSpecs[i];auto& v=sliders[i];auto& l=labels[i];
            l.setText(s.label,juce::dontSendNotification);l.setFont(juce::FontOptions(14.f));addAndMakeVisible(l);
            v.index=i;v.setRange(double(s.min)/s.divisor,double(s.max)/s.divisor,double(s.step)/s.divisor);
            v.setSliderStyle(juce::Slider::LinearHorizontal);v.setTextBoxStyle(juce::Slider::TextBoxRight,true,48,24);
            v.setValue(settings.value(i),juce::dontSendNotification);
            v.setDoubleClickReturnValue(true,double(s.initial)/s.divisor);
            v.setDescription("Double-click to restore the default.");v.onValueChange=[this]{publish();};addAndMakeVisible(v);
        }
        sensitivityLabel.setText("Sensitivity (dBFS)",juce::dontSendNotification);
        sensitivityLabel.setFont(juce::FontOptions(14.f));addAndMakeVisible(sensitivityLabel);
        sensitivity.setRange(jam::minInputSensitivity,jam::maxInputSensitivity,1);sensitivity.setSliderStyle(juce::Slider::LinearHorizontal);
        sensitivity.textFromValueFunction=[](double v){return juce::String(jam::thresholdDbFS(jam::normaliseInputSensitivity(v)),1);};
        sensitivity.valueFromTextFunction=[](const juce::String& t){return double(jam::sensitivityForDbFS(t.getDoubleValue()));};
        sensitivity.setTextBoxStyle(juce::Slider::TextBoxRight,true,48,24);
        sensitivity.setValue(settings.inputSensitivity,juce::dontSendNotification);
        sensitivity.setDoubleClickReturnValue(true,jam::defaultInputSensitivity);
        sensitivity.setDescription("Lower thresholds detect quieter input. Default -60 dBFS RMS.");
        sensitivity.onValueChange=[this]{publish();};addAndMakeVisible(sensitivity);
        timeoutLabel.setText("Silence timeout",juce::dontSendNotification);
        timeoutLabel.setFont(juce::FontOptions(14.f)); addAndMakeVisible(timeoutLabel);
        timeout.setRange(1,10,0.1); timeout.setSliderStyle(juce::Slider::LinearHorizontal);
        timeout.setTextBoxStyle(juce::Slider::TextBoxRight,true,48,24);
        timeout.setTextValueSuffix(" s");
        timeout.setValue(settings.silenceSeconds,juce::dontSendNotification);
        timeout.setDoubleClickReturnValue(true,jam::defaultSilenceSeconds);
        timeout.setDescription("Time before the 200 ms fade to standby.");
        timeout.onValueChange=[this]{publish();}; addAndMakeVisible(timeout);
        reset.onClick=[this]{
            for(size_t i=0;i<sliders.size();++i)sliders[i].setValue(jam::GenerationSettings{}.value(i),juce::dontSendNotification);
            sensitivity.setValue(jam::defaultInputSensitivity,juce::dontSendNotification);
            timeout.setValue(jam::defaultSilenceSeconds,juce::dontSendNotification);
            publish();
        };
    }
    ~GenerationPanel() override {setLookAndFeel(nullptr);}
    void resized() override {
        auto a=getLocalBounds().reduced(12);auto head=a.removeFromTop(30);reset.setBounds(head.removeFromRight(65));title.setBounds(head);a.removeFromTop(8);
        for(size_t i=0;i<sliders.size();++i){auto r=a.removeFromTop(34);labels[i].setBounds(r.removeFromLeft(128));sliders[i].setBounds(r);}
        auto row=a.removeFromTop(34);sensitivityLabel.setBounds(row.removeFromLeft(128));sensitivity.setBounds(row);
        row=a.removeFromTop(34);timeoutLabel.setBounds(row.removeFromLeft(128));timeout.setBounds(row);
    }
    void paint(juce::Graphics& g) override {g.fillAll(ui::card);}
};
