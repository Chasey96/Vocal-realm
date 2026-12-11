#pragma once

#include "Common.h"
#include "HostedSlot.h"
#include <atomic>
#include <memory>
#include <map>

namespace lw
{
    struct FxParams
    {
        int   throwTiming = 6;       // 1/4
        int   throwStyle = 0;
        float throwFeedback = 0.42f;
        float throwTone = 0.0f;
        float throwWidth = 0.8f;

        int   stutterRate = 3;       // 1/16
        int   stutterRepeats = 4;
        int   stutterPosition = 0;   // 0 = after the word, 1 = before it
        float stutterTone = 0.0f;

        int   reverbMode = 0;        // 0 = reverse swell, 1 = tail
        float reverbLength = 1.6f;   // seconds
        float reverbSize = 0.75f;
        float reverbTone = 0.0f;

        float duck = 0.5f;
    };

    enum DirtyBits : juce::uint32
    {
        dirtyThrow   = 1u << 0,
        dirtyStutter = 1u << 1,
        dirtyReverb  = 1u << 2,
        dirtyPost    = 1u << 3,
        dirtyAll     = 0xffu
    };

    /** Settings for one section after its own overrides are applied. */
    struct ResolvedSpot
    {
        int throwTiming; float throwFeedback;
        int stutterRate; int stutterRepeats;
        int reverbMode;  float reverbLength;
        float gain;
    };

    struct RenderRequest
    {
        std::shared_ptr<const juce::AudioBuffer<float>> vocal; // mono
        double sampleRate = 48000.0;
        double bpm = 120.0;
        double ppqAtVocalStart = 0.0;
        juce::int64 vocalOffset = 0;      // project sample position of vocal[0]
        std::vector<Spot> spots;
        FxParams params;
        HostedSlot* throwHost = nullptr;  // set when a third-party delay is the throw engine
        HostedSlot* reverbHost = nullptr; // set when a third-party reverb is the reverb engine
        juce::uint32 dirty = dirtyAll;

        ResolvedSpot resolve (const Spot& s) const
        {
            ResolvedSpot r;
            const bool own = s.choice >= 0, ownAmt = s.amount >= 0.0f;
            r.throwTiming    = (s.type == FxType::throwFx && own)    ? s.choice : params.throwTiming;
            r.throwFeedback  = (s.type == FxType::throwFx && ownAmt) ? s.amount : params.throwFeedback;
            r.stutterRate    = (s.type == FxType::stutter && own)    ? s.choice : params.stutterRate;
            r.stutterRepeats = (s.type == FxType::stutter && ownAmt) ? juce::roundToInt (s.amount) : params.stutterRepeats;
            r.reverbMode     = (s.type == FxType::reverb && own)     ? s.choice : params.reverbMode;
            r.reverbLength   = (s.type == FxType::reverb && ownAmt)  ? s.amount : params.reverbLength;
            r.gain = juce::Decibels::decibelsToGain (s.levelDb, -60.0f);
            return r;
        }
    };

    /** A short piece of effect audio. 'start' is relative to vocal[0] and may be negative. */
    struct Clip
    {
        juce::int64 start = 0;
        int spotId = -1;                // section this came from (-1 = several, e.g. a hosted plugin run)
        juce::AudioBuffer<float> audio; // stereo
        juce::int64 end() const { return start + audio.getNumSamples(); }
    };

    using ClipPtr = std::shared_ptr<const Clip>;

    /** Finished effect stems (toned and ducked). Mix levels are applied at playback / export.
        Clips are shared and never modified once made, so this is cheap to rebuild. */
    struct RenderedFx
    {
        double sampleRate = 48000.0;
        juce::int64 vocalOffset = 0;       // project sample position of vocal[0]
        juce::int64 vocalLength = 0;
        std::vector<ClipPtr> stems[numFxTypes];

        static constexpr int overviewHop = 256;
        std::vector<float> overview[numFxTypes]; // peak per hop, indexed from vocal[0]

        juce::int64 lastSample() const
        {
            juce::int64 e = vocalLength;
            for (auto& s : stems)
                for (auto& c : s)
                    e = juce::jmax (e, c->end());
            return e;
        }

        /** Adds stem k into dest for vocal-relative range [from, from + numSamples). */
        void mixInto (int k, juce::AudioBuffer<float>& dest, int destOffset, juce::int64 from, int numSamples, float gain) const
        {
            if (gain <= 0.0f)
                return;

            for (auto& c : stems[k])
            {
                const juce::int64 a = juce::jmax (from, c->start);
                const juce::int64 b = juce::jmin (from + numSamples, c->end());
                if (b <= a)
                    continue;
                const int n = (int) (b - a);
                const int src = (int) (a - c->start);
                const int dst = destOffset + (int) (a - from);
                for (int ch = 0; ch < juce::jmin (2, dest.getNumChannels()); ++ch)
                    dest.addFrom (ch, dst, c->audio, juce::jmin (ch, c->audio.getNumChannels() - 1), src, n, gain);
            }
        }
    };

    class FxRenderer
    {
    public:
        /** Renders effects. Every spot's effect is cached, so toggling one spot only renders that one.
            Returns nullptr if aborted. */
        std::unique_ptr<RenderedFx> render (const RenderRequest&, const std::atomic<bool>& abort);

        void invalidate();

    private:
        using Key = juce::uint64;
        struct Cached { Key key; ClipPtr clip; };

        ClipPtr renderThrowSpot   (const RenderRequest&, const Spot&) const;
        ClipPtr renderStutterSpot (const RenderRequest&, const Spot&) const;
        ClipPtr renderReverbSpot  (const RenderRequest&, const Spot&) const;
        Key spotKey (const RenderRequest&, const Spot&) const;
        Key hostedKey (const RenderRequest&, FxType) const;

        bool renderHostedThrow  (const RenderRequest&, std::vector<ClipPtr>&, const std::atomic<bool>&);
        bool renderHostedReverb (const RenderRequest&, std::vector<ClipPtr>&, const std::atomic<bool>&);
        bool renderHosted (const RenderRequest&, HostedSlot&, const std::vector<const Spot*>&, bool reversed,
                           double preSec, double postSec, std::vector<Clip>&, const std::atomic<bool>&);

        void computeDuckEnvelope (const RenderRequest&);

        std::map<int, Cached> spotCache;               // builtin raw clip per spot id
        struct PostEntry { Key key; ClipPtr post; ClipPtr raw; }; // raw kept alive so its address can't be reused
        std::map<const Clip*, PostEntry> postCache;     // toned/ducked clip per raw clip
        std::vector<ClipPtr> hostedRaw[numFxTypes];
        Key hostedSig[numFxTypes] = {};
        bool hostedValid[numFxTypes] = {};

        std::vector<float> duckGain;
        const void* lastVocal = nullptr;
        float lastDuck = -1.0f;
    };
}
