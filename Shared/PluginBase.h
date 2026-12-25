#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace kb
{
inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };

// Bausteine für Parameterlisten
using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
inline void addFloat (Layout& l, const char* id, const char* name, juce::NormalisableRange<float> range, float def,
                      std::function<juce::String (float)> text)
{
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, u8 (name), range, def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })
                                                 .withValueFromStringFunction ([] (const juce::String& s) { return s.replaceCharacter (',', '.').getFloatValue(); })));
}
inline void addPercent (Layout& l, const char* id, const char* name, float def)
{
    addFloat (l, id, name, { 0.0f, 100.0f, 0.1f }, def, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; });
}
inline void addDb (Layout& l, const char* id, const char* name, float range, float def)
{
    addFloat (l, id, name, { -range, range, 0.1f }, def, [] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; });
}
inline void addBool (Layout& l, const char* id, const char* name, bool def)
{
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, u8 (name), def));
}
inline void addChoice (Layout& l, const char* id, const char* name, std::initializer_list<const char*> items, int def)
{
    juce::StringArray a; for (auto* i : items) a.add (u8 (i));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, u8 (name), a, def));
}

// Gemeinsames Grundgerüst: Kanal-Layouts, Programme, Speichern und Laden
class PluginBase : public juce::AudioProcessor
{
public:
    // instrument: Klangerzeuger ohne Audio-Eingang, gespielt über MIDI
    PluginBase (const char* fullName, const char* stateType, Layout layout, const std::vector<Preset>& presetList, bool instrument = false)
        : AudioProcessor (instrument ? BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                     : BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, stateType, std::move (layout)), title (fullName), list (presetList), synth (instrument) {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override
    {
        const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
        if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
        if (synth) return in.isDisabled();
        return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
    }
    void releaseResources() override {}
    using AudioProcessor::processBlock;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return title; }
    bool acceptsMidi() const override  { return synth; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return tail; }

    int getNumPrograms() override { return (int) list.size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override
    {
        if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
        currentProgram = index;
        for (auto& [id, v] : list[(size_t) index].values)
            if (auto* rp = apvts.getParameter (id))
                rp->setValueNotifyingHost (rp->convertTo0to1 (v));
    }
    const juce::String getProgramName (int index) override
    {
        return juce::isPositiveAndBelow (index, (int) list.size()) ? u8 (list[(size_t) index].name) : juce::String();
    }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override
    {
        auto state = apvts.copyState();
        state.setProperty ("program", currentProgram, nullptr);
        if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
    }
    void setStateInformation (const void* data, int sizeInBytes) override
    {
        auto xml = getXmlFromBinary (data, sizeInBytes);
        if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
        auto tree = juce::ValueTree::fromXml (*xml);
        currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
        apvts.replaceState (tree);
        for (auto* p : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));
    }

    float value (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState apvts;

protected:
    double tail = 0.1;

private:
    juce::String title;
    const std::vector<Preset>& list;
    int currentProgram = 0;
    const bool synth;
};
} // namespace kb
