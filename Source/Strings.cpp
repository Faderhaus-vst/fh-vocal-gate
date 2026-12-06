// FH Vocal Gate: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen und -Kategorien: Schlüssel = bisheriger deutscher Name (steht so in Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Regler-Beschriftung)
        { "param.threshold",  "Threshold",   "Threshold" },
        { "param.hysteresis", "Hysteresis",  "Hysterese" },
        { "param.attack",     "Attack",      "Attack" },
        { "param.hold",       "Hold",        "Hold" },
        { "param.release",    "Release",     "Release" },
        { "param.range",      "Range",       "Range" },
        { "param.schp",       "SC HP",       "SC HP" },
        { "param.sclp",       "SC LP",       "SC LP" },
        { "param.lookahead",  "Lookahead",   "Vorlauf" },
        { "param.expander",   "Expander",    "Expander" },
        { "param.expratio",   "Ratio",       "Ratio" },

        // Oberfläche
        { "label.attenuation", "Attenuation",  "Absenkung" },
        { "label.open",        "OPEN",         "OFFEN" },
        { "label.closed",      "CLOSED",       "ZU" },
        { "label.gateClosed",  "Gate Closed",  "Gate zu" },
        { "label.output",      "Output",       "Ausgang" },
        { "label.input",       "Input",        "Eingang" },

        // Tooltips
        { "tip.threshold",  "The gate opens above this level (dashed line). Set it just above the noise floor.",
                            "Ab diesem Pegel geht das Gate auf (gestrichelte Linie). Knapp über das Grundrauschen stellen." },
        { "tip.hysteresis", "It only closes this much lower (dotted line). Prevents chattering when the level hovers around the threshold.",
                            "Zu geht es erst so viel tiefer (gepunktete Linie). Verhindert Flattern, wenn der Pegel um den Threshold pendelt." },
        { "tip.attack",     "How fast it opens. Very short can click slightly on low notes, longer softens the onsets.",
                            "Wie schnell es aufgeht. Sehr kurz kann bei tiefen Tönen leicht knacken, länger macht Einsätze weicher." },
        { "tip.hold",       "Minimum time it stays open after the level falls below the threshold. Bridges short gaps.",
                            "So lange bleibt es mindestens offen, nachdem der Pegel unter die Schwelle fällt. Überbrückt kurze Pausen." },
        { "tip.release",    "How gently it closes: time to full attenuation. Longer lets tails fade out naturally.",
                            "Wie sanft es zugeht: Zeit bis zur vollen Absenkung. Länger lässt Ausklänge natürlich auslaufen." },
        { "tip.range",      "How far it closes. −20 dB only attenuates, −∞ mutes completely.",
                            "Wie weit es zumacht. −20 dB dämpft nur, −∞ schaltet ganz stumm." },
        { "tip.schp",       "Sidechain high-pass: lows below this (hum, rumble, footsteps) don't open the gate. Affects the detection only.",
                            "Sidechain-Hochpass: Tiefen darunter (Brummen, Rumpeln, Trittschall) öffnen das Gate nicht. Wirkt nur auf die Erkennung." },
        { "tip.sclp",       "Sidechain low-pass: highs above this (hiss, cymbals) don't open the gate. 20 kHz = off.",
                            "Sidechain-Tiefpass: Höhen darüber (Zischeln, Becken) öffnen das Gate nicht. 20 kHz = aus." },
        { "tip.lookahead",  "The gate looks this far ahead and is already open at the start of a word. Delays the sound by this time (latency).",
                            "Das Gate schaut so weit voraus und ist zum Wortanfang schon offen. Verzögert den Klang um diese Zeit (Latenz)." },
        { "tip.expratio",   "Expander mode only: how strongly it attenuates below the threshold (1:2 = 1 dB quieter per dB below).",
                            "Nur im Expander-Modus: so stark wird unter dem Threshold abgesenkt (1:2 = 1 dB leiser je dB darunter)." },
        { "tip.expander",   "Expander instead of gate: below the threshold, attenuate gently by the ratio instead of closing (hysteresis doesn't apply then).",
                            "Expander statt Gate: unter dem Threshold sanft mit der Ratio absenken statt zumachen (Hysterese gilt dann nicht)." },
        { "tip.meters",     "Level: input (with threshold and close threshold), attenuation by the gate, output.",
                            "Pegel: Eingang (mit Threshold und Schließ-Schwelle), Absenkung durch das Gate, Ausgang." },
        { "tip.lamp",       "OPEN: the signal passes unchanged. CLOSED: attenuated by the range.",
                            "OFFEN: Signal geht unverändert durch. ZU: um die Range abgesenkt." },

        // Preset-Kategorien (Gesang, Sprache, Kreativ kommen aus dem Kit)
        { "Aufnahme",          "Recording",           "Aufnahme" },

        // Werks-Presets
        { "Atmer leiser",      "Softer Breaths",      "Atmer leiser" },
        { "Pausen beruhigen",  "Calm Pauses",         "Pausen beruhigen" },
        { "Phrasen sauber",    "Clean Phrases",       "Phrasen sauber" },
        { "Eng geschnitten",   "Tight Cut",           "Eng geschnitten" },
        { "Podcast ruhig",     "Quiet Podcast",       "Podcast ruhig" },
        { "Studio stumm",      "Silent Studio",       "Studio stumm" },
        { "Übersprechen",      "Bleed",               "Übersprechen" },
        { "Lauter Raum",       "Loud Room",           "Lauter Raum" },
        { "Hall abschneiden",  "Cut the Reverb",      "Hall abschneiden" },
        { "Stotterstimme",     "Stutter Voice",       "Stotterstimme" },
    };
    return table;
}
