#pragma once
#include "Roles.h"
#include "GenerationSettings.h"
#include <algorithm>
#include <array>
#include <atomic>

namespace jam {
// Header and footer are independent of the two performance views.
struct PerformanceState {
    enum class View { style, parameters };
    View view = View::style;
    bool running = false, modelOpen = false, diagnosticsOpen = false;
    unsigned parts = defaultRoleMask;

    void session(bool armed) {
        if (running == armed) return;
        running = armed;
        view = armed ? View::parameters : View::style;
        if (armed) modelOpen = false;
    }
    void setParts(unsigned value) { parts = value & 7u; }
};

// Lives with the processor, independent of the lifetime of any editor.
class ManualParts {
    std::atomic<unsigned> last{defaultRoleMask};
public:
    void remember(unsigned mask) noexcept {
        if (mask && mask <= 7 && mask != recall()) last.store(mask,std::memory_order_relaxed);
    }
    unsigned recall() const noexcept { return last.load(std::memory_order_relaxed); }
    // A zero bit is the Auto button. Capture the full selection before sending
    // individual switch changes to the DAW, including deselecting the last part.
    unsigned toggle(unsigned current,unsigned bit) noexcept {
        if (!bit && !current) return recall();
        const unsigned next = bit ? current ^ bit : 0u;
        remember(next ? next : current);
        return next;
    }
    void restore(unsigned parts,int saved) noexcept {
        // Old projects in Auto have no manual selection. Never inherit another project's.
        const auto fallback = saved > 0 && saved <= 7 ? unsigned(saved) : defaultRoleMask;
        remember(parts && parts <= 7 ? parts : fallback);
    }
};

struct DialSpec { const char* group; const char* name; double low, high, step, initial; };
inline DialSpec dialSpec(size_t i) {
    if (i < generationSpecs.size()) {
        const auto& s = generationSpecs[i];
        const auto d = double(s.divisor);
        constexpr const char* names[] = {"Style","Audio","Role","Temperature","Top-K"};
        return {i < 3 ? "GUIDANCE" : "SAMPLING", names[i], s.min/d, s.max/d, s.step/d, s.initial/d};
    }
    if (i == 5) return {"INPUT","Sensitivity",minInputSensitivity,maxInputSensitivity,1,defaultInputSensitivity};
    if (i == 6) return {"INPUT","Silence",1,10,0.1,defaultSilenceSeconds};
    return {"TIMING","Trim",-80,80,1,0};
}
}
