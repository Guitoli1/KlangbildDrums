#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
juce::String hzText (float v) { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v * 0.001f, 1) + " kHz"; }

kb::Layout createLayout()
{
    kb::Layout l;
    kb::addPercent (l, "amount", "St\xc3\xa4rke", 45.0f);
    kb::addPercent (l, "sharp", "Feinheit", 50.0f);
    juce::NormalisableRange<float> lo (60.0f, 6000.0f, 1.0f); lo.setSkewForCentre (700.0f);
    kb::addFloat (l, "lo", "Von", lo, 1000.0f, hzText);
    juce::NormalisableRange<float> hi (1000.0f, 18000.0f, 1.0f); hi.setSkewForCentre (5000.0f);
    kb::addFloat (l, "hi", "Bis", hi, 12000.0f, hzText);
    kb::addPercent (l, "speed", "Tempo", 60.0f);
    kb::addFloat (l, "max", "H\xc3\xb6" "chstens", { 2.0f, 24.0f, 0.1f }, 12.0f, [] (float v) { return juce::String (v, 1) + " dB"; });
    kb::addPercent (l, "mix", "Mischung", 100.0f);
    kb::addDb (l, "out", "Ausgang", 12.0f, 0.0f);
    kb::addBool (l, "delta", "Nur Abgesenktes h\xc3\xb6ren", false);
    return l;
}
}

const std::vector<kb::Preset>& SamtAudioProcessor::presetList()
{
    auto P = [] (const char* n, float amount, float sharp, float lo, float hi, float speed, float mx, float mix)
    {
        return kb::Preset { n, { { "amount", amount }, { "sharp", sharp }, { "lo", lo }, { "hi", hi }, { "speed", speed }, { "max", mx },
                                 { "mix", mix }, { "delta", 0.0f }, { "out", 0.0f } } };
    };
    static const std::vector<kb::Preset> p = {
        //                                                     Stärke Fein  Von    Bis  Tempo Max Mix
        P ("Standard \xe2\x80\x93 Pr\xc3\xa4senz gl\xc3\xa4tten",    45, 50, 1000, 12000, 60, 12, 100),
        P ("Gesang \xe2\x80\x93 schrille Stellen",                    50, 55, 1800,  9000, 70, 10, 100),
        P ("Gesang \xe2\x80\x93 n\xc3\xa4selnd und eng",              50, 40,  600,  2500, 50, 10, 100),
        P ("Verzerrte Gitarre \xe2\x80\x93 S\xc3\xa4ge weg",          55, 65, 2000,  8000, 55, 12, 100),
        P ("Becken und Hi-Hat \xe2\x80\x93 seidig",                   50, 45, 4000, 16000, 75,  9, 100),
        P ("Akustikgitarre \xe2\x80\x93 Griffger\xc3\xa4usche",       45, 60, 2500, 12000, 80, 10, 100),
        P ("Bass \xe2\x80\x93 dr\xc3\xb6hnende T\xc3\xb6ne",          55, 55,   60,  1000, 40, 10, 100),
        P ("Raum \xe2\x80\x93 hallige Resonanzen",                    50, 50,  150,  6000, 35, 10,  90),
        P ("Mix \xe2\x80\x93 ganz sanft",                             25, 40, 1500, 14000, 50,  4, 100),
        P ("Rettung \xe2\x80\x93 kr\xc3\xa4" "ftig",                  90, 60,  400, 14000, 65, 20, 100),
    };
    return p;
}

SamtAudioProcessor::SamtAudioProcessor() : PluginBase ("Klangbild Samt", "KlangbildSamt", createLayout(), presetList()) {}

void SamtAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    smoother.prepare (sr);
    setLatencySamples (smoother.latency());
    for (auto* s : { &gMix, &gOut, &gDelta }) s->reset (sr, 0.04);
    gMix.setCurrentAndTargetValue (value ("mix") * 0.01f);
    gDelta.setCurrentAndTargetValue (value ("delta") > 0.5f ? 1.0f : 0.0f);
    gOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("out")));
}

void SamtAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    samt::Settings s;
    s.amount = value ("amount") * 0.01f; s.sharp = value ("sharp") * 0.01f; s.speed = value ("speed") * 0.01f;
    s.lo = value ("lo"); s.hi = juce::jmax (s.lo * 1.2f, value ("hi")); s.maxDb = value ("max");
    gMix.setTargetValue (value ("mix") * 0.01f);
    gDelta.setTargetValue (value ("delta") > 0.5f ? 1.0f : 0.0f);
    gOut.setTargetValue (juce::Decibels::decibelsToGain (value ("out")));

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    for (int i = 0; i < n; ++i)
    {
        float l = ch[0][i], r = ch[1] != nullptr ? ch[1][i] : l, dl, dr;
        smoother.process (l, r, dl, dr, s);
        const float m = gMix.getNextValue(), d = gDelta.getNextValue(), g = gOut.getNextValue();
        const float yl = dl + m * (l - dl), yr = dr + m * (r - dr);
        ch[0][i] = g * (yl + d * ((dl - yl) - yl));          // d = 1: nur das, was herausgenommen wurde
        if (ch[1] != nullptr) ch[1][i] = g * (yr + d * ((dr - yr) - yr));
    }
    for (int i = 0; i < points; ++i)
    {
        shownIn[(size_t) i].store (smoother.shownIn[i], std::memory_order_relaxed);
        shownRed[(size_t) i].store (smoother.shownRed[i], std::memory_order_relaxed);
    }
    reductionDb.store (smoother.maxReduction);
}

juce::AudioProcessorEditor* SamtAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new SamtAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new SamtAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SamtAudioProcessor(); }
#endif
