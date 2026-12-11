#include "../src/MixRecorder.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#ifndef _WIN32
#include <csignal>
#include <sys/resource.h>
#endif

using Recorder=jam::MixRecorder;
template<class F> void waitFor(F f){
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!f()){
        assert(std::chrono::steady_clock::now()<end);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
int main(){
    namespace fs=std::filesystem;
    auto dir=fs::temp_directory_path()/("jam-checkpoint-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    auto rec=std::make_unique<Recorder>();
    auto feed=[&](int blocks){
        for(int b=0;b<blocks && rec->beginBlock();++b){
            for(int i=0;i<1024;++i)rec->add(.125f,.25f,.125f,.25f);
            rec->endBlock();
        }
    };
    auto check=[&](const fs::path& path,unsigned frames){
        std::ifstream file(path,std::ios::binary);
        auto field=[&](int pos){
            std::uint32_t value=0;
            file.seekg(pos); file.read(reinterpret_cast<char*>(&value),4);
            assert(file);return value;
        };
        assert(field(4)==48+frames*8 && field(44)==frames && field(52)==frames*8);
        file.seekg(56);
        for(unsigned i=0;i<frames;++i){
            float lr[2]{};
            file.read(reinterpret_cast<char*>(lr),8);
            assert(file && lr[0]==.25f && lr[1]==.5f);
        }
    };
    auto path=dir/"live.wav";
    assert(rec->start(path,48000));
    feed(48);waitFor([&]{return rec->frames()==48*1024;});
    check(path,47*1024); // live checkpoint, before stop
    rec->stop();waitFor([&]{return rec->state()==Recorder::State::saved;});
    check(path,48*1024);
#ifndef _WIN32
    // Permit exactly eight complete packets plus one incomplete stereo frame.
    std::signal(SIGXFSZ,SIG_IGN);
    rlimit old{};assert(getrlimit(RLIMIT_FSIZE,&old)==0);
    rlimit limit{56+8*8192+3,old.rlim_max};
    assert(setrlimit(RLIMIT_FSIZE,&limit)==0);
    path=dir/"full.wav";
    assert(rec->start(path,48000));feed(16);rec->stop();
    waitFor([&]{return rec->state()==Recorder::State::ioError;});
    assert(setrlimit(RLIMIT_FSIZE,&old)==0);
    assert(rec->frames()==8192);
    check(path,8192);
#endif
    rec.reset();fs::remove_all(dir);
    std::cout<<"PASS: periodic WAV header and sample continuity, short-write recovery where supported\n";
}
