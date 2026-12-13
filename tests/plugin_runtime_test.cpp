#include "../src/PluginRuntime.h"
#include <cassert>
#include <iostream>
#include <limits>
template<class F> void waitFor(F f){auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!f()){assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
int main(){
    jam::PluginRuntime p;
    static_assert(jam::pluginDefaultDry==0.f);
    std::array<float,jam::chunk> l{},r{};
    auto silent=[&](int n){for(int i=0;i<n;++i)assert(l[i]==0.f&&r[i]==0.f);};
    auto stopped=[&]{waitFor([&]{return p.engine.finished.load();});assert(!p.armed());};
    p.prepare(96000);assert(!p.start({"model","jazz","bass"},0));
    l.fill(.3f);r.fill(-.4f);p.process(l.data(),r.data(),64,2,jam::pluginDefaultDry,false);silent(64);
    for(int hz:{48000,44100}){
        p.prepare(hz);
        int n=jam::deviceChunk(hz);
        l.fill(.3f);r.fill(-.4f);p.process(l.data(),r.data(),64,2,0.f,false);silent(64);
        assert(p.start({"model","jazz","bass+drums"},0));waitFor([&]{return p.engine.ready.load();});
        assert(jam::pluginLead(hz,0)==hz*240/1000-jam::conversionDelay(hz));
        auto now=std::chrono::steady_clock::now();
        // Use varying host block lengths, including an odd size and a block
        // larger than the old scratch-buffer capacity. No transport required.
        for(int block=0;block<12;++block){
            int consumed=0;for(int requested:{127,256,513,1024}){
                int count=std::min(requested,n-consumed);if(!count)break;
                l.fill(.1f);r.fill(.2f);p.process(l.data(),r.data(),count,2,0.f,false,now);
                now+=std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(static_cast<double>(count)/hz));
                if(block<6)silent(count);
                if(block>=8){float expected=.8f*((mockStarts%2)? .5f:.25f);assert(std::abs(l[count-1]-expected)<.001f);assert(std::abs(r[count-1]-expected)<.001f);}
                consumed+=count;
            }
            assert(consumed==n);waitFor([&]{return p.engine.consumed.load()>=static_cast<unsigned>(block+1);});
        }
        assert(p.engine.gapEvents==0&&p.engine.late==0);
        // In-place output must not overwrite the captured human audio.
        assert(std::abs(mockInputL.load()-.1f)<.001f&&std::abs(mockInputR.load()-.2f)<.001f);
        assert(!p.callbackStalled(now+std::chrono::milliseconds(490)));
        assert(p.callbackStalled(now+std::chrono::milliseconds(510)));
        // A pause without release/reset must cancel rather than emit stale AI.
        l.fill(.4f);r.fill(.6f);p.process(l.data(),r.data(),64,2,0.f,false,now+std::chrono::seconds(1));silent(64);
        stopped();assert(p.hostInterrupted);
        assert(p.start({"model","jazz","bass+drums"},0));waitFor([&]{return p.engine.ready.load();});assert(!p.hostInterrupted);
        l.fill(.3f);r.fill(.4f);p.process(l.data(),r.data(),n,1,0.f,false);silent(n);
        // Host invokes our bypass callback: never return human input when wet-only.
        l.fill(.2f);r.fill(0);p.process(l.data(),r.data(),n,1,0.f,true);silent(n);stopped();
        // Optional dry mix still works and preserves floating-point headroom.
        l.fill(1.2f);r.fill(-1.3f);p.process(l.data(),r.data(),n,2,1.f,false);assert(l[n-1]==1.2f&&r[n-1]==-1.3f);
        l.fill(.2f);r.fill(0);p.process(l.data(),r.data(),n,1,.5f,true);assert(l[n-1]==.1f&&r[n-1]==.1f);
        l.fill(.2f);r.fill(0);p.process(l.data(),r.data(),n,1,0.f,true);silent(n);
        // Wet-only remains silent on a rejected start or nonfinite input.
        l.fill(std::numeric_limits<float>::quiet_NaN());r.fill(1.f);p.process(l.data(),r.data(),n,2,0.f,false);silent(n);
        assert(p.start({"model","jazz","bass+drums"},0));waitFor([&]{return p.engine.ready.load();});
        // Verify the optional in-session dry mix on the non-fast path.
        for(int block=0;block<10;++block){l.fill(.1f);r.fill(.2f);p.process(l.data(),r.data(),n,2,1.f,false);waitFor([&]{return p.engine.consumed.load()>=static_cast<unsigned>(block+1);});
            if(block<6){assert(std::abs(l[n-1]-.1f)<.001f);assert(std::abs(r[n-1]-.2f)<.001f);}
            if(block>=8){assert(l[n-1]>.15f);assert(r[n-1]>.25f);}
        }
        p.stop();stopped();l.fill(.1f);r.fill(.2f);p.process(l.data(),r.data(),n,2,0.f,false);assert(l[n-1]==0.f&&r[n-1]==0.f);
    }
    // Genuine host reset/release, unlike a transport change, must stop the stream.
    assert(p.start({"model","jazz","bass"},0));waitFor([&]{return p.engine.ready.load();});
    p.release();stopped();assert(!p.start({"model","jazz","bass"},0));
    p.prepare(48000);assert(p.start({"model","jazz","bass"},0));waitFor([&]{return p.engine.ready.load();});
    p.prepare(44100);stopped();assert(p.sampleRate()==44100);
    assert(mockLoads==1);assert(p.unload());stopped();assert(!p.engine.retained);p.release();
    std::cout<<"PASS: live host adapter, wet-only isolation, irregular blocks, 44.1/48 kHz, mono/stereo, dry mix, bypass, callback pause, warm restart\n";
}
