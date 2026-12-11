#include "../src/LoadMeter.h"
#include <cassert>
#include <iostream>
int main(){
    using M=jam::LoadMeter;
    assert(M::evaluate(0,0,0,0,0).level==M::idle);
    auto result=M::evaluate(128,16,19,1,0);
    assert(result.level==M::stable && result.percent==40);
    assert(M::evaluate(128,30,31,0,0).level==M::high);
    assert(M::evaluate(128,16,41,0,0).level==M::high);
    assert(M::evaluate(128,20,21,3,2).level==M::overloaded);
    assert(M::evaluate(128,20,21,3,4).level==M::high);
    assert(M::evaluate(128,20,21,5,6).level==M::overloaded);
    result=M::evaluate(128,45,49,1,1);
    assert(result.level==M::overloaded && result.percent==113);
    std::cout<<"PASS: cadence, P95, growing and recovering queue\n";
}
