#pragma once

#include "EQDsp.h"

// Klangbild EQ in der Rack-Ansicht: Kurve, Frequenz als Reglerbeschriftung, abgeschaltete Bänder blass
namespace kb::rackeq
{
inline juce::String shortHz (float f)
{
    return f < 1000.0f ? juce::String (juce::roundToInt (f)) + " HZ" : juce::String (f / 1000.0f, f < 9950.0f ? 1 : 0).replaceCharacter ('.', ',') + " KHZ";
}

template <typename Eq> bool controlState (const Eq& p, const juce::String& id, juce::String& label)
{
    if (! id.endsWith ("_gain")) return true;
    const auto s = p.getBandSettings (id.substring (1, 2).getIntValue() - 1);
    label = shortHz (s.freq);
    return s.on;
}

template <typename Eq> double stateHash (const Eq& p)
{
    double h = p.currentSampleRate.load();
    for (int b = 0; b < eq::numBands; ++b)
    {
        const auto s = p.getBandSettings (b);
        h = h * 1.0009 + s.freq + 31.0 * s.gain + 7.0 * s.q + (s.on ? 113.0 : 0.0) + 17.0 * s.slope;
    }
    return h;
}

template <typename Eq> void curve (const Eq& p, const std::vector<double>& freqs, std::vector<std::vector<float>>& out)
{
    const double sr = p.currentSampleRate.load();
    std::vector<float> db (freqs.size(), 0.0f);
    for (int b = 0; b < eq::numBands; ++b)
    {
        const auto s = p.getBandSettings (b);
        if (! s.on) continue;
        const auto c = eq::makeBand (eq::typeForBand (b), sr, s.freq, s.gain, s.q, s.slope);
        for (size_t i = 0; i < freqs.size(); ++i)
            db[i] += freqs[i] < sr * 0.5 ? (float) eq::magnitudeDb (c, freqs[i], sr) : -120.0f;
    }
    out.push_back (std::move (db));
}

inline const std::vector<RackControl>& controls()
{
    static const std::vector<RackControl> c = { { "b2_gain", "" }, { "b3_gain", "" }, { "b4_gain", "" }, { "b5_gain", "" }, { "b6_gain", "" }, { "b7_gain", "" }, { "output", "AUSGANG" } };
    return c;
}
} // namespace kb::rackeq
