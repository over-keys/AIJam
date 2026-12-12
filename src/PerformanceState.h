#pragma once
#include "Roles.h"
#include "GenerationSettings.h"
#include <algorithm>
#include <array>

namespace jam {
// The middle strip has one owner. Diagnostics temporarily covers the current
// view, without changing the transport, part selection, or mix.
struct PerformanceState {
    enum class View { style, advanced, model, diagnostics };
    View view = View::style, previous = View::style;
    bool running = false;
    unsigned parts = defaultRoleMask, manual = defaultRoleMask;

    void session(bool armed) {
        if (running == armed) return;
        running = armed;
        view = previous = armed ? View::advanced : View::style;
    }
    void toggle(View next) {
        if (view == next) { view = previous; previous = View::style; return; }
        if (view == View::model || view == View::diagnostics) view = previous;
        previous = next == View::advanced ? View::style : view;
        view = next;
    }
    void style() { view = previous = View::style; }
    void setParts(unsigned value) {
        parts = value & 7u;
        if (parts) manual = parts;
    }
    void automatic() { setParts(parts ? 0u : manual); }
    void togglePart(unsigned bit) { setParts(parts ^ bit); }
};

struct DialSpec { const char* group; const char* name; double low, high, step, initial; };
inline DialSpec dialSpec(size_t i) {
    if (i < generationSpecs.size()) {
        const auto& s = generationSpecs[i];
        const auto d = double(s.divisor);
        constexpr const char* names[] = {"Style","Audio","Role","Temperature","Top-K"};
        return {i < 3 ? "GUIDANCE" : "SAMPLING", names[i], s.min/d, s.max/d, s.step/d, s.initial/d};
    }
    if (i == 5) return {"INPUT","Sensitivity",0,100,1,defaultInputSensitivity};
    if (i == 6) return {"INPUT","Silence",1,10,1,defaultSilenceSeconds};
    return {"TIMING","Trim",-80,80,1,0};
}
}
