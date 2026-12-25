#pragma once

#include "PluginBase.h"
#include "VintageUI.h"

namespace kb
{
// Farbgruppe des Geräts: Kanal = Creme, Mischen = blaugrauer Rack-Lack (im Master-Plugin Graphit)
enum class PanelLook { cream, lacquer };

// Knöpfe und Skalen passend zur Farbgruppe
class PanelLookAndFeel : public VintageLookAndFeel
{
public:
    explicit PanelLookAndFeel (PanelLook l) : look (l) {}
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override;
private:
    const PanelLook look;
};

// Gemeinsame Frontplatte: Tolex, Creme- oder Lack-Platte, zwei große Regler, Sichtfenster,
// untere Reihe mit kleinen Reglern, Auswahlfeldern und Kippschaltern
class PanelEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    PanelEditor (PluginBase&, juce::String deviceName, juce::String subtitle, juce::String model, PanelLook = PanelLook::cream);
    ~PanelEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

protected:
    struct Knob { juce::Slider slider; juce::String name; bool big = false; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment; };
    Knob& addKnob (const juce::String& paramID, const juce::String& name, bool big, const juce::String& stepLabels);
    void addSwitch (juce::ToggleButton&, const juce::String& paramID, const juce::String& title, const juce::String& onText,
                    const juce::String& offText, juce::Colour lampColour);
    void addChoice (juce::ComboBox&, const juce::String& paramID, const juce::String& title);
    // nach dem Anlegen aller Bedienelemente aufrufen
    void start (juce::Component& window);

    virtual void layout (juce::Rectangle<int> inner, int lowerRowY) = 0;
    virtual void tick() = 0;

    void placeSmallKnobs (std::initializer_list<Knob*>, int x, int y, int cell);
    void placeTitled (juce::Component&, juce::Rectangle<int>);      // Beschriftung liegt darüber
    void placePilot (juce::Rectangle<int> r) { pilotArea = r; }

    PluginBase& base;
    const PanelLook look;
    PanelLookAndFeel lnf;
    juce::Label caption;                       // Zeile unter dem Sichtfenster
    Knob* leftKnob = nullptr; Knob* rightKnob = nullptr;

private:
    void timerCallback() override;
    void renderTextures();
    void engrave (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);

    juce::String device, sub, modelTag;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    struct Title { juce::Component* comp; juce::String text; };
    std::vector<Title> titles;
    juce::ComboBox presetBox;
    juce::Component* window = nullptr;
    juce::Rectangle<int> faceplate, presetArea, bezel, pilotArea, divider;
    juce::Image tolexImage, faceplateImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelEditor)
};
} // namespace kb
