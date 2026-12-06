// Messprogramm für den DSP-Kern von Noise Gate.
// Exit-Code 0 = alle Prüfungen bestanden (läuft auch im Release-Workflow).

#include <juce_audio_basics/juce_audio_basics.h>
#include "../Source/NoiseGate.h"

#include <cstdio>

using namespace juce;

namespace
{
    using Signal = std::array<std::vector<float>, 2>;

    Signal makeSignal (size_t length, float value = 0.0f)
    {
        Signal s;
        for (auto& c : s) c.assign (length, value);
        return s;
    }

    void processInBlocks (NoiseGate& gate, Signal& s, const NoiseGate::Settings& settings, int numChannels = 2)
    {
        const int sizes[] = { 437, 128, 512, 61, 1024, 300, 1 };
        size_t pos = 0;
        for (int i = 0; pos < s[0].size(); ++i)
        {
            const auto n = jmin ((size_t) sizes[i % 7], s[0].size() - pos);
            float* ch[2] = { s[0].data() + pos, s[1].data() + pos };
            gate.process (ch, numChannels, (int) n, settings);
            pos += n;
        }
    }

    /** Sample für Sample; liefert die Verstärkung des Gates nach jedem Sample. */
    std::vector<float> gainTrace (NoiseGate& gate, Signal& s, std::function<NoiseGate::Settings (size_t)> settingsAt)
    {
        std::vector<float> gains (s[0].size());
        for (size_t i = 0; i < s[0].size(); ++i)
        {
            float* ch[2] = { s[0].data() + i, s[1].data() + i };
            gate.process (ch, 2, 1, settingsAt (i));
            gains[i] = gate.getGain();
        }
        return gains;
    }

    bool allOk = true;

    void check (bool ok, const String& what)
    {
        std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
        allOk = allOk && ok;
    }

    NoiseGate::Settings settingsWith (float rangeDb, float attackMs = 1.0f, float holdMs = 50.0f, float releaseMs = 150.0f)
    {
        NoiseGate::Settings s;
        s.thresholdDb = -45.0f;
        s.hysteresisDb = 4.0f;
        s.attackMs = attackMs;
        s.holdMs = holdMs;
        s.releaseMs = releaseMs;
        s.rangeDb = rangeDb;
        return s;
    }

    float sineAt (double sr, size_t i, double hz, float levelDb)
    {
        return Decibels::decibelsToGain (levelDb) * (float) std::sin (MathConstants<double>::twoPi * hz * (double) i / sr);
    }
}

int main()
{
    for (const double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\n=== %.0f Hz ===\n", sr);

        // ---------- 1. Offen: bitgenau, auch bei tiefen Tönen kein Flattern ----------
        for (const double hz : { 220.0, 60.0 })
        {
            const auto len = (size_t) (sr * 2.0);
            auto s = makeSignal (len);
            for (size_t i = 0; i < len; ++i)
                s[0][i] = s[1][i] = sineAt (sr, i, hz, -30.0f);
            const auto original = s;

            NoiseGate gate;
            gate.prepare (sr);
            int closings = 0;
            bool wasOpen = false;
            const auto settings = settingsWith (-40.0f, 1.0f, NoiseGate::minHoldMs);
            for (size_t pos = 0; pos < len; pos += 64)
            {
                float* ch[2] = { s[0].data() + pos, s[1].data() + pos };
                gate.process (ch, 2, (int) jmin ((size_t) 64, len - pos), settings);
                if (wasOpen && ! gate.isOpen()) ++closings;
                wasOpen = gate.isOpen();
            }

            bool exact = true;
            for (auto i = (size_t) (sr * 0.05); i < len; ++i)
                exact = exact && s[0][i] == original[0][i] && s[1][i] == original[1][i];
            std::printf ("Sinus %.0f Hz, -30 dBFS, Hold 10 ms: %d-mal zugegangen\n", hz, closings);
            check (exact, "offen: bitgenau unveraendert");
            check (closings == 0, "kein Flattern an den Nulldurchgaengen");
        }

        // ---------- 2. Zu: Absenkung entspricht der Range ----------
        for (const float range : { -20.0f, -40.0f, NoiseGate::minRangeDb })
        {
            const auto loud = (size_t) (sr * 0.5), len = (size_t) (sr * 2.5);
            auto s = makeSignal (len);
            for (size_t i = 0; i < len; ++i)
                s[0][i] = s[1][i] = sineAt (sr, i, 220.0, i < loud ? -20.0f : -60.0f);
            const auto original = s;

            NoiseGate gate;
            gate.prepare (sr);
            processInBlocks (gate, s, settingsWith (range));

            float inPeak = 0.0f, outPeak = 0.0f;
            for (auto i = len - (size_t) (sr * 0.5); i < len; ++i)
            {
                inPeak = jmax (inPeak, std::abs (original[0][i]));
                outPeak = jmax (outPeak, std::abs (s[0][i]));
            }

            if (range <= NoiseGate::minRangeDb)
            {
                std::printf ("Range -inf: Ausgang-Spitze %.3g\n", outPeak);
                check (outPeak == 0.0f && ! gate.isOpen(), "Range -inf: ganz stumm (exakt 0)");
            }
            else
            {
                const float attenuation = Decibels::gainToDecibels (outPeak) - Decibels::gainToDecibels (inPeak);
                std::printf ("Range %.0f dB: gemessen %.3f dB\n", range, attenuation);
                check (std::abs (attenuation - range) < 0.05f && ! gate.isOpen(), "unter der Schwelle zu, Absenkung = Range");
            }
        }

        // ---------- 3. Attack, Hold, Release (Gleichspannung, Verstärkung je Sample) ----------
        {
            struct Times { float attack, hold, release, range; };
            for (const auto t : { Times { 1.0f, 50.0f, 150.0f, -40.0f }, Times { 10.0f, 10.0f, 50.0f, -20.0f },
                                  Times { 0.5f, 200.0f, 800.0f, NoiseGate::minRangeDb } })
            {
                const auto quiet = (size_t) (sr * 0.3), loud = (size_t) (sr * 0.5), tail = (size_t) (sr * 1.5);
                auto s = makeSignal (quiet + loud + tail);
                for (size_t i = 0; i < s[0].size(); ++i)
                    s[0][i] = s[1][i] = (i >= quiet && i < quiet + loud) ? 0.5f : 0.0001f;

                NoiseGate gate;
                gate.prepare (sr);
                const auto settings = settingsWith (t.range, t.attack, t.hold, t.release);
                const auto g = gainTrace (gate, s, [&] (size_t) { return settings; });
                const float floor = NoiseGate::rangeGain (t.range);

                size_t opened = quiet;
                while (opened < quiet + loud && g[opened] < 1.0f) ++opened;
                const auto drop = quiet + loud;
                size_t closing = drop;
                while (closing < g.size() && g[closing] >= 1.0f) ++closing;
                size_t closed = closing;
                while (closed < g.size() && g[closed] > floor) ++closed;

                const double attackMs = (double) (opened - quiet + 1) * 1000.0 / sr;
                const double holdMs = (double) (closing - drop) * 1000.0 / sr;
                const double releaseMs = (double) (closed - closing + 1) * 1000.0 / sr;
                std::printf ("Attack %.1f -> %.2f ms, Hold %.0f -> %.2f ms, Release %.0f -> %.2f ms (Range %s)\n",
                             t.attack, attackMs, t.hold, holdMs, t.release, releaseMs,
                             t.range <= NoiseGate::minRangeDb ? "-inf" : String (t.range, 0).toRawUTF8());

                const double tol = 2000.0 / sr;   // 2 Samples
                check (std::abs (attackMs - t.attack) <= tol, "Attack: in der eingestellten Zeit ganz offen");
                check (std::abs (holdMs - t.hold) <= tol, "Hold: bleibt so lange voll offen");
                check (std::abs (releaseMs - t.release) <= tol, "Release: in der eingestellten Zeit bei der Range");
            }
        }

        // ---------- 4. Hysterese ----------
        {
            const auto len = (size_t) (sr * 1.5);
            const auto between = [&] (size_t i) { return sineAt (sr, i, 220.0, -47.0f); };   // zwischen -49 und -45 dB

            auto s = makeSignal (len);
            for (size_t i = 0; i < len; ++i)
                s[0][i] = s[1][i] = i < (size_t) (sr * 0.2) ? sineAt (sr, i, 220.0, -20.0f) : between (i);
            NoiseGate fromOpen;
            fromOpen.prepare (sr);
            const auto g1 = gainTrace (fromOpen, s, [] (size_t) { return settingsWith (-40.0f); });
            check (*std::min_element (g1.begin() + (long) (sr * 0.2), g1.end()) == 1.0f,
                   "offen + Pegel zwischen den Schwellen: bleibt offen");

            for (size_t i = 0; i < len; ++i)
                s[0][i] = s[1][i] = between (i);
            NoiseGate fromClosed;
            fromClosed.prepare (sr);
            const auto g2 = gainTrace (fromClosed, s, [] (size_t) { return settingsWith (-40.0f); });
            check (*std::max_element (g2.begin(), g2.end()) == NoiseGate::rangeGain (-40.0f),
                   "zu + Pegel zwischen den Schwellen: bleibt zu");

            // Pegel pendelt 6-mal pro Sekunde zwischen -43 und -48 dB: mit 4 dB Hysterese genau einmal auf, nie wieder zu
            for (size_t i = 0; i < len; ++i)
            {
                const float level = -45.5f + 2.5f * (float) std::sin (MathConstants<double>::twoPi * 6.0 * (double) i / sr);
                s[0][i] = s[1][i] = sineAt (sr, i, 220.0, level);
            }
            NoiseGate wobble;
            wobble.prepare (sr);
            int changes = 0;
            bool last = false;
            for (size_t i = 0; i < len; ++i)
            {
                float* ch[2] = { s[0].data() + i, s[1].data() + i };
                wobble.process (ch, 2, 1, settingsWith (-40.0f, 1.0f, NoiseGate::minHoldMs));
                if (wobble.isOpen() != last) ++changes;
                last = wobble.isOpen();
            }
            std::printf ("Pegel pendelt um den Threshold: %d Zustandswechsel\n", changes);
            check (changes == 1, "Hysterese: kein Auf-Zu-Flattern");
        }

        // ---------- 5. Keine Sprünge: Gesangsphrasen mit Pausen, Range wird zwischendurch verstellt ----------
        {
            const auto len = (size_t) (sr * 4.0);
            auto s = makeSignal (len);
            Random rng (9);
            for (size_t i = 0; i < len; ++i)
            {
                const bool phrase = std::fmod ((double) i / sr, 0.8) < 0.45;
                const float v = phrase ? sineAt (sr, i, 180.0, -18.0f) : (rng.nextFloat() * 2.0f - 1.0f) * 0.002f;
                s[0][i] = s[1][i] = v;
            }
            NoiseGate gate;
            gate.prepare (sr);
            const float attackMs = 1.0f;
            const auto g = gainTrace (gate, s, [&] (size_t i)
            {
                // Range springt jede Sekunde: -40, -10, -inf, -25 dB
                const float ranges[] = { -40.0f, -10.0f, NoiseGate::minRangeDb, -25.0f };
                return settingsWith (ranges[jmin ((size_t) 3, i / (size_t) sr)], attackMs, 30.0f, 100.0f);
            });

            float worst = 0.0f;
            for (size_t i = 1; i < len; ++i)
                worst = jmax (worst, std::abs (g[i] - g[i - 1]));
            const float allowed = (float) (1.0 / (attackMs * 0.001 * sr));
            std::printf ("groesste Aenderung der Verstaerkung: %.5f pro Sample (Attack-Rampe erlaubt %.5f, hartes Gate: 0.99)\n",
                         worst, allowed);
            check (worst <= allowed * 1.0001f, "keine Spruenge: nur die Attack-Rampe ist so schnell");
        }

        // ---------- 6. Kanäle gekoppelt ----------
        {
            const auto len = (size_t) (sr * 1.0);
            auto s = makeSignal (len);
            for (size_t i = 0; i < len; ++i)
            {
                s[0][i] = sineAt (sr, i, 220.0, i < len / 2 ? -20.0f : -70.0f);
                s[1][i] = sineAt (sr, i, 330.0, -60.0f);   // allein wäre der rechte Kanal immer zu
            }
            const auto original = s;
            NoiseGate gate;
            gate.prepare (sr);
            processInBlocks (gate, s, settingsWith (-40.0f));
            bool exact = true;
            for (auto i = (size_t) (sr * 0.05); i < len / 2; ++i)
                exact = exact && s[1][i] == original[1][i];
            check (exact, "leiser Kanal folgt dem lauten (gemeinsames Gate, Stereobild bleibt)");
        }

        // ---------- 7. Sidechain-Filter: Brummen und Rumpeln öffnen nicht ----------
        {
            /** Öffnet das Gate bei diesem Signal (nach 0,2 s Einschwingen)? */
            const auto opens = [sr] (double hz, float levelDb, float hpHz, float lpHz)
            {
                const auto len = (size_t) (sr * 1.0);
                auto s = makeSignal (len);
                for (size_t i = 0; i < len; ++i)
                    s[0][i] = s[1][i] = sineAt (sr, i, hz, levelDb);
                NoiseGate gate;
                gate.prepare (sr);
                auto settings = settingsWith (-40.0f);
                settings.scHpHz = hpHz;
                settings.scLpHz = lpHz;
                bool opened = false;
                for (size_t pos = 0; pos < len; pos += 64)
                {
                    float* ch[2] = { s[0].data() + pos, s[1].data() + pos };
                    gate.process (ch, 2, (int) jmin ((size_t) 64, len - pos), settings);
                    if (pos > (size_t) (sr * 0.2))
                        opened = opened || gate.isOpen();
                }
                return opened;
            };

            const float off = NoiseGate::minScHpHz, lpOff = NoiseGate::maxScLpHz;
            check (opens (30.0, -36.0f, off, lpOff) && ! opens (30.0, -36.0f, 80.0f, lpOff),
                   "Rumpeln 30 Hz, -36 dBFS (ueber dem Threshold): ohne Filter auf, mit SC HP 80 Hz bleibt es zu");
            check (opens (50.0, -40.0f, off, lpOff) && ! opens (50.0, -40.0f, 120.0f, lpOff),
                   "Brummen 50 Hz, -40 dBFS: ohne Filter auf, mit SC HP 120 Hz bleibt es zu");
            check (opens (12000.0, -38.0f, off, lpOff) && ! opens (12000.0, -38.0f, off, 3000.0f),
                   "Zischeln 12 kHz: mit SC LP 3 kHz bleibt es zu");
            check (opens (1000.0, -30.0f, 80.0f, 3000.0f), "Stimme (1 kHz, -30 dBFS) oeffnet auch mit beiden Filtern");
        }

        // ---------- 8. Vorlauf: Einsatz bleibt vollständig, Latenz = gemeldete ----------
        {
            const auto len = (size_t) (sr * 0.6);
            const auto onset = (size_t) (sr * 0.3);
            auto base = makeSignal (len);
            for (size_t i = onset; i < len; ++i)
                base[0][i] = base[1][i] = sineAt (sr, i - onset, 1000.0, -30.0f);   // leiser, harter Einsatz

            for (const float lookMs : { 0.0f, 3.0f })
            {
                auto s = base;
                NoiseGate gate;
                gate.prepare (sr);
                auto settings = settingsWith (NoiseGate::minRangeDb, 1.0f);   // ganz zu, Attack 1 ms
                settings.lookaheadMs = lookMs;
                processInBlocks (gate, s, settings);
                const auto d = (size_t) NoiseGate::lookaheadSamples (lookMs, sr);

                // Energie der ersten 3 ms nach dem Einsatz: Ausgang gegen Eingang
                double eIn = 0.0, eOut = 0.0;
                bool exact = true;
                for (size_t i = onset; i < onset + (size_t) (sr * 0.003); ++i)
                {
                    eIn  += (double) base[0][i] * base[0][i];
                    eOut += (double) s[0][i + d] * s[0][i + d];
                    exact = exact && s[0][i + d] == base[0][i];
                }
                const double lossDb = 10.0 * std::log10 (eIn / jmax (eOut, 1.0e-30));
                std::printf ("Vorlauf %.1f ms (%d Samples): erste 3 ms des Einsatzes %.2f dB leiser%s\n",
                             lookMs, (int) d, lossDb, exact ? ", bitgenau" : "");
                if (lookMs > 0.0f)
                    check (exact, "mit 3 ms Vorlauf bleibt ein leiser Einsatz vollstaendig erhalten (bitgenau)");
                else
                    check (lossDb > 0.5, "ohne Vorlauf wird der Einsatz angeschnitten (Vergleich)");
            }

            // Latenz: offenes Gate (Range 0 dB), Rauschen hindurch, Verzögerung per Kreuzkorrelation
            for (const float lookMs : { 0.5f, 2.0f, 3.0f })
            {
                Random rng (5);
                auto x = makeSignal ((size_t) (sr * 0.3));
                for (size_t i = 0; i < x[0].size(); ++i)
                    x[0][i] = x[1][i] = 0.3f * (rng.nextFloat() * 2.0f - 1.0f);
                auto y = x;
                NoiseGate gate;
                gate.prepare (sr);
                auto settings = settingsWith (0.0f);
                settings.lookaheadMs = lookMs;
                processInBlocks (gate, y, settings);
                int bestLag = -1;
                double best = -1.0;
                for (int lag = 0; lag < (int) (sr * 0.005); ++lag)
                {
                    double c = 0.0;
                    for (size_t i = 1000; i < 6000; ++i)
                        c += (double) x[0][i] * y[0][i + (size_t) lag];
                    if (c > best) { best = c; bestLag = lag; }
                }
                const int reported = NoiseGate::lookaheadSamples (lookMs, sr);
                std::printf ("Vorlauf %.1f ms: gemeldet %d Samples, gemessen %d Samples\n", lookMs, reported, bestLag);
                check (bestLag == reported, "gemessene Latenz = gemeldete Latenz");
            }
        }

        // ---------- 9. Expander: Absenkung mit der Ratio statt hart zu ----------
        {
            const auto steady = [sr] (float levelDb, float ratio)
            {
                const auto len = (size_t) (sr * 1.5);
                auto s = makeSignal (len);
                for (size_t i = 0; i < len; ++i)
                    s[0][i] = s[1][i] = sineAt (sr, i, 220.0, levelDb);
                const auto original = s;
                NoiseGate gate;
                gate.prepare (sr);
                auto settings = settingsWith (-60.0f);
                settings.expander = true;
                settings.expanderRatio = ratio;
                processInBlocks (gate, s, settings);
                float inPeak = 0.0f, outPeak = 0.0f;
                bool exact = true;
                for (size_t i = len - len / 4; i < len; ++i)
                {
                    inPeak = jmax (inPeak, std::abs (original[0][i]));
                    outPeak = jmax (outPeak, std::abs (s[0][i]));
                    exact = exact && s[0][i] == original[0][i];
                }
                return std::pair<float, bool> { Decibels::gainToDecibels (inPeak) - Decibels::gainToDecibels (outPeak, -200.0f), exact };
            };

            const auto above = steady (-30.0f, 2.0f);
            check (above.second, "Expander, ueber dem Threshold: bitgenau unveraendert");
            float worst = 0.0f;
            for (const auto [level, ratio] : { std::pair<float, float> { -50.0f, 2.0f }, { -55.0f, 2.0f }, { -50.0f, 4.0f } })
            {
                const float expected = jmin (60.0f, (-45.0f - level) * (ratio - 1.0f));
                const auto [att, exact] = steady (level, ratio);
                std::printf ("Expander 1:%.0f, Sinus %.0f dBFS: Absenkung %.2f dB (soll %.1f)\n", ratio, level, att, expected);
                worst = jmax (worst, std::abs (att - expected));
            }
            check (worst < 0.5f, "Expander: Absenkung = (Ratio - 1) x Abstand zum Threshold (auf 0,5 dB)");
            const auto floored = steady (-70.0f, 10.0f);
            std::printf ("Expander 1:10, Sinus -70 dBFS: Absenkung %.2f dB (Range -60)\n", floored.first);
            check (std::abs (floored.first - 60.0f) < 0.5f, "Expander: hoechstens bis zur Range");
        }
    }

    std::printf ("\n%s\n", allOk ? "ALLE PRUEFUNGEN BESTANDEN" : "PRUEFUNGEN FEHLGESCHLAGEN");
    return allOk ? 0 : 1;
}
