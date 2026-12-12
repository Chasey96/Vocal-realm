#pragma once

#include <JuceHeader.h>
#include <vector>

namespace lw
{
    enum class FxType { throwFx = 0, stutter = 1, reverb = 2 };
    constexpr int numFxTypes = 3;

    inline juce::String fxName (FxType t)
    {
        switch (t)
        {
            case FxType::throwFx: return "Delay";
            case FxType::stutter: return "Stutter";
            case FxType::reverb:  return "Reverb";
        }
        return {};
    }

    /** One place in the vocal where an effect can go.
        Positions are in samples, relative to the start of the captured vocal. */
    struct Spot
    {
        int id = 0;
        juce::int64 wordStart = 0;
        juce::int64 wordEnd = 0;
        FxType type = FxType::throwFx;
        bool enabled = true;
        bool autoPlaced = false; // placed by auto effects; becomes false as soon as you touch it

        // Per-section settings. Negative values mean "follow the main knobs".
        float levelDb = 0.0f; // section level
        int choice = -1;      // Throw: timing index, Stutter: rate index, Reverb: 0 swell / 1 tail
        float amount = -1.0f; // Throw: feedback (0..0.9), Stutter: repeats, Reverb: length in seconds
    };

    struct Word
    {
        juce::int64 start = 0, end = 0;
    };

    // ---- musical note lengths (in quarter notes) --------------------------
    inline const juce::StringArray& throwTimingNames()
    {
        static juce::StringArray s { "1/16", "1/16 D", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1/2 D" };
        return s;
    }

    inline double throwTimingBeats (int index)
    {
        static const double v[] = { 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0 };
        return v[juce::jlimit (0, 9, index)];
    }

    inline const juce::StringArray& stutterRateNames()
    {
        static juce::StringArray s { "1/64", "1/32", "1/16 T", "1/16", "1/8 T", "1/8" };
        return s;
    }

    inline double stutterRateBeats (int index)
    {
        static const double v[] = { 1.0 / 16.0, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5 };
        return v[juce::jlimit (0, 5, index)];
    }

    inline const juce::StringArray& throwStyleNames()
    {
        static juce::StringArray s { "Clean", "Phone", "Tape", "Dark", "Lo-Fi" };
        return s;
    }

    inline juce::int64 beatsToSamples (double beats, double bpm, double sr)
    {
        return (juce::int64) std::llround (beats * 60.0 / juce::jmax (20.0, bpm) * sr);
    }

    // ---- colour scheme ------------------------------------------------------
    namespace colours
    {
        const juce::Colour bg        { 0xff09090e };
        const juce::Colour surface   { 0xff111118 };   // cards
        const juce::Colour surface2  { 0xff181821 };   // controls on cards
        const juce::Colour inset     { 0xff0c0c12 };   // timeline background
        const juce::Colour line      { 0xff25252f };   // hairlines
        const juce::Colour text      { 0xffececf1 };
        const juce::Colour textDim   { 0xff8b8b9b };
        const juce::Colour throwCol  { 0xffff7a3d };   // delays: warm orange
        const juce::Colour stutterCol{ 0xffc8f542 };   // stutters: acid lime
        const juce::Colour reverbCol { 0xff9b87ff };   // reverb: soft violet
        const juce::Colour vocal     { 0xffe6e1d8 };
        const juce::Colour danger    { 0xffff4d6a };

        // older names
        const juce::Colour panel   = surface;
        const juce::Colour panelHi = surface2;
        const juce::Colour outline = line;
    }

    inline juce::Colour fxColour (FxType t)
    {
        switch (t)
        {
            case FxType::throwFx: return colours::throwCol;
            case FxType::stutter: return colours::stutterCol;
            case FxType::reverb:  return colours::reverbCol;
        }
        return colours::text;
    }

    // ---- simple TPT state variable filter (offline use) --------------------
    struct SVF
    {
        float g = 0, k = 1.41421356f, a1 = 0, a2 = 0, a3 = 0;
        float ic1 = 0, ic2 = 0;

        void set (double cutoff, double sr, double q = 0.7071)
        {
            cutoff = juce::jlimit (10.0, sr * 0.49, cutoff);
            g = (float) std::tan (juce::MathConstants<double>::pi * cutoff / sr);
            k = (float) (1.0 / q);
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }

        void reset() { ic1 = ic2 = 0; }

        // returns low-pass, writes high-pass and band-pass
        inline float process (float x, float& hp, float& bp)
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            bp = v1;
            const float lp = v2;
            hp = x - k * v1 - v2;
            return lp;
        }

        inline float lp (float x) { float h, b; return process (x, h, b); }
        inline float hp (float x) { float h, b; process (x, h, b); return h; }
    };

    /** Tilt-style tone control: <0 darkens (low-pass), >0 thins (high-pass). */
    struct ToneFilter
    {
        SVF f[2];
        float tone = 0;

        void set (float t, double sr)
        {
            tone = t;
            for (auto& s : f)
            {
                if (t < 0) s.set (20000.0 * std::pow (1200.0 / 20000.0, (double) -t), sr);
                else       s.set (30.0 * std::pow (1400.0 / 30.0, (double) t), sr);
                s.reset();
            }
        }

        inline float process (int ch, float x)
        {
            if (std::abs (tone) < 0.01f) return x;
            return tone < 0 ? f[ch].lp (x) : f[ch].hp (x);
        }
    };
}
