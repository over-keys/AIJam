#include "../src/Realtime.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <cmath>
int main(){
    jam::Ring<int,4> r;assert(r.push(1));assert(r.push(2));assert(r.push(3));assert(!r.push(4));assert(*r.front()==1);r.pop();assert(r.push(4));for(int i=2;i<=4;++i){assert(*r.front()==i);r.pop();}assert(!r.front());
    jam::Ring<int,64> threaded;std::thread producer([&]{for(int i=0;i<100000;++i)while(!threaded.push(i))std::this_thread::yield();});for(int i=0;i<100000;++i){const int* p;while(!(p=threaded.front()))std::this_thread::yield();assert(*p==i);threaded.pop();}producer.join();
    jam::Playback p;jam::Block b;b.start=100;b.pcm.fill(0.25f);assert(p.queue.push(b));float l,r2;assert(!p.read(99,l,r2)&&l==0);for(int i=0;i<jam::chunk;++i){assert(p.read(100+i,l,r2));assert(l==0.25f&&r2==0.25f);}assert(!p.read(100+jam::chunk,l,r2));assert(p.missed==0);
    p.reset();p.resetClock();b.start=100;assert(p.queue.push(b));assert(p.read(123,l,r2));assert(p.missed==23);assert(p.read(124,l,r2));assert(p.missed==23);
    p.reset();p.resetClock();assert(p.queue.push(b));assert(!p.read(100+jam::chunk,l,r2));assert(p.missed==jam::chunk);
    // Startup priming and time before the first scheduled frame are not gaps.
    jam::GapCounter gaps; gaps.reset(100);
    for(int i=0;i<100;++i)gaps.observe(i,false);
    assert(gaps.samples==0 && gaps.events==0);
    gaps.observe(100,false);gaps.observe(101,false);gaps.observe(102,true);
    gaps.observe(103,false);gaps.observe(104,true);
    assert(gaps.samples==3 && gaps.events==2);
    gaps.reset(500);assert(gaps.samples==0 && gaps.events==0);
    // A block arriving late must not be played late; missing and late are
    // different measures of the same interval, not additive.
    p.reset();p.resetClock();gaps.reset(100);b.start=100;
    for(int i=100;i<123;++i)gaps.observe(i,p.read(i,l,r2));
    assert(gaps.samples==23 && gaps.events==1 && p.missed==0);
    assert(p.queue.push(b));gaps.observe(123,p.read(123,l,r2));
    assert(gaps.samples==23 && p.missed==23 && !gaps.inGap);
    // Producer-side queue snapshot wraps correctly.
    r.reset();assert(r.pending()==0);assert(r.push(10));assert(r.push(11));assert(r.pending()==2);
    r.pop();assert(r.pending()==1);assert(r.push(12));assert(r.push(13));assert(r.pending()==3);
    // Bounded moving mean and P95; lifetime peak and slow count are retained.
    jam::ComputeStats stats;
    for(int i=0;i<128;++i)stats.add(i<8?50.f:10.f);
    assert(std::abs(stats.mean()-12.5f)<0.001f);assert(stats.p95()==50.f);
    assert(stats.peak==50.f && stats.overBudget==8 && stats.total==128);
    for(int i=0;i<128;++i)stats.add(20.f);
    assert(stats.mean()==20.f && stats.p95()==20.f && stats.peak==50.f && stats.overBudget==8 && stats.total==256);
    jam::Gain gain;float prior=0;
    for(int i=0;i<241;++i){float v=gain.next(1.f);assert(v>=prior && v<=1.f);assert(v-prior<0.00418f);prior=v;}
    assert(std::abs(gain.value-1.f)<0.00001f);
    for(int i=0;i<241;++i)gain.next(0.f);
    assert(std::abs(gain.value)<0.00001f);
    std::cout<<"PASS: FIFO, concurrency, scheduled playback, late-frame discard, gaps, queue depth, rolling statistics, gain ramp\n";
}
