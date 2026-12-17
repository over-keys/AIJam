#include "../src/JamEngine.h"
#include <cassert>
#include <iostream>
template<class F> void waitFor(F f){auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!f()){assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
int main(){
    jam::InputGate gate;
    assert(!gate.update(0).generate);
    assert(!gate.update(0.5e-6).generate);
    auto first=gate.update(2e-6);assert(first.first&&first.generate);
    for(int i=0;i<100;++i){auto d=gate.update(0);assert(d.generate&&!d.last&&d.fadeTo==5);}
    auto fade=gate.update(0);assert(fade.fadeFrom==5&&fade.fadeTo==4&&!fade.last);
    assert(gate.update(.01).fadeTo==5); // signal recovers during fade
    for(int i=0;i<100;++i)assert(!gate.update(0).last);
    for(int i=0;i<5;++i){auto d=gate.update(0);assert(d.fadeTo==4-i&&d.last==(i==4));}
    assert(!gate.update(0).generate);assert(gate.update(.01).first);
    gate.setSensitivity(0);gate.reset();
    assert(!gate.update(1e-6).generate);
    assert(gate.update(2e-4).first);
    gate.setSensitivity(100);gate.reset();
    assert(!gate.update(0).generate);
    assert(gate.update(2e-8).first);
    assert(jam::normaliseInputSensitivity(-51)==-50&&jam::normaliseInputSensitivity(101)==100);
    assert(jam::normaliseInputSensitivity(NAN)==50);
    assert(jam::thresholdDbFS(-50)==-20&&jam::thresholdDbFS(0)==-40);
    assert(jam::thresholdDbFS(50)==-60&&jam::thresholdDbFS(100)==-80);
    for(int s=jam::minInputSensitivity;s<=jam::maxInputSensitivity;++s){
        assert(jam::sensitivityForDbFS(jam::thresholdDbFS(s))==s);
        assert(jam::normaliseInputSensitivity(jam::sensitivityFromPosition(jam::sensitivityToPosition(s)))==s);
    }
    gate.setSensitivity(jam::minInputSensitivity);gate.reset();
    const auto previous=gate.detections();
    assert(!gate.update(.0099).generate&&gate.detections()==previous);
    assert(gate.update(.01).first&&gate.detections()==previous+1);
    assert(gate.update(0).generate&&gate.detections()==previous+1);
    assert(jam::normaliseSilenceSeconds(-10)==1 && jam::normaliseSilenceSeconds(100)==10);
    assert(jam::normaliseSilenceSeconds(NAN)==4);
    for(int tenths=10;tenths<=100;++tenths){
        const double seconds=tenths/10.0;
        assert(jam::normaliseSilenceSeconds(float(seconds))==seconds);
        gate.reset();gate.setSilenceTimeout(seconds);
        assert(gate.update(1.).first);
        for(int i=0;i*40<tenths*100;++i)assert(gate.update(0).fadeTo==5);
        assert(gate.update(0).fadeTo==4);
        gate.setSilenceTimeout(10); // never strand the fade at reduced volume
        for(int i=3;i>=0;--i)assert(gate.update(0).fadeTo==i);
        assert(!gate.update(0).generate);
    }
    auto engine=std::make_unique<jam::Engine>();auto& e=*engine;
    for(int hz:{48000,44100}){
        int n=jam::deviceChunk(hz), lead=hz*240/1000;
        {
            std::array<float,jam::chunk> signal{};
            const float* mono[]={signal.data()};
            const auto hits=e.inputDetections();
            e.setInputSensitivity(100);
            signal.fill(.0003f);
            e.previewInput(mono,1,n-1,hz);
            assert(e.inputDetections()==hits);
            e.previewInput(mono,1,1,hz);
            assert(e.inputDetections()==hits+1&&!e.playing);
            signal.fill(0);signal[0]=.001f;
            e.previewInput(mono,1,n,hz); // Above threshold only as a peak.
            assert(e.inputDetections()==hits+1);
            e.metersEnabled=false;
            signal.fill(.5f);e.previewInput(mono,1,n,hz);
            assert(e.inputDetections()==hits+1);
            e.metersEnabled=true;
        }
        jam::Config cfg{"model","jazz","bass+drums",lead,hz};cfg.generation.set(0,2.0);cfg.generation.set(1,0.8);cfg.generation.set(2,4.0);cfg.generation.set(3,0.8);cfg.generation.set(4,15);
        e.start(cfg);waitFor([&]{return e.ready.load();});
        const auto verifyOptions=[&]{for(size_t i=0;i<jam::generationSpecs.size();++i)assert(mockOptions.at(jam::generationSpecs[i].key)==cfg.generation.option(i));};
        verifyOptions();
        assert(mockRole=="bass+drums");
        int blocks=0;
        std::array<float,jam::chunk> in{},l{},r{};
        const float* ins[]={in.data(),in.data()};float* outs[]={l.data(),r.data()};
        auto feed=[&](float x){in.fill(x); e.process(ins,2,outs,2,n); ++blocks;waitFor([&]{return e.consumed.load()>=static_cast<unsigned>(blocks);});};
        auto silent=[&]{for(int i=0;i<n;++i)assert(l[i]==0&&r[i]==0);};
        const auto initialStarts=mockStarts;
        for(int i=0;i<20;++i){feed(0);silent();}
        assert(e.processed==0&&!e.playing&&mockStarts==initialStarts&&e.maxBacklog==0);
        for(int i=0;i<12;++i){feed(.1f);assert(mockStartSample==static_cast<std::int64_t>(i)*jam::chunk*2);if(i<7)silent();else assert(l[n-1]>.1f);}
        assert(e.playing&&e.processed==12);
        for(int i=0;i<50;++i)feed(0); // brief break: no reset
        assert(e.playing&&mockStarts==initialStarts);
        feed(.1f);
        for(int i=0;i<100;++i)feed(0);
        for(int i=0;i<5;++i)feed(0);
        assert(!e.playing&&mockStarts==initialStarts+1&&mockRole=="bass+drums");verifyOptions();
        const auto processed=e.processed.load();
        float before=l[n-1];
        for(int i=0;i<6;++i){feed(0);assert(l[n-1]<=before+0.002f);before=l[n-1];}
        feed(0);
        silent();
        for(int i=0;i<20;++i){feed(0);silent();}
        assert(e.processed==processed);
        for(int i=0;i<12;++i){feed(.1f);assert(mockStartSample==static_cast<std::int64_t>(i)*jam::chunk*2);if(i<7)silent();else assert(l[n-1]>.1f);}
        assert(e.playing&&e.processed==processed+12&&e.gapEvents==0&&e.late==0&&e.clipped==0);
        e.setSilenceTimeout(1);
        for(int i=0;i<25+jam::InputGate::fadeBlocks;++i)feed(0);
        assert(!e.playing && mockStarts==initialStarts+2);
        e.stop();waitFor([&]{return e.finished.load();});assert(e.modelLoads==1);
    }
    // Change only sensitivity during waiting, playback and a fade at both rates.
    // The same quiet input is below the default threshold, but above sensitivity 100.
    for(int hz:{48000,44100}){
        jam::Config sensitive{"model","jazz","drums",hz*240/1000,hz};
        e.start(sensitive);waitFor([&]{return e.ready.load();});
        const int starts=mockStarts,resets=mockResets,updates=mockUpdates;
        std::array<float,jam::chunk> quietInput{},left{},right{};
        quietInput.fill(0.0005f);
        const float* inputs[]={quietInput.data(),quietInput.data()};float* outputs[]={left.data(),right.data()};
        auto feed=[&]{
            const auto target=e.consumed.load()+1;
            e.process(inputs,2,outputs,2,jam::deviceChunk(hz));
            waitFor([&]{return e.consumed.load()>=target;});
        };
        feed();assert(!e.playing&&e.processed==0);
        const auto beforeHit=e.inputDetections();
        e.metersEnabled=false;
        e.setInputSensitivity(100);feed();
        assert(e.playing&&mockRole=="drums"&&e.inputDetections()==beforeHit+1);
        e.metersEnabled=true;
        e.setInputSensitivity(0);
        for(int i=0;i<jam::InputGate::holdBlocks+2;++i){feed();assert(e.playing);}
        assert(e.inputDetections()==beforeHit+1);
        // Restore detection during the fade: cancel the impending automatic reset.
        e.setInputSensitivity(100);feed();feed();
        assert(e.playing&&mockStarts==starts&&mockResets==resets);
        e.setInputSensitivity(0);
        for(int i=0;i<jam::InputGate::holdBlocks+jam::InputGate::fadeBlocks;++i)feed();
        assert(!e.playing&&mockStarts==starts+1&&mockResets==resets+1);
        feed();assert(!e.playing);
        e.setInputSensitivity(100);feed();feed();
        assert(e.playing&&mockStarts==starts+1&&mockUpdates==updates&&e.modelLoads==1);
        assert(mockOptions.count("input_sensitivity")==0&&e.gapEvents==0&&e.late==0);
        e.stop();waitFor([&]{return e.finished.load();});
    }
    std::cout<<"PASS: live sensitivity, silence, onset, short break, fade recovery, automatic reset/restart, unchanged scheduling, role, model reuse, both rates\n";
}
