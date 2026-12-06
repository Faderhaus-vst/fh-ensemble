#include "PbPlugin.h"
#include "EnsembleDsp.h"

using namespace juce;

/** FH Ensemble: Stimmen, Detune, Spread, Motion, Mix - ohne Latenz. */
class EnsembleProcessor : public pb::Processor
{
public:
    EnsembleProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        // 9-16 ab 1.2 hinten angehängt: Index 0..6 bleibt 2..8, gespeicherte Zustände laden unverändert
        layout.add (pb::choiceParam ("voices", "param.voices", { "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12",
                                                                 "13", "14", "15", "16" }, 2));
        layout.add (pb::percentParam ("detune", "param.detune", 0.5f));
        layout.add (pb::percentParam ("spread", "param.spread", 0.7f));
        layout.add (pb::percentParam ("motion", "param.motion", 0.4f));
        layout.add (pb::percentParam ("mix", "param.mix", 0.7f));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "voices", "detune", "spread", "motion", "mix" }; }
    std::unique_ptr<Component> createDisplay() override;
    Colour getPluginColour() const override { return Colour (0xFFB06CFF); }
    // Stimmen 2..16: das Kit macht daraus einen Rastregler ohne Sync (Schema 6.8, HANDOFF §5: eine Raste je Stimmenzahl)

    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (4 Stimmen, Detune 50 %, Spread 70 %, Motion 40 %, Mix 70 %). Stimmen: Index 0..14 = 2..16.
    // Kategorie und Name sind Schlüssel (stehen so in gespeicherten Projekten), Übersetzung in Strings.cpp.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Gesang", "Gesang doppeln",       { { "voices", 0 }, { "detune", 15 }, { "spread", 80 }, { "motion", 30 }, { "mix", 35 } } },
            { "Gesang", "Chor",                 { { "voices", 4 }, { "detune", 35 }, { "spread", 90 }, { "motion", 50 }, { "mix", 50 } } },

            { "Synth", "Leicht verdoppelt",     { { "voices", 0 }, { "detune", 20 }, { "spread", 50 }, { "motion", 20 }, { "mix", 40 } } },
            { "Synth", "Superstimmen",          { { "voices", 5 }, { "detune", 60 }, { "spread", 100 }, { "mix", 80 } } },
            { "Synth", "Wand",                  { { "voices", 10 }, { "detune", 85 }, { "spread", 100 }, { "motion", 60 }, { "mix", 100 } } },

            { "Pad", "Streicher",               { { "voices", 3 }, { "detune", 40 }, { "spread", 90 }, { "motion", 70 } } },
            { "Pad", "Breiter Teppich",         { { "voices", 6 }, { "detune", 55 }, { "spread", 100 }, { "motion", 80 }, { "mix", 85 } } },

            { "Kreativ", "Verstimmt",           { { "voices", 14 }, { "detune", 100 }, { "spread", 100 }, { "motion", 100 }, { "mix", 100 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        dsp.process (buffer, currentSettings());
    }

    EnsembleDsp::Settings currentSettings() const
    {
        EnsembleDsp::Settings s;
        s.voices = (int) param ("voices") + 2;
        s.detune = param ("detune");
        s.spread = param ("spread");
        s.motion = param ("motion");
        s.mix = param ("mix");
        return s;
    }

    EnsembleDsp dsp;
};

//==============================================================================
/** Anzeige: ein Feld in leichter Perspektive, jede Stimme ist eine Kugel.
      waagrecht (links/rechts)  = Platz im Stereobild
      Tiefe (vorn/hinten)       = Verzögerung der Stimme, mit ihrer Schwankung
      Höhe über dem Boden       = Verstimmung in Cent (Schatten und Stiel zeigen den Bodenpunkt)
    Die Bewegung rechnet die Anzeige mit eigener Uhr (60 Bilder/s) nach denselben Formeln wie der DSP und
    gleicht ihre Phasen sanft an die des DSP an, solange Audio läuft - flüssig und trotzdem echt. */
class EnsembleDisplay : public pb::Display, private Timer
{
public:
    explicit EnsembleDisplay (EnsembleProcessor& p) : processor (p)
    {
        for (int v = 0; v < EnsembleDsp::maxVoices; ++v)
        {
            slow[(size_t) v] = EnsembleDsp::startSlowPhase (v);
            fast[(size_t) v] = EnsembleDsp::startFastPhase (v);
        }
        lastTime = Time::getMillisecondCounterHiRes();
        startTimerHz (60);
    }

    void paintBackground (Graphics& g, Rectangle<float> bounds, const ds::AluTheme& t, Colour) override
    {
        const Field f (bounds);

        // Boden: Raster aus Stereo-Linien (nach hinten zusammenlaufend) und Verzögerungs-Linien
        for (float x : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        {
            g.setColour (x == 0.0f ? t.gridStrong : t.grid);
            g.drawLine (Line<float> (f.at (x, 0.0f, 0.0f), f.at (x, 1.0f, 0.0f)), 1.0f);
        }
        for (float ms : { 5.0f, 10.0f, 15.0f, 20.0f, 25.0f })
        {
            const float z = Field::depthFor (ms);
            g.setColour (t.grid);
            g.drawLine (Line<float> (f.at (-1.0f, z, 0.0f), f.at (1.0f, z, 0.0f)), 1.0f);
        }

        g.setFont (ds::alu::scaleFont());
        g.setColour (t.scale);
        const auto nearL = f.at (-1.0f, 0.0f, 0.0f), nearR = f.at (1.0f, 0.0f, 0.0f);
        // L/R unter die vorderen Ecken, rechts daneben stehen die Verzögerungen
        g.drawText ("L", Rectangle<float> (nearL.x - 8.0f, nearL.y + 3.0f, 16.0f, 14.0f), Justification::centred);
        g.drawText ("R", Rectangle<float> (nearR.x - 8.0f, nearR.y + 3.0f, 16.0f, 14.0f), Justification::centred);
        for (float ms : { 5.0f, 15.0f, 25.0f })
        {
            const auto p = f.at (1.0f, Field::depthFor (ms), 0.0f);
            g.drawText (String ((int) ms) + " ms", Rectangle<float> (p.x + 6.0f, p.y - 7.0f, 48.0f, 14.0f), Justification::centredLeft);
        }
        g.drawText (pb::tr ("display.delay"), Rectangle<float> (bounds.getX() + 14.0f, bounds.getY() + 8.0f, 200.0f, 14.0f),
                    Justification::topLeft);
    }

    void paintContent (Graphics& g, Rectangle<float> bounds, const ds::AluTheme& t, Colour pc) override
    {
        const Field f (bounds);
        const auto s = processor.currentSettings();

        struct Ball { float z; Point<float> floor, top; float radius; };
        std::array<Ball, EnsembleDsp::maxVoices> balls {};
        float widest = 0.0f;
        for (int v = 0; v < s.voices; ++v)
        {
            const float x = EnsembleDsp::voicePan (v, s.voices) * s.spread;
            const float z = Field::depthFor (EnsembleDsp::voiceDelayMs (v, slow[(size_t) v], fast[(size_t) v], s.detune));
            const float c = height[(size_t) v];
            widest = jmax (widest, std::abs (centsNow[(size_t) v]));
            balls[(size_t) v] = { z, f.at (x, z, 0.0f), f.at (x, z, std::tanh (c / centsScale)), 4.0f + 5.0f * f.scale (z) };
        }
        std::sort (balls.begin(), balls.begin() + s.voices, [] (const Ball& a, const Ball& b) { return a.z > b.z; });   // hinten zuerst

        for (int i = 0; i < s.voices; ++i)
        {
            const auto& b = balls[(size_t) i];
            // Schatten auf dem Boden, Stiel zur Kugel
            g.setColour (t.notch.withAlpha (0.28f));
            g.fillEllipse (Rectangle<float> (b.radius * 2.4f, b.radius * 0.8f).withCentre (b.floor));
            g.setColour (pc.withAlpha (0.35f));
            g.drawLine (Line<float> (b.floor, b.top), 1.0f);

            Path ball;
            ball.addEllipse (Rectangle<float> (b.radius * 2.0f, b.radius * 2.0f).withCentre (b.top));
            ds::alu::fillGlow (g, ball, pc, 3.0f);
            // Glanzpunkt oben links: wirkt als Kugel
            g.setGradientFill (ColourGradient (t.needle.withAlpha (0.55f), b.top.translated (-b.radius * 0.35f, -b.radius * 0.4f),
                                               t.needle.withAlpha (0.0f), b.top.translated (b.radius * 0.3f, b.radius * 0.3f), true));
            g.fillPath (ball);
        }

        // Statuszeile oben rechts (Schema 7a, Kit)
        drawStatus (g, bounds, pb::tr ("display.readout", s.voices, roundToInt (widest)));
    }

private:
    static constexpr float centsScale = 30.0f;   // 30 Cent = drei Viertel der vollen Höhe

    /** Projektion des Felds: x -1..1 (L..R), z 0..1 (vorn..hinten), y -1..1 (Höhe) -> Punkt in der Mulde. */
    struct Field
    {
        explicit Field (Rectangle<float> b)
        {
            nearY = b.getBottom() - 22.0f;
            farY  = b.getY() + 0.42f * b.getHeight();
            centreX = b.getCentreX();
            halfWidth = b.getWidth() * 0.5f - 60.0f;
            lift = b.getHeight() * 0.26f;
            // Fluchtpunkt so, dass z = 1 genau auf farY liegt
            horizon = (farY - nearY * scale (1.0f)) / (1.0f - scale (1.0f));
        }

        static float scale (float z) noexcept      { return 1.0f / (1.0f + 1.4f * z); }
        static float depthFor (float ms) noexcept  { return jlimit (0.0f, 1.0f, (ms - 4.0f) / 23.0f); }

        Point<float> at (float x, float z, float y) const noexcept
        {
            const float p = scale (z);
            return { centreX + x * halfWidth * p, horizon + (nearY - horizon) * p - y * lift * p };
        }

        float nearY = 0, farY = 0, centreX = 0, halfWidth = 0, lift = 0, horizon = 0;
    };

    void timerCallback() override
    {
        const double now = Time::getMillisecondCounterHiRes();
        const double dt = jlimit (0.0, 0.1, (now - lastTime) / 1000.0);
        lastTime = now;

        const auto count = processor.dsp.getProcessCount();
        idleTicks = count != lastCount ? 0 : idleTicks + 1;
        lastCount = count;
        const bool live = idleTicks < 12;   // ~0,2 s ohne Blöcke: Host steht, eigene Uhr läuft allein weiter

        const auto s = processor.currentSettings();
        const float smooth = 1.0f - std::exp (-(float) dt / 0.04f);   // Höhe leicht geglättet (40 ms)
        for (int v = 0; v < EnsembleDsp::maxVoices; ++v)
        {
            auto& sp = slow[(size_t) v];
            auto& fp = fast[(size_t) v];
            sp += EnsembleDsp::slowRateHz (s.motion) * EnsembleDsp::slowFactor (v) * dt;
            fp += EnsembleDsp::fastRateHz (s.motion) * EnsembleDsp::fastFactor (v) * dt;
            if (live)
            {
                // sanft zur Phase des DSP ziehen (kürzester Weg auf dem Kreis)
                auto pull = [] (double& own, double target) { own += 0.15 * (target - own - std::round (target - own)); };
                pull (sp, processor.dsp.getSlowPhase (v));
                pull (fp, processor.dsp.getFastPhase (v));
            }
            sp -= std::floor (sp);
            fp -= std::floor (fp);

            const float c = EnsembleDsp::voiceCents (v, sp, fp, s.detune, s.motion);
            centsNow[(size_t) v] = c;
            height[(size_t) v] += smooth * (c - height[(size_t) v]);
        }
        repaint();
    }

    EnsembleProcessor& processor;
    std::array<double, EnsembleDsp::maxVoices> slow {}, fast {};
    std::array<float, EnsembleDsp::maxVoices> height {}, centsNow {};
    double lastTime = 0.0;
    int idleTicks = 0;
    juce::uint32 lastCount = 0;
};

std::unique_ptr<Component> EnsembleProcessor::createDisplay() { return std::make_unique<EnsembleDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EnsembleProcessor(); }
