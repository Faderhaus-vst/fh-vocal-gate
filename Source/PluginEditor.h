#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "DesignSystem.h"
#include "AluLookAndFeel.h"
#include "AluParamControl.h"

//==============================================================================
/** Anzeige in einer dunklen Mulde (Designschema Alu §6.6). Grund, Raster und Glasreflex werden gecacht,
    pro Bild wird nur der Inhalt gezeichnet. Farben nur aus dem Alu-Theme oder der Plugin-Farbe pc. */
class WellDisplay : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    /** Vom Editor bei Theme-Wechsel aufgerufen. */
    void setLook (bool isDark, juce::Colour pluginColour);

    void paint (juce::Graphics&) override;
    void resized() override { background = {}; }

protected:
    const ds::AluTheme& theme() const { return ds::AluTheme::get (dark); }

    /** Statischer Teil (Raster, Skala) - gecacht. */
    virtual void paintBackground (juce::Graphics&, juce::Rectangle<float> well, const ds::AluTheme&, juce::Colour pc) = 0;
    /** Bewegter Inhalt, auf die Mulde geclippt. */
    virtual void paintContent (juce::Graphics&, juce::Rectangle<float> well, const ds::AluTheme&, juce::Colour pc) = 0;

private:
    bool dark = false;
    juce::Colour lookColour = ds::AluTheme::aluIndigo();
    juce::Image background, overlay;
    float cachedScale = 0.0f;
};

//==============================================================================
/** Drei Pegelmeter in einer Mulde: Eingang (mit Threshold und Schließ-Schwelle), Absenkung (von oben, in pc),
    Ausgang - jeweils mit Haltewert. */
class MeterDisplay : public WellDisplay
{
public:
    enum Index { in, gate, out };

    /** value: Pegel in dBFS bzw. Absenkung in dB (positiv). */
    void push (Index, float value, double dt);
    void setMarkers (float openDb, float closeDb);

    static constexpr float minDb = -72.0f, maxReductionDb = 60.0f;

protected:
    void paintBackground (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;
    void paintContent (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;

private:
    juce::Rectangle<float> barArea (int index) const;
    float levelProportion (int index, float value) const;

    struct Meter { float shown = 0.0f, hold = 0.0f; double holdAge = 0.0; };
    std::array<Meter, 3> meters { Meter { -100.0f, -100.0f }, Meter {}, Meter { -100.0f, -100.0f } };
    float openMarkerDb = -45.0f, closeMarkerDb = -49.0f;
};

//==============================================================================
/** Verlauf der letzten ~5 s: Eingang und Ausgang als Flächen auf einer dB-Skala, Zeiten mit geschlossenem Gate
    hinterlegt, dazu Threshold (gestrichelt) und Schließ-Schwelle (gepunktet). */
class LevelHistory : public WellDisplay
{
public:
    void push (float inputDb, float outputDb, bool wasOpen);
    void setThresholds (float openDb, float closeDb);

    static constexpr float topDb = 6.0f, bottomDb = -78.0f;

protected:
    void paintBackground (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;
    void paintContent (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;

private:
    juce::Rectangle<float> plotArea() const;
    float yForLevel (float db) const;

    static constexpr int length = 150;
    std::array<float, length> input {}, output {};
    std::array<bool, length> opened {};
    int writePos = 0;
    float openThresholdDb = -45.0f, closeThresholdDb = -49.0f;
};

//==============================================================================
class NoiseGateEditor : public juce::AudioProcessorEditor,
                        public juce::TooltipClient,
                        private juce::Timer,
                        private pb::i18n::Listener
{
public:
    explicit NoiseGateEditor (NoiseGateProcessor&);
    ~NoiseGateEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    juce::String getTooltip() override;

    /** Plugin-Farbe pc (Designschema Alu §4): Hellgrün, Kontrast >= 4,5 : 1 auf #121417. */
    static juce::Colour pluginColour() { return juce::Colour (0xFF5BD46B); }

private:
    void timerCallback() override;
    void themeChanged();
    void setOpen (bool shouldBeOpen);
    void setAttenuationText (const juce::String&);
    void languageChanged() override;
    void updateModeControls();

    /** Kopf rechts (7b): Absenkung (Label + Mulde) und Status (Mulde mit LED + OFFEN/ZU); kein Bypass.
        Ohne Graphics nur messen: gibt den linken Rand der Extras zurück. */
    float paintHeadExtras (juce::Graphics*) const;
    juce::Rectangle<float> lampWell() const;
    static juce::FontOptions lampFont();
    static juce::String displayName();

    NoiseGateProcessor& processor;
    ds::AluLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 500 };
    pb::PresetBar presetBar { processor.presets() };

    // Die Sprache wählt der Nutzer in Faderhaus (%APPDATA%\Faderhaus\settings.json) - kein Sprachknopf im Kopf

    MeterDisplay meters;
    LevelHistory history;

    // Reglerzeilen (7b): 1) Threshold, ~Hysterese, Attack, Hold, Release, Range
    //                    2) SC HP, SC LP, ~Vorlauf, Expander (Taster), Ratio (inaktiv ohne Expander)
    juce::OwnedArray<vocal::AluParamControl> controls;
    std::vector<vocal::RowItem> row1, row2;
    vocal::AluParamControl* hysteresis = nullptr;
    vocal::AluParamControl* ratio = nullptr;
    juce::Rectangle<float> rowSeam;
    std::unique_ptr<juce::AudioProcessorParameter::Listener> modeWatch;   // Expander an/aus -> Ratio/Hysterese

    bool open = false;
    juce::String attenuationText { "0.0 dB" };
    double lastTime = 0.0;
    double openShownFor = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseGateEditor)
};
