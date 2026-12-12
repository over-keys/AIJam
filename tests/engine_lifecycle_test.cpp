// Test only: mock the audio.cpp ABI; no GPU or real audio model.
#include "../src/JamEngine.h"
#include <cassert>
#include <iostream>
template<class F> void waitFor(F f){auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!f()){assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
int main(){
    jam::Engine e;
    auto start=[&](const char* path,int rate){e.start({path,"jazz","bass",rate*240/1000,rate});waitFor([&]{return e.ready.load();});};
    auto stop=[&]{e.stop();waitFor([&]{return e.finished.load();});};
    start("first",48000);for(size_t i=0;i<jam::generationSpecs.size();++i)assert(mockOptions.at(jam::generationSpecs[i].key)==jam::GenerationSettings{}.option(i));stop();assert(e.retained&&mockLoads==1&&mockSessions==1&&mockStarts==2);
    start("first",44100);stop();assert(mockLoads==1&&mockSessions==1&&mockStarts==3);
    e.start({"first","funk","drums",11520,48000});waitFor([&]{return e.ready.load();});stop();assert(mockLoads==1&&mockStarts==4);
    start("second",48000);stop();assert(mockLoads==2&&mockFreed==1);
    e.start({"second","jazz","bass",11520,48000});e.stop();waitFor([&]{return e.finished.load();});
    start("second",48000);stop();assert(mockLoads==2);
    mockFail=true;e.start({"second","jazz","bass",11520,48000});waitFor([&]{return e.finished.load();});assert(!e.retained&&mockFreed==2);
    mockFail=false;start("second",48000);stop();assert(mockLoads==3);
    // Feed actual callback blocks through the retained worker at both rates.
    // Use the same verified schedule as the app, without a physical device.
    for(int hz:{48000,44100,48000}) {
        start("second",hz);
        const int frames=jam::deviceChunk(hz);
        std::array<float,jam::chunk> in{},left{},right{};
        in.fill(.1f); const float* inputs[]={in.data(),in.data()};float* outputs[]={left.data(),right.data()};
        // The first push primes; with 240 ms lead the first event is played in block 7.
        for(int block=0;block<10;++block) {
            e.metersEnabled=block!=8;
            e.process(inputs,2,outputs,2,frames);
            assert(e.inputPeak.load()==(block==8?0.f:.1f));
            if(block>=7)assert((e.aiPeak.load()>0.f)==(block!=8));
            waitFor([&]{return e.consumed.load()>=static_cast<unsigned>(block+1);});
            // Playback is six blocks ahead; all earlier events have been published before later blocks are processed.
            if(block<7)for(int i=0;i<frames;++i)assert(left[i]==0.f&&right[i]==0.f);
            else {
                const float expected=0.8f*((mockStarts%2)?0.5f:0.25f);
                assert(std::abs(left[frames-1]-expected)<0.001f);
                assert(std::abs(right[frames-1]-expected)<0.001f);
            }
        }
        assert(e.gapEvents==0&&e.late==0&&e.clipped==0);
        stop();assert(mockLoads==3);
    }
    // Unload is rejected while running and works between streams; the next
    // Start reloads once, then returns to the normal warm-cache behavior.
    start("second",48000);assert(!e.releaseModel());stop();
    mockBlockFree=true;
    assert(e.releaseModel());waitFor([&]{return mockFreeEntered.load();});
    assert(!e.finished&&!e.releaseModel());
    bool rejected=false;
    try { e.start({"second","jazz","bass",11520,48000}); }
    catch(const std::logic_error&) { rejected=true; }
    assert(rejected);
    mockBlockFree=false;waitFor([&]{return e.finished.load();});
    assert(!e.retained&&mockFreed==3&&!e.releaseModel());
    start("second",44100);stop();assert(e.retained&&mockLoads==4);
    start("second",48000);stop();assert(mockLoads==4);
    const char* unicodePath=u8"C:/\u97f3\u697d/\u4f34\u594f Q8.gguf";
    start(unicodePath,48000);assert(mockPath==unicodePath);stop();
    e.shutdown();assert(mockFreed==5&&!e.retained&&e.finished);
    std::cout<<"PASS: warm session reuse, rate/condition changes, model replacement, cancellation, error recovery, playback across repeated 48/44.1kHz runs, unload/reload, shutdown\n";
}
