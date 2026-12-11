#pragma once
#include "JamEngine.h"
#include "LoadMeter.h"
#include <juce_core/juce_core.h>

namespace jam {
inline juce::String loadSummary(Engine& engine,unsigned& previous) {
    const unsigned pending=engine.inputBacklog.load();
    const auto meter=LoadMeter::evaluate(engine.processed.load(),engine.meanMs.load(),
                                         engine.p95Ms.load(),pending,previous);
    previous=pending;
    if(!engine.playing.load() || meter.level==LoadMeter::idle)return {};
    return juce::String(meter.label())+"  /  "+juce::String(meter.percent)+"% of 40 ms";
}

inline juce::String modelFormat(const juce::String& name){
    if(name.containsIgnoreCase("q8"))return "Q8";
    if(name.containsIgnoreCase("f16"))return "F16";
    return "unknown";
}

// Explicit Copy diagnostics only. Never load GPU libraries during host scan,
// a timer tick or the audio callback. No dependency on a CUDA development kit.
inline juce::String driverReport(){
    juce::String gpu="unavailable", vram="unavailable", driver="unavailable", api="unavailable";
#ifdef _WIN32
    struct SystemDll {
        HMODULE handle;
        explicit SystemDll(const wchar_t* name):handle(LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){}
        ~SystemDll(){if(handle)FreeLibrary(handle);}
        FARPROC get(const char* name) const {return handle ? GetProcAddress(handle,name) : nullptr;}
    };
    SystemDll cuda(L"nvcuda.dll");
    const auto init=reinterpret_cast<int(WINAPI*)(unsigned)>(cuda.get("cuInit"));
    const auto device=reinterpret_cast<int(WINAPI*)(int*,int)>(cuda.get("cuDeviceGet"));
    const auto name=reinterpret_cast<int(WINAPI*)(char*,int,int)>(cuda.get("cuDeviceGetName"));
    const auto memory=reinterpret_cast<int(WINAPI*)(size_t*,int)>(cuda.get("cuDeviceTotalMem_v2"));
    const auto version=reinterpret_cast<int(WINAPI*)(int*)>(cuda.get("cuDriverGetVersion"));
    int dev=0, v=0;
    if(version && version(&v)==0)api=juce::String(v/1000)+"."+juce::String((v%1000)/10);
    if(init && device && init(0)==0 && device(&dev,0)==0){
        char text[256]{};
        size_t bytes=0;
        if(name && name(text,255,dev)==0)gpu=juce::String::fromUTF8(text);
        if(memory && memory(&bytes,dev)==0)vram=juce::String(static_cast<double>(bytes)/1073741824.,2)+" GiB";
    }
    SystemDll nvml(L"nvml.dll");
    const auto begin=reinterpret_cast<int(WINAPI*)()>(nvml.get("nvmlInit_v2"));
    const auto end=reinterpret_cast<int(WINAPI*)()>(nvml.get("nvmlShutdown"));
    const auto read=reinterpret_cast<int(WINAPI*)(char*,unsigned)>(nvml.get("nvmlSystemGetDriverVersion"));
    if(begin && end && read && begin()==0){
        char text[128]{};
        const int result=read(text,127);
        end();
        if(result==0)driver=juce::String::fromUTF8(text);
    }
#endif
    return "CUDA device 0: "+gpu+" | VRAM: "+vram+" | NVIDIA driver: "+driver+" | CUDA driver API: "+api;
}
inline juce::String reportHeader(){
    const auto host=juce::File::getSpecialLocation(juce::File::hostApplicationPath);
    const auto version=host.getVersion();
    return juce::String("AI Jam " AIJAM_VERSION_STRING)+"\nHost: "+host.getFileName()+" "+
        (version.isEmpty()?juce::String("version unavailable"):version)+"\n"+driverReport();
}
}
