#include "PluginEditor.h"

using namespace vintage;
using kb::u8;

SamtAudioProcessorEditor::SamtAudioProcessorEditor (SamtAudioProcessor& p)
    : PanelEditor (p, "SAMT", u8 ("RESONANZ-GL\xc3\x84TTER \xc2\xb7 FINDET SCHRILLE UND DR\xc3\x96HNENDE STELLEN \xc2\xb7 SENKT NUR AB, WAS HERAUSSTICHT"), "KB-71", kb::PanelLook::lacquer), proc (p)
{
    leftKnob  = &addKnob ("amount", u8 ("ST\xc3\x84RKE"), true, "0|1|2|3|4|5|6|7|8|9|10");
    rightKnob = &addKnob ("sharp", "FEINHEIT", true, "BREIT||||||||||SCHMAL");
    lo    = &addKnob ("lo", "VON", false, "60||700||6K");
    hi    = &addKnob ("hi", "BIS", false, "1K||5K||18K");
    speed = &addKnob ("speed", "TEMPO", false, u8 ("TR\xc3\x84GE||||FLINK"));
    maxDb = &addKnob ("max", u8 ("H\xc3\x96" "CHSTENS"), false, "2||13||24");
    mix   = &addKnob ("mix", "MISCHUNG", false, "0||||MAX");
    out   = &addKnob ("out", "AUSGANG", false, "-12|-6|0|+6|+12");
    addSwitch (delta, "delta", u8 ("ABH\xc3\x96REN"), "NUR ABGESENKTES", "NORMAL", lampRed);
    start (view);
}

void SamtAudioProcessorEditor::layout (juce::Rectangle<int> in, int y)
{
    placeSmallKnobs ({ lo, hi, speed, maxDb, mix, out }, in.getX() - 6, y, 112);
    const int x = in.getX() + 716, right = in.getRight();
    placeTitled (delta, { x, y + 22, 240, 40 });
    placePilot ({ x, y + 86, right - x, 34 });
}

void SamtAudioProcessorEditor::tick()
{
    view.update();
    const float r = proc.reductionDb.load();
    const auto t = proc.value ("delta") > 0.5f ? u8 ("DU H\xc3\x96RST NUR, WAS HERAUSGENOMMEN WIRD")
                 : r > 0.3f ? u8 ("ST\xc3\x84RKSTE ABSENKUNG \xe2\x88\x92") + juce::String (r, 1) + " dB" : juce::String ("NICHTS STICHT HERAUS");
    if (caption.getText() != t) caption.setText (t, juce::dontSendNotification);
}

void SamtAudioProcessorEditor::SpectrumWindow::update()
{
    for (size_t i = 0; i < in.size(); ++i)
    {
        const float v = proc.shownIn[i].load (std::memory_order_relaxed);
        in[i] += (v - in[i]) * (v > in[i] ? 0.5f : 0.15f);
        red[i] += (proc.shownRed[i].load (std::memory_order_relaxed) - red[i]) * 0.5f;
    }
    repaint();
}

void SamtAudioProcessorEditor::SpectrumWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23201b), 0, b.getY(), juce::Colour (0xff121110), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    const auto a = b.reduced (12.0f, 8.0f).withTrimmedBottom (16.0f);
    auto xFor = [&a] (double hz) { return a.getX() + a.getWidth() * (float) (std::log (hz / 60.0) / std::log (300.0)); };
    // Arbeitsbereich
    const float x0 = xFor (proc.value ("lo")), x1 = xFor (juce::jmax (proc.value ("lo") * 1.2f, proc.value ("hi")));
    g.setColour (juce::Colour (0xffe9a04a).withAlpha (0.07f));
    g.fillRect (juce::Rectangle<float> (x0, a.getY(), x1 - x0, a.getHeight()));
    g.setFont (lnf.labelFont (10.0f, 0.08f));
    for (auto [hz, txt] : { std::pair { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1K" }, { 2000.0, "2K" }, { 5000.0, "5K" }, { 10000.0, "10K" } })
    {
        const float x = xFor (hz);
        g.setColour (cream.withAlpha (0.10f)); g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
        g.setColour (cream.withAlpha (0.55f)); g.drawText (txt, juce::Rectangle<float> (x - 20, a.getBottom() + 2, 40, 13), juce::Justification::centred);
    }
    juce::Path spec, cut;
    const int N = (int) in.size();
    for (int i = 0; i < N; ++i)
    {
        const float x = a.getX() + a.getWidth() * (float) i / (float) (N - 1);
        // 3 dB je Oktave aufgerichtet, damit Musik ungefähr waagerecht liegt
        const float tilt = 3.0f * (float) std::log2 (samt::Smoother::displayHz (i) / 1000.0);
        const float y = a.getBottom() - a.getHeight() * juce::jlimit (0.0f, 1.0f, (in[(size_t) i] + tilt + 92.0f) / 80.0f);
        const float c = a.getY() + a.getHeight() * juce::jlimit (0.0f, 1.0f, red[(size_t) i] / 24.0f);
        if (i == 0) { spec.startNewSubPath (x, y); cut.startNewSubPath (x, c); } else { spec.lineTo (x, y); cut.lineTo (x, c); }
    }
    auto fill = spec; fill.lineTo (a.getBottomRight()); fill.lineTo (a.getBottomLeft()); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (cream.withAlpha (0.22f), 0, a.getY(), cream.withAlpha (0.04f), 0, a.getBottom(), false));
    g.fillPath (fill);
    g.setColour (cream.withAlpha (0.55f)); g.strokePath (spec, juce::PathStrokeType (1.3f));
    auto cf = cut; cf.lineTo (a.getTopRight()); cf.lineTo (a.getTopLeft()); cf.closeSubPath();
    g.setColour (lampRed.withAlpha (0.40f)); g.fillPath (cf);
    g.setColour (lampRed.withAlpha (0.95f)); g.strokePath (cut, juce::PathStrokeType (1.8f));
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
