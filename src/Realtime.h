#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include "InputGate.h"

namespace jam {
constexpr int rate = 48000, chunk = 1920;
struct Block { std::int64_t start = 0; std::array<float, chunk*2> pcm{}; GateDecision gate{}; };
// Exactly one producer and one consumer. Reset only when both are stopped.
template <class T, std::size_t N> class Ring {
    static_assert(N > 1);
    std::array<T,N> slots{};
    alignas(64) std::atomic<std::size_t> w{0};
    alignas(64) std::atomic<std::size_t> r{0};
public:
    bool push(const T& value) noexcept {
        auto i=w.load(std::memory_order_relaxed), n=(i+1)%N;
        if(n==r.load(std::memory_order_acquire)) return false;
        slots[i]=value; w.store(n,std::memory_order_release); return true;
    }
    const T* front() const noexcept {
        auto i=r.load(std::memory_order_relaxed);
        return i==w.load(std::memory_order_acquire) ? nullptr : &slots[i];
    }
    void pop() noexcept { r.store((r.load(std::memory_order_relaxed)+1)%N,std::memory_order_release); }
    // Producer-side snapshot: the consumer may advance immediately afterwards.
    std::size_t pending() const noexcept {
        auto i=w.load(std::memory_order_relaxed), j=r.load(std::memory_order_acquire);
        return (i+N-j)%N;
    }
    void reset() noexcept { w.store(0); r.store(0); }
};
// Callback-owned counters. Initial encoder priming is not a dropout.
struct GapCounter {
    std::int64_t expectedStart=0;
    std::uint64_t samples=0, events=0;
    bool inGap=false;
    void reset(std::int64_t first) noexcept { expectedStart=first; samples=events=0; inGap=false; }
    void observe(std::int64_t now,bool present) noexcept {
        if(now<expectedStart) return;
        if(present) { inGap=false; return; }
        ++samples;
        if(!inGap) { ++events; inGap=true; }
    }
};
// Ramp level changes over up to 5 ms at the device sample rate.
struct Gain {
    float value=0;
    float next(float target,int sampleRate=rate) noexcept {
        const float step=1.f/(sampleRate*0.005f);
        value+=std::clamp(target-value,-step,step);
        return value;
    }
};
// Inference thread only; bounded rolling window (last ~5.12 seconds of input).
struct ComputeStats {
    static constexpr std::size_t capacity=128;
    std::array<float,capacity> times{};
    std::size_t pos=0,count=0;
    double sum=0;
    std::uint64_t total=0, overBudget=0;
    float peak=0;
    void add(float ms) noexcept {
        if(count==capacity) sum-=times[pos]; else ++count;
        times[pos]=ms; sum+=ms; pos=(pos+1)%capacity;
        ++total; if(ms>40.f) ++overBudget;
        peak=std::max(peak,ms);
    }
    float mean() const noexcept { return count?static_cast<float>(sum/count):0.f; }
    float p95() const noexcept {
        if(!count) return 0;
        auto sorted=times;
        auto index=(count*95+99)/100-1;
        std::nth_element(sorted.begin(),sorted.begin()+index,sorted.begin()+count);
        return sorted[index];
    }
};
// Play each frame at its assigned sample-clock position, never replay stale audio.
class Playback {
public:
    Ring<Block,16> queue;
    std::atomic<std::uint64_t> missed{0};
    void reset() noexcept { queue.reset(); missed=0; }
    bool read(std::int64_t now, float& l,float& r,int blockFrames=chunk) noexcept {
        l=r=0;
        while(const auto* b=queue.front()) {
            if(now < b->start) return false;
            auto pos=now-b->start;
            if(pos >= blockFrames) { missed.fetch_add(blockFrames,std::memory_order_relaxed); queue.pop(); continue; }
            if(pos && lastStart!=b->start) missed.fetch_add(static_cast<std::uint64_t>(pos),std::memory_order_relaxed);
            lastStart=b->start; l=b->pcm[static_cast<std::size_t>(2*pos)]; r=b->pcm[static_cast<std::size_t>(2*pos+1)];
            if(pos==blockFrames-1) queue.pop();
            return true;
        }
        return false;
    }
    void resetClock() noexcept { lastStart=-1; }
private:
    std::int64_t lastStart=-1;
};
}
