#include "DrumsRack.h"
#include "RackEq.h"

#include "../Modules/EQ/PluginProcessor.h"
#include "../Modules/Bus/PluginProcessor.h"
#include "../Modules/Samt/PluginProcessor.h"

const std::vector<kb::RackControl>& DrumsRackModel::controls (int item)
{
    static const std::vector<kb::RackControl> band = {
        { "input", "EINGANG" }, { "output", "AUSGANG" }, { "speed", "GESCHWINDIGKEIT", "", "", 136 }, { "bias", "BIAS" }, { "wow", "WOW" }, { "flutter", "FLUTTER" },
        { "hiss", "RAUSCHEN" }, { "autogain", "AUTO-GAIN" } };
    static const std::vector<kb::RackControl> bus = {
        { "threshold", "THRESHOLD" }, { "ratio", "RATIO", "", "", 88 }, { "attack", "ATTACK", "", "", 96 }, { "release", "RELEASE", "", "", 96 },
        { "scfilter", "SC-FILTER", "", "", 96 }, { "makeup", "MAKEUP" }, { "mix", "MIX" } };
    static const std::vector<kb::RackControl> samt = { { "amount", "ST\xc3\x84RKE" }, { "sharp", "FEINHEIT" }, { "lo", "VON" }, { "hi", "BIS" }, { "speed", "TEMPO" }, { "max", "H\xc3\x96" "CHSTENS" }, { "mix", "MIX" }, { "delta", "ABH\xc3\x96REN", "DIFFERENZ", "NORMAL", 124 } };
    static const std::vector<kb::RackControl> platte = {
        { "decay", "NACHHALL" }, { "mix", "MIX" }, { "predelay", "PRE-DELAY" }, { "damping", "D\xc3\x84MPFUNG" }, { "lowcut", "LOW CUT" }, { "width", "BREITE" }, { "modulation", "MODULATION" } };
    switch (item)
    {
        case 0:  return band;
        case 1:  return kb::rackeq::controls();
        case 2:  return samt;
        case 3:  return bus;
        default: return platte;
    }
}

std::vector<float> DrumsRackModel::reductions (int item)
{
    if (item == busItem)
        if (auto* b = dynamic_cast<BusAudioProcessor*> (&module (item)))
            return { std::abs (b->grDb.load()) };
    if (item == samtItem)
        if (auto* s = dynamic_cast<SamtAudioProcessor*> (&module (item)))
            return { s->reductionDb.load() };
    return {};
}

bool DrumsRackModel::controlState (int item, const juce::String& id, juce::String& label)
{
    return item != eqItem || kb::rackeq::controlState (dynamic_cast<KlangbildAudioProcessor&> (module (item)), id, label);
}

void DrumsRackModel::curves (int item, const std::vector<double>& freqs, std::vector<std::vector<float>>& db)
{
    kb::rackeq::curve (dynamic_cast<KlangbildAudioProcessor&> (module (item)), freqs, db);
}

double DrumsRackModel::stateHash (int item) { return kb::rackeq::stateHash (dynamic_cast<KlangbildAudioProcessor&> (module (item))); }
