#pragma once
#include <JuceHeader.h>
#include <vector>

struct Truth { juce::int64 lineStart, lineEnd, lastWordStart, firstWordEnd; std::vector<std::pair<juce::int64, juce::int64>> words; };

// Builds a fake rap vocal: syllables (voiced tones with noise) grouped into lines separated by pauses
static juce::AudioBuffer<float> makeVocal (double sr, double seconds, std::vector<Truth>& truth, juce::Random& rnd)
{
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (1, n);
    b.clear();
    auto* d = b.getWritePointer (0);

    // background noise floor (-60 dB) like a real recording
    for (int i = 0; i < n; ++i)
        d[i] = (rnd.nextFloat() * 2.0f - 1.0f) * 0.001f;

    double t = 0.8;
    while (t < seconds - 3.0)
    {
        Truth tr {};
        tr.lineStart = (juce::int64) (t * sr);
        const int syllables = 4 + rnd.nextInt (6);
        juce::int64 lastStart = 0;
        for (int s = 0; s < syllables; ++s)
        {
            const double dur = 0.14 + rnd.nextDouble() * 0.2;
            const double f0 = 140.0 + rnd.nextDouble() * 90.0;
            const float amp = 0.25f + rnd.nextFloat() * 0.3f;
            const auto a = (juce::int64) (t * sr), len = (juce::int64) (dur * sr);
            if (s == 0) tr.firstWordEnd = a + len;
            tr.words.push_back ({ a, a + len });
            lastStart = a;
            for (juce::int64 i = 0; i < len && a + i < n; ++i)
            {
                const double ph = (double) i / sr;
                const float env = (float) std::sin (juce::MathConstants<double>::pi * (double) i / (double) len);
                float x = 0.0f;
                for (int h = 1; h <= 6; ++h)
                    x += (float) std::sin (juce::MathConstants<double>::twoPi * f0 * h * ph) / (float) h;
                x += (rnd.nextFloat() * 2.0f - 1.0f) * 0.15f;
                d[a + i] += amp * env * std::pow (env, 0.3f) * x * 0.5f;
            }
            t += dur + 0.04 + rnd.nextDouble() * 0.05; // dip between syllables
        }
        tr.lastWordStart = lastStart;
        tr.lineEnd = (juce::int64) ((t - 0.05) * sr);
        truth.push_back (tr);
        t += 0.6 + rnd.nextDouble() * 1.2; // pause between lines
    }
    return b;
}

