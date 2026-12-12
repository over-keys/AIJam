#include "../src/PerformanceState.h"
#include <cassert>
int main(){
    using View = jam::PerformanceState::View;
    jam::PerformanceState s;
    s.togglePart(1);
    assert(s.parts == 3);
    s.automatic();
    assert(!s.parts);
    s.automatic();
    assert(s.parts == 3);
    s.modelOpen = s.diagnosticsOpen = true;
    s.session(true);
    assert(s.view == View::parameters && !s.modelOpen && s.diagnosticsOpen);
    s.view = View::style;
    s.modelOpen = true;
    s.session(true);
    assert(s.view == View::style && s.modelOpen && s.diagnosticsOpen);
    s.session(false);
    assert(s.view == View::style && s.parts == 3);
    for (size_t i = 0; i < 8; ++i) {
        auto d = jam::dialSpec(i);
        assert(d.low < d.initial && d.initial < d.high && d.step > 0);
        if (i < 5) assert(d.initial == jam::GenerationSettings{}.value(i));
    }
    auto t = jam::dialSpec(7);
    assert(t.low == -80 && t.high == 80 && t.initial == 0);
}
