#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>

namespace jam {
// Keep the saved units from v0.2.7 (0..100). Negative values extend the
// insensitive end by 20 dB without changing any existing stored threshold.
inline constexpr int minInputSensitivity=-50;
inline constexpr int defaultInputSensitivity=50;
inline constexpr int maxInputSensitivity=100;
inline constexpr int defaultSilenceSeconds=4;
inline int silenceTenths(double seconds) noexcept {
    return std::isfinite(seconds) ? static_cast<int>(std::lround(std::clamp(seconds,1.0,10.0)*10)) : defaultSilenceSeconds*10;
}
inline double normaliseSilenceSeconds(double seconds) noexcept {
    return silenceTenths(seconds)/10.0;
}
inline int normaliseInputSensitivity(double value) noexcept {
    return std::isfinite(value) ? static_cast<int>(std::lround(std::clamp(value,double(minInputSensitivity),double(maxInputSensitivity)))) : defaultInputSensitivity;
}
inline constexpr double thresholdDbFS(int sensitivity) noexcept {
    return -40.0-0.4*std::clamp(sensitivity,minInputSensitivity,maxInputSensitivity);
}
inline int sensitivityForDbFS(double db) noexcept {
    return normaliseInputSensitivity((-40.0-db)/0.4);
}
// Centre the default on both the host control and the UI knob. Clockwise
// motion raises sensitivity, so the required RMS level falls.
inline double sensitivityFromPosition(double pos) noexcept {
    return defaultInputSensitivity+(2*pos-1)*(pos<.5 ? defaultInputSensitivity-minInputSensitivity
                                                      : maxInputSensitivity-defaultInputSensitivity);
}
inline double sensitivityToPosition(double value) noexcept {
    return .5+.5*(value-defaultInputSensitivity)/(value<defaultInputSensitivity ? defaultInputSensitivity-minInputSensitivity
                                                                              : maxInputSensitivity-defaultInputSensitivity);
}
// One decision per 40 ms device frame. Both sample rates use the same timing.
struct GateDecision {
    bool generate=false, first=false, last=false;
    int fadeFrom=5, fadeTo=5;
};
class InputGate {
    int quiet=0, level=5;
    bool fading=false;
    bool playing=false;
    std::atomic<int> hold{defaultSilenceSeconds*25};
    static_assert(std::atomic<double>::is_always_lock_free, "The input gate must not lock the audio thread");
    std::atomic<double> thresholdSquared{1e-6}; // -60 dBFS stereo RMS at the default
    std::atomic<unsigned> hits{0};
public:
    void setSensitivity(int sensitivity) noexcept {
        // Control thread computes the threshold; audio thread only loads it.
        thresholdSquared.store(std::pow(10.0,thresholdDbFS(sensitivity)/10.0),std::memory_order_relaxed);
    }
    // Count above-threshold frames, including short attacks between GUI ticks.
    // The silent hold and fade never count as new input.
    unsigned detections() const noexcept { return hits.load(std::memory_order_relaxed); }
    bool detect(double meanSquare) noexcept {
        if(!(meanSquare>=thresholdSquared.load(std::memory_order_relaxed)))return false;
        hits.fetch_add(1,std::memory_order_relaxed);
        return true;
    }
    static constexpr int holdBlocks=defaultSilenceSeconds*25, fadeBlocks=5;
    void setSilenceTimeout(double seconds) noexcept {
        // Round up to a 40 ms frame so the fade never starts early.
        hold.store((silenceTenths(seconds)*5+1)/2,std::memory_order_relaxed);
    }
    void reset() noexcept { quiet=0; level=fadeBlocks; playing=false; fading=false; }
    GateDecision update(double meanSquare) noexcept {
        const bool audible=detect(meanSquare);
        if(!playing) {
            if(!audible) return {};
            playing=true; quiet=0; level=fadeBlocks;
            return {true,true,false,level,level};
        }
        const int from=level;
        if(audible) { fading=false; quiet=0; level=std::min(fadeBlocks,level+1); }
        else if(!fading && quiet<hold.load(std::memory_order_relaxed)) ++quiet;
        else { fading=true; level=std::max(0,level-1); }
        const bool last=level==0;
        GateDecision decision{true,false,last,from,level};
        if(last) reset();
        return decision;
    }
};
// Callback-owned expectations. Look up the input frame whose scheduled output
// belongs to 'now'. Intentional silence and each encoder priming block are not
// gaps; a late/missing generated frame still counts, even if the worker stalls.
class ExpectedPlayback {
    struct Entry { std::int64_t start=-1; bool expected=false; };
    std::array<Entry,32> entries{};
public:
    void reset() noexcept { entries.fill(Entry{}); }
    void mark(std::int64_t start,int frames,bool expected) noexcept {
        entries[static_cast<std::size_t>(start/frames)%entries.size()]={start,expected};
    }
    bool at(std::int64_t now,int frames,int lead) const noexcept {
        const auto source=now-lead;
        if(source<0) return false;
        const auto block=source/frames;
        const auto& entry=entries[static_cast<std::size_t>(block)%entries.size()];
        return entry.start==block*frames && entry.expected;
    }
};
}
