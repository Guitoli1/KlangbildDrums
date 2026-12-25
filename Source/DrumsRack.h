#pragma once

#include "DrumsProcessor.h"
#include "RackView.h"

// Verbindet die gemeinsame Rack-Ansicht mit den Modulen des Drum-Kanalzugs
class DrumsRackModel : public kb::RackModel
{
public:
    explicit DrumsRackModel (DrumsAudioProcessor& p) : proc (p) {}

    int numItems() const override { return DrumsAudioProcessor::numModules; }
    std::vector<int> order() const override { return { 0, 1, 2, 3, 4 }; }
    bool isOn (int item) const override { return proc.isModuleOn (item); }
    juce::RangedAudioParameter* onParam (int item) override { return proc.apvts.getParameter (DrumsAudioProcessor::onParamID (item)); }
    juce::AudioProcessor& module (int item) override { return proc.getModule (item); }
    juce::String title (int item) const override { return DrumsAudioProcessor::moduleInfos()[(size_t) item].title; }
    const std::vector<kb::RackControl>& controls (int item) override;
    std::vector<float> reductions (int item) override;
    bool controlState (int item, const juce::String& id, juce::String& label) override;
    bool hasCurve (int item) const override { return item == eqItem; }
    void curves (int item, const std::vector<double>& freqs, std::vector<std::vector<float>>& db) override;
    double stateHash (int item) override;

private:
    static constexpr int eqItem = 1, samtItem = 2, busItem = 3;
    DrumsAudioProcessor& proc;
};
