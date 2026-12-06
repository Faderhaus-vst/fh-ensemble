#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "ModDelay.h"

/** DSP von FH Ensemble - ohne JUCE-Processor, damit der Test ihn direkt messen kann.
    2 bis 16 Stimmen mit gestaffelter Grundverzögerung (Stimmen 1-8: 7..23 ms, 9-16 auf Lücke dazwischen). Jede Stimme schwankt mit zwei eigenen LFOs
    (langsam + schnell, leicht verstimmte Geschwindigkeiten, damit sie nie im Gleichschritt laufen) und sitzt an
    ihrem eigenen Platz im Stereobild. Trockenes Signal unverzögert (Latenz 0). */
class EnsembleDsp
{
public:
    static constexpr int maxVoices = 16;

    struct Settings
    {
        int voices = 4;         // 2..16
        float detune = 0.5f;    // 0..1: Tonhöhenschwankung (Verzögerung +-2,3 ms)
        float spread = 0.7f;    // 0..1: Stimmen über das Stereobild verteilt
        float motion = 0.4f;    // 0..1: Geschwindigkeit der Bewegung
        float mix = 0.7f;       // 0..1
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle. Einstellungen werden pro Block übernommen und geglättet. */
    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Für die Anzeige: Platz im Stereobild (-1..1, ohne Spread) einer Stimme. */
    static float voicePan (int voice, int voices) noexcept;
    /** Für die Anzeige: LFO-Phasen einer Stimme am Ende des letzten Blocks (0..1). */
    double getSlowPhase (int voice) const noexcept { return slowOut[(size_t) voice].load(); }
    double getFastPhase (int voice) const noexcept { return fastOut[(size_t) voice].load(); }

    /** Für die Anzeige: aktuelle Verstimmung einer Stimme in Cent (aus der Änderungsgeschwindigkeit der Verzögerung). */
    float getVoiceCents (int voice) const noexcept { return cents[(size_t) voice].load(); }

    /** Zählt verarbeitete Blöcke - die Anzeige erkennt daran, ob gerade Audio läuft. */
    juce::uint32 getProcessCount() const noexcept { return processCount.load(); }

    /** Verstimmung in Cent einer Stimme bei gegebenen LFO-Phasen - gemeinsam für DSP und Anzeige. */
    static float voiceCents (int voice, double slow, double fast, float detune, float motion) noexcept;

    /** Auslenkung der Verzögerung (-1..1) bei gegebenen LFO-Phasen und Verzögerung in ms - gemeinsam für DSP und Anzeige. */
    static float voiceMod (double slow, double fast) noexcept;
    static float voiceDelayMs (int voice, double slow, double fast, float detune) noexcept { return baseDelayMs (voice) + detune * 2.3f * voiceMod (slow, fast); }
    static double slowRateHz (float motion) noexcept { return 0.12 + 1.3 * motion; }
    static double fastRateHz (float motion) noexcept { return 3.5 + 4.5 * motion; }
    static double startSlowPhase (int voice) noexcept { return std::fmod (0.37 * voice, 1.0); }
    static double startFastPhase (int voice) noexcept { return std::fmod (0.61 * voice + 0.2, 1.0); }

    /** Stimmen 1-8 wie bisher im 2,3-ms-Raster, 9-16 jeweils mittig dazwischen (8,15..24,25 ms). */
    static float baseDelayMs (int voice) noexcept { return voice < 8 ? 7.0f + 2.3f * (float) voice : 8.15f + 2.3f * (float) (voice - 8); }

    /** Eigene LFO-Geschwindigkeit je Stimme (langsam / schnell), 9-16 versetzt zu 1-8. */
    static double slowFactor (int voice) noexcept { return voice < 8 ? 1.0 + 0.11 * voice : 1.055 + 0.11 * (voice - 8); }
    static double fastFactor (int voice) noexcept { return voice < 8 ? 1.0 + 0.07 * voice : 1.035 + 0.07 * (voice - 8); }

private:
    double sampleRate = 44100.0;
    std::array<ModDelay, 2> lines;
    std::array<double, maxVoices> slowPhase {}, fastPhase {};
    juce::SmoothedValue<float> detune { 0.5f }, spread { 0.7f }, motion { 0.4f }, mix { 0.7f };
    std::array<juce::SmoothedValue<float>, maxVoices> gains, pans;
    std::array<std::atomic<float>, maxVoices> cents {};
    std::array<std::atomic<double>, maxVoices> slowOut {}, fastOut {};
    std::atomic<juce::uint32> processCount { 0 };
};
