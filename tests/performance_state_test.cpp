#include "../src/PerformanceState.h"
#include <cassert>
int main(){
    using View = jam::PerformanceState::View;
    jam::PerformanceState s;
    jam::ManualParts manual;
    s.setParts(manual.toggle(s.parts,1));
    assert(s.parts == 3);
    s.setParts(manual.toggle(s.parts,0));
    assert(!s.parts);
    manual.remember(0);
    jam::PerformanceState reopened;
    reopened.setParts(s.parts);
    reopened.setParts(manual.toggle(reopened.parts,0));
    assert(reopened.parts == 3);
    s.setParts(manual.toggle(s.parts,0));
    assert(s.parts == 3);
    assert(manual.toggle(4,4)==0 && manual.toggle(0,0)==4);
    manual.restore(0,5);
    assert(manual.recall()==5);
    manual.restore(6,3);
    assert(manual.recall()==6);
    for (int invalid : {-1,0,8}) {
        manual.remember(7);
        manual.restore(0,invalid);
        assert(manual.recall()==jam::defaultRoleMask);
    }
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
