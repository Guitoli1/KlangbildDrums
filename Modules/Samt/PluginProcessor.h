#pragma once

#include "PluginBase.h"
#include "SamtDsp.h"

// Klangbild Samt: Resonanz-Glätter – senkt schrille und dröhnende Stellen nur ab, wenn sie auftreten
class SamtAudioProcessor : public kb::PluginBase
{
public:
    SamtAudioProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    static const std::vector<kb::Preset>& presetList();

    // fürs Sichtfenster
    static constexpr int points = samt::Smoother::displayPoints;
    std::array<std::atomic<float>, points> shownIn {}, shownRed {};
    std::atomic<float> reductionDb { 0 };

private:
    samt::Smoother smoother;
    juce::SmoothedValue<float> gMix, gOut, gDelta;
    double sr = 48000;
};
