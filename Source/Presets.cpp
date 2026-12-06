#include "PluginProcessor.h"

// Werks-Presets (Aufbau wie FH Kit / FH Microwave): Kategorie nach Einsatz, je Kategorie von zurückhaltend
// über die Arbeitseinstellung bis extrem. Nur Abweichungen vom Standard (Threshold −45 dB, Hysteresis 4 dB,
// Attack 1 ms, Hold 50 ms, Release 150 ms, Range −40 dB, SC HP 80 Hz, SC LP 20 kHz = aus, Vorlauf 0 = aus,
// Expander aus, Ratio 1:2), Werte in Anzeige-Einheiten. Range −80 = ganz zu.
// Vorlauf nur dort, wo die Latenz nicht stört (Sprache/Podcast, Nachbearbeitung).
std::vector<pb::Preset> NoiseGateProcessor::getFactoryPresets()
{
    return {
        { "Gesang", "Atmer leiser",               { { "threshold", -40 }, { "attack", 3 },    { "hold", 40 },  { "release", 200 }, { "range", -8 },
                                                    { "expander", 1 }, { "expratio", 1.5f } } },
        { "Gesang", "Pausen beruhigen",           { { "threshold", -52 }, { "attack", 2 },    { "hold", 80 },  { "release", 350 }, { "range", -12 },
                                                    { "expander", 1 }, { "expratio", 2 } } },
        { "Gesang", "Phrasen sauber",             { { "threshold", -46 }, { "hysteresis", 5 }, { "attack", 1.5f }, { "hold", 70 },  { "release", 250 }, { "range", -24 } } },
        { "Gesang", "Eng geschnitten",            { { "threshold", -38 }, { "hysteresis", 3 }, { "attack", 0.5f }, { "hold", 30 },  { "release", 90 },  { "range", -60 } } },

        { "Sprache", "Podcast ruhig",             { { "threshold", -50 }, { "hysteresis", 6 }, { "attack", 2 },    { "hold", 150 }, { "release", 400 }, { "range", -18 },
                                                    { "schp", 100 }, { "lookahead", 2 } } },
        { "Sprache", "Studio stumm",              { { "threshold", -44 },                      { "hold", 120 }, { "release", 300 }, { "range", -80 },
                                                    { "schp", 120 }, { "lookahead", 3 } } },

        { "Aufnahme", "Übersprechen",        { { "threshold", -42 }, { "hysteresis", 5 }, { "hold", 60 }, { "release", 180 }, { "range", -30 },
                                                    { "sclp", 8000 } } },
        { "Aufnahme", "Lauter Raum",              { { "threshold", -32 },                      { "attack", 0.5f }, { "release", 120 }, { "range", -36 },
                                                    { "schp", 150 } } },

        { "Kreativ", "Hall abschneiden",          { { "threshold", -30 }, { "hysteresis", 2 }, { "attack", 0.3f }, { "hold", 20 },  { "release", 30 },  { "range", -80 } } },
        { "Kreativ", "Stotterstimme",             { { "threshold", -24 }, { "hysteresis", 0 }, { "attack", 0.1f }, { "hold", 10 },  { "release", 5 },   { "range", -80 } } },
    };
}
