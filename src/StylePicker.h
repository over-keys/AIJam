#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "GenerationSettings.h"
#include <vector>
#include <initializer_list>

// Both hosts use the same small user-style library. Built-ins are immutable;
// user presets contain only name + prompt (never parts or generation settings).
class StylePicker final : public juce::Component {
    struct Combo final : juce::ComboBox {
        std::function<void()> beforePopup;
        void showPopup() override {if(beforePopup)beforePopup();juce::ComboBox::showPopup();}
    } combo;
    juce::TextEditor name;
    juce::TextButton save{"Save"}, remove{"Delete"};
    juce::TextEditor& prompt;
    struct Entry {juce::String name,prompt;bool user;};
    std::vector<Entry> entries;
    const juce::File file=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("AI Jam").getChildFile("styles.xml");
    static bool builtin(const juce::String& n) {
        for(const auto& s:jam::builtinStyles)if(n.equalsIgnoreCase(s.name))return true;
        return false;
    }
    std::unique_ptr<juce::XmlElement> read() const {
        if(!file.exists())return std::make_unique<juce::XmlElement>("AIJAM_STYLES");
        auto xml=juce::XmlDocument::parse(file);
        if(xml&&xml->hasTagName("AIJAM_STYLES"))return xml;
        return {};
    }
    static juce::XmlElement* find(juce::XmlElement& root,const juce::String& n) {
        for(auto* p=root.getFirstChildElement();p;p=p->getNextElement())if(p->hasTagName("STYLE")&&p->getStringAttribute("name").equalsIgnoreCase(n))return p;
        return nullptr;
    }
    void message(const juce::String& s){if(onMessage)onMessage(s);}
    const Entry* selected() const {
        const int id=combo.getSelectedId();return id>0&&id<=static_cast<int>(entries.size())?&entries[size_t(id-1)]:nullptr;
    }
    void updateDelete(){const auto* s=selected();remove.setEnabled(s&&s->user);}
    void refresh(const juce::String& preferred={}) {
        juce::String prev=preferred;if(prev.isEmpty())if(auto* e=selected())prev=e->name;
        auto xml=read();entries.clear();combo.clear(juce::dontSendNotification);
        if(xml)for(auto* p=xml->getFirstChildElement();p;p=p->getNextElement()) {
            auto n=p->getStringAttribute("name"),text=p->getStringAttribute("prompt");
            if(!p->hasTagName("STYLE")||n.trim().isEmpty()||text.trim().isEmpty()||builtin(n))continue;
            if(std::any_of(entries.begin(),entries.end(),[&](const Entry& e){return e.name.equalsIgnoreCase(n);}))continue;
            entries.push_back({n,text,true});combo.addItem(n,static_cast<int>(entries.size()));
        }
        if(!entries.empty())combo.addSeparator();
        for(const auto& s:jam::builtinStyles){entries.push_back({s.name,s.prompt,false});combo.addItem(s.name,static_cast<int>(entries.size()));}
        int id=0;
        for(size_t i=0;i<entries.size();++i)if(entries[i].prompt==prompt.getText()) {
            if(id==0)id=static_cast<int>(i+1);
            if(entries[i].name==prev){id=static_cast<int>(i+1);break;}
        }
        combo.setSelectedId(id,juce::dontSendNotification);updateDelete();
        if(!xml)message("User styles unreadable; built-in styles available.");
    }
    // Serialize read-modify-write across the standalone and VST3 processes.
    void edit(const juce::String& n,const juce::String& text,bool deleting,bool replace) {
        if(!isEnabled())return;
        juce::InterProcessLock lock("AIJam.UserStyles.v1");
        if(!lock.enter(100)){message("User styles busy; try again.");return;}
        struct Unlock {juce::InterProcessLock& l;~Unlock(){l.exit();}} unlock{lock};
        auto root=read();if(!root){message("User styles unreadable; not overwritten.");return;}
        auto* existing=find(*root,n);
        if(deleting){if(!existing){refresh();return;}root->removeChildElement(existing,true);}
        else {
            if(existing&&!replace){message("Style already exists; select Save again.");refresh();return;}
            if(!existing){existing=new juce::XmlElement("STYLE");root->insertChildElement(existing,0);}
            existing->setAttribute("name",n);existing->setAttribute("prompt",text);
        }
        if(file.getParentDirectory().createDirectory().failed()){message("Cannot create user styles folder.");return;}
        juce::TemporaryFile temporary(file);
        if(!root->writeTo(temporary.getFile())||!temporary.overwriteTargetFileWithTemporary()){message("Cannot save user styles.");return;}
        if(deleting){name.clear();refresh();}else {name.setText(n,false);refresh(n);}
        message(deleting?"Style deleted.":"Style saved.");
    }
    void saveStyle() {
        auto n=name.getText().trim(),text=prompt.getText();
        if(n.isEmpty()||text.trim().isEmpty()){message("Enter a style name and prompt.");return;}
        if(builtin(n)){message("Choose a different name for your style.");return;}
        auto root=read();if(!root){message("User styles unreadable; not overwritten.");return;}
        if(!find(*root,n)){edit(n,text,false,false);return;}
        juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,"Replace style","Replace "+n+"?","Replace","Cancel",this,
            juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<StylePicker>(this),n,text](int result){if(result==1&&safe)safe->edit(n,text,false,true);}));
    }
    void deleteStyle() {
        auto* s=selected();if(!s||!s->user)return;auto n=s->name;
        juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,"Delete style","Delete "+n+"?","Delete","Cancel",this,
            juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<StylePicker>(this),n](int result){if(result==1&&safe)safe->edit(n,{},true,false);}));
    }
public:
    std::function<void()> onChange;
    std::function<void(const juce::String&)> onMessage;
    explicit StylePicker(juce::TextEditor& p):prompt(p) {
        for(auto* c:std::initializer_list<juce::Component*>{&combo,&name,&save,&remove})addAndMakeVisible(c);
        combo.setTextWhenNothingSelected("Choose style");name.setTextToShowWhenEmpty("Style name",juce::Colours::grey);name.setInputRestrictions(80);
        combo.beforePopup=[this]{refresh();};
        combo.onChange=[this]{if(auto* e=selected()){prompt.setText(e->prompt,false);name.setText(e->user?e->name:juce::String{},false);updateDelete();if(onChange)onChange();}};
        save.onClick=[this]{saveStyle();};remove.onClick=[this]{deleteStyle();};refresh();
    }
    void syncPrompt(){if(auto* e=selected();e&&e->prompt!=prompt.getText())combo.setSelectedId(0,juce::dontSendNotification);updateDelete();}
    void restore(){refresh();if(auto* e=selected())name.setText(e->user?e->name:juce::String{},false);}
    void resized() override {auto r=getLocalBounds();remove.setBounds(r.removeFromRight(62));r.removeFromRight(5);save.setBounds(r.removeFromRight(58));r.removeFromRight(5);combo.setBounds(r.removeFromLeft(r.getWidth()*3/5));r.removeFromLeft(5);name.setBounds(r);}
};
