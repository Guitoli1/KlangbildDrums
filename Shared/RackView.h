#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "VintageUI.h"

// Rack-Ansicht für Kanalzug, Drums und Master (gleiche Datei in allen drei Plugins):
// alle eingeschalteten Module als flache Streifen in Signal-Reihenfolge.
namespace kb
{
// Ein Bedienelement im Streifen. Art (Drehregler, Schalter, Menü) ergibt sich aus dem Parameter.
struct RackControl
{
    const char* id;
    const char* label;
    const char* on = "AN";
    const char* off = "AUS";
    int width = 0;          // 0 = Standardbreite
};

// Was die Rack-Ansicht vom jeweiligen Plugin wissen muss (alles Message-Thread)
class RackModel
{
public:
    virtual ~RackModel() = default;
    virtual int numItems() const = 0;
    virtual std::vector<int> order() const = 0;
    virtual bool isOn (int item) const = 0;
    virtual juce::RangedAudioParameter* onParam (int item) = 0;
    virtual juce::AudioProcessor& module (int item) = 0;
    virtual juce::String title (int item) const = 0;
    virtual const std::vector<RackControl>& controls (int item) = 0;
    virtual int variant (int) const { return 0; }                                    // z. B. gewählter Pedaltyp
    virtual std::array<juce::String, 2> info (int) { return {}; }                    // zwei Zeilen unter dem Namen (geladene Dateien)
    virtual std::vector<float> reductions (int) { return {}; }                       // Pegelreduktion in dB (leer = keine)
    virtual bool controlState (int, const juce::String&, juce::String&) { return true; }   // false = wirkt gerade nicht; darf die Beschriftung ändern
    virtual juce::String dimmedText (int, const juce::String&) { return {}; }        // Text statt des Werts, wenn der Regler nicht wirkt

    // kleine Kurve (EQ): stateHash ändert sich, wenn neu gezeichnet werden muss
    virtual bool hasCurve (int) const { return false; }
    virtual void curves (int, const std::vector<double>& /*freqs*/, std::vector<std::vector<float>>& /*db*/) {}
    virtual double stateHash (int) { return 0.0; }

    // Messwerte als Zahlen (Titel, Wert)
    virtual std::vector<std::pair<juce::String, juce::String>> readouts (int) { return {}; }
};

// Pegel je Modul für die Anzeigen, einmal pro Bild geglättet
struct RackLevels
{
    std::vector<float> outDb, reduction;     // Spitze hinter dem Modul · größte Pegelreduktion (-1 = keine)
    float inputDb = -100.0f;

    explicit RackLevels (int n) : outDb ((size_t) n, -100.0f), reduction ((size_t) n, -1.0f) {}
    void update (RackModel&, std::atomic<float>& inputPeak, std::atomic<float>* itemPeaks, float dt);
};

// Farben der Streifen passend zur Gerätegruppe
struct RackTheme
{
    juce::Colour top, bottom, text, edge;
    bool dark;
    static RackTheme cream();                              // Kanal
    static RackTheme lacquer (juce::Colour base);          // Mischen (blaugrau) und Mastering (Graphit)
};

// Schmale Leuchtleiste in der Kachel: Pegel hinter dem Modul, darüber blau die Pegelreduktion
class TileMeter : public juce::Component
{
public:
    TileMeter() { setInterceptsMouseClicks (false, false); }
    void set (float db, float reductionDb, bool active);
    void paint (juce::Graphics&) override;

private:
    int lit = -1, red = -1;
    bool on = false;
};

class RackView : public juce::Component
{
public:
    RackView (RackModel&, VintageLookAndFeel&, RackTheme, int maxStripHeight = 112);
    ~RackView() override;

    std::function<void (int)> onOpen;      // Klick auf den Namen: Modul groß öffnen

    void sync();                           // Streifen an Reihenfolge, An/Aus und Varianten anpassen
    void update (const RackLevels&);       // Anzeigen auffrischen
    void reveal (int item);                // Streifen hervorheben und ins Bild holen (auch wenn das Modul aus ist)
    void clearReveal() { revealed = -1; }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Strip;
    void layoutStrips();

    RackModel& model;
    VintageLookAndFeel& lnf;
    const RackTheme theme;
    juce::Viewport viewport;
    juce::Component content;
    std::vector<std::unique_ptr<Strip>> strips;
    std::vector<int> shown;                // Module von oben nach unten
    int revealed = -1;

    static constexpr int gap = 6, minStrip = 74;
    const int maxStrip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackView)
};
} // namespace kb
