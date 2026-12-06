#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/**
    Noise Gate (Kanäle gekoppelt, bis 2 Kanäle, ohne Vorlauf keine Latenz).

    Pro Sample:
      - Erkennung = lauteste Kanal-Spitze, optional über Sidechain-Filter (Hochpass/Tiefpass, je 12 dB/Oktave) -
                    die Filter wirken nur auf die Erkennung, der Klang bleibt unberührt
      - Aufgehen: sobald der Pegel den Threshold erreicht
      - Zugehen:  erst wenn der Pegel Hold lang durchgehend unter Threshold - Hysterese lag
                  (Hold mindestens 10 ms, damit tiefe Töne nicht bei jedem Nulldurchgang "flattern")
      - Verstärkung:
          auf  -> linear in der Amplitude von der Range auf 1 in Attack-Zeit (sanftes Einblenden, kein Klick)
          zu   -> gleichmäßig in dB von 0 dB auf die Range in Release-Zeit (klingt wie ein natürliches Ausklingen;
                  bei Range -inf bis -80 dB, danach ganz zu)
      - Expander (statt hartem Zu): unter dem Threshold wird mit der Ratio abgesenkt - 1 dB unter dem Threshold
        ergibt (Ratio - 1) dB Absenkung (1:2 -> 1 dB), höchstens bis zur Range. Pegel dafür = Spitzenwert, der
        Hold lang gehalten wird und danach mit der Release-Zeit fällt.
      - Vorlauf: der Klang wird um lookaheadMs verzögert, die Erkennung nicht - das Gate ist zum Wortanfang
        schon offen. Die Verzögerung ist die Latenz (lookaheadSamples).

    Offen ist der Ausgang bitgenau der (ggf. verzögerte) Eingang, ganz zu bei Range -inf exakt 0.
    Die Range wird über 50 ms geglättet. Audio-Thread: keine Allokation, keine Locks.
*/
class NoiseGate
{
public:
    static constexpr float minRangeDb = -80.0f;
    static constexpr float minHoldMs = 10.0f;
    static constexpr float minScHpHz = 20.0f, maxScHpHz = 500.0f, minScLpHz = 2000.0f, maxScLpHz = 20000.0f;
    static constexpr float maxLookaheadMs = 3.0f;
    static constexpr float minExpanderRatio = 1.1f, maxExpanderRatio = 10.0f;

    struct Settings
    {
        float thresholdDb = -45.0f;
        float hysteresisDb = 4.0f;
        float attackMs = 1.0f;
        float holdMs = 50.0f;
        float releaseMs = 150.0f;
        float rangeDb = -40.0f;     // <= minRangeDb bedeutet ganz zu (-inf)

        // Erkennung und Modus (Standard hier = aus, also genau das Gate von vorher)
        float scHpHz = minScHpHz;   // <= minScHpHz = aus
        float scLpHz = maxScLpHz;   // >= maxScLpHz = aus
        float lookaheadMs = 0.0f;   // 0 .. maxLookaheadMs
        bool expander = false;
        float expanderRatio = 2.0f; // 1:2
    };

    /** Verstärkung (linear), auf die das geschlossene Gate absenkt. */
    static float rangeGain (float rangeDb) noexcept
    {
        return rangeDb <= minRangeDb ? 0.0f : juce::Decibels::decibelsToGain (rangeDb, -1000.0f);
    }

    /** Vorlauf in Samples (= Latenz). */
    static int lookaheadSamples (float lookaheadMs, double sampleRate) noexcept
    {
        return (int) std::lround (juce::jlimit (0.0f, maxLookaheadMs, lookaheadMs) * 0.001 * sampleRate);
    }

    /** Allokiert (Verzögerungsleitung). Nicht auf dem Audio-Thread aufrufen. */
    void prepare (double sampleRate);
    void reset() noexcept;

    /** Verarbeitet an Ort und Stelle. numChannels 1 oder 2. */
    void process (float* const* channels, int numChannels, int numSamples, const Settings&) noexcept;

    // Anzeige (seit dem letzten Abholen): Spitzen linear, Absenkung in dB (positiv, bis 80), offen?
    float getAndResetInputPeak() noexcept          { return inputPeak.exchange (0.0f); }
    float getAndResetOutputPeak() noexcept         { return outputPeak.exchange (0.0f); }
    float getAndResetAttenuationDb() noexcept      { return maxAttenuationDb.exchange (0.0f); }
    bool getAndResetWasOpen() noexcept             { return wasOpen.exchange (false); }

    // für Tests
    bool isOpen() const noexcept                   { return open; }
    float getGain() const noexcept                 { return (float) gain; }

private:
    double sampleRate = 44100.0;
    bool firstBlock = true;

    bool open = false;
    int belowCount = 0;      // Samples seit der Pegel zuletzt über Threshold - Hysterese lag
    double gain = 0.0;       // aktuelle Verstärkung (linear; double, damit lange Release-Rampen genau enden)
    float expLevel = 0.0f;   // Expander: Spitzenwert mit Hold
    int expHold = 0;         // Expander: Samples seit der letzten neuen Spitze

    // Sidechain-Filter (TPT-SVF): [Kanal][Hochpass s1, s2, Tiefpass s1, s2] - laufen immer mit
    float svf[2][4] {};

    // Vorlauf: Verzögerungsleitung je Kanal
    std::vector<float> delayLine[2];
    int delayPos = 0;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> floorGain;

    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, maxAttenuationDb { 0.0f };
    std::atomic<bool> wasOpen { false };
};
