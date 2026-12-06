#include "EnsembleDsp.h"

namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
}

float EnsembleDsp::voiceCents (int voice, double slow, double fast, float detune, float motion) noexcept
{
    const double dMod = twoPi * (0.85 * slowRateHz (motion) * slowFactor (voice) * std::cos (twoPi * slow)
                               + 0.15 * fastRateHz (motion) * fastFactor (voice) * std::cos (twoPi * fast));
    const double slope = (double) detune * 2.3e-3 * dMod;   // Sekunden Verzögerung je Sekunde
    return (float) (1200.0 * std::log2 (juce::jmax (0.5, 1.0 - slope)));
}

float EnsembleDsp::voiceMod (double slow, double fast) noexcept
{
    return 0.85f * std::sin (twoPi * (float) slow) + 0.15f * std::sin (twoPi * (float) fast);
}

float EnsembleDsp::voicePan (int voice, int voices) noexcept
{
    // abwechselnd links/rechts von außen nach innen, damit das Bild bei jeder Stimmenzahl ausgewogen bleibt
    if (voices <= 1)
        return 0.0f;
    const int slot = (voice % 2 == 0) ? voice / 2 : voices - 1 - voice / 2;
    return -1.0f + 2.0f * (float) slot / (float) (voices - 1);
}

void EnsembleDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    for (auto& l : lines)
        l.prepare ((int) std::ceil (0.04 * sr));   // max. 24,25 ms + 2,3 ms Modulation

    for (auto* v : { &detune, &spread, &motion, &mix })
        v->reset (sr, 0.05);
    for (int v = 0; v < maxVoices; ++v)
    {
        gains[(size_t) v].reset (sr, 0.05);
        pans[(size_t) v].reset (sr, 0.1);
    }

    reset();
}

void EnsembleDsp::reset()
{
    for (auto& l : lines)
        l.reset();

    for (int v = 0; v < maxVoices; ++v)
    {
        // feste, unregelmäßige Startphasen
        slowPhase[(size_t) v] = startSlowPhase (v);
        fastPhase[(size_t) v] = startFastPhase (v);
        gains[(size_t) v].setCurrentAndTargetValue (gains[(size_t) v].getTargetValue());
        pans[(size_t) v].setCurrentAndTargetValue (pans[(size_t) v].getTargetValue());
        slowOut[(size_t) v] = slowPhase[(size_t) v];
        fastOut[(size_t) v] = fastPhase[(size_t) v];
        cents[(size_t) v] = 0.0f;
    }

    for (auto* v : { &detune, &spread, &motion, &mix })
        v->setCurrentAndTargetValue (v->getTargetValue());
}

void EnsembleDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    const int voices = juce::jlimit (2, maxVoices, s.voices);

    detune.setTargetValue (juce::jlimit (0.0f, 1.0f, s.detune));
    spread.setTargetValue (juce::jlimit (0.0f, 1.0f, s.spread));
    motion.setTargetValue (juce::jlimit (0.0f, 1.0f, s.motion));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    for (int v = 0; v < maxVoices; ++v)
    {
        gains[(size_t) v].setTargetValue (v < voices ? 1.0f : 0.0f);
        if (v < voices)
            pans[(size_t) v].setTargetValue (voicePan (v, voices));
    }

    const float msToSamples = (float) (sampleRate / 1000.0);
    const double invSr = 1.0 / sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dt = detune.getNextValue(), sp = spread.getNextValue(), mo = motion.getNextValue(), m = mix.getNextValue();
        const double slowRate = slowRateHz (mo), fastRate = fastRateHz (mo);

        float g[maxVoices], energy = 0.0f;
        for (int v = 0; v < maxVoices; ++v)
        {
            g[v] = gains[(size_t) v].getNextValue();
            energy += g[v] * g[v];
        }
        const float norm = 1.0f / std::sqrt (juce::jmax (1.0f, energy));

        float wetL = 0.0f, wetR = 0.0f;
        const float inL = buffer.getSample (0, i);
        const float inR = numChannels > 1 ? buffer.getSample (1, i) : inL;
        lines[0].push (inL);
        if (numChannels > 1)
            lines[1].push (inR);

        for (int v = 0; v < maxVoices; ++v)
        {
            auto& sp1 = slowPhase[(size_t) v];
            auto& fp1 = fastPhase[(size_t) v];
            sp1 += slowRate * slowFactor (v) * invSr;
            fp1 += fastRate * fastFactor (v) * invSr;
            if (sp1 >= 1.0) sp1 -= 1.0;
            if (fp1 >= 1.0) fp1 -= 1.0;

            const float pan = pans[(size_t) v].getNextValue();
            if (g[v] <= 0.0f)
                continue;

            const float mod = voiceMod (sp1, fp1);
            const float delay = (baseDelayMs (v) + dt * 2.3f * mod) * msToSamples;

            if (numChannels > 1)
            {
                const float angle = (pan * sp + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                wetL += g[v] * std::cos (angle) * juce::MathConstants<float>::sqrt2 * lines[0].read (delay);
                wetR += g[v] * std::sin (angle) * juce::MathConstants<float>::sqrt2 * lines[1].read (delay);
            }
            else
            {
                wetL += g[v] * lines[0].read (delay);
            }
        }

        buffer.setSample (0, i, inL + m * (wetL * norm - inL));
        if (numChannels > 1)
            buffer.setSample (1, i, inR + m * (wetR * norm - inR));
    }

    // Verstimmung für die Anzeige: Tonhöhe = 1 - d(Verzögerung)/dt
    const float dtNow = detune.getCurrentValue(), moNow = motion.getCurrentValue();
    for (int v = 0; v < maxVoices; ++v)
    {
        slowOut[(size_t) v] = slowPhase[(size_t) v];
        fastOut[(size_t) v] = fastPhase[(size_t) v];
        cents[(size_t) v] = voiceCents (v, slowPhase[(size_t) v], fastPhase[(size_t) v], dtNow, moNow);
    }
    processCount.fetch_add (1);
}
