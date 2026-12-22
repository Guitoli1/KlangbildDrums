#include "RackView.h"

using namespace vintage;

namespace kb
{
namespace
{
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
const juce::Colour reductionBlue { 0xff7db8e8 };

juce::RangedAudioParameter* findParam (juce::AudioProcessor& p, const juce::String& id)
{
    for (auto* q : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q))
            if (r->paramID == id)
                return r;
    return nullptr;
}

juce::Colour levelColour (float frac) { return frac > 0.95f ? lampRed : (frac > 0.8f ? lampAmber : lampGreen); }
float levelFraction (float db) { return juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f); }
constexpr float reductionRange = 18.0f;
}

RackTheme RackTheme::cream() { return { vintage::cream.brighter (0.06f), creamDark, ink, gold.darker (0.5f), false }; }
RackTheme RackTheme::lacquer (juce::Colour base) { return { base.brighter (0.14f), base.darker (0.16f), juce::Colour (0xfff2eee4), juce::Colours::black.withAlpha (0.7f), true }; }

void RackLevels::update (RackModel& m, std::atomic<float>& inputPeak, std::atomic<float>* itemPeaks, float dt)
{
    // schneller Anstieg, 26 dB pro Sekunde Rücklauf
    auto follow = [dt] (float& shown, float peak)
    {
        shown = juce::jmax (juce::Decibels::gainToDecibels (peak, -100.0f), shown - 26.0f * dt);
    };
    follow (inputDb, inputPeak.exchange (0.0f));
    for (int i = 0; i < (int) outDb.size(); ++i)
    {
        follow (outDb[(size_t) i], itemPeaks[i].exchange (0.0f));
        const auto r = m.reductions (i);
        reduction[(size_t) i] = r.empty() ? -1.0f : *std::max_element (r.begin(), r.end());
    }
}

//==============================================================================
void TileMeter::set (float db, float reductionDb, bool active)
{
    const int w = juce::jmax (1, getWidth());
    const int l = active ? juce::roundToInt (levelFraction (db) * (float) w) : 0;
    const int r = active && reductionDb >= 0.0f ? juce::roundToInt (juce::jlimit (0.0f, 1.0f, reductionDb / reductionRange) * (float) w) : (reductionDb >= 0.0f ? 0 : -1);
    if (l == lit && r == red && active == on)
        return;
    lit = l; red = r; on = active;
    repaint();
}

void TileMeter::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto bar = b.withTop (b.getBottom() - 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRect (bar);
    const float w = bar.getWidth();
    for (auto [from, to] : { std::pair { 0.0f, 0.8f }, { 0.8f, 0.95f }, { 0.95f, 1.0f } })
    {
        const float x0 = from * w, x1 = juce::jmin (to * w, (float) lit);
        if (x1 <= x0) break;
        g.setColour (levelColour (to - 0.001f));
        g.fillRect (bar.getX() + x0, bar.getY() + 0.5f, x1 - x0, bar.getHeight() - 1.0f);
    }
    if (red >= 0)   // Pegelreduktion wächst von rechts
    {
        const auto rb = b.withHeight (3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (rb);
        g.setColour (reductionBlue);
        g.fillRect (rb.withTrimmedLeft (w - (float) red));
    }
}

//==============================================================================
class RackView::Strip : public juce::Component
{
public:
    Strip (RackModel& m, VintageLookAndFeel& l, const RackTheme& t, int itemIndex, std::function<void (int)> open)
        : model (m), lnf (l), theme (t), item (itemIndex), type (m.variant (itemIndex)), module (m.module (itemIndex))
    {
        nameKey.setButtonText (model.title (item));
        nameKey.getProperties().set ("noLamp", true);
        nameKey.setColour (juce::TextButton::buttonOnColourId, gold);
        nameKey.setTooltip (u8 ("Modul gro\xc3\x9f \xc3\xb6" "ffnen"));
        nameKey.onClick = [open, itemIndex] { open (itemIndex); };
        addAndMakeVisible (nameKey);

        power.setButtonText ("x");
        power.getProperties().set ("lamp", (int) lampRed.getARGB());
        power.setColour (juce::ToggleButton::textColourId, logo);
        addAndMakeVisible (power);
        if (auto* onParam = model.onParam (item))
            powerAttachment = std::make_unique<juce::ButtonParameterAttachment> (*onParam, power);

        if (module.getNumPrograms() > 1)
        {
            for (int i = 0; i < module.getNumPrograms(); ++i)
                programs.addItem (module.getProgramName (i), i + 1);
            programs.setSelectedId (module.getCurrentProgram() + 1, juce::dontSendNotification);
            programs.onChange = [this] { module.setCurrentProgram (programs.getSelectedId() - 1); };
            programs.setTooltip ("Programm");
            addAndMakeVisible (programs);
        }

        for (const auto& c : model.controls (item))
            addControl (c);
        innerOn = findParam (module, "on");
        curve = model.hasCurve (item);
        readouts = model.readouts (item);
        refreshTexts();
        refreshStates (true);
    }

    int getItem() const { return item; }
    int getType() const { return type; }

    void setHighlighted (bool b) { if (b != highlighted) { highlighted = b; repaint(); } }
    void setWheelEnabled (bool b) { for (auto& c : controls) if (c->slider != nullptr) c->slider->setScrollWheelEnabled (b); }

    void update (float inDb, float outDb, bool active)
    {
        auto red = model.reductions (item);
        for (auto& r : red) r = active ? juce::jlimit (0.0f, reductionRange, r) : 0.0f;
        const int w = juce::jmax (1, meterBar (0).getWidth());
        std::vector<int> now { juce::roundToInt (levelFraction (inDb) * (float) w), juce::roundToInt (levelFraction (outDb) * (float) w) };
        for (auto r : red) now.push_back (juce::roundToInt (r * 10.0f));
        if (now != meterState)
        {
            meterState = std::move (now);
            repaint (meterArea);
        }
        refreshStates (false);
        if (! readouts.empty() && slowTick % 3 == 0)
        {
            auto r = model.readouts (item);
            if (r != readouts) { readouts = std::move (r); repaint (displayArea); }
        }
        if (++slowTick >= 15) { slowTick = 0; refreshTexts(); }
    }

    void resized() override
    {
        const int H = getHeight(), W = getWidth();
        const bool low = H < 92;
        const int ky = low ? 6 : 12;
        nameKey.setBounds (12, ky, 96, low ? 28 : 34);
        power.setBounds (114, ky + (low ? 0 : 2), 78, low ? 27 : 30);
        lowerLeft = { 12, nameKey.getBottom() + (low ? 5 : 11), plateW - 20, low ? 24 : 26 };
        programs.setBounds (lowerLeft);
        meterArea = { W - meterW - 14, 8, meterW, H - 16 };

        // Bedienelemente gleichmäßig zwischen Namensschild und Anzeige verteilen
        juce::Rectangle<int> mid (plateW + 10, 0, meterArea.getX() - plateW - 20, H);
        int need = 0;
        for (auto& c : controls) need += c->width();
        if (curve || ! readouts.empty())
        {
            const int wish = curve ? 230 : (int) readouts.size() * 92;
            displayArea = mid.removeFromLeft (juce::jlimit (juce::jmin (140, wish), wish, mid.getWidth() - juce::roundToInt (0.9f * (float) need))).reduced (6, 9);
            mid.removeFromLeft (4);
        }
        const float stretch = juce::jlimit (0.8f, 1.12f, (float) mid.getWidth() / (float) juce::jmax (1, need));
        float x = (float) mid.getX();
        const int labelY = low ? 4 : 8, labelH = 13;
        for (auto& c : controls)
        {
            const float cw = (float) c->width() * stretch;
            const juce::Rectangle<int> cell ((int) x, 0, (int) cw, H);
            c->label = cell.withY (labelY).withHeight (labelH);
            const int top = labelY + labelH;
            if (c->slider != nullptr)
            {
                c->slider->setBounds (cell.withTop (top - 2).withBottom (H - (low ? 3 : 6)).withSizeKeepingCentre (juce::jmin (84, cell.getWidth()), H - (low ? 3 : 6) - top + 2));   // einheitliche Knopfgröße
                c->value = c->slider->getBounds().removeFromBottom (16);
            }
            else if (c->box != nullptr)
                c->box->setBounds (cell.reduced (4, 0).withY (juce::jmax (top + 4, (H - 28) / 2)).withHeight (28));
            else if (c->toggle != nullptr)
                c->toggle->setBounds (cell.withTrimmedLeft (4).withY (juce::jmax (top + 2, (H - 34) / 2)).withHeight (34));
            x += cw;
        }
        renderBackground();
    }

    void paint (juce::Graphics& g) override
    {
        g.drawImage (background, getLocalBounds().toFloat());

        // Geladene Profile / Boxen statt Programm-Menü
        if (names[0].isNotEmpty() || names[1].isNotEmpty())
        {
            g.setFont (lnf.labelFontRegular (12.0f));
            const auto r = lowerLeft.toFloat();
            for (int i = 0; i < 2; ++i)
            {
                g.setColour (names[(size_t) i].endsWith (u8 ("\xe2\x80\x93")) ? logo.withAlpha (0.4f) : logo.withAlpha (0.9f));
                g.drawFittedText (names[(size_t) i], r.withHeight (14.0f).translated (0.0f, (float) i * 14.0f - 1.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            }
        }

        for (auto& c : controls)
        {
            const float a = c->dimmed ? 0.45f : 1.0f;
            g.setColour (theme.text.withAlpha (a));
            g.setFont (lnf.labelFont (10.5f, 0.08f));
            g.drawFittedText (c->labelText, c->label, juce::Justification::centred, 1, 0.75f);
            if (c->slider != nullptr)
            {
                if (theme.dark)      // dunkler Lack: feine Skala rund um den Knopf, damit er sich abhebt
                {
                    auto k = c->slider->getBounds().toFloat().withTrimmedBottom (16.0f);
                    const float r = juce::jmin (k.getWidth(), k.getHeight()) * 0.5f - 6.0f;
                    g.setColour (theme.text.withAlpha (0.7f * a));
                    for (int t = 0; t <= 10; ++t)
                    {
                        const float an = juce::MathConstants<float>::pi * (1.2f + 0.16f * (float) t);
                        g.drawLine ({ k.getCentre().getPointOnCircumference (r + 2.0f, an), k.getCentre().getPointOnCircumference (r + (t % 5 == 0 ? 6.0f : 4.5f), an) }, 1.1f);
                    }
                }
                g.setFont (lnf.labelFontRegular (12.0f));
                g.setColour (theme.text.withAlpha (0.8f * a));
                const auto instead = c->dimmed ? model.dimmedText (item, c->id) : juce::String();
                g.drawFittedText (instead.isNotEmpty() ? instead : c->slider->getTextFromValue (c->slider->getValue()), c->value, juce::Justification::centred, 1, 0.8f);
            }
        }
        if (curve) paintCurve (g);
        else if (! readouts.empty()) paintReadouts (g);
        paintMeters (g);

        if (highlighted)
        {
            g.setColour (gold.brighter (0.4f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f, 2.0f);
        }
    }

private:
    struct Ctl
    {
        juce::String id, labelText, baseLabel;
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> box;
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<juce::SliderParameterAttachment> sa;
        std::unique_ptr<juce::ComboBoxParameterAttachment> ca;
        std::unique_ptr<juce::ButtonParameterAttachment> ba;
        juce::Rectangle<int> label, value;
        bool dimmed = false;
        int wide = 0;
        juce::Component* component() const { return slider != nullptr ? (juce::Component*) slider.get() : (box != nullptr ? (juce::Component*) box.get() : toggle.get()); }
        int width() const { return wide > 0 ? wide : (slider != nullptr ? 88 : (box != nullptr ? 118 : 104)); }
    };

    void addControl (const RackControl& d)
    {
        auto* p = findParam (module, d.id);
        jassert (p != nullptr);
        if (p == nullptr) return;
        auto c = std::make_unique<Ctl>();
        c->id = d.id;
        c->baseLabel = c->labelText = u8 (d.label);
        c->wide = d.width;
        c->param = p;
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr)
        {
            c->toggle = std::make_unique<juce::ToggleButton> ("x");
            c->toggle->getProperties().set ("onText", d.on);
            c->toggle->getProperties().set ("offText", d.off);
            c->toggle->getProperties().set ("lamp", (int) lampAmber.getARGB());
            c->toggle->setColour (juce::ToggleButton::textColourId, theme.text);
            c->ba = std::make_unique<juce::ButtonParameterAttachment> (*p, *c->toggle);
            addAndMakeVisible (*c->toggle);
        }
        else if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
        {
            c->box = std::make_unique<juce::ComboBox>();
            c->box->addItemList (choice->choices, 1);
            c->ca = std::make_unique<juce::ComboBoxParameterAttachment> (*p, *c->box);
            addAndMakeVisible (*c->box);
        }
        else
        {
            c->slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
            c->slider->setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
            c->slider->getProperties().set ("noScale", true);
            c->sa = std::make_unique<juce::SliderParameterAttachment> (*p, *c->slider);
            c->slider->setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
            c->slider->setTooltip (p->getName (64));
            auto* raw = c.get();
            c->slider->onValueChange = [this, raw] { repaint (raw->value); };
            addAndMakeVisible (*c->slider);
        }
        controls.push_back (std::move (c));
    }

    // Was sich ohne eigenes Ereignis ändert: Programmwahl, geladene Dateien
    void refreshTexts()
    {
        if (programs.isVisible() && programs.getSelectedId() != module.getCurrentProgram() + 1 && ! programs.isPopupActive())
            programs.setSelectedId (module.getCurrentProgram() + 1, juce::dontSendNotification);

        auto n = model.info (item);
        if (n != names) { names = n; repaint (lowerLeft.expanded (2)); }
    }

    // Regler, die gerade nicht wirken (Tempo im Takt, Band aus …), abblenden; Kurve neu zeichnen, wenn nötig
    void refreshStates (bool force)
    {
        bool changed = force;
        for (auto& c : controls)
        {
            auto label = c->baseLabel;
            const bool active = model.controlState (item, c->id, label);
            if (! force && active != c->dimmed && label == c->labelText) continue;
            c->dimmed = ! active;
            c->labelText = label;
            if (auto* comp = c->component())
                comp->setAlpha (active ? 1.0f : 0.45f);
            changed = true;
        }
        const bool off = innerOn != nullptr && innerOn->getValue() < 0.5f;
        const double h = curve ? model.stateHash (item) : 0.0;
        if (off != innerOff || ! juce::exactlyEqual (h, hash)) { innerOff = off; hash = h; changed = true; }
        if (changed) repaint();
    }

    void paintCurve (juce::Graphics& g)
    {
        const auto r = displayArea.toFloat();
        g.setColour (juce::Colour (0xff17130f));
        g.fillRoundedRectangle (r, 4.0f);
        const auto p = r.reduced (4.0f, 5.0f);
        g.setColour (logo.withAlpha (0.12f));
        for (double f : { 100.0, 1000.0, 10000.0 })
            g.drawVerticalLine ((int) (p.getX() + p.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0))), p.getY(), p.getBottom());
        g.setColour (logo.withAlpha (0.25f));
        g.drawHorizontalLine ((int) p.getCentreY(), p.getX(), p.getRight());

        std::vector<double> freqs;
        for (float x = 0.0f; x <= p.getWidth(); x += 2.0f)
            freqs.push_back (20.0 * std::pow (1000.0, (double) (x / p.getWidth())));
        std::vector<std::vector<float>> lines;
        model.curves (item, freqs, lines);
        for (size_t k = lines.size(); k-- > 0;)
        {
            juce::Path path;
            for (size_t i = 0; i < freqs.size() && i < lines[k].size(); ++i)
            {
                const float y = p.getCentreY() - juce::jlimit (-18.0f, 18.0f, lines[k][i]) / 18.0f * p.getHeight() * 0.5f;
                const float x = p.getX() + 2.0f * (float) i;
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
            g.setColour (k == 0 ? lampAmber : reductionBlue.withAlpha (0.8f));
            g.strokePath (path, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
        }
    }

    void paintReadouts (juce::Graphics& g)
    {
        const auto r = displayArea.toFloat();
        g.setColour (juce::Colour (0xff17130f));
        g.fillRoundedRectangle (r, 4.0f);
        const float w = r.getWidth() / (float) readouts.size();
        for (size_t i = 0; i < readouts.size(); ++i)
        {
            const auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (4.0f, 5.0f);
            g.setColour (logo.withAlpha (0.6f));
            g.setFont (lnf.labelFont (9.5f, 0.08f));
            g.drawFittedText (readouts[i].first, cell.withHeight (13.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);
            g.setColour (lampAmber);
            g.setFont (lnf.labelFont (21.0f, 0.02f));
            g.drawFittedText (readouts[i].second, cell.withTrimmedTop (13.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
    }

    juce::Rectangle<int> meterBar (int row) const
    {
        const int rh = (meterArea.getHeight() - 12) / 3;
        return { meterArea.getX() + 34, meterArea.getY() + 6 + row * rh + (rh - 9) / 2, meterArea.getWidth() - 34 - 42, 9 };
    }

    static void leds (juce::Graphics& g, juce::Rectangle<float> b, float px, bool red)
    {
        for (float x = 0.0f; x < b.getWidth() - 1.0f; x += 4.0f)
        {
            const auto col = red ? reductionBlue : levelColour (x / b.getWidth());
            g.setColour (x + 1.0f < px ? col : col.withAlpha (0.13f));
            g.fillRect (b.getX() + x + 0.5f, b.getY(), 3.0f, b.getHeight());
        }
    }

    void paintMeters (juce::Graphics& g)
    {
        const char* rows[] = { "EIN", "AUS", "RED." };
        g.setFont (lnf.labelFont (10.0f, 0.06f));
        for (int k = 0; k < 3; ++k)
        {
            const int numRed = (int) meterState.size() - 2;
            if (k == 2 && numRed < 1) break;
            const auto b = meterBar (k).toFloat();
            g.setColour (logo.withAlpha (0.65f));
            g.drawText (rows[k], b.withX ((float) meterArea.getX() + 8.0f).withWidth (28.0f).expanded (0.0f, 3.0f), juce::Justification::centredLeft);
            g.setColour (juce::Colours::black);
            g.fillRect (b.expanded (0.0f, k == 2 && numRed > 1 ? 2.0f : 0.0f));

            juce::String text;
            if (k < 2)
            {
                const float px = (float) meterState[(size_t) k];
                leds (g, b.reduced (0.0f, 1.5f), px, false);
                const int db = juce::roundToInt (px / b.getWidth() * 54.0f - 54.0f);
                text = px < 1.0f ? u8 ("\xe2\x80\x93") : (db < 0 ? u8 ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (db));
            }
            else
            {
                // mehrere Bänder (Trio) als schmale Leisten übereinander: Höhen oben, Tiefen unten
                const auto all = numRed > 1 ? b.expanded (0.0f, 1.0f) : b.reduced (0.0f, 1.5f);
                const float h = all.getHeight() / (float) numRed;
                int mx = 0;
                for (int r = 0; r < numRed; ++r)
                {
                    const int v = meterState[(size_t) (2 + r)];
                    mx = juce::jmax (mx, v);
                    leds (g, all.withY (all.getBottom() - h * (float) (r + 1)).withHeight (numRed > 1 ? h - 1.0f : h), (float) v / (reductionRange * 10.0f) * b.getWidth(), true);
                }
                text = mx < 1 ? juce::String ("0") : u8 ("\xe2\x88\x92") + juce::String ((float) mx * 0.1f, 1).replaceCharacter ('.', ',');
            }
            g.setColour (logo.withAlpha (0.85f));
            g.drawText (text, b.withX (b.getRight() + 4.0f).withWidth (32.0f).expanded (0.0f, 3.0f), juce::Justification::centredRight);
        }
        if (innerOff)
        {
            g.setColour (juce::Colour (0xee17130f));
            g.fillRoundedRectangle (meterArea.toFloat().reduced (3.0f), 4.0f);
            g.setColour (lampAmber);
            g.setFont (lnf.labelFont (11.0f, 0.08f));
            g.drawFittedText ("SCHALTER IM MODUL STEHT AUF AUS", meterArea.reduced (10, 4), juce::Justification::centred, 2, 0.9f);
        }
    }

    void renderBackground()
    {
        // Hintergrund einmal in doppelter Auflösung zeichnen, damit er auch auf Retina scharf bleibt
        background = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()) * 2, juce::jmax (1, getHeight()) * 2, true);
        juce::Graphics g (background);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setGradientFill (juce::ColourGradient (theme.top, 0, r.getY(), theme.bottom, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        juce::Random rnd (11 + item);
        for (int y = 2; y < getHeight() - 2; ++y)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : ink).withAlpha (rnd.nextFloat() * 0.05f));
            g.drawHorizontalLine (y, 4.0f, (float) getWidth() - 4.0f);
        }
        // dunkles Namensschild links, dunkles Anzeigefeld rechts
        const auto plate = juce::Rectangle<float> (4.0f, 4.0f, (float) plateW - 2.0f, (float) getHeight() - 8.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c241f), 0, plate.getY(), juce::Colour (0xff1a1512), 0, plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 4.0f);
        g.setColour (gold.withAlpha (0.5f));
        g.drawRoundedRectangle (plate, 4.0f, 1.0f);
        g.setColour (juce::Colour (0xff17130f));
        g.fillRoundedRectangle (meterArea.toFloat(), 4.0f);
        g.setColour (gold.withAlpha (0.5f));
        g.drawRoundedRectangle (meterArea.toFloat(), 4.0f, 1.0f);
        g.setColour (theme.edge);
        g.drawRoundedRectangle (r, 6.0f, 1.4f);
    }

    static constexpr int plateW = 200, meterW = 172;

    RackModel& model;
    VintageLookAndFeel& lnf;
    const RackTheme& theme;
    const int item, type;
    juce::AudioProcessor& module;
    juce::RangedAudioParameter* innerOn = nullptr;

    juce::TextButton nameKey;
    juce::ToggleButton power;
    std::unique_ptr<juce::ButtonParameterAttachment> powerAttachment;
    juce::ComboBox programs;
    std::vector<std::unique_ptr<Ctl>> controls;
    std::array<juce::String, 2> names;

    juce::Rectangle<int> lowerLeft, meterArea, displayArea;
    std::vector<int> meterState { 0, 0 };
    std::vector<std::pair<juce::String, juce::String>> readouts;
    juce::Image background;
    double hash = 0.0;
    int slowTick = 0;
    bool curve = false, innerOff = false, highlighted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Strip)
};

//==============================================================================
RackView::RackView (RackModel& m, VintageLookAndFeel& l, RackTheme t, int maxStripHeight)
    : model (m), lnf (l), theme (t), maxStrip (maxStripHeight)
{
    strips.resize ((size_t) model.numItems());
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.7f));
    addAndMakeVisible (viewport);
}

RackView::~RackView() = default;

void RackView::sync()
{
    std::vector<int> want;
    for (int item : model.order())
        if (model.isOn (item) || item == revealed)
            want.push_back (item);

    bool changed = want != shown;
    for (int i = 0; i < model.numItems(); ++i)
    {
        auto& s = strips[(size_t) i];
        const bool visible = std::find (want.begin(), want.end(), i) != want.end();
        if (s != nullptr && (! visible || s->getType() != model.variant (i)))
        {
            s.reset();
            changed = true;
        }
        if (visible && s == nullptr)
        {
            s = std::make_unique<Strip> (model, lnf, theme, i, [this] (int item) { if (onOpen) onOpen (item); });
            content.addAndMakeVisible (*s);
            changed = true;
        }
        if (s != nullptr)
        {
            s->setHighlighted (i == revealed);
            s->setAlpha (model.isOn (i) ? 1.0f : 0.6f);
        }
    }
    if (changed)
    {
        shown = std::move (want);
        layoutStrips();
        repaint();
    }
}

void RackView::layoutStrips()
{
    const int n = (int) shown.size(), H = viewport.getHeight();
    if (n == 0 || H <= 0)
    {
        content.setSize (viewport.getWidth(), 1);
        return;
    }
    // Je mehr Module laufen, desto flacher die Streifen; erst wenn auch das nicht reicht, wird gescrollt
    const int h = juce::jlimit (minStrip, maxStrip, (H + gap) / n - gap);
    const int total = n * (h + gap) - gap;
    const bool scroll = total > H;
    const int w = viewport.getWidth() - (scroll ? viewport.getScrollBarThickness() + 4 : 0);
    content.setSize (w, total);
    for (int k = 0; k < n; ++k)
    {
        auto& s = *strips[(size_t) shown[(size_t) k]];
        s.setBounds (0, k * (h + gap), w, h);
        s.setWheelEnabled (! scroll);      // beim Scrollen keine Regler verstellen
    }
}

void RackView::update (const RackLevels& l)
{
    float in = l.inputDb;
    for (int item : shown)
    {
        const bool on = model.isOn (item);
        const float out = on ? l.outDb[(size_t) item] : in;
        if (auto* s = strips[(size_t) item].get())
            s->update (in, out, on);
        in = out;
    }
}

void RackView::reveal (int item)
{
    revealed = item;
    sync();
    if (item >= 0)
        if (auto* s = strips[(size_t) item].get())
        {
            const auto view = viewport.getViewArea();
            if (s->getY() < view.getY())                viewport.setViewPosition (0, s->getY());
            else if (s->getBottom() > view.getBottom()) viewport.setViewPosition (0, s->getBottom() - view.getHeight());
        }
}

void RackView::resized()
{
    viewport.setBounds (getLocalBounds());
    layoutStrips();
}

void RackView::paint (juce::Graphics& g)
{
    if (! shown.empty()) return;
    g.setColour (logo.withAlpha (0.5f));
    g.setFont (lnf.labelFontRegular (18.0f));
    g.drawText (u8 ("Kein Modul eingeschaltet \xe2\x80\x93 oben einen Schalter auf AN stellen"), getLocalBounds(), juce::Justification::centred);
}
} // namespace kb
