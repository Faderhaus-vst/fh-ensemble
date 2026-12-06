// Messprogramm für FH Ensemble - läuft im Release-CI, Release nur wenn alles grün ist.
#include "EnsembleDsp.h"
#include "PbTest.h"

using namespace pbtest;
using juce::String;

namespace
{
    constexpr double sr = 48000.0;

    void run (EnsembleDsp& dsp, Buffer& b, const EnsembleDsp::Settings& s, int start = 0, int length = -1)
    {
        length = length < 0 ? b.getNumSamples() - start : length;
        for (int pos = start; pos < start + length; pos += 512)
        {
            const int n = juce::jmin (512, start + length - pos);
            Buffer view (b.getArrayOfWritePointers(), b.getNumChannels(), pos, n);
            dsp.process (view, s);
        }
    }

    std::unique_ptr<EnsembleDsp> make (const EnsembleDsp::Settings& s, int channels = 2)
    {
        auto dsp = std::make_unique<EnsembleDsp>();
        dsp->prepare (sr, 512, channels);
        auto warm = silence (0.3, sr, channels);   // Glättung auf Zielwerte bringen
        run (*dsp, warm, s);
        dsp->reset();
        return dsp;
    }
}

int main()
{
    Report r ("FH Ensemble");

    // Mix 0: unverändert, ohne Latenz
    {
        EnsembleDsp::Settings s;
        s.mix = 0.0f;
        auto dsp = make (s);
        auto x = impulse (4096, 100);
        run (*dsp, x, s);
        r.check (indexOfPeak (x) == 100 && near (x.getSample (0, 100), 1.0f, 1.0e-6f) && peak (x, 101) < 1.0e-6f,
                 "Mix 0: Signal unverändert, Latenz 0 Samples");
    }

    // Mix 100, Detune 0, Spread 0: Impulse genau bei den gestaffelten Grundverzögerungen, kein Trockenanteil
    {
        EnsembleDsp::Settings s;
        s.mix = 1.0f;
        s.detune = 0.0f;
        s.spread = 0.0f;
        s.voices = 3;
        auto dsp = make (s);
        auto x = impulse (4096, 100);
        run (*dsp, x, s);
        bool ok = std::abs (x.getSample (0, 100)) < 1.0e-6f;
        String where;
        for (int v = 0; v < 3; ++v)
        {
            const int at = 100 + juce::roundToInt (EnsembleDsp::baseDelayMs (v) * sr / 1000.0);
            const float level = peak (x, at - 2, 5, 0);   // gebrochene Verzögerung verteilt den Impuls auf Nachbarn
            ok = ok && level > 0.25f && x.getMagnitude (0, at + 40, 20) < 1.0e-3f;
            where << at << " ";
        }
        r.check (ok, "3 Stimmen: Impulse bei Sample " + where + "(7 / 9,3 / 11,6 ms), kein Trockenanteil");
    }

    // Pegel auf Rauschen bei 2, 8 und 16 Stimmen: etwa wie das Original
    for (int voices : { 2, 8, 16 })
    {
        EnsembleDsp::Settings s;
        s.mix = 1.0f;
        s.voices = voices;
        s.spread = 0.0f;
        auto dsp = make (s);
        auto x = noise (2.0, sr, 0.5f);
        const float inDb = rmsDb (x, 48000, 48000);
        run (*dsp, x, s);
        const float outDb = rmsDb (x, 48000, 48000);
        r.check (near (outDb, inDb, 1.5f), String (voices) + " Stimmen, Rauschen: Pegel " + fmt (outDb - inDb) + " dB zum Original (soll +-1,5)");
    }

    // Anzeige: Verstimmung in Cent - 0 ohne Detune, bei vollem Detune deutlich, aber plausibel (< 150 Cent)
    for (float detune : { 0.0f, 1.0f })
    {
        EnsembleDsp::Settings s;
        s.voices = 16; s.detune = detune; s.motion = 1.0f;
        auto dsp = make (s);
        float widest = 0.0f, largest = 0.0f;
        for (int block = 0; block < 40; ++block)
        {
            auto x = noise (0.05, sr, 0.1f);
            run (*dsp, x, s);
            for (int v = 0; v < s.voices; ++v)
            {
                const float c = std::abs (dsp->getVoiceCents (v));
                largest = juce::jmax (largest, c);
                widest = juce::jmax (widest, std::isfinite (c) ? c : 1.0e9f);
            }
        }
        if (detune == 0.0f)
            r.check (largest < 0.01f, "Detune 0 %: Anzeige 0 Cent (" + fmt (largest, 3) + ")");
        else
            r.check (largest > 5.0f && widest < 150.0f, "Detune 100 %, 16 Stimmen: Anzeige bis " + fmt (largest, 1) + " Cent (soll 5..150)");
    }

    // Detune wirkt: 1 kHz wird verschmiert
    {
        EnsembleDsp::Settings s;
        s.mix = 1.0f;
        s.detune = 1.0f;
        s.motion = 1.0f;
        s.voices = 6;
        auto dsp = make (s);
        auto x = sine (1000.0, 2.0, sr, 0.5f);
        run (*dsp, x, s);
        const float m = magnitudeAt (x, 1000.0, sr, 0, 48000, 48000);
        r.check (m < 0.3f, "Detune 100 %: 1-kHz-Anteil verschmiert auf " + fmt (m, 3) + " (Eingang 0,5)");
    }

    // Spread: 0 % -> links = rechts (gleicher Eingang), 100 % -> verschieden
    for (float spread : { 0.0f, 1.0f })
    {
        EnsembleDsp::Settings s;
        s.mix = 1.0f;
        s.spread = spread;
        auto dsp = make (s);
        auto x = noise (1.0, sr, 0.5f, 1, 7);
        Buffer st (2, x.getNumSamples());
        st.copyFrom (0, 0, x, 0, 0, x.getNumSamples());
        st.copyFrom (1, 0, x, 0, 0, x.getNumSamples());
        run (*dsp, st, s);
        float diff = 0.0f;
        for (int i = 24000; i < 48000; ++i)
            diff = juce::jmax (diff, std::abs (st.getSample (0, i) - st.getSample (1, i)));
        if (spread == 0.0f)
            r.check (diff < 1.0e-5f, "Spread 0 %: links und rechts gleich");
        else
            r.check (diff > 0.1f, "Spread 100 %: Stimmen im Stereobild verteilt (Abstand " + fmt (diff, 3) + ")");
    }

    // Stimmenzahl und Detune umschalten ohne Knackser
    {
        EnsembleDsp::Settings a, b;
        a.voices = 2; a.detune = 0.1f; a.mix = 1.0f;
        b.voices = 16; b.detune = 1.0f; b.motion = 1.0f; b.mix = 1.0f;
        auto dsp = make (a);
        auto x = sine (200.0, 2.0, sr, 0.5f);
        run (*dsp, x, a, 0, 48000);
        run (*dsp, x, b, 48000, 48000);
        const float step = maxStep (Buffer (x.getArrayOfWritePointers(), 2, 2400, 93600));
        r.check (step < 0.06f, "Stimmen 2->16, Detune 10->100 %: ohne Sprung (größter Schritt " + fmt (step, 4) + ")");
    }

    // Mono, laut, Stille
    {
        EnsembleDsp::Settings s;
        s.mix = 1.0f; s.detune = 1.0f; s.motion = 1.0f; s.voices = 16;
        auto dsp = make (s, 1);
        auto mono = noise (1.0, sr, 1.0f, 1);
        run (*dsp, mono, s);
        r.check (allFinite (mono) && rms (mono, 24000, 24000) > 0.1f, "Mono, Extremwerte, lautes Rauschen: gültig");

        auto dsp2 = make (s);
        auto quiet = silence (0.5, sr);
        run (*dsp2, quiet, s);
        r.check (peak (quiet) < 1.0e-6f, "Stille bleibt still");
    }

    return r.finish();
}
