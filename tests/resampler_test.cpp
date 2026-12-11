#include "../src/Resampler.h"
#include <cassert>
#include <chrono>
#include <iostream>

constexpr double pi=3.14159265358979323846;
// Compare the actual streaming waveform with an analytic, delayed sine.
// All block boundaries after startup are included, both channels differ.
void verify(int from,int to,double freq,bool reject=false) {
    jam::Resampler conv(from,to);
    std::array<float,jam::chunk*2> in{},out{};
    double error=0,energy=0;std::int64_t count=0;
    const auto ni=jam::deviceChunk(from),no=jam::deviceChunk(to);
    for(int b=0;b<100;++b){
        for(int i=0;i<ni;++i){
            double t=static_cast<double>(b*ni+i)/from;
            in[2*i]=static_cast<float>(0.6*std::sin(2*pi*freq*t));
            in[2*i+1]=static_cast<float>(0.3*std::cos(2*pi*freq*t));
        }
        out.fill(123.0f);conv.convert(in.data(),out.data());
        for(int i=no*2;i<jam::chunk*2;++i)assert(out[i]==123.0f);
        if(b==0)continue;
        for(int j=0;j<no;++j){
            const double t=static_cast<double>(b*no+j)/to-static_cast<double>(jam::Resampler::delay)/from;
            double l=reject?0.0:0.6*std::sin(2*pi*freq*t),r=reject?0.0:0.3*std::cos(2*pi*freq*t);
            error+=std::pow(out[2*j]-l,2)+std::pow(out[2*j+1]-r,2);
            energy+=out[2*j]*out[2*j]+out[2*j+1]*out[2*j+1];count+=2;
        }
    }
    auto rms=std::sqrt(error/count);
    std::cout<<from<<" -> "<<to<<" / "<<freq<<" Hz: RMS error "<<rms<<", RMS output "<<std::sqrt(energy/count)<<'\n';
    assert(rms<(reject?0.006:0.002));
    conv.reset();in.fill(0);conv.convert(in.data(),out.data());for(int i=0;i<no*2;++i)assert(out[i]==0.f);
}
int main(){
    assert(jam::supportedRate(44100)&&jam::supportedRate(48000)&&!jam::supportedRate(96000));
    assert(jam::deviceChunk(44100)==1764&&jam::deviceChunk(48000)==1920);
    assert(jam::conversionDelay(44100)==61&&jam::conversionDelay(48000)==0);
    for(auto freq:{100.0,997.0,10000.0,18000.0}) {verify(44100,48000,freq);verify(48000,44100,freq);}
    verify(48000,44100,23500,true);
    // Delay, gain and timestamps are in device samples, not model samples.
    jam::Playback p;jam::Block b;b.start=100;b.pcm.fill(0.25f);assert(p.queue.push(b));
    float l,r;for(int i=0;i<1764;++i)assert(p.read(100+i,l,r,1764)&&l==0.25f&&r==0.25f);
    assert(!p.read(1864,l,r,1764)&&p.missed==0);
    p.reset();p.resetClock();assert(p.queue.push(b));assert(!p.read(1864,l,r,1764)&&p.missed==1764);
    jam::Gain gain;for(int i=0;i<221;++i)gain.next(1.f,44100);assert(std::abs(gain.value-1.f)<1e-5f);
    // Conversion has no per-block sample-count rounding; verify 24 hours in integer clock arithmetic.
    constexpr std::int64_t blocks=25LL*60*60*24;
    assert(blocks*jam::deviceChunk(44100)==44100LL*86400);
    assert((blocks*1764/1764)*1920==48000LL*86400);
    jam::Resampler a(44100,48000),c(48000,44100);std::array<float,jam::chunk*2> x{},y{},z{};
    x.fill(0.25f);auto t=std::chrono::steady_clock::now();
    for(int i=0;i<1000;++i){a.convert(x.data(),y.data());c.convert(y.data(),z.data());}
    auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/1000;
    assert(std::abs(z[0]-0.25f)<1e-6f);std::cout<<"Roundtrip conversion: "<<ms<<" ms per 40ms block (local CPU only)\n";
    std::cout<<"PASS: rate conversion, stereo, continuity, alias suppression, reset, scheduling and clock arithmetic\n";
}
