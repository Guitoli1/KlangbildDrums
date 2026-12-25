#include "PanelEditor.h"

using namespace vintage;

namespace kb
{
namespace
{
const juce::Colour silk { 0xfff2eee4 };          // weißer Siebdruck
#ifdef KB_PANEL_COLOUR
const juce::Colour lacquer { (juce::uint32) KB_PANEL_COLOUR };
#else
const juce::Colour lacquer { 0xff5f7487 };       // Blaugrau (Mischen)
#endif
}

void PanelLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider& slider)
{
    if (look == PanelLook::cream) { VintageLookAndFeel::drawRotarySlider (g, x, y, w, h, pos, startAngle, endAngle, slider); return; }

    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = b.getCentre();
    const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f, knobR = juce::jmax (16.0f, R - 21.0f), angle = startAngle + pos * (endAngle - startAngle);
    const auto steps = juce::StringArray::fromTokens (slider.getProperties()["stepLabels"].toString(), "|", "");
    g.setColour (silk);
    for (int i = 0; i < steps.size() && steps.size() > 1; ++i)
    {
        const float a = startAngle + (float) i / (float) (steps.size() - 1) * (endAngle - startAngle);
        g.drawLine ({ c.getPointOnCircumference (knobR + 4.0f, a), c.getPointOnCircumference (knobR + 9.0f, a) }, 1.5f);
        if (steps[i].isEmpty()) continue;
        g.setFont (labelFont (10.0f, 0.02f));
        g.drawText (steps[i], juce::Rectangle<float> (48.0f, 13.0f).withCentre (c.getPointOnCircumference (knobR + 16.0f, a)), juce::Justification::centred);
    }
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (c.translated (2.5f, 4.0f)));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3836), c.x, c.y - knobR, juce::Colour (0xff0c0b0a), c.x, c.y + knobR, false));
    g.fillEllipse (juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    for (int k = 0; k < 48; ++k)
    {
        const float a = (float) k / 48.0f * juce::MathConstants<float>::twoPi;
        g.drawLine ({ c.getPointOnCircumference (knobR * 0.86f, a), c.getPointOnCircumference (knobR - 0.5f, a) }, 1.2f);
    }
    const float capR = knobR * 0.74f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4744), c.x - capR * 0.5f, c.y - capR, juce::Colour (0xff161514), c.x + capR * 0.4f, c.y + capR, false));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillEllipse (juce::Rectangle<float> (capR * 1.1f, capR * 0.55f).withCentre (c.translated (-capR * 0.2f, -capR * 0.5f)));
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c), 1.0f);
    g.setColour (juce::Colour (0xfff5f1e6));
    g.drawLine ({ c.getPointOnCircumference (capR * 0.25f, angle), c.getPointOnCircumference (knobR - 1.5f, angle) }, knobR > 40.0f ? 3.0f : 2.4f);
}

PanelEditor::PanelEditor (PluginBase& p, juce::String deviceName, juce::String subtitle, juce::String model, PanelLook l)
    : AudioProcessorEditor (&p), base (p), look (l), lnf (l), device (std::move (deviceName)), sub (std::move (subtitle)), modelTag (std::move (model))
{
    setLookAndFeel (&lnf);
    presetBox.getProperties().set ("plate", look == PanelLook::cream);
    for (int i = 0; i < base.getNumPrograms(); ++i)
        presetBox.addItem (base.getProgramName (i), i + 1);
    presetBox.setSelectedId (base.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { base.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);
    caption.setJustificationType (juce::Justification::centred);
    caption.setFont (lnf.labelFont (15.0f, 0.15f));
    caption.setColour (juce::Label::textColourId, look == PanelLook::cream ? ink : silk);
    caption.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (caption);
}

PanelEditor::~PanelEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PanelEditor::start (juce::Component& w)
{
    window = &w;
    w.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (w);
    setSize (1180, 660);
    startTimerHz (30);
}

PanelEditor::Knob& PanelEditor::addKnob (const juce::String& paramID, const juce::String& name, bool big, const juce::String& stepLabels)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->big = big;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k->slider.setPopupDisplayEnabled (true, true, this);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k->slider.setMouseDragSensitivity (big ? 320 : 220);
    k->slider.getProperties().set ("stepLabels", stepLabels);
    addAndMakeVisible (k->slider);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (base.apvts, paramID, k->slider);
    if (auto* rp = base.apvts.getParameter (paramID))
        k->slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
    knobs.push_back (std::move (k));
    return *knobs.back();
}

void PanelEditor::addSwitch (juce::ToggleButton& b, const juce::String& paramID, const juce::String& title, const juce::String& onText,
                             const juce::String& offText, juce::Colour lampColour)
{
    b.setButtonText ("x");
    b.getProperties().set ("onText", onText);
    b.getProperties().set ("offText", offText);
    b.getProperties().set ("lamp", (int) lampColour.getARGB());
    if (look == PanelLook::lacquer) b.setColour (juce::ToggleButton::textColourId, silk);
    addAndMakeVisible (b);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (base.apvts, paramID, b));
    titles.push_back ({ &b, title });
}

void PanelEditor::addChoice (juce::ComboBox& b, const juce::String& paramID, const juce::String& title)
{
    b.getProperties().set ("plate", look == PanelLook::cream);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (base.apvts.getParameter (paramID)))
        b.addItemList (c->choices, 1);
    addAndMakeVisible (b);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (base.apvts, paramID, b));
    titles.push_back ({ &b, title });
}

void PanelEditor::placeSmallKnobs (std::initializer_list<Knob*> row, int x, int y, int cell)
{
    constexpr int kw = 104, kh = 108;
    int i = 0;
    for (auto* k : row) { k->slider.setBounds (x + i * cell + (cell - kw) / 2, y, kw, kh); ++i; }
}

void PanelEditor::placeTitled (juce::Component& c, juce::Rectangle<int> r) { c.setBounds (r); }

void PanelEditor::timerCallback()
{
    if (presetBox.getSelectedId() != base.getCurrentProgram() + 1)
        presetBox.setSelectedId (base.getCurrentProgram() + 1, juce::dontSendNotification);
    tick();
}

void PanelEditor::renderTextures()
{
    tolexImage = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false);
    {
        juce::Image::BitmapData data (tolexImage, juce::Image::BitmapData::writeOnly);
        juce::Random rnd (11);
        for (int y = 0; y < tolexImage.getHeight(); ++y)
            for (int x = 0; x < tolexImage.getWidth(); ++x)
            {
                const int weave = ((x + y) % 4 == 0 || (x - y + 4096) % 4 == 0) ? -5 : 0;
                const int n = rnd.nextInt (13) - 6 + weave;
                data.setPixelColour (x, y, juce::Colour ((juce::uint8) juce::jlimit (0, 255, 34 + n),
                                                         (juce::uint8) juce::jlimit (0, 255, 28 + n),
                                                         (juce::uint8) juce::jlimit (0, 255, 24 + n)));
            }
    }
    if (faceplate.isEmpty())
        return;
    faceplateImage = juce::Image (juce::Image::ARGB, faceplate.getWidth(), faceplate.getHeight(), true);
    juce::Graphics g (faceplateImage);
    const auto r = faceplateImage.getBounds().toFloat();
    if (look == PanelLook::lacquer)
    {
        // Hammerschlaglack
        g.setGradientFill (juce::ColourGradient (lacquer.brighter (0.12f), 0, 0, lacquer.darker (0.18f), 0, r.getHeight(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.reduceClipRegion (faceplateImage.getBounds().reduced (2));
        juce::Random spots (9);
        for (int i = 0; i < faceplate.getWidth() * faceplate.getHeight() / 70; ++i)
        {
            const float q = 1.5f + spots.nextFloat() * 4.0f, px = spots.nextFloat() * r.getWidth(), py = spots.nextFloat() * r.getHeight();
            g.setColour ((spots.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.012f + spots.nextFloat() * 0.02f));
            g.fillEllipse (px - q, py - q, 2 * q, 2 * q);
        }
        return;
    }
    g.setGradientFill (juce::ColourGradient (cream.brighter (0.06f), 0, 0, creamDark, 0, r.getHeight(), false));
    g.fillRoundedRectangle (r, 6.0f);
    juce::Random rnd (5);
    for (int y = 0; y < faceplate.getHeight(); ++y)
    {
        g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colour (0xff6b5534)).withAlpha (0.015f + rnd.nextFloat() * 0.035f));
        g.drawHorizontalLine (y, 0.0f, r.getWidth());
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                                             juce::Colour (0x30694a1c), 0, 0, true));
    g.fillRoundedRectangle (r, 6.0f);
}

void PanelEditor::engrave (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                             juce::Font f, juce::Justification j)
{
    g.setFont (f);
    if (look == PanelLook::lacquer)
    {
        g.setColour (silk);
        g.drawFittedText (text, r.toNearestInt(), j, 2, 1.0f);
        return;
    }
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawFittedText (text, r.translated (0.0f, 1.0f).toNearestInt(), j, 2, 1.0f);
    g.setColour (ink);
    g.drawFittedText (text, r.toNearestInt(), j, 2, 1.0f);
}

void PanelEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (tolexImage, 0, 0);

    const auto scriptF = lnf.scriptFont (64.0f);
    const auto logoArea = juce::Rectangle<float> (40.0f, 8.0f, 400.0f, 84.0f);
    g.setFont (scriptF);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText ("Klangbild", logoArea.translated (2.0f, 3.0f), juce::Justification::centredLeft);
    g.setColour (logo);
    g.drawText ("Klangbild", logoArea, juce::Justification::centredLeft);
    const float sw = (float) juce::GlyphArrangement::getStringWidthInt (scriptF, "Klangbild");
    g.setColour (gold);
    g.setFont (lnf.labelFont (26.0f, 0.35f));
    g.drawText (device, juce::Rectangle<float> (logoArea.getX() + sw + 14.0f, logoArea.getY() + 30.0f, 260.0f, 40.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f));
    g.setFont (lnf.labelFont (12.0f, 0.3f));
    g.drawText (sub, juce::Rectangle<float> (44.0f, 90.0f, 900.0f, 16.0f), juce::Justification::centredLeft);
    const auto pa = presetArea.toFloat();
    g.setColour (logo.withAlpha (0.6f));
    g.setFont (lnf.labelFont (10.0f, 0.3f));
    g.drawText ("PROGRAMM", pa.withY (pa.getY() - 15.0f).withHeight (13.0f), juce::Justification::centredLeft);

    // Frontplatte
    const auto fp = faceplate.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (fp.expanded (4.0f).translated (0, 2.0f), 9.0f);
    const auto edge = look == PanelLook::cream ? gold : lacquer.darker (0.5f);
    g.setGradientFill (juce::ColourGradient (edge.brighter (0.3f), 0, fp.getY(), edge.darker (0.6f), 0, fp.getBottom(), false));
    g.fillRoundedRectangle (fp.expanded (3.0f), 8.0f);
    g.drawImageAt (faceplateImage, faceplate.getX(), faceplate.getY());
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (fp, 6.0f, 1.0f);
    for (auto [x, y, a] : { std::tuple { fp.getX() + 12.0f, fp.getY() + 12.0f, 0.4f }, std::tuple { fp.getRight() - 12.0f, fp.getY() + 12.0f, 1.3f },
                            std::tuple { fp.getX() + 12.0f, fp.getBottom() - 12.0f, 2.2f }, std::tuple { fp.getRight() - 12.0f, fp.getBottom() - 12.0f, 0.9f } })
        VintageLookAndFeel::drawScrew (g, { x, y }, 5.0f, a);

    // Rahmen um das Lampenfenster
    const auto lb = bezel.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (lb.translated (2.0f, 3.0f), 12.0f);
    if (look == PanelLook::cream) g.setGradientFill (juce::ColourGradient (gold.brighter (0.25f), 0, lb.getY(), gold.darker (0.55f), 0, lb.getBottom(), false));
    else g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2a28), 0, lb.getY(), juce::Colour (0xff121110), 0, lb.getBottom(), false));
    g.fillRoundedRectangle (lb, 12.0f);
    for (auto pt : { lb.getTopLeft().translated (11, 11), lb.getTopRight().translated (-11, 11),
                     lb.getBottomLeft().translated (11, -11), lb.getBottomRight().translated (-11, -11) })
        VintageLookAndFeel::drawScrew (g, pt, 4.0f, pt.x * 0.013f);

    // Trennlinie
    const auto dv = divider.toFloat();
    g.setColour (juce::Colours::white.withAlpha (look == PanelLook::cream ? 0.5f : 0.25f));
    g.drawHorizontalLine ((int) dv.getY() + 1, dv.getX(), dv.getRight());
    g.setColour (ink.withAlpha (0.45f));
    g.drawHorizontalLine ((int) dv.getY(), dv.getX(), dv.getRight());

    for (auto& k : knobs)
    {
        const auto sb = k->slider.getBounds().toFloat();
        engrave (g, k->name, { sb.getX() - 20.0f, sb.getBottom() - 4.0f, sb.getWidth() + 40.0f, k->big ? 24.0f : 18.0f },
                 lnf.labelFont (k->big ? 18.0f : 13.0f, k->big ? 0.2f : 0.12f), juce::Justification::centred);
    }
    for (auto& t : titles)
    {
        const auto cb = t.comp->getBounds().toFloat();
        engrave (g, t.text, { cb.getX(), cb.getY() - 18.0f, 200.0f, 16.0f }, lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    }

    const auto pl = pilotArea.toFloat();
    VintageLookAndFeel::drawJewel (g, juce::Rectangle<float> (28.0f, 28.0f).withCentre ({ pl.getX() + 16.0f, pl.getCentreY() }), lampRed, true);
    engrave (g, "BETRIEB", { pl.getX() + 36.0f, pl.getCentreY() - 8.0f, 80.0f, 16.0f }, lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    const auto tag = juce::Rectangle<float> (120.0f, 24.0f).withCentre ({ pl.getRight() - 60.0f, pl.getCentreY() });
    g.setColour (ink.withAlpha (0.85f));
    g.fillRoundedRectangle (tag, 3.0f);
    g.setColour (gold);
    g.setFont (lnf.labelFont (11.0f, 0.2f));
    g.drawText ("MODELL " + modelTag, tag, juce::Justification::centred);
}

void PanelEditor::resized()
{
    presetArea = { 44, 128, 340, 32 };
    presetBox.setBounds (presetArea);
    faceplate = { 24, 178, getWidth() - 48, getHeight() - 202 };
    const auto in = faceplate.reduced (34, 22);
    if (leftKnob != nullptr)  leftKnob->slider.setBounds (in.getX() + 10, in.getY() + 10, 230, 210);
    if (rightKnob != nullptr) rightKnob->slider.setBounds (in.getRight() - 240, in.getY() + 10, 230, 210);
    bezel = juce::Rectangle<int> (540, 214).withCentre ({ in.getCentreX(), in.getY() + 113 });
    if (window != nullptr) window->setBounds (bezel.reduced (16).withTrimmedBottom (24));
    caption.setBounds (bezel.getX() + 16, bezel.getBottom() - 36, bezel.getWidth() - 32, 22);
    divider = { in.getX() + 10, in.getY() + 246, in.getWidth() - 20, 2 };
    layout (in, in.getY() + 262);
    renderTextures();
}
} // namespace kb
