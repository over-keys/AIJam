#pragma once
#include "Resampler.h"
#include "GenerationSettings.h"
#include "Roles.h"
#include "WorkerSignal.h"
#include <audiocpp.h>
#include <thread>
#include <mutex>
#include <string>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <memory>
#include <utility>
#include <condition_variable>
#include <optional>

namespace jam {
#ifndef AIJAM_PLUGIN_DYNAMIC
using ::audiocpp_event_as_result;
using ::audiocpp_event_free;
using ::audiocpp_last_error;
using ::audiocpp_model_free;
using ::audiocpp_model_load_utf8;
using ::audiocpp_model_supports;
using ::audiocpp_registry_create;
using ::audiocpp_registry_free;
using ::audiocpp_request_create;
using ::audiocpp_request_free;
using ::audiocpp_request_set_audio;
using ::audiocpp_request_set_option;
using ::audiocpp_request_set_text;
using ::audiocpp_result_audio;
using ::audiocpp_session_create;
using ::audiocpp_session_free;
using ::audiocpp_stream_policy;
using ::audiocpp_stream_push;
using ::audiocpp_stream_reset;
using ::audiocpp_stream_start;
using ::audiocpp_stream_update_mrt3_controls;
#endif
struct Config { std::string path, prompt, role; int leadSamples = 11520; int deviceRate = rate; GenerationSettings generation{}; };
class Engine {
    std::thread worker;
    std::mutex commandMutex;
    std::condition_variable commandReady;
    std::optional<Config> nextConfig;
    struct LiveControls { unsigned parts; GenerationSettings generation; };
    std::optional<LiveControls> pendingControls; // commandMutex; never accessed by audio callback
    bool quitting=false, releaseRequested=false;
    std::mutex statusMutex;
    std::string message="Stopped";
    Ring<Block,16> input;
    WorkerSignal workAvailable;
    Playback playback;
    Block capture;
    GapCounter gaps;
    InputGate inputGate;
    ExpectedPlayback expected;
    double inputEnergy=0;
    // The idle preview owns a separate window. It never primes the live gate.
    double previewEnergy=0;
    int previewSamples=0,previewRate=0;
    std::atomic<bool> restartPreview{false};
    static std::pair<const float*,const float*> inputPair(const float* const* ins,int channels) noexcept {
        const float* left=nullptr;
        for(int c=0;c<channels;++c)if(ins[c]){
            if(left)return {left,ins[c]};
            left=ins[c];
        }
        return {left,left};
    }
    int leadSamples=0;
    Gain wetGain,dryGain;
    int captured=0, sampleRate=rate, blockFrames=chunk;
    std::int64_t clock=0;
    std::atomic<bool> overflow{false};
    void status(std::string s) { std::lock_guard<std::mutex> lock(statusMutex); message=std::move(s); }
    static void check(audiocpp_status s) { if(s!=AUDIOCPP_OK) throw std::runtime_error(::jam::audiocpp_last_error()); }
    template<class T, void(*F)(T*)> using Handle=std::unique_ptr<T,decltype(F)>;
    // All CUDA handles live on the same persistent worker, even between runs.
    struct Cache {
        Handle<audiocpp_registry,::jam::audiocpp_registry_free> reg{nullptr,::jam::audiocpp_registry_free};
        Handle<audiocpp_model,::jam::audiocpp_model_free> model{nullptr,::jam::audiocpp_model_free};
        Handle<audiocpp_session,::jam::audiocpp_session_free> session{nullptr,::jam::audiocpp_session_free};
        std::string path;
        bool warmed=false;
        void clear() { session.reset(); model.reset(); reg.reset(); path.clear(); warmed=false; }
    };
    void run(const Config& cfg, Cache& cache) noexcept {
        try {
            if(!stopRequested && (!cache.session || cache.path!=cfg.path)) {
                cache.clear(); retained=false;
                status("Loading model / preparing CUDA...");
                audiocpp_registry* rawReg=nullptr; check(::jam::audiocpp_registry_create(nullptr,&rawReg));
                cache.reg.reset(rawReg);
                audiocpp_model_config mc{}; mc.family_hint="magenta_realtime_3";
                audiocpp_model* rawModel=nullptr; check(::jam::audiocpp_model_load_utf8(cache.reg.get(),cfg.path.c_str(),&mc,nullptr,&rawModel));
                cache.model.reset(rawModel);
                ++modelLoads;
                if(!::jam::audiocpp_model_supports(cache.model.get(),"gen","streaming")) throw std::runtime_error("This audio.cpp build does not support MRT3 streaming");
                audiocpp_backend_config bc{"cuda",0,8}; audiocpp_session* rawSession=nullptr;
                check(::jam::audiocpp_session_create(cache.model.get(),"gen","streaming",&bc,nullptr,&rawSession));
                cache.session.reset(rawSession); cache.path=cfg.path; retained=true;
            }
            if(!stopRequested) {
                status(cache.warmed?"Starting cached CUDA session...":"Preparing CUDA session...");
                auto& session=cache.session;
                Handle<audiocpp_request,::jam::audiocpp_request_free> request(::jam::audiocpp_request_create(),::jam::audiocpp_request_free);
                if(!request) throw std::runtime_error("Cannot allocate request");
                check(::jam::audiocpp_request_set_audio(request.get(),nullptr,0,rate,2));
                check(::jam::audiocpp_request_set_text(request.get(),cfg.prompt.c_str(),nullptr));
                check(::jam::audiocpp_request_set_option(request.get(),"target_role",cfg.role.c_str()));
                for(size_t i=0;i<generationSpecs.size();++i) {
                    const auto value=cfg.generation.option(i);
                    check(::jam::audiocpp_request_set_option(request.get(),generationSpecs[i].key,value.c_str()));
                }
                check(::jam::audiocpp_stream_start(session.get(),request.get()));
                audiocpp_stream_input_kind in; audiocpp_stream_output_kind out;
                check(::jam::audiocpp_stream_policy(session.get(),&in,&out,nullptr,nullptr));
                if(in!=AUDIOCPP_STREAM_INPUT_AUDIO_CHUNKS || out!=AUDIOCPP_STREAM_OUTPUT_PULL_EVENTS)
                    throw std::runtime_error("Unexpected streaming policy");
                // Prime lazy graphs once per loaded session. A cancelled warmup is retried.
                if(!cache.warmed) {
                    std::array<float,chunk*2> zero{};
                    int i=0;
                    for(;i<4 && !stopRequested;++i) {
                        audiocpp_event* event=nullptr;
                        check(::jam::audiocpp_stream_push(session.get(),zero.data(),chunk,rate,2,static_cast<std::int64_t>(i)*chunk*2,&event));
                        ::jam::audiocpp_event_free(event);
                    }
                    check(::jam::audiocpp_stream_reset(session.get()));
                    cache.warmed=(i==4);
                    if(!stopRequested) check(::jam::audiocpp_stream_start(session.get(),request.get()));
                }
                if(!stopRequested) {
                    ComputeStats stats;
                    std::unique_ptr<Resampler> toModel, toDevice;
                    if(cfg.deviceRate!=rate) {
                        toModel=std::make_unique<Resampler>(cfg.deviceRate,rate);
                        toDevice=std::make_unique<Resampler>(rate,cfg.deviceRate);
                    }
                    std::array<float,chunk*2> modelInput{}, modelOutput{};
                    std::int64_t origin=0;
                    status("Waiting for input"); ready.store(true,std::memory_order_release);
                    while(!stopRequested && !overflow) {
                        auto* p=input.front();
                        if(!p) {
                            workAvailable.wait([this]{return stopRequested || overflow || input.front()!=nullptr;});
                            continue;
                        }
                        Block b=*p; input.pop();
                        if(b.gate.first) {
                            origin=b.start;
                            status("Live / CUDA");
                            playing.store(true,std::memory_order_release);
                        }
                        auto t=std::chrono::steady_clock::now();
                        // Coalesce UI changes and apply only on the session-owning worker.
                        std::optional<LiveControls> update;
                        {
                            std::lock_guard<std::mutex> lock(commandMutex);
                            update=std::exchange(pendingControls,std::nullopt);
                        }
                        if(update) {
                            const auto role=roleToken(update->parts);
                            check(::jam::audiocpp_request_set_option(request.get(),"target_role",role.data()));
                            for(size_t i=0;i<generationSpecs.size();++i) {
                                const auto value=update->generation.option(i);
                                check(::jam::audiocpp_request_set_option(request.get(),generationSpecs[i].key,value.c_str()));
                            }
                            // Keep this same request for automatic silence/restart.
                            check(::jam::audiocpp_stream_update_mrt3_controls(session.get(),request.get()));
                        }
                        audiocpp_event* rawEvent=nullptr;
                        const float* modelPCM=b.pcm.data();
                        if(toModel) { toModel->convert(modelPCM,modelInput.data()); modelPCM=modelInput.data(); }
                        const auto modelStart=((b.start-origin)/deviceChunk(cfg.deviceRate))*chunk;
                        check(::jam::audiocpp_stream_push(session.get(),modelPCM,chunk,rate,2,modelStart*2,&rawEvent));
                        Handle<audiocpp_event,::jam::audiocpp_event_free> event(rawEvent,::jam::audiocpp_event_free);
                        auto recordTiming=[&] {
                            float ms=std::chrono::duration<float,std::milli>(std::chrono::steady_clock::now()-t).count();
                            stats.add(ms);
                            lastMs.store(ms,std::memory_order_relaxed);
                            meanMs.store(stats.mean(),std::memory_order_relaxed);
                            peakMs.store(stats.peak,std::memory_order_relaxed);
                            processed.store(stats.total,std::memory_order_relaxed);
                            slow.store(stats.overBudget,std::memory_order_relaxed);
                            if(stats.total==1 || stats.total%16==0) p95Ms.store(stats.p95(),std::memory_order_relaxed);
                        };
                        const float* pcm=nullptr; size_t frames=0; int sr=0,ch=0;
                        if(event) {
                            auto s=::jam::audiocpp_result_audio(::jam::audiocpp_event_as_result(event.get()),&pcm,&frames,&sr,&ch);
                            if(s==AUDIOCPP_ERR_NOT_AVAILABLE) frames=0; // encoder priming
                            else check(s);
                        }
                        if(frames) {
                            if(!pcm || frames!=chunk || sr!=rate || ch!=2) throw std::runtime_error("Unexpected audio event format");
                            Block result; result.start=b.start+cfg.leadSamples;
                            if(toDevice) {
                                for(size_t i=0;i<modelOutput.size();++i) modelOutput[i]=std::isfinite(pcm[i])?pcm[i]:0.0f;
                                toDevice->convert(modelOutput.data(),result.pcm.data());
                            } else {
                                for(size_t i=0;i<result.pcm.size();++i) result.pcm[i]=std::isfinite(pcm[i])?pcm[i]:0.0f;
                            }
                            if(b.gate.fadeFrom!=InputGate::fadeBlocks || b.gate.fadeTo!=InputGate::fadeBlocks) {
                                const int n=deviceChunk(cfg.deviceRate);
                                for(int i=0;i<n;++i) {
                                    const float f=(b.gate.fadeFrom+(b.gate.fadeTo-b.gate.fadeFrom)*static_cast<float>(i+1)/n)/InputGate::fadeBlocks;
                                    result.pcm[2*i]*=f; result.pcm[2*i+1]*=f;
                                }
                            }
                            recordTiming();
                            if(!playback.queue.push(result)) throw std::runtime_error("Output queue overflow; restart stream");
                        } else recordTiming();
                        // Free borrowed event before resetting its session.
                        event.reset();
                        if(b.gate.last) {
                            // Prepare an empty stream while waiting, not at the next onset.
                            // The model/session are retained. Already scheduled fade samples
                            // stay in the playback queue and drain at their original times.
                            check(::jam::audiocpp_stream_reset(session.get()));
                            if(toModel) toModel->reset();
                            if(toDevice) toDevice->reset();
                            if(!stopRequested) check(::jam::audiocpp_stream_start(session.get(),request.get()));
                            playing.store(false,std::memory_order_release);
                            status("Waiting for input");
                        }
                        ++consumed;
                    }
                    ready=false;
                }
                // Also reset if Stop arrived after start but before entering the live loop.
                check(::jam::audiocpp_stream_reset(session.get())); // discard retained waveform and stream state
            }
            status(overflow?"Input queue overflow; GPU could not keep up or audio stalled":(retained?"Stopped / model retained":"Stopped"));
        } catch(const std::exception& e) { ready=false; cache.clear(); retained=false; status(std::string("Error: ")+e.what()); }
        playing=false; ready=false; finished.store(true,std::memory_order_release);
    }
    void workerLoop() {
        Cache cache;
        for(;;) {
            Config cfg;
            {
                std::unique_lock<std::mutex> lock(commandMutex);
                commandReady.wait(lock,[this]{return quitting || releaseRequested || nextConfig.has_value();});
                if(quitting) break;
                if(releaseRequested) {
                    releaseRequested=false;
                    lock.unlock();
                    cache.clear(); retained=false;
                    status("Stopped / model released");
                    finished.store(true,std::memory_order_release);
                    continue;
                }
                cfg=std::move(*nextConfig); nextConfig.reset();
            }
            run(cfg,cache);
        }
        // Destroy all CUDA handles on their owning thread, even on shutdown.
        cache.clear(); retained=false; ready=false;
        finished.store(true,std::memory_order_release);
    }
public:
    std::atomic<bool> retained{false};
    std::atomic<unsigned> modelLoads{0};
    std::atomic<bool> ready{false},finished{true},stopRequested{false},playing{false};
    std::atomic<std::uint64_t> consumed{0};
    std::atomic<float> lastMs{0},peakMs{0},wet{0.8f},dry{0.f};
    // Keep fader values intact. Mutes affect the gain ramps, never the input gate.
    std::atomic<bool> aiMuted{false},inputMuted{true};
    std::atomic<bool> metersEnabled{true};
    std::atomic<float> meanMs{0},p95Ms{0},inputPeak{0},aiPeak{0};
    std::atomic<std::uint64_t> late{0},missing{0},gapEvents{0},processed{0},slow{0},clipped{0};
    std::atomic<unsigned> inputBacklog{0},maxBacklog{0};
    Engine() { worker=std::thread([this]{workerLoop();}); }
    ~Engine(){ shutdown(); }
    void shutdown() {
        stop();
        { std::lock_guard<std::mutex> lock(commandMutex); quitting=true; }
        commandReady.notify_one();
        if(worker.joinable()) worker.join();
    }
    void start(Config cfg) {
        if(!supportedRate(cfg.deviceRate)) throw std::invalid_argument("Unsupported device sample rate");
        std::lock_guard<std::mutex> lock(commandMutex);
        if(!finished.load(std::memory_order_acquire)) throw std::logic_error("Stream still active");
        if(quitting) throw std::logic_error("Engine is shutting down");
        sampleRate=cfg.deviceRate; blockFrames=deviceChunk(sampleRate); input.reset(); playback.reset(); playback.resetClock(); captured=0; clock=0;
        gaps.reset(0); inputGate.setSensitivity(cfg.generation.inputSensitivity); inputGate.setSilenceTimeout(cfg.generation.silenceSeconds); inputGate.reset(); expected.reset(); inputEnergy=0; leadSamples=cfg.leadSamples;
        playing=false; consumed=0;
        wetGain.value=0; dryGain.value=0;
        overflow=false; ready=false; finished=false; stopRequested=false;
        lastMs=0; peakMs=0; meanMs=0; p95Ms=0; late=0; missing=0; gapEvents=0;
        processed=0; slow=0; clipped=0; inputPeak=0; aiPeak=0; inputBacklog=0; maxBacklog=0;
        status("Starting...");
        pendingControls.reset();
        nextConfig.emplace(std::move(cfg)); commandReady.notify_one();
    }
    // Only between streams, after the device callback has been detached.
    // Freeing CUDA resources is a worker command, never a GUI-thread call.
    bool releaseModel() {
        std::lock_guard<std::mutex> lock(commandMutex);
        if(quitting || !finished.load(std::memory_order_acquire) || !retained.load()) return false;
        status("Releasing model...");
        finished.store(false,std::memory_order_release);
        releaseRequested=true; commandReady.notify_one();
        return true;
    }
    // Non-audio caller: update the gate threshold without touching its audio-thread state.
    void setSilenceTimeout(double seconds) noexcept { inputGate.setSilenceTimeout(seconds); }
    void setInputSensitivity(int sensitivity) noexcept { inputGate.setSensitivity(sensitivity); }
    unsigned inputDetections() const noexcept { return inputGate.detections(); }
    void resetInputPreview() noexcept { restartPreview.store(true,std::memory_order_relaxed); }
    // Non-audio callers only; the worker applies the newest complete snapshot.
    void updateLiveControls(unsigned parts,const GenerationSettings& generation) {
        std::lock_guard<std::mutex> lock(commandMutex);
        if(!finished.load()&&!stopRequested.load()&&!quitting)
            pendingControls=LiveControls{parts,generation};
    }
    void stop() noexcept { if(!stopRequested.exchange(true))workAvailable.signal(); }
    std::string getStatus(){ std::lock_guard<std::mutex> lock(statusMutex); return message; }
    // Before Start, sample only the input. Use the same stereo RMS window as
    // live detection without starting generation, monitoring or recording.
    void previewInput(const float* const* ins,int channels,int n,int hz) noexcept {
        if(!metersEnabled.load(std::memory_order_relaxed)||!supportedRate(hz))return;
        if(previewRate!=hz || restartPreview.load(std::memory_order_relaxed)){
            restartPreview.store(false,std::memory_order_relaxed);
            previewSamples=0;previewEnergy=0;previewRate=hz;
        }
        const auto [left,right]=inputPair(ins,channels);
        const int window=deviceChunk(hz);
        float peak=0.f;
        for(int i=0;i<n;++i){
            const float l=left&&std::isfinite(left[i])?left[i]:0.f;
            const float r=right&&std::isfinite(right[i])?right[i]:0.f;
            peak=std::max(peak,std::max(std::abs(l),std::abs(r)));
            previewEnergy+=static_cast<double>(l)*l+static_cast<double>(r)*r;
            if(++previewSamples==window){
                inputGate.detect(previewEnergy/(2*window));
                previewSamples=0;previewEnergy=0;
            }
        }
        const float decay=std::exp(-static_cast<float>(n)/(hz*.25f));
        inputPeak.store(std::max(peak,inputPeak.load(std::memory_order_relaxed)*decay),std::memory_order_relaxed);
    }
    // Called by the device thread only; no locks, heap allocation or GPU calls.
    void process(const float* const* ins,int ni,float* const* outs,int no,int n) noexcept {
        processWithMix(ins,ni,outs,no,n,[](float,float,float,float) noexcept {});
    }
    // The standalone recorder taps raw input and the scheduled, gain-adjusted
    // AI output before monitor mixing. The default no-op is compiled away.
    template<class MixSink>
    void processWithMix(const float* const* ins,int ni,float* const* outs,int no,int n,MixSink&& sink) noexcept {
        previewRate=0;
        const bool live=ready.load(std::memory_order_acquire) && !stopRequested.load(std::memory_order_relaxed) && !overflow.load(std::memory_order_relaxed);
        const auto a=aiMuted.load(std::memory_order_relaxed)?0.f:wet.load(std::memory_order_relaxed);
        const auto d=inputMuted.load(std::memory_order_relaxed)?0.f:dry.load(std::memory_order_relaxed);
        const auto [left,right]=inputPair(ins,ni);
        const bool metering=metersEnabled.load(std::memory_order_relaxed);
        float inPeak=0, outPeak=0;
        std::uint64_t clipCount=0;
        for(int i=0;i<n;++i) {
            float l=left?left[i]:0.f,r=right?right[i]:0.f; float wl=0,wr=0;
            if(!std::isfinite(l))l=0;
            if(!std::isfinite(r))r=0;
            if(metering)inPeak=std::max(inPeak,std::max(std::abs(l),std::abs(r)));
            if(live && !overflow.load(std::memory_order_relaxed)) {
                if(captured==0)capture.start=clock;
                capture.pcm[2*captured]=l;capture.pcm[2*captured+1]=r;
                inputEnergy+=static_cast<double>(l)*l+static_cast<double>(r)*r;
                if(++captured==blockFrames){
                    capture.gate=inputGate.update(inputEnergy/(2*blockFrames)); inputEnergy=0;
                    expected.mark(capture.start,blockFrames,capture.gate.generate&&!capture.gate.first);
                    // Skip idle PCM entirely. Keep the device clock, playback of
                    // the previous fade and gap accounting running as usual.
                    if(capture.gate.generate){
                        if(!input.push(capture))overflow=true;
                        workAvailable.signal();
                    } else ++consumed;
                    auto pending=static_cast<unsigned>(input.pending());
                    if(pending>maxBacklog.load(std::memory_order_relaxed))maxBacklog.store(pending,std::memory_order_relaxed);
                    captured=0;
                }
                const bool present=playback.read(clock,wl,wr,blockFrames);
                if(expected.at(clock,blockFrames,leadSamples)) gaps.observe(clock,present);
                else gaps.inGap=false;
                ++clock;
            }
            const auto w=wetGain.next(a,sampleRate), x=dryGain.next(d,sampleRate);
            if(metering)outPeak=std::max(outPeak,std::max(std::abs(w*wl),std::abs(w*wr)));
            sink(l,r,w*wl,w*wr);
            int channel=0;
            for(int c=0;c<no;++c) if(outs[c]) {
                auto v=channel==0?x*l+w*wl:channel==1?x*r+w*wr:0.f;
                if(std::abs(v)>1.f)++clipCount;
                outs[c][i]=std::clamp(v,-1.f,1.f);++channel;
            }
        }
        late.store(playback.missed.load(std::memory_order_relaxed),std::memory_order_relaxed);
        missing.store(gaps.samples,std::memory_order_relaxed);
        gapEvents.store(gaps.events,std::memory_order_relaxed);
        clipped.fetch_add(clipCount,std::memory_order_relaxed);
        if(metering){
            const float decay=std::exp(-static_cast<float>(n)/(sampleRate*0.25f));
            inputPeak.store(std::max(inPeak,inputPeak.load(std::memory_order_relaxed)*decay),std::memory_order_relaxed);
            aiPeak.store(std::max(outPeak,aiPeak.load(std::memory_order_relaxed)*decay),std::memory_order_relaxed);
        }else if(inputPeak.load(std::memory_order_relaxed)!=0.f || aiPeak.load(std::memory_order_relaxed)!=0.f){
            inputPeak.store(0.f,std::memory_order_relaxed);
            aiPeak.store(0.f,std::memory_order_relaxed);
        }
        inputBacklog.store(static_cast<unsigned>(input.pending()),std::memory_order_relaxed);
    }
};
}
