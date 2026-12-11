// Portable test of recording and its integration with the scheduled wet output.
// The engine uses the same mock C ABI as the other tests, not CUDA.
#include "../src/JamEngine.h"
#include "../src/MixRecorder.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <iterator>
#include <vector>

template<class F> void waitFor(F f) {
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!f()){assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
}
static std::uint32_t u32(const std::vector<unsigned char>& b,std::size_t i) {
    return std::uint32_t(b[i])|(std::uint32_t(b[i+1])<<8)|(std::uint32_t(b[i+2])<<16)|(std::uint32_t(b[i+3])<<24);
}
static void verify(const std::filesystem::path& path,int hz,const std::vector<float>& expected) {
    std::ifstream f(path,std::ios::binary);
    std::vector<unsigned char> b{std::istreambuf_iterator<char>(f),{}};
    assert(b.size()==56+expected.size()*sizeof(float));
    assert(std::memcmp(b.data(),"RIFF",4)==0&&std::memcmp(b.data()+8,"WAVEfmt ",8)==0);
    assert(u32(b,4)==b.size()-8&&u32(b,16)==16&&u32(b,20)==0x00020003);
    assert(u32(b,24)==static_cast<unsigned>(hz)&&u32(b,28)==static_cast<unsigned>(hz*8));
    assert(u32(b,32)==0x00200008&&std::memcmp(b.data()+36,"fact",4)==0&&u32(b,40)==4);
    assert(u32(b,44)==expected.size()/2&&std::memcmp(b.data()+48,"data",4)==0&&u32(b,52)==expected.size()*sizeof(float));
    if(!expected.empty())assert(std::memcmp(b.data()+56,expected.data(),expected.size()*sizeof(float))==0);
}
int main() {
    namespace fs=std::filesystem;
    using State=jam::MixRecorder::State;
    const auto dir=fs::temp_directory_path()/ ("aijam-rec-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    auto rec=std::make_unique<jam::MixRecorder>();
    auto e=std::make_unique<jam::Engine>();
    assert(!rec->beginBlock()&&!rec->start(dir/"bad.wav",96000));
    assert(!rec->start(dir/"missing"/"bad.wav",48000));
    for(int hz:{48000,44100}) {
        e->start({"model","jazz","bass",hz*240/1000,hz});waitFor([&]{return e->ready.load();});
        const int block=jam::deviceChunk(hz);
        const auto path=dir/(std::to_string(hz)+".wav");
        assert(rec->start(path,hz));assert(!rec->start(dir/"other.wav",hz));
        std::vector<float> expected;
        std::array<float,jam::chunk> l{},r{},outL{},outR{};l.fill(.95f);r.fill(-.61f);
        const float* ins[]={l.data(),r.data()};float* outs[]={outL.data(),outR.data()};
        bool overFullScale=false;
        for(int b=0;b<10;++b) {
            // Vary callback length; don't align recording packets with model frames.
            for(int off=0;off<block;) {
                const int n=std::min(257,block-off);
                assert(rec->beginBlock());
                e->processWithMix(ins,2,outs,2,n,[&](float a,float c,float w,float z) noexcept {rec->add(a,c,w,z);});
                rec->endBlock();
                for(int i=0;i<n;++i) {
                    const auto a=l[i]+outL[i],c=r[i]+outR[i];expected.push_back(a);expected.push_back(c);
                    overFullScale|=a>1.f;
                    if(b<7)assert(outL[i]==0.f&&outR[i]==0.f);
                }
                off+=n;
            }
            waitFor([&]{return e->consumed.load()>=static_cast<unsigned>(b+1);});
        }
        assert(overFullScale&&e->gapEvents==0&&e->late==0&&e->clipped==0);
        // Stop while a callback owns the producer; finish that block exactly once.
        assert(rec->beginBlock());rec->add(.25f,.5f,.125f,-.25f);rec->stop();
        assert(!rec->beginBlock());rec->add(-.5f,.75f,.25f,.5f);rec->endBlock();
        expected.insert(expected.end(),{.375f,.25f,-.25f,1.25f});
        waitFor([&]{return rec->state()!=State::finishing;});assert(rec->state()==State::saved);
        assert(rec->frames()==expected.size()/2);verify(path,hz,expected);
        assert(!rec->start(path,hz));verify(path,hz,expected);
        e->stop();waitFor([&]{return e->finished.load();});
    }
    // Empty capture and destruction during recording must finalize the file.
    auto empty=dir/"empty.wav";assert(rec->start(empty,48000));rec->stop();waitFor([&]{return rec->state()==State::saved;});verify(empty,48000,{});
    auto closing=dir/"closing.wav";assert(rec->start(closing,44100));assert(rec->beginBlock());rec->add(1.0f,-1.0f,.5f,-.5f);rec->endBlock();rec.reset();verify(closing,44100,{1.5f,-1.5f});
    e->shutdown();fs::remove_all(dir);
    std::cout<<"PASS: float WAV headers/data, 44.1/48 kHz, synchronized wet + independent dry, headroom, variable blocks, partial flush, stop/restart, existing file protection, close during recording\n";
}
