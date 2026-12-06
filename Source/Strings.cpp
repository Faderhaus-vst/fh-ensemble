// FH Ensemble: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Editor)
        { "param.voices",       "Voices",                   "Stimmen" },
        { "param.detune",       "Detune",                   "Detune" },
        { "param.spread",       "Spread",                   "Spread" },
        { "param.motion",       "Motion",                   "Motion" },
        { "param.mix",          "Mix",                      "Mix" },

        // Anzeige
        { "display.delay",      "DEPTH = DELAY, HEIGHT = PITCH",  "TIEFE = VERZÖGERUNG, HÖHE = TONHÖHE" },
        { "display.readout",    "{0} voices  \xc2\xb1{1} cents",  "{0} Stimmen  \xc2\xb1{1} Cent" },

        // Presets (Schlüssel = bisheriger Name)
        { "Gesang doppeln",     "Double Vocals",            "Gesang doppeln" },
        { "Chor",               "Choir",                    "Chor" },
        { "Leicht verdoppelt",  "Light Doubling",           "Leicht verdoppelt" },
        { "Superstimmen",       "Super Voices",             "Superstimmen" },
        { "Wand",               "Wall",                     "Wand" },
        { "Streicher",          "Strings",                  "Streicher" },
        { "Breiter Teppich",    "Wide Carpet",              "Breiter Teppich" },
        { "Verstimmt",          "Detuned",                  "Verstimmt" },
    };
    return table;
}
