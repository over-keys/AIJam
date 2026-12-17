#pragma once
#include "JamEngine.h"
#include <mutex>

namespace jam {
// Live host adapter. The host owns the device clock. No hardware latency is
// subtracted: input and output use the same host sample timeline.
inline constexpr float pluginDefaultDry=0.f;
inline int pluginLead(int hz, double trimMs) noexcept {
    return hz*240/1000-conversionDelay(hz)+static_cast<int>(std::lround(trimMs*hz/1000.0));
}
class PluginRuntime {
    std::mutex commands; // non-audio callers only
    std::atomic<bool> gate{false};
    std::atomic<unsigned> callbacks{0};
    std::atomic<unsigned> epoch{0};
    std::atomic<int> hz{0};
    struct CallbackGuard {
        std::atomic<unsigned>& count;
        explicit CallbackGuard(std::atomic<unsigned>& c):count(c){++count;}
        ~CallbackGuard(){--count;}
    };
    void quiesce() {
        gate=false;
        while(callbacks.load()!=0) std::this_thread::yield();
    }
    Gain dryGain{pluginDefaultDry}; // independent of engine's wet ramp; dry signal never reset on Start
    float tailL=0,tailR=0;
    int tailLeft=0, tailLength=1;
    std::atomic<unsigned> resetEpoch{0};
    unsigned lastReset=0;
    bool wasLive=false;
    using Clock=std::chrono::steady_clock;
    std::atomic<unsigned> runId{0};
    std::atomic<unsigned> lastRun{0}; // written only by the callback
    // Share the audio thread's existing pause deadline with the UI. The UI
    // only observes it, leaving all stream and ramp changes on their owners.
    static_assert(std::atomic<Clock::rep>::is_always_lock_free);
    std::atomic<Clock::rep> callbackDeadline{0};
public:
    Engine engine;
    std::atomic<bool> hostInterrupted{false}, previewEnabled{false};
    bool callbackStalled(Clock::time_point now=Clock::now())const noexcept {
        const auto end=callbackDeadline.load(std::memory_order_relaxed);
        return end!=0 && now.time_since_epoch().count()>end;
    }
    bool awaitingFirstBlock() const noexcept {return lastRun.load(std::memory_order_relaxed)!=runId.load();}
    int sampleRate() const noexcept {return hz.load();}
    bool armed() const noexcept {return gate.load()&&!engine.finished.load();}
    void stop() noexcept {++epoch;gate=false;engine.stop();}
    // Only the callback touches the ramp and continuity state. A manual Stop
    // fades normally, but the next host timeline must start with fresh gains.
    void resetHostState() noexcept { stop(); ++resetEpoch; }
    void prepare(int sampleRate) noexcept {hz=0;resetHostState();hz=supportedRate(sampleRate)?sampleRate:0;}
    void release() noexcept {hz=0;resetHostState();}
    bool start(Config cfg, double trimMs) {
        std::lock_guard<std::mutex> lock(commands);
        const auto e=epoch.load(); const auto r=hz.load();
        if(!supportedRate(r)||!engine.finished.load()) return false;
        quiesce();
        if(epoch.load()!=e||hz.load()!=r) return false;
        cfg.deviceRate=r;cfg.leadSamples=pluginLead(r,trimMs);
        engine.dry=0;engine.start(std::move(cfg));
        hostInterrupted=false; ++runId;
        gate=true;
        if(epoch.load()!=e||hz.load()!=r){gate=false;engine.stop();return false;}
        return true;
    }
    bool unload() {std::lock_guard<std::mutex> lock(commands);if(!engine.finished.load())return false;quiesce();return engine.releaseModel();}
    // Host provides one or two input channels and two output channels, in place.
    // No allocation, mutex, waiting or GPU calls here. Float host signals retain
    // headroom; only the existing wet engine applies its own safety limiter.
    void process(float* l,float* r,int n,int inputs,float dry,bool bypass,
                 Clock::time_point now=Clock::now()) noexcept {
        if(n<=0)return;
        CallbackGuard guard(callbacks);
        dry=std::isfinite(dry)?std::clamp(dry,0.f,1.f):0.f;
        if(bypass)stop();
        const int sampleHz=hz.load();
        bool active=gate.load()&&!engine.finished.load()&&!bypass&&supportedRate(sampleHz);
        const bool live=active&&engine.ready.load();
        const auto currentRun=runId.load();
        const unsigned reset=resetEpoch.load();
        const bool changed=reset!=lastReset || !supportedRate(sampleHz);
        // Check pauses even during a manual Stop or a partly drained tail.
        // A new session can legitimately start while the host was suspended.
        const bool paused=!changed && callbackStalled(now);
        if(paused && live && currentRun==lastRun.load(std::memory_order_relaxed)){
            hostInterrupted=true;
            stop();
            active=false;
        }
        lastReset=reset;
        const auto deadline=supportedRate(sampleHz)
            ? (now.time_since_epoch()+std::chrono::milliseconds(500)+
               std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(double(n)/sampleHz))).count()
            : 0;
        callbackDeadline.store(deadline,std::memory_order_relaxed);
        lastRun.store(currentRun,std::memory_order_relaxed);
        if(changed || paused || bypass)engine.resetInputPreview();
        if(!active && !bypass && previewEnabled.load(std::memory_order_relaxed)){
            const float* ins[]={l,r};
            engine.previewInput(ins,inputs,n,sampleHz);
        }
        if(changed || paused || bypass){
            tailLeft=0;
            tailL=tailR=0;
            dryGain.value=dry;
        } else if(!active && wasLive){
            tailLeft=tailLength=std::max(1,sampleHz/200);
        }
        wasLive=active;
        if(dry==0.f&&dryGain.value==0.f){
            if(active){
                // Engine reads both input samples before writing each output
                // sample. In-place wet-only processing avoids scratch and mixing.
                const float* ins[]={l,inputs==2?r:l};float* outs[]={l,r};
                engine.process(ins,2,outs,2,n);
                tailL=l[n-1];tailR=r[n-1];tailLeft=0;
                return;
            }
            if(tailLeft==0){std::fill_n(l,n,0.f);std::fill_n(r,n,0.f);return;}
        }
        constexpr int capacity=256;
        std::array<float,capacity> wetL{},wetR{};
        for(int off=0;off<n;off+=capacity){
            int count=std::min(capacity,n-off);
            if(active){
                const float* ins[]={l+off,inputs==2?r+off:l+off};float* outs[]={wetL.data(),wetR.data()};
                engine.process(ins,2,outs,2,count);
            } else {std::fill_n(wetL.data(),count,0.f);std::fill_n(wetR.data(),count,0.f);}
            for(int i=0;i<count;++i){
                float a=l[off+i],b=inputs==2?r[off+i]:a;
                if(!std::isfinite(a))a=0;
                if(!std::isfinite(b))b=0;
                const float d=dryGain.next(dry,sampleHz>0?sampleHz:rate);
                float wL=wetL[i],wR=wetR[i];
                if(active){tailL=wL;tailR=wR;tailLeft=0;}
                else if(tailLeft>0){const float f=std::clamp(static_cast<float>(tailLeft--)/tailLength,0.f,1.f);wL=tailL*f;wR=tailR*f;}
                l[off+i]=a*d+wL;r[off+i]=b*d+wR;
            }
        }
    }
};
}
