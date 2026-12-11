// Mock ABI: verify live updates do not reset/reload and persist through silence.
#include "../src/JamEngine.h"
#include <cassert>
#include <iostream>
template<class F> void waitFor(F f){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!f()){assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
int main(){
    jam::Engine e;
    e.start({"model","jazz","drums",11520,48000});
    waitFor([&]{return e.ready.load();});
    const int starts=mockStarts,resets=mockResets;
    std::array<float,jam::chunk> in{},l{},r{};
    const float* ins[]={in.data(),in.data()};float* outs[]={l.data(),r.data()};
    auto feed=[&](float v){
        in.fill(v);const auto target=e.consumed.load()+1;
        e.process(ins,2,outs,2,jam::chunk);
        waitFor([&]{return e.consumed.load()>=target;});
    };
    jam::GenerationSettings g;
    g.set(0,2.4);g.set(1,1.2);g.set(2,4.0);g.set(3,.7);g.set(4,12);
    e.updateLiveControls(1,g);e.updateLiveControls(3,g);
    feed(.1f);feed(.1f);
    assert(mockUpdates==1&&mockRole=="bass+drums");
    for(size_t i=0;i<jam::generationSpecs.size();++i)assert(mockOptions.at(jam::generationSpecs[i].key)==g.option(i));
    g.set(3,1.3);g.set(4,55);
    e.updateLiveControls(2,g);feed(.1f);
    assert(mockUpdates==2&&mockRole=="drums"&&mockOptions.at("temperature")=="1.3"&&mockOptions.at("top_k")=="55");
    assert(mockStarts==starts&&mockResets==resets&&mockLoads==1&&mockSessions==1);
    for(int i=0;i<jam::InputGate::holdBlocks+jam::InputGate::fadeBlocks+2;++i)feed(0);
    assert(mockStarts==starts+1&&mockResets==resets+1&&mockRole=="drums");
    assert(mockOptions.at("temperature")=="1.3"&&mockOptions.at("top_k")=="55");
    feed(.1f);feed(.1f);
    assert(mockUpdates==2&&mockStarts==starts+1&&mockLoads==1);
    assert(e.gapEvents==0&&e.late==0);
    e.stop();waitFor([&]{return e.finished.load();});
    e.updateLiveControls(7,g);
    e.start({"model","jazz","bass",11520,48000});waitFor([&]{return e.ready.load();});
    feed(.1f);assert(mockRole=="bass"&&mockUpdates==2);
    e.stop();waitFor([&]{return e.finished.load();});
    std::cout<<"PASS: coalesced live settings, no reset or reload, persistence across silence, clean next start\n";
}
