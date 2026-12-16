#pragma once
#include "PadModel.h"

// Built-in drum sounds, generated in code so the plugin makes noise out of the box.
namespace DefaultSounds
{
    inline const char* names[10] = { "Kick", "Snare", "Closed Hat", "Open Hat", "Clap",
                                     "Rim", "Low Tom", "Mid Tom", "High Tom", "Crash" };

    inline std::shared_ptr<const pf::SampleData> make (int id, double sr = 44100.0)
    {
        auto d = std::make_shared<pf::SampleData>();
        d->sampleRate = sr;
        d->name = names[id];
        d->path = "builtin:" + juce::String (id);

        const double lens[10] = { 0.50, 0.30, 0.08, 0.40, 0.30, 0.06, 0.35, 0.35, 0.35, 1.20 };
        const int n = (int) (lens[id] * sr);
        d->audio.setSize (1, n);
        d->audio.clear();
        auto* x = d->audio.getWritePointer (0);

        juce::Random rnd (1234 + id);
        const double twoPi = 6.283185307179586;
        double phase = 0.0, prevNoise = 0.0;

        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const double noise = rnd.nextFloat() * 2.0 - 1.0;
            const double hp = noise - prevNoise;   // crude high-pass
            prevNoise = noise;
            double v = 0.0;

            switch (id)
            {
                case 0: // kick
                {
                    const double f = 45.0 + 105.0 * std::exp (-t * 28.0);
                    phase += twoPi * f / sr;
                    v = std::sin (phase) * std::exp (-t * 7.0) + 0.3 * noise * std::exp (-t * 400.0);
                    break;
                }
                case 1: // snare
                {
                    phase += twoPi * 190.0 / sr;
                    v = 0.5 * std::sin (phase) * std::exp (-t * 25.0) + 0.35 * hp * std::exp (-t * 14.0);
                    break;
                }
                case 2: v = 0.6 * hp * std::exp (-t * 60.0); break;   // closed hat
                case 3: v = 0.6 * hp * std::exp (-t * 9.0);  break;   // open hat
                case 4: // clap
                {
                    double env = 0.0;
                    for (int k = 0; k < 3; ++k)
                        if (t >= k * 0.011) env += std::exp (-(t - k * 0.011) * 300.0);
                    if (t >= 0.033) env += 0.8 * std::exp (-(t - 0.033) * 20.0);
                    v = 0.5 * hp * env;
                    break;
                }
                case 5: // rim
                {
                    phase += twoPi * 820.0 / sr;
                    v = std::sin (phase) * std::exp (-t * 90.0) + 0.3 * noise * std::exp (-t * 300.0);
                    break;
                }
                case 6: case 7: case 8: // toms
                {
                    const double f0 = id == 6 ? 110.0 : id == 7 ? 150.0 : 200.0;
                    const double f = f0 * (1.0 + 0.6 * std::exp (-t * 18.0));
                    phase += twoPi * f / sr;
                    v = std::sin (phase) * std::exp (-t * 9.0);
                    break;
                }
                default: v = 0.5 * hp * std::exp (-t * 3.2); break;  // crash
            }
            x[i] = (float) v;
        }

        const float peak = d->audio.getMagnitude (0, n);
        if (peak > 0.0f) d->audio.applyGain (0.9f / peak);
        return d;
    }
}
