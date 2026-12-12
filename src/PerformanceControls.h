#pragma once
#include "PluginLook.h"
#include "PerformanceState.h"

namespace performance {
using Rect = juce::Rectangle<int>;
using Colour = juce::Colour;
const Colour base{0xff1c2129}, well{0xff10161d}, line{0xff37414d}, ink{0xffedf3f8},
             muted{0xffadbccc}, mint{0xff78e5c4}, amber{0xffffbf77}, coral{0xffffa397},
             sky{0xffa6c8f8}, lilac{0xffc1b5ff};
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
        setColour(juce::TextButton::buttonColourId,Colour(0xff29313c));
        setColour(juce::TextButton::buttonOnColourId,Colour(0xff203a36));
        setColour(juce::TextButton::textColourOnId,mint);
        setColour(juce::TextEditor::backgroundColourId,well);
        setColour(juce::TextEditor::outlineColourId,line);
        setColour(juce::ComboBox::backgroundColourId,well);
        setColour(juce::ComboBox::outlineColourId,line);
    }
    int getSliderThumbRadius(juce::Slider&) override {return 10;}
    void drawButtonBackground(juce::Graphics& g,juce::Button& b,const Colour& c,bool over,bool down) override {
        auto edge=b.getToggleState()?mint.withAlpha(.62f):line;
        if(b.hasKeyboardFocus(true))edge=mint;
        panel(g,b.getLocalBounds(),!b.isEnabled()?base:(over||down?c.brighter(.1f):c),edge,6);
    }
    juce::Font getTextButtonFont(juce::TextButton&,int height) override {
        return juce::Font(juce::FontOptions(height>40?16.f:14.f));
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

class PartButton final : public juce::TextButton {
public:
    void paintButton(juce::Graphics& g,bool over,bool down) override {
        const bool on=getToggleState();
        auto c=on?mint:ink;
        const float x=25.f,y=getHeight()*.5f;
        const auto fill=on?Colour(0xff203a36):Colour(0xff262e38);
        panel(g,getLocalBounds(),fill,
              (over||down||hasKeyboardFocus(true))?ink:(on?mint.withAlpha(.7f):line));
        const auto name=getButtonText();
        {
            juce::Graphics::ScopedSaveState saved(g);
            g.setColour(c);
            if(name=="Bass"){
                // Long scale, offset horns and four inline tuners.
                g.addTransform(juce::AffineTransform::scale(.79f).rotated(juce::degreesToRadians(44.f)).translated(x,y));
                juce::Path bass;
                bass.startNewSubPath(-1.6f,11);bass.lineTo(-1.15f,-13);
                bass.quadraticTo(-1.2f,-14,-2.5f,-15);bass.lineTo(-2.6f,-23);
                bass.quadraticTo(-2.7f,-25.2f,-.7f,-25.2f);bass.quadraticTo(2,-25,1.35f,-22);
                bass.lineTo(1,-14);bass.lineTo(1.65f,11);bass.closeSubPath();
                g.fillPath(bass);bass.clear();
                bass.startNewSubPath(-1,7);
                bass.cubicTo(-4.8f,8.3f,-4.3f,3.5f,-4.5f,.1f);
                bass.cubicTo(-4.6f,-1.6f,-5.7f,-1.3f,-6.5f,.3f);
                bass.cubicTo(-10,7.8f,-4.5f,8.1f,-7.1f,13.2f);
                bass.cubicTo(-11.3f,21.2f,-6.1f,24.5f,-.3f,24.5f);
                bass.cubicTo(5,24.5f,10,20.7f,6.8f,15);
                bass.cubicTo(4.1f,10.3f,7.6f,10.2f,7.3f,6.2f);
                bass.cubicTo(7.2f,4.6f,6,4.7f,5.4f,6.3f);
                bass.quadraticTo(4,9.8f,1,8);bass.closeSubPath();
                g.fillPath(bass);
                for(int i=0;i<4;++i)g.fillRoundedRectangle(-5.3f,-23.8f+2.7f*i,4.f,1.6f,.7f);
                g.setColour(fill);
                g.drawLine(-3.5f,12,.1f,12,1.65f);g.drawLine(-.1f,13.3f,3.5f,13.3f,1.65f);
                g.drawLine(-3,18,3,18,1.65f);g.fillEllipse(3.75f,18.95f,1.7f,1.7f);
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
        performance::text(g,getLocalBounds().reduced(48,0),name,16,c);
        auto dot=juce::Rectangle<float>(getWidth()-31.f,y-8,16,16);
        g.setColour(on?mint:Colour(0xff607080));
        if(on){
            g.fillEllipse(dot);g.setColour(well);
            auto a=dot.getCentreX();
            g.drawLine(a-4,y,a-1,y+3,1.7f);g.drawLine(a-1,y+3,a+4,y-3,1.7f);
        }else g.drawEllipse(dot,1);
    }
};

class Dial final : public juce::Slider {
    size_t index=0;
public:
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
        if(i==6)setTextValueSuffix(" s");
        if(i==7)setTextValueSuffix(" ms");
        auto name=i<5?jam::generationSpecs[i].label:i==6?"Silence timeout":i==7?"Timing trim":s.name;
        setTitle(name);
        setTooltip(juce::String(name)+" | Double-click to reset");
    }
    double proportionOfLengthToValue(double p)override {
        return index<5?jam::GenerationSettings::fromPosition(index,p):juce::Slider::proportionOfLengthToValue(p);
    }
    double valueToProportionOfLength(double v)override {
        return index<5?jam::GenerationSettings::toPosition(index,v):juce::Slider::valueToProportionOfLength(v);
    }
    void paint(juce::Graphics& g)override {
        const auto c=!isEnabled()?muted:index<3?mint:index<5?amber:index<7?sky:lilac;
        const float x=getWidth()*.5f,r=juce::jmin(x-6,(getHeight()-25)*.5f,40.f),y=5+r;
        const float a=juce::MathConstants<float>::pi*.75f;
        const float angle=(float(valueToProportionOfLength(getValue()))*2-1)*a;
        auto arc=[&](float end, Colour col){
            juce::Path p;p.addCentredArc(x,y,r,r,0,-a,end,true);g.setColour(col);
            g.strokePath(p,juce::PathStrokeType(3,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        };
        arc(a,line);arc(angle,c);
        g.setColour(well);g.fillEllipse(x-r+5,y-r+5,2*r-10,2*r-10);
        g.setColour(c);
        g.drawLine(x+(r-6)*std::sin(angle),y-(r-6)*std::cos(angle),
                   x+(r-11)*std::sin(angle),y-(r-11)*std::cos(angle),2);
        juce::String v(getValue(),index<4?1:0);
        if(index==6)v+=" s";
        if(index==7){if(getValue()>0)v="+"+v;v+=" ms";}
        text(g,{0,int(y)-10,getWidth(),20},v,index==7?13.f:15.f,getValue()==jam::dialSpec(index).initial?ink:c,juce::Justification::centred);
        auto label=getLocalBounds().removeFromBottom(20);
        if(index==7&&!isEnabled()){
            label.translate(-9,0);
            padlock(g,x+15,getHeight()-11.f,muted,true);
        }
        text(g,label,getName(),13,muted,juce::Justification::centred);
        if(hasKeyboardFocus(true)) {g.setColour(c);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),5,1);}
    }
};

class Fader final : public juce::Slider {
public:
    Fader(){
        setSliderStyle(LinearHorizontal);
        setTextBoxStyle(NoTextBox,false,0,0);
        setScrollWheelEnabled(false);setWantsKeyboardFocus(true);
    }
    bool input=false;
    void paint(juce::Graphics& g)override {
        const float y=getHeight()*.5f-3;
        auto length=getWidth()-20.f;
        const float pos=isEnabled()?(float)getValue():0;
        g.setColour(well);g.fillRoundedRectangle(10,y-2.5f,length,5,2.5f);
        g.setColour(input?mint:amber);g.fillRoundedRectangle(10,y-2.5f,length*pos,5,2.5f);
        for(int i=0;i<=10;++i){g.setColour(muted.withAlpha(.5f));g.fillRect(int(10+length*i*.1f),int(y)+13,1,4);}
        g.setColour(isEnabled()?ink:muted.withAlpha(.6f));g.fillRoundedRectangle(length*pos,y-11,20,22,4);
        g.setColour(line);g.fillRect(int(9+length*pos),int(y)-10,2,20);
        if(hasKeyboardFocus(true)){g.setColour(mint);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),5,1);}
    }
};

class PeakMeters final : public juce::TextButton {
    std::array<int,2> db{{-601,-601}};
public:
    PeakMeters():juce::TextButton("Level meters"){
        setComponentID("Level meters");
        setClickingTogglesState(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTooltip("Show or hide level meters");
    }
    void setLevels(float input,float ai) {
        auto level=[](float v){return v<=.001f||!std::isfinite(v)?-601:juce::jlimit(-600,999,int(std::round(200*std::log10(v))));};
        std::array<int,2> next{{level(input),level(ai)}};
        if(next!=db){db=next;repaint();}
    }
    void paintButton(juce::Graphics& g,bool over,bool down)override {
        if(!getToggleState()){
            const float x=getWidth()*.5f,y=getHeight()*.5f;
            auto colour=over||down||hasKeyboardFocus(true)?ink:Colour(0xff91a2b4);
            g.setColour(colour);
            int k=0;
            for(float height:{8.f,15.f,10.f,17.f})
                g.fillRoundedRectangle(x-10.5f+6*k++,y+8-height,3,height,1.5f);
            g.setColour(well);g.drawLine(x-10,y-10,x+10,y+10,5);
            g.setColour(colour);g.drawLine(x-10,y-10,x+10,y+10,1.8f);
            return;
        }
        const int width=getWidth()-69;
        const int y=(getHeight()-60)/2;
        for(int i=0;i<2;++i){
            auto colour=i?amber:mint;auto top=y+i*21;
            performance::text(g,{0,top,23,18},i?"AI":"IN",13,colour,juce::Justification::centredLeft,true);
            for(int k=0;k<40;++k){
                int x=k*width/40;
                g.setColour((k+1)*15<=db[i]+600?(k>=38?coral:colour):Colour(0xff293440));
                g.fillRect(24+x,top+4,juce::jmax(1,(k+1)*width/40-x-2),10);
            }
            performance::text(g,{width+25,top,44,18},db[i]<-600?juce::String::fromUTF8("-\xe2\x88\x9e"):juce::String(db[i]*.1,1),
                 13,db[i]>=0?coral:colour,juce::Justification::centredRight);
        }
        for(int k=0;k<=5;++k)performance::text(g,{9+k*width/5,y+42,30,16},juce::String(-60+k*12),11,muted,juce::Justification::centred);
    }
};
}

namespace performance {
class Action final : public juce::TextButton {
public:
    enum Kind { link, transport, lock, compact, diagnostics };
    const Kind kind;
    bool stopping=false;
    Colour tone=muted;
    explicit Action(const juce::String& s,Kind k=link):TextButton(s),kind(k){setComponentID(s);}
    void colour(Colour next){if(next!=tone){tone=next;repaint();}}
    void paintButton(juce::Graphics& g,bool over,bool down)override {
        auto r=getLocalBounds();
        bool on=getToggleState();
        Colour c=on&&kind!=diagnostics?mint:tone;
        if(over||down)c=c.brighter(.3f);
        if(!isEnabled())c=muted.withAlpha(.58f);
        if(kind==lock){
            padlock(g,getWidth()*.5f,getHeight()*.5f,c,on);
        }else if(kind==transport){
            Colour fill=stopping?Colour(0xff40262b):mint;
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
                panel(g,r,on?Colour(0xff203a36):Colour(0xff262e38),on?mint.withAlpha(.65f):line,5);
            if(kind==diagnostics){
                const auto x=10.f,y=getHeight()*.5f;
                juce::Path pulse;
                pulse.startNewSubPath(x,y);pulse.lineTo(x+4,y);pulse.lineTo(x+7,y-6);
                pulse.lineTo(x+11,y+6);pulse.lineTo(x+14,y);pulse.lineTo(x+18,y);
                g.setColour(c);g.strokePath(pulse,juce::PathStrokeType(1.6f));
                r.removeFromLeft(28);
            }
            performance::text(g,r.reduced(3,0),getButtonText(),15,c,juce::Justification::centred,kind==compact);
        }
        if(hasKeyboardFocus(true)){g.setColour(ink);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),5,1);}
    }
};
}
