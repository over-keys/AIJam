#pragma once
#include "JamEngine.h"
#include "ModelFiles.h"
#include "PerformanceState.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace performance {
inline constexpr float defaultMixLevel=.8f;

// Keep the old XML key so older versions also mute the input when reopening.
inline void writeMutes(juce::XmlElement& root,const jam::Engine& e) {
    root.setAttribute("aiMuted",e.aiMuted.load());
    root.setAttribute("inputLocked",e.inputMuted.load());
}
inline void readMutes(const juce::XmlElement& root,jam::Engine& e) {
    e.aiMuted=root.getBoolAttribute("aiMuted",false);
    e.inputMuted=root.getBoolAttribute("inputLocked",false);
}
inline bool legacyLock(const juce::XmlElement& root) {
    // The old lock forced the dry parameter to zero, losing the previous level.
    return !root.hasAttribute("aiMuted")&&root.getBoolAttribute("inputLocked",false);
}
struct Settings {
    juce::String path{jam::defaultDownloadedModel()}, prompt{jam::builtinStyles[0].prompt};
    unsigned parts=jam::defaultRoleMask;
    double trim=0;
    jam::GenerationSettings generation;
};

// VST3 owns these values even when no editor is open. Standalone uses Settings.
struct LiveAutomation {
    virtual ~LiveAutomation()=default;
    virtual unsigned partMask() const=0;
    virtual jam::GenerationSettings generation() const=0;
    virtual void setParts(unsigned mask)=0;
    virtual void resetDials()=0;
};

// Shared control state. Only the host owns audio I/O, session lifetime and gain
// routing. The editor can be destroyed without touching the audio callback.
class Host {
    mutable std::mutex stateMutex;
    Settings settings;
    std::atomic<unsigned> stateRevision{0};
public:
    jam::ManualParts manualParts;
    void writeParts(juce::XmlElement& root,unsigned parts) const {
        root.setAttribute("parts",static_cast<int>(parts));
        root.setAttribute("manualParts",static_cast<int>(parts ? parts : manualParts.recall()));
    }
    void restoreManualParts(const juce::XmlElement& root,unsigned parts) {
        manualParts.restore(parts,root.getIntAttribute("manualParts",jam::defaultRoleMask));
    }
    virtual ~Host()=default;
    virtual jam::Engine& getEngine()=0;
    virtual bool armed() const=0;
    virtual bool start()=0;
    virtual void stopSession()=0;
    virtual void unload()=0;
    virtual int rateHz() const=0;
    virtual int blockSize() const=0;
    virtual void settingsChanged()=0;
    virtual juce::String timingReport() const=0;
    virtual juce::String warning() const {return {};}
    virtual bool draining() const {return false;}
    virtual bool callbackStalled() const {return false;}
    virtual bool interrupted() const {return false;}
    virtual bool hasDeviceSettings() const {return false;}
    virtual void openDeviceSettings() {}
    virtual void service() {}
    virtual void mixChanged(float,float) {}
    virtual void setMuted(bool input,bool muted) {
        auto& e=getEngine();
        (input?e.inputMuted:e.aiMuted)=muted;
        settingsChanged();
    }
    virtual const LiveAutomation* automation() const {return nullptr;}
    virtual LiveAutomation* automation() {return nullptr;}
    Settings getSettings() const {
        std::lock_guard<std::mutex> l(stateMutex);
        auto s=settings;
        if(auto* a=automation()){
            s.parts=a->partMask();
            s.generation=a->generation();
        }
        return s;
    }
    unsigned revision()const noexcept{return stateRevision.load();}
    bool setSettings(Settings s){
        // Return true only for a real change. Never call a host while holding
        // stateMutex, as it may immediately request a copy of the state.
        std::lock_guard<std::mutex> l(stateMutex);
        if(s.path==settings.path && s.prompt==settings.prompt && s.parts==settings.parts &&
           s.trim==settings.trim && s.generation==settings.generation) return false;
        if(!automation()&&armed()){
            if(s.generation.silenceSeconds!=settings.generation.silenceSeconds)
                getEngine().setSilenceTimeout(s.generation.silenceSeconds);
            if(s.generation.inputSensitivity!=settings.generation.inputSensitivity)
                getEngine().setInputSensitivity(s.generation.inputSensitivity);
            if(s.parts!=settings.parts||s.generation.units!=settings.generation.units)
                getEngine().updateLiveControls(s.parts,s.generation);
        }
        settings=std::move(s);++stateRevision;return true;
    }
    bool validModel(const Settings& s)const {return juce::File::isAbsolutePath(s.path)&&juce::File(s.path).existsAsFile();}
};
}
