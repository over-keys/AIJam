#pragma once
#include "Realtime.h"
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace jam {
constexpr bool supportedRate(int hz) noexcept { return hz==44100 || hz==rate; }
constexpr int deviceChunk(int hz) noexcept { return hz/25; }
// Fixed 40 ms blocks align exactly at both rates (1764 <-> 1920 frames).
// Causal windowed-sinc polyphase FIR; history persists across blocks.
// Only used on the inference thread. No resampling or extra buffering at 48 kHz.
class Resampler {
public:
    static constexpr int taps=64, delay=32;
    Resampler(int inputRate,int outputRate):inFrames(deviceChunk(inputRate)),outFrames(deviceChunk(outputRate)) {
        if(!supportedRate(inputRate) || !supportedRate(outputRate) || inputRate==outputRate)
            throw std::invalid_argument("Unsupported resampling ratio");
        const int gcd=std::gcd(inputRate,outputRate);
        numerator=inputRate/gcd; denominator=outputRate/gcd;
        constexpr double pi=3.14159265358979323846;
        const double cutoff=0.94*std::min(1.0,static_cast<double>(outputRate)/inputRate);
        for(int p=0;p<denominator;++p){
            const double fraction=static_cast<double>(p)/denominator;
            double sum=0;
            for(int k=0;k<taps;++k){
                const double x=delay-fraction-k;
                const double u=x/delay;
                const double win=std::abs(u)<=1.0 ? 0.42+0.5*std::cos(pi*u)+0.08*std::cos(2*pi*u):0.0;
                const double sinc=std::abs(x)<1e-12?cutoff:std::sin(pi*cutoff*x)/(pi*x);
                weights[p][k]=static_cast<float>(win*sinc);sum+=weights[p][k];
            }
            for(auto& w:weights[p])w=static_cast<float>(w/sum);
        }
    }
    void convert(const float* src,float* dst) noexcept {
        for(int j=0;j<outFrames;++j){
            const int pos=j*numerator, i=pos/denominator;
            const auto& w=weights[pos%denominator];
            float l=0,r=0;
            for(int k=0;k<taps;++k){
                const int at=i-k;
                const float* s=at>=0?src+2*at:history.data()+2*(taps+at);
                l+=s[0]*w[k];r+=s[1]*w[k];
            }
            dst[2*j]=l;dst[2*j+1]=r;
        }
        std::copy_n(src+2*(inFrames-taps),taps*2,history.data());
    }
    void reset() noexcept { history.fill(0); }
private:
    int inFrames,outFrames,numerator=0,denominator=0;
    std::array<std::array<float,taps>,160> weights{};
    std::array<float,taps*2> history{};
};
// Total filter delay in device-clock samples (one delay at each input rate).
inline int conversionDelay(int hz) noexcept {
    return hz==rate?0:Resampler::delay+static_cast<int>(std::lround(Resampler::delay*static_cast<double>(hz)/rate));
}
}
