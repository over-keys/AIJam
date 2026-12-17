#pragma once
#include <array>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <string>
#include "InputGate.h"

namespace jam {
struct GenerationSpec {
    const char* key;
    const char* label;
    int min, initial, max, step, divisor;
};
// Integer units keep the supported guidance quantisation exact and avoid
// locale-dependent decimal formatting when passing options to audio.cpp.
inline constexpr std::array<GenerationSpec,5> generationSpecs{{
    {"guidance_scale", "Style guidance", 0,14,40,2,10},
    {"audio_guidance_scale", "Audio guidance", 0,6,20,1,10},
    {"role_guidance_scale", "Role guidance", 0,36,40,2,10},
    {"temperature", "Temperature", 5,10,15,1,10},
    {"top_k", "Top-K", 5,30,100,1,1}
}};
struct GenerationSettings {
    std::array<int,5> units{{14,6,36,10,30}};
    int inputSensitivity=defaultInputSensitivity;
    double silenceSeconds=defaultSilenceSeconds;
    bool operator==(const GenerationSettings& other) const noexcept {
        return units==other.units && inputSensitivity==other.inputSensitivity &&
               silenceSeconds==other.silenceSeconds;
    }
    static int normalise(size_t i,double value) noexcept {
        const auto& s=generationSpecs[i];
        if(!std::isfinite(value))return s.initial;
        const double v=std::clamp(value,static_cast<double>(s.min)/s.divisor,static_cast<double>(s.max)/s.divisor);
        return s.min+static_cast<int>(std::lround((v*s.divisor-s.min)/s.step))*s.step;
    }
    void set(size_t i,double value) noexcept {units[i]=normalise(i,value);}
    static double fromPosition(size_t i,double pos) noexcept {
        const auto& s=generationSpecs[i];pos=std::clamp(pos,0.0,1.0);
        return (pos<=0.5?s.min+(s.initial-s.min)*pos*2:s.initial+(s.max-s.initial)*(pos-0.5)*2)/s.divisor;
    }
    static double toPosition(size_t i,double v) noexcept {
        const auto& s=generationSpecs[i];const double n=std::clamp(v*s.divisor,static_cast<double>(s.min),static_cast<double>(s.max));
        return n<=s.initial?0.5*(n-s.min)/(s.initial-s.min):0.5+0.5*(n-s.initial)/(s.max-s.initial);
    }
    double value(size_t i) const noexcept {
        const auto& s=generationSpecs[i];
        return static_cast<double>(normalise(i,static_cast<double>(units[i])/s.divisor))/s.divisor;
    }
    std::string option(size_t i) const {
        const auto& s=generationSpecs[i];const int n=normalise(i,static_cast<double>(units[i])/s.divisor);
        return s.divisor==1?std::to_string(n):std::to_string(n/10)+"."+std::to_string(n%10);
    }
};
struct BuiltinStyle { const char* name; const char* prompt; };
inline constexpr std::array<BuiltinStyle,16> builtinStyles{{
    {"Jazz / Swing", "Acoustic jazz swing, walking upright bass, steady ride cymbal, subtle drum comping"},
    {"Jazz / Bossa Nova", "Acoustic bossa nova, gentle bass, soft cross-stick drums, Brazilian groove"},
    {"Jazz / Ballad", "Slow acoustic jazz ballad, lyrical upright bass, soft brushed drums, sparse accompaniment"},
    {"Jazz / Latin", "Latin jazz, syncopated bass, Afro-Cuban groove, acoustic percussion"},
    {"Jazz / Waltz", "Acoustic jazz waltz, upright bass, swinging three-four groove, subtle drums"},
    {"Pop / Acoustic", "Acoustic pop, warm melodic bass, natural acoustic drums, steady groove"},
    {"Pop / Ballad", "Pop ballad, melodic bass, soft acoustic drums, restrained accompaniment"},
    {"Rock / Classic", "Classic rock, electric bass, acoustic rock drums, steady backbeat"},
    {"Rock / Pop", "Pop rock, melodic electric bass, tight live drums, steady backbeat"},
    {"Funk", "Funk, syncopated electric bass, tight pocket drums, steady sixteenth-note groove"},
    {"Soul / R&B", "Soul and R&B, warm electric bass, laid-back pocket drums, deep groove"},
    {"Blues", "Blues shuffle, electric bass, acoustic drums, steady shuffle groove"},
    {"J-Pop / Standard", "Melodic Japanese pop, expressive bass, tight live rhythm section"},
    {"J-Pop / Ballad", "Japanese pop ballad, lyrical bass, gentle acoustic drums"},
    {"J-Pop / Rock", "Japanese pop rock, melodic electric bass, energetic live drums"},
    {"J-Pop / City Pop", "Japanese city pop, groovy electric bass, smooth live drums, funk and soul feel"}
}};
}
