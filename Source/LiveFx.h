#pragma once

#include "Common.h"
#include <algorithm>
#include <cmath>

namespace lw
{
    /** Values for the live stage. All of these can be automated in the DAW. */
    struct LiveParams
    {
        float tone[numFxTypes] = { 0.0f, 0.0f, 0.0f };  // -1 dark .. +1 bright
        float width = 0.8f;                             // delay stereo width
        float duck = 0.5f;                              // 0..1
        float gain[numFxTypes] = { 1.0f, 1.0f, 1.0f };  // mix level of each effect (0 when switched off)
    };

    /** Real-time stage after the rendered effects: tone, delay width, ducking and mix.
        Used for playback, in-plugin preview and export, so all three sound the same. */
    class LiveFx
    {
    public:
        /** The "loud" level of a vocal (95th percentile of its envelope), used to scale ducking. */
        static float referenceLevel (const juce::AudioBuffer<float>& vocal, double sr)
        {
            const int n = vocal.getNumSamples();
            if (n == 0) return 1.0f;
            const float* v = vocal.getReadPointer (0);
            const float att = (float) std::exp (-1.0 / (0.004 * sr));
            const float rel = (float) std::exp (-1.0 / (0.20 * sr));
            std::vector<float> samples;
            samples.reserve ((size_t) n / 64 + 1);
            float e = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float a = std::abs (v[i]);
                e = a > e ? att * e + (1.0f - att) * a : rel * e + (1.0f - rel) * a;
                if ((i & 63) == 0) samples.push_back (e);
            }
            std::sort (samples.begin(), samples.end());
            return juce::jmax (1.0e-5f, samples[(size_t) (0.95 * (double) (samples.size() - 1))]);
        }

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            att = (float) std::exp (-1.0 / (0.004 * sr));
            rel = (float) std::exp (-1.0 / (0.20 * sr));
            reset();
        }

        void reset()
        {
            env = 0.0f;
            for (auto& st : filters)
                for (auto& f : st)
                    f.reset();
            first = true;
        }

        /** Processes n samples of the three stems (stereo, untouched) and ADDS the result to out at outOffset.
            sidechain is the dry vocal for ducking (may be nullptr). */
        void process (juce::AudioBuffer<float>* stems, const float* sidechain, int n, const LiveParams& p,
                      float duckRef, juce::AudioBuffer<float>& out, int outOffset)
        {
            if (n <= 0) return;

            for (int k = 0; k < numFxTypes; ++k)
            {
                if (first || std::abs (p.tone[k] - tone[k]) > 0.002f)
                    setTone (k, p.tone[k]);
            }
            if (first)
            {
                for (int k = 0; k < numFxTypes; ++k) gain[k] = p.gain[k];
                width = p.width;
                first = false;
            }

            const float invRef = 1.0f / juce::jmax (1.0e-5f, duckRef);
            const float duckAmt = juce::jlimit (0.0f, 1.0f, p.duck);
            const float inv = 1.0f / (float) n;
            float* oL = out.getWritePointer (0, outOffset);
            float* oR = out.getWritePointer (juce::jmin (1, out.getNumChannels() - 1), outOffset);

            for (int i = 0; i < n; ++i)
            {
                // ducking follows the dry vocal
                float d = 1.0f;
                if (sidechain != nullptr)
                {
                    const float a = std::abs (sidechain[i]);
                    env = a > env ? att * env + (1.0f - att) * a : rel * env + (1.0f - rel) * a;
                    if (duckAmt > 0.0f)
                        d = 1.0f - duckAmt * 0.95f * std::pow (juce::jmin (1.0f, env * invRef), 0.6f);
                }

                const float t = (float) (i + 1) * inv; // ramps so automation is smooth
                for (int k = 0; k < numFxTypes; ++k)
                {
                    const float g = gain[k] + (p.gain[k] - gain[k]) * t;
                    if (g <= 0.0f && gain[k] <= 0.0f) continue;

                    float l = stems[k].getSample (0, i);
                    float r = stems[k].getSample (1, i);
                    if (l == 0.0f && r == 0.0f && silent (k)) continue;

                    if (mode[k] < 0)      { l = filters[k][0].lp (l); r = filters[k][1].lp (r); }
                    else if (mode[k] > 0) { l = filters[k][0].hp (l); r = filters[k][1].hp (r); }

                    if (k == (int) FxType::throwFx)
                    {
                        const float w = width + (p.width - width) * t;
                        const float m = 0.5f * (l + r), s = 0.5f * (l - r) * w;
                        const float comp = 1.0f + (1.0f - w);
                        l = (m + s) * comp;
                        r = (m - s) * comp;
                    }
                    if (k != (int) FxType::stutter)
                    {
                        l *= d;
                        r *= d;
                    }
                    oL[i] += l * g;
                    oR[i] += r * g;
                }
            }

            for (int k = 0; k < numFxTypes; ++k) gain[k] = p.gain[k];
            width = p.width;
        }

    private:
        void setTone (int k, float t)
        {
            tone[k] = t;
            if (std::abs (t) < 0.01f) { mode[k] = 0; return; }
            const int newMode = t < 0 ? -1 : 1;
            const double cutoff = t < 0 ? 20000.0 * std::pow (1200.0 / 20000.0, (double) -t)
                                        : 30.0 * std::pow (1400.0 / 30.0, (double) t);
            for (auto& f : filters[k])
            {
                if (newMode != mode[k]) f.reset();
                f.set (cutoff, sr);
            }
            mode[k] = newMode;
        }

        // lets us skip filtering silence (filters must still ring out, so only skip once settled)
        bool silent (int k) const
        {
            return std::abs (filters[k][0].ic1) + std::abs (filters[k][0].ic2)
                 + std::abs (filters[k][1].ic1) + std::abs (filters[k][1].ic2) < 1.0e-7f;
        }

        double sr = 48000.0;
        float att = 0.0f, rel = 0.0f, env = 0.0f;
        SVF filters[numFxTypes][2];
        int mode[numFxTypes] = { 0, 0, 0 };
        float tone[numFxTypes] = { 0, 0, 0 };
        float gain[numFxTypes] = { 0, 0, 0 };
        float width = 1.0f;
        bool first = true;
    };
}
