#pragma once
#include "PluginLook.h"
#include "PerformanceState.h"
#include <optional>

namespace performance {
using Rect = juce::Rectangle<int>;
using Colour = juce::Colour;
const Colour transportWell{0xff0d141c}, controlFill{0xff222e3c},
             selectedFill{0xff18423e}, stopFill{0xff40262b};
const Colour base{0xff161d26}, well{0xff0e151e}, line{0xff394859}, ink{0xffedf3f8},
             muted{0xffb7c6d6}, mint{0xff78e5c4}, amber{0xffffbf77}, coral{0xffffa397},
             sky{0xff91caff}, lilac{0xffc1b5ff};
inline void text(juce::Graphics& g, Rect r, const juce::String& s, float size, Colour colour,
                 int align=juce::Justification::centredLeft,bool bold=false) {
    g.setColour(colour);
    g.setFont(juce::FontOptions(size,bold ? juce::Font::bold : juce::Font::plain));
    g.drawText(s,r,align,true);
}
inline void panel(juce::Graphics& g,Rect r,Colour fill,Colour edge,float radius=7.f) {
    const auto box=r.toFloat().reduced(.5f);
    g.setColour(fill);g.fillRoundedRectangle(box,radius);
    g.setColour(edge);g.drawRoundedRectangle(box,radius,1.f);
}
inline void padlock(juce::Graphics& g,float x,float y,Colour c,bool closed) {
    g.setColour(c);
    g.drawRoundedRectangle(x-6,y-1,12,9,2,1.5f);
    juce::Path p;
    p.startNewSubPath(x-3.5f,y-1);
    p.lineTo(x-3.5f,y-4);
    p.cubicTo(x-3.5f,y-9,x+3.5f,y-9,x+3.5f,y-4);
    if(closed)p.lineTo(x+3.5f,y-1);
    g.strokePath(p,juce::PathStrokeType(1.5f));
    g.fillRoundedRectangle(x-1,y+2,2,3,1);
}
class Look final : public JamLook {
public:
    Look(){
        setColour(juce::TextButton::buttonColourId,controlFill);
        setColour(juce::TextButton::buttonOnColourId,selectedFill);
        setColour(juce::TextButton::textColourOnId,mint);
        setColour(juce::TextEditor::backgroundColourId,well);
        setColour(juce::TextEditor::outlineColourId,line);
        setColour(juce::ComboBox::backgroundColourId,well);
        setColour(juce::ComboBox::outlineColourId,line);
    }
    int getSliderThumbRadius(juce::Slider&) override {return 11;}
    void drawButtonBackground(juce::Graphics& g,juce::Button& b,const Colour& c,bool over,bool down) override {
        auto edge=b.getToggleState()?mint.withAlpha(.62f):line;
        if(b.hasKeyboardFocus(true))edge=mint;
        panel(g,b.getLocalBounds(),!b.isEnabled()?base:(over||down?c.brighter(.1f):c),edge,6);
    }
    juce::Font getTextButtonFont(juce::TextButton&,int height) override {
        return juce::Font(juce::FontOptions(height>=34?16.f:14.f));
    }
    void positionComboBoxText(juce::ComboBox& box,juce::Label& label) override {
        JamLook::positionComboBoxText(box,label);
        label.setBounds(12,0,juce::jmax(0,box.getWidth()-42),box.getHeight());
        label.setBorderSize(juce::BorderSize<int>(0));
        label.setFont(juce::FontOptions(16.f));
    }
    void drawComboBox(juce::Graphics& g,int w,int h,bool,int,int,int,int,juce::ComboBox& c) override {
        panel(g,{0,0,w,h},well,c.hasKeyboardFocus(true)?mint:line);
        g.setColour(muted);
        g.drawLine(w-23.f,h*.5f-2,w-18.f,h*.5f+3,1.5f);
        g.drawLine(w-18.f,h*.5f+3,w-13.f,h*.5f-2,1.5f);
    }
    void fillTextEditorBackground(juce::Graphics& g,int w,int h,juce::TextEditor&) override {
        g.setColour(well);g.fillRoundedRectangle(0,0,(float)w,(float)h,6);
    }
    void drawTextEditorOutline(juce::Graphics& g,int w,int h,juce::TextEditor& e) override {
        g.setColour(e.hasKeyboardFocus(true)?mint:line);
        g.drawRoundedRectangle(.5f,.5f,w-1.f,h-1.f,6,1);
    }
};

// A click or the host restoring focus should not mark a control as selected.
template<class Control>
class TabFocus : public Control {
    bool tabbed=false;
public:
    using Control::Control;
    bool showFocus() const {return tabbed&&this->hasKeyboardFocus(false);}
    void focusGained(juce::Component::FocusChangeType cause) override {
        tabbed=cause==juce::Component::focusChangedByTabKey;
        Control::focusGained(cause);
        if(tabbed)this->repaint();
    }
    void focusLost(juce::Component::FocusChangeType cause) override {
        clearTabFocus();
        Control::focusLost(cause);
    }
    void mouseDown(const juce::MouseEvent& event) override {
        // Clicking the already focused control won't trigger focusGained again.
        clearTabFocus();
        Control::mouseDown(event);
    }
private:
    void clearTabFocus() {
        if(tabbed){tabbed=false;this->repaint();}
    }
};
using FocusButton=TabFocus<juce::TextButton>;

class PartButton final : public FocusButton {
public:
    void paintButton(juce::Graphics& g,bool over,bool down) override {
        const bool on=getToggleState();
        auto c=on?mint:ink;
        const float x=28.f,y=getHeight()*.5f;
        const auto fill=on?selectedFill:controlFill;
        panel(g,getLocalBounds(),fill,
              showFocus()?mint:(over||down)?muted:(on?mint.withAlpha(.7f):line));
        const auto name=getButtonText();
        {
            juce::Graphics::ScopedSaveState saved(g);
            g.setColour(c);
            if(name=="Bass"){
                // Long scale, offset horns and four inline tuners.
                g.addTransform(juce::AffineTransform::scale(.79f).rotated(juce::degreesToRadians(44.f)).translated(x,y));
                juce::Path bass;
                bass.startNewSubPath(-1.55f,10);bass.lineTo(-1.2f,-12.9f);
                bass.quadraticTo(-1.3f,-14,-2.65f,-15);bass.lineTo(-2.65f,-24);
                bass.quadraticTo(-2.65f,-26.2f,-.3f,-26.2f);
                bass.cubicTo(3,-26.2f,5.1f,-24.8f,4.75f,-22.4f);
                bass.cubicTo(4.4f,-20,1,-20.6f,1.9f,-17.4f);
                bass.quadraticTo(2.7f,-15,1.2f,-13);bass.lineTo(1.55f,10);bass.closeSubPath();
                g.fillPath(bass);bass.clear();
                for(int i=0;i<4;++i){
                    float peg=-24.f+2.9f*i;
                    g.drawLine(-2,peg,-4.8f,peg,1.1f);
                    g.fillEllipse(-6.1f,peg-1.08f,2.3f,2.16f);
                }
                bass.startNewSubPath(-1,7);
                bass.cubicTo(-5,8,-4,3,-4.3f,-.6f);
                bass.cubicTo(-4.5f,-2,-6,-1.5f,-7.3f,1.5f);
                bass.cubicTo(-9.9f,7.2f,-4,9,-7.8f,14);
                bass.cubicTo(-11.4f,19.4f,-8.7f,24.7f,-.3f,24.7f);
                bass.cubicTo(7.3f,24.7f,11.6f,19.7f,7,13.6f);
                bass.cubicTo(4.7f,10.7f,8.8f,7.6f,7,4.8f);
                bass.cubicTo(6.1f,3.5f,5.6f,5.2f,5,6.5f);
                bass.quadraticTo(3.7f,9.2f,1,8);bass.closeSubPath();
                g.fillPath(bass);
                g.setColour(fill);
                for(float row:{11.5f,15.3f,20.f})g.drawLine(-3.3f,row,3.3f,row,1.5f);
                g.fillEllipse(4.75f,16.65f,1.7f,1.7f);g.fillEllipse(4.15f,19.25f,1.7f,1.7f);
            }else if(name=="Drums"){
                for(float side:{-1.f,1.f}){
                    const float stand=x+12*side,top=y+(side<0?-9:-7);
                    g.drawLine(stand,top,stand,y+7,1.6f);
                    for(float foot:{-3.f,3.f})g.drawLine(stand,y+6,stand+foot,y+10,1.6f);
                    juce::Path cymbal,tom;
                    cymbal.addEllipse(-6,-1.7f,12,3.4f);
                    tom.addRoundedRectangle(-3.8f,-3,7.6f,6,1);
                    auto tilt=juce::AffineTransform::rotation(-.24f*side);
                    g.fillPath(cymbal,tilt.translated(x+10*side,top));
                    g.fillPath(tom,tilt.translated(x+4.7f*side,y-2));
                }
                g.setColour(fill);g.fillEllipse(x-8.3f,y-3.3f,16.6f,16.6f);
                g.setColour(c);g.drawEllipse(x-6.2f,y-1.2f,12.4f,12.4f,2.2f);
                g.fillEllipse(x+.3f,y+5.3f,2.8f,2.8f);
            }else{
                g.fillRoundedRectangle(x-14.5f,y-9.5f,29,19,2.5f);
                g.setColour(fill);
                for(int k:{-10,-3,3,10}){
                    const auto key=x+.85f*k;
                    g.drawLine(key,y-10,key,y+10,1.2f);
                    if(k!=3)g.fillRect(key-1.7f,y-10,3.4f,12.f);
                }
            }
        }
        performance::text(g,getLocalBounds().reduced(55,0),name,18,c,juce::Justification::centredLeft,on);
        auto dot=juce::Rectangle<float>(getWidth()-31.f,y-8,16,16);
        g.setColour(on?mint:Colour(0xff607080));
        if(on){
            g.fillEllipse(dot);g.setColour(well);
            auto a=dot.getCentreX();
            g.drawLine(a-4,y,a-1,y+3,1.7f);g.drawLine(a-1,y+3,a+4,y-3,1.7f);
        }else g.drawEllipse(dot,1);
    }
};

class Dial final : public TabFocus<juce::Slider> {
    size_t index=0;
    bool detected=false;
public:
    void setInputDetected(bool active){
        if(detected!=active){detected=active;repaint();}
    }
    bool inputDetected() const noexcept {return detected;}
    void updateHint(){
        static constexpr const char* hints[]={
            "How closely the AI follows your prompt",
            "How closely the AI follows your playing",
            "How strongly the AI follows the selected parts",
            "Higher values add more variation",
            "How many choices the AI considers at each step",
            "Turn clockwise to detect quieter playing. Input threshold in dBFS RMS",
            "How long to wait in silence before returning to standby",
            "Move the accompaniment earlier (-) or later (+)"
        };
        setDescription(juce::String(hints[index])+(isEnabled()?" | Double-click to reset":" | Stop to adjust"));
    }
    void setup(size_t i){
        index=i;
        auto s=jam::dialSpec(i);
        setName(s.name);setComponentID(s.name);
        setSliderStyle(RotaryVerticalDrag);
        setTextBoxStyle(NoTextBox,false,0,0);
        setRange(s.low,s.high,s.step);
        setDoubleClickReturnValue(true,s.initial);
        setValue(s.initial,juce::dontSendNotification);
        setMouseDragSensitivity(170);
        setScrollWheelEnabled(false);
        setWantsKeyboardFocus(true);
        if(i==5){
            textFromValueFunction=[](double v){return juce::String(jam::thresholdDbFS(jam::normaliseInputSensitivity(v)),1)+" dBFS";};
            valueFromTextFunction=[](const juce::String& t){return double(jam::sensitivityForDbFS(t.getDoubleValue()));};
        }
        if(i==6)setTextValueSuffix(" s");
        if(i==7)setTextValueSuffix(" ms");
        auto name=i<5?jam::generationSpecs[i].label:i==6?"Silence timeout":i==7?"Timing trim":s.name;
        setTitle(name);
        updateHint();
    }
    double proportionOfLengthToValue(double p)override {
        if(index==5)return jam::sensitivityFromPosition(p);
        return index<5?jam::GenerationSettings::fromPosition(index,p):juce::Slider::proportionOfLengthToValue(p);
    }
    double valueToProportionOfLength(double v)override {
        if(index==5)return jam::sensitivityToPosition(v);
        return index<5?jam::GenerationSettings::toPosition(index,v):juce::Slider::valueToProportionOfLength(v);
    }
    void paint(juce::Graphics& g)override {
        const auto c=!isEnabled()?muted:index<3?mint:index<5?amber:index<7?sky:lilac;
        const float x=getWidth()*.5f;
        const float r=juce::jmin(x-7,(getHeight()-31)*.5f,48.f);
        const float valueSize=juce::jlimit(14.f,20.f,std::round(r*.45f));
        const float y=(getHeight()-21)*.5f;
        const float a=juce::MathConstants<float>::pi*.75f;
        const float angle=(float(valueToProportionOfLength(getValue()))*2-1)*a;
        auto arc=[&](float end, Colour col){
            juce::Path p;p.addCentredArc(x,y,r,r,0,-a,end,true);g.setColour(col);
            g.strokePath(p,juce::PathStrokeType(3,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        };
        arc(a,line);arc(angle,c);
        g.setColour(well);g.fillEllipse(x-r+5,y-r+5,2*r-10,2*r-10);
        g.setColour(c);
        // Leave room for both the number and its unit on the smallest dial.
        const float pointer=index>=5&&r<33.f?r-2.f:r-6.f;
        g.drawLine(x+pointer*std::sin(angle),y-pointer*std::cos(angle),
                   x+(pointer-5)*std::sin(angle),y-(pointer-5)*std::cos(angle),2);
        const auto valueColour=std::abs(getValue()-jam::dialSpec(index).initial)<.0001?ink:c;
        if(index==5){
            const auto db=jam::thresholdDbFS(jam::normaliseInputSensitivity(getValue()));
            text(g,{0,int(y)-16,getWidth(),19},juce::String(db,1),valueSize,valueColour,juce::Justification::centred);
            text(g,{0,int(y)+2,getWidth(),15},"dBFS",r>40?14.f:12.f,muted,juce::Justification::centred);
            g.setColour(detected?mint:line);
            g.fillEllipse(x-3.5f,y+r-3.5f,7.f,7.f);
        }else{
            juce::String v(getValue(),(index<4||index==6)?1:0);
            if(index==6)v+=" s";
            if(index==7){if(getValue()>0)v="+"+v;v+=" ms";}
            const float size=index==7?juce::jmax(13.f,valueSize-2):index==6&&r<30?13.f:valueSize;
            text(g,{0,int(y)-12,getWidth(),24},v,size,valueColour,juce::Justification::centred);
        }
        auto label=getLocalBounds().removeFromBottom(20);
        if(index==7&&!isEnabled()){
            label.translate(-9,0);
            padlock(g,x+15,getHeight()-11.f,muted,true);
        }
        const float labelSize=juce::jlimit(13.f,16.f,std::floor(getWidth()*.175f));
        text(g,label,getName(),labelSize,isEnabled()?ink:muted,juce::Justification::centred);
        if(showFocus()) {g.setColour(c);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),5,1);}
    }
};

class Fader final : public TabFocus<juce::Slider> {
public:
    Fader(){
        setSliderStyle(LinearHorizontal);
        setTextBoxStyle(NoTextBox,false,0,0);
        setScrollWheelEnabled(false);setWantsKeyboardFocus(true);
    }
    bool input=false;
    // Display silence without writing zero into the attached host parameter.
    double displayedLevel() const {return isEnabled()?getValue():0.;}
    void paint(juce::Graphics& g)override {
        const float y=getHeight()*.5f-3;
        auto length=getWidth()-22.f;
        const float pos=static_cast<float>(displayedLevel());
        g.setColour(isEnabled()?line:line.withAlpha(.55f));g.fillRoundedRectangle(11,y-3,length,6,3);
        if(pos>0.f){g.setColour(input?mint:amber);g.fillRoundedRectangle(11,y-3,length*pos,6,3);}
        g.setColour(muted.withAlpha(isEnabled()?.65f:.32f));
        for(int i=0;i<=10;++i)g.fillRect(juce::roundToInt(11+length*i*.1f),int(y)+10,1,i%5==0?7:4);
        g.setColour(isEnabled()?ink:Colour(0xff8496ab));g.fillRoundedRectangle(length*pos,y-13,22,26,5);
        g.setColour(line);g.fillRect(int(10+length*pos),int(y)-12,2,24);
        if(showFocus()){g.setColour(mint);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),5,1);}
    }
};

class PeakMeters final : public FocusButton {
    static constexpr int floorDb=-80;
    static constexpr int silent=floorDb*10-1;
    std::array<int,2> db{{silent,silent}};
    int sensitivity=jam::defaultInputSensitivity;
    int barWidth() const {return juce::jmax(1,getWidth()-69);}
    int markerX() const {return 24+juce::roundToInt(barWidth()*(threshold()-floorDb)/-floorDb);}
    // Keep the entire pointer sequence on the handle, away from the meter toggle.
    struct ThresholdHandle final : juce::Component {
        PeakMeters& meter;
        juce::Slider& dial;
        std::optional<juce::Slider::ScopedDragNotification> gesture;
        double startDb=0;
        ThresholdHandle(PeakMeters& owner,juce::Slider& slider):meter(owner),dial(slider){
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            setAccessible(false); // The same parameter is exposed by the dial.
        }
        bool hitTest(int,int) override {return meter.getToggleState()&&dial.isEnabled();}
        void mouseDown(const juce::MouseEvent&) override {startDb=meter.threshold();}
        void mouseDrag(const juce::MouseEvent& e) override {
            if(!dial.isEnabled()||!meter.getToggleState()||!e.mods.isLeftButtonDown())return;
            const int dx=e.getDistanceFromDragStartX();
            if(!gesture){
                if(dx==0)return;
                gesture.emplace(dial);
                meter.repaint();
            }
            dial.setValue(jam::sensitivityForDbFS(startDb+double(dx)*-floorDb/meter.barWidth()),juce::sendNotificationSync);
        }
        void mouseUp(const juce::MouseEvent&) override {gesture.reset();meter.repaint();}
        void mouseDoubleClick(const juce::MouseEvent& e) override {
            if(!dial.isEnabled()||!meter.getToggleState()||e.mods.isPopupMenu())return;
            juce::Slider::ScopedDragNotification reset(dial);
            dial.setValue(jam::defaultInputSensitivity,juce::sendNotificationSync);
        }
    } handle;
    void placeHandle(){handle.setBounds(markerX()-6,(getHeight()-60)/2-2,13,22);}
public:
    explicit PeakMeters(juce::Slider& dial):FocusButton("Level meters"),handle(*this,dial){
        setInterceptsMouseClicks(true,true);
        addAndMakeVisible(handle);
        setComponentID("Level meters");
        setClickingTogglesState(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setDescription("Drag the input threshold or double-click it to reset. Click elsewhere to toggle meters.");
    }
    void resized() override {FocusButton::resized();placeHandle();}
    void endDrag(){handle.gesture.reset();}
    void setSensitivity(int value) {
        if(sensitivity!=value){sensitivity=value;placeHandle();if(getToggleState())repaint();}
    }
    double threshold() const noexcept {return jam::thresholdDbFS(sensitivity);}
    void setLevels(float input,float ai) {
        auto level=[](float v){return v<.0001f||!std::isfinite(v)?silent:juce::jlimit(floorDb*10,999,int(std::round(200*std::log10(v))));};
        std::array<int,2> next{{level(input),level(ai)}};
        if(next!=db){db=next;repaint();}
    }
    void paintButton(juce::Graphics& g,bool over,bool down)override {
        if(!getToggleState()){
            const float x=getWidth()*.5f,y=getHeight()*.5f;
            auto colour=over||down||showFocus()?ink:Colour(0xff91a2b4);
            g.setColour(colour);
            int k=0;
            for(float height:{8.f,15.f,10.f,17.f})
                g.fillRoundedRectangle(x-10.5f+6*k++,y+8-height,3,height,1.5f);
            g.setColour(transportWell);g.drawLine(x-10,y-10,x+10,y+10,5);
            g.setColour(colour);g.drawLine(x-10,y-10,x+10,y+10,1.8f);
            return;
        }
        const int width=barWidth();
        const int y=(getHeight()-60)/2;
        for(int i=0;i<2;++i){
            auto colour=i?amber:mint;auto top=y+i*22;
            performance::text(g,{0,top,23,18},i?"AI":"IN",14,colour,juce::Justification::centredLeft,true);
            const int bars=db[i]==silent?0:juce::jmax(1,(db[i]-floorDb*10)/20);
            for(int k=0;k<40;++k){
                int x=k*width/40;
                g.setColour(k<bars?(k>=38?coral:colour):Colour(0xff293440));
                g.fillRect(24+x,top+3,juce::jmax(1,(k+1)*width/40-x-2),12);
            }
            if(i==0){
                // Reference for the RMS detector. The bars remain peak meters.
                const int x=markerX(),half=handle.gesture?2:1;
                // A dark edge keeps the grab point visible over lit segments.
                g.setColour(transportWell);g.fillRect(x-half-1,top,half*2+2,18);
                g.fillRect(x-6,top-3,12,7);
                g.setColour(sky);g.fillRect(x-half,top,half*2,18);
                g.fillRoundedRectangle(float(x-5),float(top-2),10.f,5.f,1.5f);
            }
            performance::text(g,{width+25,top,44,18},db[i]==silent?juce::String::fromUTF8("-\xe2\x88\x9e"):juce::String(db[i]*.1,1),
                 15,db[i]>=0?coral:colour,juce::Justification::centredRight);
        }
        for(int k=0;k<=4;++k)performance::text(g,{9+k*width/4,y+42,30,16},juce::String(floorDb+k*20),13,muted,juce::Justification::centred);
    }
};
}

namespace performance {
class Action final : public FocusButton {
public:
    enum Kind { link, transport, mute, compact, diagnostics, tab, gear, reset, resizePrompt, dismiss };
    const Kind kind;
    bool stopping=false;
    Colour tone=muted;
    explicit Action(const juce::String& s,Kind k=link):FocusButton(s),kind(k){setComponentID(s);}
    void colour(Colour next){if(next!=tone){tone=next;repaint();}}
    void paintButton(juce::Graphics& g,bool over,bool down)override {
        auto r=getLocalBounds();
        bool on=getToggleState();
        Colour c=on&&kind!=diagnostics?mint:tone;
        if(over||down)c=c.brighter(.3f);
        if(!isEnabled())c=muted.withAlpha(.58f);
        if(kind==mute){
            const float x=getWidth()*.5f,y=getHeight()*.5f;
            const auto colour=on?coral:tone;
            auto fill=on?stopFill:controlFill;
            panel(g,r,over||down?fill.brighter(.12f):fill,
                  showFocus()||over?colour:on?coral.withAlpha(.56f):line,6);
            g.setColour(colour);
            juce::Path speaker;
            speaker.startNewSubPath(x-9,y-3);
            speaker.lineTo(x-5,y-3);speaker.lineTo(x,y-7);
            speaker.lineTo(x,y+7);speaker.lineTo(x-5,y+3);
            speaker.lineTo(x-9,y+3);speaker.closeSubPath();
            g.fillPath(speaker);
            if(on){
                g.drawLine(x+3,y-3,x+9,y+3,1.9f);
                g.drawLine(x+3,y+3,x+9,y-3,1.9f);
            }else{
                juce::Path waves;
                for(float radius:{5.f,9.f})
                    waves.addCentredArc(x-1,y,radius,radius,0.f,.85f,2.29f,true);
                g.strokePath(waves,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            }
        }else if(kind==tab){
            if(on){g.setColour(mint);g.fillRect(r.removeFromBottom(2));}
            performance::text(g,r,getButtonText(),17,on?ink:c,juce::Justification::centred,on);
        }else if(kind==dismiss||kind==resizePrompt){
            const float x=r.getCentreX(),y=r.getCentreY();
            if(over||down)panel(g,r,line,line,5);
            g.setColour(c);
            g.drawLine(x-6,y+6,x+6,y-6,1.6f);
            if(kind==dismiss)g.drawLine(x-6,y-6,x+6,y+6,1.6f);
            else for(float d:{-1.f,1.f}){
                const float corner=on?d:7*d,tip=on?7*d:d;
                g.drawLine(x+corner,y-corner,x+tip,y-corner,1.6f);
                g.drawLine(x+corner,y-corner,x+corner,y-tip,1.6f);
            }
        }else if(kind==gear||kind==reset){
            const auto x=12.f,y=getHeight()*.5f;
            g.setColour(c);
            if(kind==gear){
                juce::Path outline;
                for(int i=0;i<32;++i){
                    const auto a=juce::MathConstants<float>::twoPi*i/32;
                    const float radius=i%4<2?8.6f:7.f;
                    const juce::Point<float> point{x+std::cos(a)*radius,y+std::sin(a)*radius};
                    if(i==0)outline.startNewSubPath(point);else outline.lineTo(point);
                }
                outline.closeSubPath();
                g.strokePath(outline,juce::PathStrokeType(1.35f,juce::PathStrokeType::curved));
                g.drawEllipse(x-3,y-3,6,6,1.4f);
            }else{
                juce::Path arc;
                arc.addCentredArc(x,y,6,6,0,-1.4f,3.95f,true);
                g.strokePath(arc,juce::PathStrokeType(1.5f));
                g.drawLine(x-6,y-6,x-6,y,1.5f);g.drawLine(x-6,y-1,x-1,y-1,1.5f);
            }
            performance::text(g,r.withTrimmedLeft(26),getButtonText(),15,c);
        }else if(kind==transport){
            Colour fill=stopping?stopFill:mint;
            if(!isEnabled())fill=line;
            panel(g,r,(over||down)?fill.brighter(.13f):fill,stopping?coral.withAlpha(.6f):fill);
            c=isEnabled()?(stopping?coral:well):muted;
            auto label=getButtonText();
            if(label=="Stop"||label=="Start"||label=="Cancel"){
                float x=getWidth()*.5f-(label=="Cancel"?33:28),y=getHeight()*.5f;
                g.setColour(c);
                if(stopping)g.fillRoundedRectangle(x-5,y-5,10,10,2);
                else{juce::Path p;p.addTriangle(x-4,y-6,x+6,y,x-4,y+6);g.fillPath(p);}
                r.removeFromLeft(19);
            }
            performance::text(g,r,label,18,c,juce::Justification::centred,true);
        }else{
            if(kind==compact||over||down)
                panel(g,r,on?selectedFill:controlFill,on?mint.withAlpha(.65f):line,5);
            if(kind==diagnostics){
                const int contentWidth=juce::jmin(r.getWidth(),int(juce::GlyphArrangement::getStringWidth(juce::Font(juce::FontOptions(15.f)),getButtonText()))+54);
                r=r.withTrimmedLeft(r.getWidth()-contentWidth);
                const auto x=r.getX()+6.f,y=getHeight()*.5f;
                juce::Path pulse;
                pulse.startNewSubPath(x,y);pulse.lineTo(x+4,y);pulse.lineTo(x+7,y-6);
                pulse.lineTo(x+11,y+6);pulse.lineTo(x+14,y);pulse.lineTo(x+18,y);
                g.setColour(c);g.strokePath(pulse,juce::PathStrokeType(1.6f));
                r.removeFromLeft(26);
                const float end=r.getRight()-5.f;
                g.drawLine(end-4,y-4,end,y,1.4f);g.drawLine(end,y,end-4,y+4,1.4f);
                r.removeFromRight(13);
            }
            performance::text(g,r.reduced(3,0),getButtonText(),15,c,juce::Justification::centred,kind==compact);
        }
        if(showFocus()&&kind!=mute){
            g.setColour(kind==transport&&!stopping?well:mint);
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2),4,1);
        }
    }
};
}
