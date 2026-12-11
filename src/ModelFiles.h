#pragma once
#include <juce_core/juce_core.h>
#include <initializer_list>

namespace jam {
inline juce::File downloadedModelsDirectory() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("AI Jam").getChildFile("models");
}
inline juce::String defaultDownloadedModel() {
    auto dir = downloadedModelsDirectory();
    for (auto* name : {"magenta-rt3-base-q8_0.gguf", "magenta-rt3-base-f16.gguf"}) {
        auto file = dir.getChildFile(name);
        if (file.existsAsFile()) return file.getFullPathName();
    }
    return {};
}
}
