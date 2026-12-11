#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
namespace ui {
const juce::Colour bg{0xff11171f}, card{0xff1b2531}, edge{0xff334353}, text{0xffeaf0f6}, muted{0xff9fb0c1}, accent{0xff5de0bc}, warn{0xffffbc78};
}

class JamLook final : public juce::LookAndFeel_V4 {
public:
    JamLook() {
        setColour(juce::ResizableWindow::backgroundColourId,ui::bg);
        setColour(juce::Label::textColourId,ui::text);
        setColour(juce::TextEditor::backgroundColourId,ui::bg);
        setColour(juce::TextEditor::textColourId,ui::text);
        setColour(juce::TextEditor::outlineColourId,ui::edge);
        setColour(juce::TextEditor::focusedOutlineColourId,ui::accent);
        setColour(juce::ComboBox::backgroundColourId,ui::bg);
        setColour(juce::ComboBox::textColourId,ui::text);
        setColour(juce::ComboBox::outlineColourId,ui::edge);
        setColour(juce::ComboBox::arrowColourId,ui::muted);
        setColour(juce::PopupMenu::backgroundColourId,ui::card);
        setColour(juce::PopupMenu::textColourId,ui::text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId,ui::edge);
        setColour(juce::PopupMenu::highlightedTextColourId,ui::text);
        setColour(juce::TextButton::buttonColourId,ui::edge);
        setColour(juce::TextButton::buttonOnColourId,ui::accent);
        setColour(juce::TextButton::textColourOffId,ui::text);
        setColour(juce::TextButton::textColourOnId,ui::bg);
        setColour(juce::Slider::trackColourId,ui::accent);
        setColour(juce::Slider::backgroundColourId,ui::edge);
        setColour(juce::Slider::thumbColourId,ui::accent);
        setColour(juce::Slider::textBoxTextColourId,ui::text);
        setColour(juce::Slider::textBoxBackgroundColourId,ui::bg);
        setColour(juce::Slider::textBoxOutlineColourId,ui::edge);
        setColour(juce::ToggleButton::textColourId,ui::text);
        setColour(juce::ToggleButton::tickColourId,ui::accent);
        setColour(juce::ToggleButton::tickDisabledColourId,ui::muted);
    }
};
