#pragma once
#include "JamEngine.h"
#include "ModelFiles.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace performance {
struct Settings {
    juce::String path{jam::defaultDownloadedModel()}, prompt{jam::builtinStyles[0].prompt};
    unsigned parts=jam::defaultRoleMask;
    double trim=0;
    jam::GenerationSettings generation;
};

// Shared control state. Only the host owns audio I/O, session lifetime and gain
// routing. The editor can be destroyed without touching the audio callback.
class Host {
    mutable std::mutex stateMutex;
    Settings settings;
    std::atomic<unsigned> stateRevision{0};
public:
    std::atomic<bool> inputLocked{true};
    virtual ~Host()=default;
    virtual jam::Engine& getEngine()=0;
    virtual bool armed() const=0;
    virtual bool start()=0;
    virtual void stopSession()=0;
    virtual void unload()=0;
    virtual int rateHz() const=0;
    virtual int blockSize() const=0;
    virtual void lockInput(bool)=0;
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
    Settings getSettings() const {std::lock_guard<std::mutex> l(stateMutex);return settings;}
    unsigned revision()const noexcept{return stateRevision.load();}
    bool setSettings(Settings s){
        // Return true only for a real change. Never call a host while holding
        // stateMutex, as it may immediately request a copy of the state.
        std::lock_guard<std::mutex> l(stateMutex);
        if(s.path==settings.path && s.prompt==settings.prompt && s.parts==settings.parts &&
           s.trim==settings.trim && s.generation==settings.generation) return false;
        if(armed()){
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
