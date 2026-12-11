#include "../src/PluginRuntime.h"
#include <cassert>
#include <iostream>
using namespace std::chrono;
template<class F> void waitFor(F f){
    auto end=steady_clock::now()+seconds(3);
    while(!f()){
        assert(steady_clock::now()<end);
        std::this_thread::sleep_for(milliseconds(1));
    }
}
int main(){
    for(int next:{96000,44100,48000,0,-1,-2}){
        auto runtime=std::make_unique<jam::PluginRuntime>();
        auto& p=*runtime;
        std::array<float,jam::chunk> l{},r{};
        auto now=steady_clock::now();
        auto process=[&](int n,float dry){
            l.fill(.3f);r.fill(.2f);
            p.process(l.data(),r.data(),n,2,dry,false,now);
            now+=microseconds(n*1000000LL/48000);
        };
        p.prepare(48000);
        assert(p.start({"model","jazz","bass"},0));
        waitFor([&]{return p.engine.ready.load();});
        for(unsigned b=0;b<12;++b){
            process(jam::chunk,next<0?1.f:0.f);
            waitFor([&]{return p.engine.consumed.load()>b;});
        }
        const float wet=l.back();assert(wet>.1f);
        p.stop();waitFor([&]{return p.engine.finished.load();});
        if(next>0){
            process(64,0);
            assert(l[0]==wet && l[63]>0 && l[63]<wet);
            p.release();p.prepare(next);
        } else if(next==-1)p.resetHostState();
        else now+=seconds(3);
        process(256,0);
        for(int i=0;i<256;++i)assert(l[i]==0 && r[i]==0);
    }
    std::cout<<"PASS: stop fade, rate switch, reset and paused host discard wet tails and old dry gain\n";
}
