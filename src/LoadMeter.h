#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jam {
// One generation step must sustain a 40 ms cadence. This is a fraction
// of the time budget, not the utilization reported by a GPU driver.
struct LoadMeter {
    enum Level { idle, stable, high, overloaded };
    Level level=idle;
    int percent=0;
    const char* label() const noexcept {
        switch(level){
            case stable: return "Stable";
            case high: return "High load";
            case overloaded: return "Overloaded";
            default: return "Waiting";
        }
    }
    static LoadMeter evaluate(std::uint64_t count,float mean,float p95,unsigned backlog,unsigned prior) noexcept {
        if(!count)return {};
        const int percent=static_cast<int>(std::lround(mean*100.0/40.0));
        // An isolated slow step is covered by the scheduled lead. Persistent
        // queue growth or a mean over budget indicates loss of real time.
        if(mean>=40 || backlog>=5 || (backlog>=3 && backlog>prior))
            return {overloaded,percent};
        if(mean>=30 || p95>=40 || backlog>=2)return {high,percent};
        return {stable,percent};
    }
};
}
