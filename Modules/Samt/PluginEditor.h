#pragma once

#include "PanelEditor.h"
#include "PluginProcessor.h"

class SamtAudioProcessorEditor : public kb::PanelEditor
{
public:
    explicit SamtAudioProcessorEditor (SamtAudioProcessor&);

private:
    // Sichtfenster: Klangverlauf, Arbeitsbereich und die Absenkungen von oben
    struct SpectrumWindow : public juce::Component
    {
        SpectrumWindow (SamtAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) { in.fill (-110.0f); }
        SamtAudioProcessor& proc; VintageLookAndFeel& lnf;
        std::array<float, SamtAudioProcessor::points> in {}, red {};
        void update();
        void paint (juce::Graphics&) override;
    };
    void layout (juce::Rectangle<int>, int) override;
    void tick() override;

    SamtAudioProcessor& proc;
    SpectrumWindow view { proc, lnf };
    juce::ToggleButton delta;
    Knob *lo, *hi, *speed, *maxDb, *mix, *out;
};
