#include "FxRenderer.h"
#include <algorithm>
#include <cmath>

namespace lw
{
namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    inline float edgeFade (juce::int64 fromStart, juce::int64 toEnd, juce::int64 fadeIn, juce::int64 fadeOut)
    {
        float g = 1.0f;
        if (fromStart < fadeIn) g *= (float) fromStart / (float) juce::jmax ((juce::int64) 1, fadeIn);
        if (toEnd < fadeOut)    g *= (float) toEnd / (float) juce::jmax ((juce::int64) 1, fadeOut);
        return g;
    }

    /** Trims silent samples off the end of a clip (keeps a short margin). */
    void trimTail (Clip& c, float thresh = 1.0e-4f)
    {
        int last = -1;
        for (int ch = 0; ch < c.audio.getNumChannels(); ++ch)
        {
            auto* d = c.audio.getReadPointer (ch);
            for (int i = c.audio.getNumSamples() - 1; i > last; --i)
                if (std::abs (d[i]) > thresh) { last = i; break; }
        }
        const int newLen = juce::jmin (c.audio.getNumSamples(), last + 64);
        if (newLen <= 0)
            c.audio.setSize (2, 0);
        else if (newLen < c.audio.getNumSamples())
            c.audio.setSize (2, newLen, true, true, false);
    }

    /** Copies vocal[ws..we) into dst (both channels) at dstPos with short fades. */
    void writeWord (juce::AudioBuffer<float>& dst, int dstPos, const juce::AudioBuffer<float>& vocal,
                    juce::int64 ws, juce::int64 we, double sr, bool reversed, float gain = 1.0f)
    {
        ws = juce::jlimit ((juce::int64) 0, (juce::int64) vocal.getNumSamples(), ws);
        we = juce::jlimit (ws, (juce::int64) vocal.getNumSamples(), we);
        const int len = (int) (we - ws);
        const auto fade = (juce::int64) (sr * 0.004);
        const float* v = vocal.getReadPointer (0);

        for (int i = 0; i < len; ++i)
        {
            const int d = dstPos + i;
            if (d < 0 || d >= dst.getNumSamples())
                continue;
            const juce::int64 srcIdx = reversed ? (we - 1 - i) : (ws + i);
            const float g = edgeFade (srcIdx - ws, we - srcIdx, fade, fade);
            const float s = v[srcIdx] * g * gain;
            dst.addSample (0, d, s);
            dst.addSample (1, d, s);
        }
    }

    void reverseBuffer (juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            auto* d = b.getWritePointer (ch);
            std::reverse (d, d + b.getNumSamples());
        }
    }

    /** Fractional delay line. */
    struct DelayLine
    {
        std::vector<float> buf;
        int w = 0;

        void init (int size) { buf.assign ((size_t) juce::jmax (4, size), 0.0f); w = 0; }

        inline float read (double delay) const
        {
            const int n = (int) buf.size();
            double rp = (double) w - delay;
            while (rp < 0) rp += n;
            const int i0 = (int) rp;
            const float frac = (float) (rp - i0);
            const float a = buf[(size_t) (i0 % n)];
            const float b = buf[(size_t) ((i0 + 1) % n)];
            return a + (b - a) * frac;
        }

        inline void write (float x)
        {
            buf[(size_t) w] = x;
            if (++w >= (int) buf.size()) w = 0;
        }
    };

    struct ThrowStyle
    {
        double loopHp = 120, loopLp = 10000, preHp = 0, preLp = 0;
        float drive = 0.0f;   // pre-saturation amount
        bool loopSat = false;
        double wowDepth = 0, wowRate = 0;
        int crushHold = 0, crushBits = 0;
    };

    ThrowStyle getStyle (int idx)
    {
        ThrowStyle s;
        switch (idx)
        {
            case 1: // Phone
                s.preHp = 450; s.preLp = 2900; s.drive = 3.0f; s.loopHp = 500; s.loopLp = 3200; break;
            case 2: // Tape
                s.drive = 1.6f; s.loopSat = true; s.loopHp = 90; s.loopLp = 5200; s.wowDepth = 0.0025; s.wowRate = 0.7; break;
            case 3: // Dark
                s.loopHp = 160; s.loopLp = 2100; break;
            case 4: // Lo-Fi
                s.loopHp = 250; s.loopLp = 3800; s.crushHold = 4; s.crushBits = 7; s.drive = 1.2f; break;
            default: // Clean
                s.loopHp = 110; s.loopLp = 11000; break;
        }
        return s;
    }

    inline double ppqAt (const RenderRequest& rq, juce::int64 vocalIdx)
    {
        return rq.ppqAtVocalStart + (double) vocalIdx / rq.sampleRate * rq.bpm / 60.0;
    }

    inline juce::int64 idxAtPpq (const RenderRequest& rq, double ppq)
    {
        return (juce::int64) std::llround ((ppq - rq.ppqAtVocalStart) * 60.0 / rq.bpm * rq.sampleRate);
    }
}

namespace
{
    struct Hasher
    {
        juce::uint64 h = 1469598103934665603ull;
        Hasher& add (const void* data, size_t n)
        {
            auto* d = static_cast<const juce::uint8*> (data);
            for (size_t i = 0; i < n; ++i) { h ^= d[i]; h *= 1099511628211ull; }
            return *this;
        }
        template <typename T> Hasher& operator<< (T v) { return add (&v, sizeof (T)); }
    };
}

void FxRenderer::invalidate()
{
    spotCache.clear();
    postCache.clear();
    for (int k = 0; k < numFxTypes; ++k) { hostedRaw[k].clear(); hostedValid[k] = false; }
    lastDuck = -1.0f;
}

FxRenderer::Key FxRenderer::spotKey (const RenderRequest& rq, const Spot& s) const
{
    const auto& p = rq.params;
    const auto r = rq.resolve (s);
    Hasher h;
    h << (int) s.type << s.wordStart << s.wordEnd << rq.sampleRate << r.gain;
    switch (s.type)
    {
        case FxType::throwFx: h << r.throwTiming << p.throwStyle << r.throwFeedback << p.throwWidth << rq.bpm; break;
        case FxType::stutter: h << r.stutterRate << r.stutterRepeats << p.stutterPosition << rq.bpm << rq.ppqAtVocalStart; break;
        case FxType::reverb:  h << r.reverbMode << r.reverbLength << p.reverbSize; break;
    }
    return h.h;
}

FxRenderer::Key FxRenderer::hostedKey (const RenderRequest& rq, FxType type) const
{
    Hasher h;
    h << rq.sampleRate << rq.bpm << rq.ppqAtVocalStart << rq.vocalOffset;
    for (auto& s : rq.spots)
    {
        if (s.enabled && s.type == type)
        {
            const auto r = rq.resolve (s);
            h << s.id << s.wordStart << s.wordEnd << r.gain;
            if (type == FxType::reverb) h << r.reverbMode << r.reverbLength;
        }
    }
    return h.h;
}

//==============================================================================
std::unique_ptr<RenderedFx> FxRenderer::render (const RenderRequest& rq, const std::atomic<bool>& abort)
{
    auto out = std::make_unique<RenderedFx>();
    if (rq.vocal == nullptr || rq.vocal->getNumSamples() == 0)
        return out;

    if (rq.vocal.get() != lastVocal)
    {
        invalidate();
        lastVocal = rq.vocal.get();
    }

    out->sampleRate = rq.sampleRate;
    out->vocalOffset = rq.vocalOffset;
    out->vocalLength = rq.vocal->getNumSamples();

    // ---- raw effect clips ------------------------------------------------------
    std::vector<ClipPtr> raw[numFxTypes];
    std::map<int, Cached> newSpotCache;
    HostedSlot* hosts[numFxTypes] = { rq.throwHost, nullptr, rq.reverbHost };

    for (int k = 0; k < numFxTypes; ++k)
    {
        const auto type = (FxType) k;

        if (hosts[k] != nullptr && hosts[k]->isLoaded())
        {
            const auto sig = hostedKey (rq, type);
            const bool bitDirty = (rq.dirty & (1u << k)) != 0;
            if (! hostedValid[k] || sig != hostedSig[k] || bitDirty)
            {
                std::vector<ClipPtr> clips;
                const bool ok = type == FxType::throwFx ? renderHostedThrow (rq, clips, abort)
                                                        : renderHostedReverb (rq, clips, abort);
                if (! ok)
                {
                    hostedValid[k] = false;
                    return nullptr;
                }
                hostedRaw[k] = std::move (clips);
                hostedSig[k] = sig;
                hostedValid[k] = true;
            }
            raw[k] = hostedRaw[k];
            continue;
        }

        hostedValid[k] = false;
        hostedRaw[k].clear();

        for (auto& s : rq.spots)
        {
            if (! s.enabled || s.type != type)
                continue;
            if (abort.load())
                return nullptr;

            const auto key = spotKey (rq, s);
            auto it = spotCache.find (s.id);
            ClipPtr clip;
            if (it != spotCache.end() && it->second.key == key)
                clip = it->second.clip;
            else if (type == FxType::throwFx) clip = renderThrowSpot (rq, s);
            else if (type == FxType::stutter) clip = renderStutterSpot (rq, s);
            else                              clip = renderReverbSpot (rq, s);

            if (clip != nullptr && clip->spotId != s.id)
            {
                auto tagged = std::make_shared<Clip> (*clip);
                tagged->spotId = s.id;
                clip = tagged;
            }
            newSpotCache[s.id] = { key, clip };
            if (clip != nullptr && clip->audio.getNumSamples() > 0)
                raw[k].push_back (clip);
        }
    }
    spotCache = std::move (newSpotCache);

    if (std::abs (rq.params.duck - lastDuck) > 1.0e-4f || duckGain.size() != (size_t) rq.vocal->getNumSamples())
        computeDuckEnvelope (rq);

    // ---- post: tone + ducking (cached per clip) --------------------------------
    const float tones[numFxTypes] = { rq.params.throwTone, rq.params.stutterTone, rq.params.reverbTone };
    const bool ducked[numFxTypes] = { true, false, true };
    const auto vocalLen = (juce::int64) duckGain.size();
    std::map<const Clip*, PostEntry> newPost;

    for (int k = 0; k < numFxTypes; ++k)
    {
        Hasher ph;
        ph << tones[k] << (ducked[k] ? lastDuck : -1.0f);
        const Key postKey = ph.h;

        for (const auto& rc : raw[k])
        {
            if (abort.load())
                return nullptr;

            auto it = postCache.find (rc.get());
            if (it != postCache.end() && it->second.key == postKey)
            {
                newPost[rc.get()] = it->second;
                out->stems[k].push_back (it->second.post);
                continue;
            }

            auto c = std::make_shared<Clip>();
            c->start = rc->start;
            c->spotId = rc->spotId;
            c->audio.makeCopyOf (rc->audio);

            ToneFilter tf;
            tf.set (tones[k], rq.sampleRate);

            for (int ch = 0; ch < c->audio.getNumChannels(); ++ch)
            {
                auto* d = c->audio.getWritePointer (ch);
                for (int i = 0; i < c->audio.getNumSamples(); ++i)
                {
                    float x = tf.process (ch, d[i]);
                    if (ducked[k])
                    {
                        const auto vi = c->start + i;
                        if (vi >= 0 && vi < vocalLen)
                            x *= duckGain[(size_t) vi];
                    }
                    d[i] = x;
                }
            }

            ClipPtr done = c;
            newPost[rc.get()] = { postKey, done, rc };
            out->stems[k].push_back (done);
        }
    }
    postCache = std::move (newPost);

    // ---- overview for the editor ------------------------------------------------
    for (int k = 0; k < numFxTypes; ++k)
    {
        const auto hop = RenderedFx::overviewHop;
        auto& ov = out->overview[k];
        ov.assign ((size_t) (vocalLen / hop + 1), 0.0f);
        for (const auto& c : out->stems[k])
        {
            for (int ch = 0; ch < c->audio.getNumChannels(); ++ch)
            {
                auto* d = c->audio.getReadPointer (ch);
                for (int i = 0; i < c->audio.getNumSamples(); i += 4)
                {
                    const auto vi = c->start + i;
                    if (vi < 0) continue;
                    const auto bin = (size_t) (vi / hop);
                    if (bin >= ov.size()) break;
                    ov[bin] = std::max (ov[bin], std::abs (d[i]));
                }
            }
        }
    }

    return out;
}

//==============================================================================
void FxRenderer::computeDuckEnvelope (const RenderRequest& rq)
{
    lastDuck = rq.params.duck;
    const int n = rq.vocal->getNumSamples();
    const float* v = rq.vocal->getReadPointer (0);
    const double sr = rq.sampleRate;

    std::vector<float> env ((size_t) n);
    const float att = (float) std::exp (-1.0 / (0.004 * sr));
    const float rel = (float) std::exp (-1.0 / (0.20 * sr));
    float e = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float a = std::abs (v[i]);
        e = a > e ? att * e + (1.0f - att) * a : rel * e + (1.0f - rel) * a;
        env[(size_t) i] = e;
    }

    std::vector<float> samples;
    samples.reserve ((size_t) n / 64 + 1);
    for (int i = 0; i < n; i += 64)
        samples.push_back (env[(size_t) i]);
    std::sort (samples.begin(), samples.end());
    const float ref = juce::jmax (1.0e-5f, samples.empty() ? 1.0f : samples[(size_t) (0.95 * (double) (samples.size() - 1))]);

    duckGain.resize ((size_t) n);
    const float amount = juce::jlimit (0.0f, 1.0f, rq.params.duck);
    for (int i = 0; i < n; ++i)
    {
        const float x = juce::jmin (1.0f, env[(size_t) i] / ref);
        duckGain[(size_t) i] = 1.0f - amount * 0.95f * std::pow (x, 0.6f); // up to about -26 dB
    }
}

//==============================================================================
bool FxRenderer::renderHosted (const RenderRequest& rq, HostedSlot& host, const std::vector<const Spot*>& spots, bool reversed,
                               double preSec, double postSec, std::vector<Clip>& clips, const std::atomic<bool>& abort)
{
    // Group nearby sections into runs so silence between them is skipped entirely
    struct Run { juce::int64 a, b; std::vector<const Spot*> spots; };
    std::vector<const Spot*> list (spots);
    std::sort (list.begin(), list.end(), [] (auto* x, auto* y) { return x->wordStart < y->wordStart; });

    const auto pre = (juce::int64) (preSec * rq.sampleRate);
    const auto post = (juce::int64) (postSec * rq.sampleRate);

    std::vector<Run> runs;
    for (auto* s : list)
    {
        const auto a = s->wordStart - pre;
        const auto b = s->wordEnd + post;
        if (! runs.empty() && a <= runs.back().b)
        {
            runs.back().b = juce::jmax (runs.back().b, b);
            runs.back().spots.push_back (s);
        }
        else
            runs.push_back ({ a, b, { s } });
    }

    for (auto& run : runs)
    {
        const int len = (int) (run.b - run.a);
        juce::AudioBuffer<float> send (2, len);
        send.clear();
        for (auto* s : run.spots)
            writeWord (send, (int) (s->wordStart - run.a), *rq.vocal, s->wordStart, s->wordEnd, rq.sampleRate, false,
                       rq.resolve (*s).gain);

        if (reversed)
            reverseBuffer (send);

        Clip c;
        c.start = run.a;
        if (! host.renderOffline (send, c.audio, rq.sampleRate, rq.bpm, ppqAt (rq, run.a), rq.vocalOffset + run.a, abort))
            return false;

        if (reversed)
            reverseBuffer (c.audio);

        clips.push_back (std::move (c));
    }
    return true;
}

bool FxRenderer::renderHostedThrow (const RenderRequest& rq, std::vector<ClipPtr>& out, const std::atomic<bool>& abort)
{
    std::vector<const Spot*> list;
    for (auto& s : rq.spots)
        if (s.enabled && s.type == FxType::throwFx)
            list.push_back (&s);

    std::vector<Clip> clips;
    if (! renderHosted (rq, *rq.throwHost, list, false, 0.02, 10.0, clips, abort))
        return false;
    for (auto& c : clips)
    {
        trimTail (c);
        if (c.audio.getNumSamples() > 0)
            out.push_back (std::make_shared<Clip> (std::move (c)));
    }
    return true;
}

namespace
{
    // Gain window for a reverb spot at vocal time t
    inline float reverbWindow (bool swell, const Spot& s, juce::int64 t, juce::int64 lenS, juce::int64 after)
    {
        if (swell)
        {
            const auto a = s.wordStart - lenS, b = s.wordStart + after;
            if (t < a || t >= b) return 0.0f;
            const float u = (float) (t - a) / (float) lenS;  // 0 at window start, 1 at word
            float g = juce::jmin (1.0f, u / 0.25f);           // gentle fade in
            g *= g;
            if (t > s.wordStart) g *= 1.0f - (float) (t - s.wordStart) / (float) after;
            return g;
        }
        const auto a = s.wordStart, b = s.wordEnd + lenS;
        if (t < a || t >= b) return 0.0f;
        const float u = (float) (t - a) / (float) (b - a);
        return u < 0.6f ? 1.0f : 1.0f - (u - 0.6f) / 0.4f;
    }
}

bool FxRenderer::renderHostedReverb (const RenderRequest& rq, std::vector<ClipPtr>& out, const std::atomic<bool>& abort)
{
    const double sr = rq.sampleRate;
    const auto after = (juce::int64) (0.03 * sr);

    // sections can each be a swell or a tail, so render the two groups separately
    for (int mode = 0; mode < 2; ++mode)
    {
        const bool swell = mode == 0;
        std::vector<const Spot*> list;
        double maxLen = 0.2;
        for (auto& s : rq.spots)
        {
            if (! s.enabled || s.type != FxType::reverb) continue;
            const auto r = rq.resolve (s);
            if (r.reverbMode != mode) continue;
            list.push_back (&s);
            maxLen = juce::jmax (maxLen, (double) juce::jlimit (0.2f, 8.0f, r.reverbLength));
        }
        if (list.empty())
            continue;

        std::vector<Clip> clips;
        const double preSec = swell ? maxLen + 0.2 : 0.02;
        const double postSec = swell ? 0.1 : maxLen + 0.3;
        if (! renderHosted (rq, *rq.reverbHost, list, swell, preSec, postSec, clips, abort))
            return false;

        // keep only the swell / tail windows around this group's sections
        for (auto& c : clips)
        {
            const int n = c.audio.getNumSamples();
            std::vector<float> mask ((size_t) n, 0.0f);
            for (auto* s : list)
            {
                const auto lenS = (juce::int64) (juce::jlimit (0.2f, 8.0f, rq.resolve (*s).reverbLength) * sr);
                const auto wa = swell ? s->wordStart - lenS : s->wordStart;
                const auto wb = swell ? s->wordStart + after : s->wordEnd + lenS;
                const int i0 = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, wa - c.start);
                const int i1 = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, wb - c.start);
                for (int i = i0; i < i1; ++i)
                    mask[(size_t) i] = juce::jmax (mask[(size_t) i], reverbWindow (swell, *s, c.start + i, lenS, after));
            }
            for (int ch = 0; ch < c.audio.getNumChannels(); ++ch)
                juce::FloatVectorOperations::multiply (c.audio.getWritePointer (ch), mask.data(), n);
            trimTail (c);
            if (c.audio.getNumSamples() > 0)
                out.push_back (std::make_shared<Clip> (std::move (c)));
        }
    }
    return true;
}

//==============================================================================
ClipPtr FxRenderer::renderThrowSpot (const RenderRequest& rq, const Spot& s) const
{
    const double sr = rq.sampleRate;
    const auto& p = rq.params;
    const float* v = rq.vocal->getReadPointer (0);
    const auto vocLen = (juce::int64) rq.vocal->getNumSamples();

    const auto rs = rq.resolve (s);
    const double D = juce::jmax (0.01 * sr, (double) beatsToSamples (throwTimingBeats (rs.throwTiming), rq.bpm, sr));
    const float fb = juce::jlimit (0.0f, 0.95f, rs.throwFeedback);
    const int numEchoes = fb < 0.02f ? 1 : juce::jlimit (1, 80, (int) std::ceil (std::log (0.0015) / std::log ((double) fb)));
    const auto tailLen = juce::jmin ((juce::int64) (D * (numEchoes + 1)), (juce::int64) (12.0 * sr));
    const auto st = getStyle (p.throwStyle);
    const float width = juce::jlimit (0.0f, 1.0f, p.throwWidth);
    const float comp = 1.0f + (1.0f - width);
    const auto fade = (juce::int64) (sr * 0.004);
    const float driveNorm = st.drive > 0 ? 1.0f / std::tanh (st.drive) : 1.0f;

    const auto ws = juce::jlimit ((juce::int64) 0, vocLen, s.wordStart);
    const auto we = juce::jlimit (ws, vocLen, s.wordEnd);
    if (we - ws < (juce::int64) (0.02 * sr))
        return nullptr;

    auto c = std::make_shared<Clip>();
    c->start = ws;
    const int len = (int) (we - ws + tailLen);
    c->audio.setSize (2, len);
    c->audio.clear();
    auto* outL = c->audio.getWritePointer (0);
    auto* outR = c->audio.getWritePointer (1);

    DelayLine dl, dr;
    const int size = (int) (D * (1.0 + st.wowDepth * 2.0)) + 8;
    dl.init (size);
    dr.init (size);

    SVF preHp, preLp, hpL, lpL, hpR, lpR;
    if (st.preHp > 0) preHp.set (st.preHp, sr, 0.8);
    if (st.preLp > 0) preLp.set (st.preLp, sr, 0.9);
    hpL.set (st.loopHp, sr); hpR.set (st.loopHp, sr);
    lpL.set (st.loopLp, sr); lpR.set (st.loopLp, sr);

    float held = 0.0f;
    const float crushSteps = st.crushBits > 0 ? (float) (1 << st.crushBits) : 0.0f;

    for (int i = 0; i < len; ++i)
    {
        const auto vi = ws + i;
        float x = 0.0f;
        if (vi < we)
            x = v[vi] * edgeFade (vi - ws, we - vi, fade, fade) * rs.gain;

        if (st.preHp > 0) x = preHp.hp (x);
        if (st.preLp > 0) x = preLp.lp (x);
        if (st.drive > 0) x = std::tanh (st.drive * x) * driveNorm;
        if (st.crushHold > 0)
        {
            if (i % st.crushHold == 0)
                held = std::round (x * crushSteps) / crushSteps;
            x = held;
        }

        double delay = D;
        if (st.wowDepth > 0)
            delay *= 1.0 + st.wowDepth * std::sin (twoPi * st.wowRate * (double) i / sr);

        float l = lpL.lp (hpL.hp (dl.read (delay)));
        float r = lpR.lp (hpR.hp (dr.read (delay)));
        if (st.loopSat) { l = std::tanh (l); r = std::tanh (r); }

        // ping-pong: the word goes in on the left, echoes bounce across
        dl.write (x + fb * r);
        dr.write (fb * l);

        const float m = 0.5f * (l + r);
        const float sd = 0.5f * (l - r) * width;
        outL[i] = (m + sd) * comp;
        outR[i] = (m - sd) * comp;
    }

    trimTail (*c);
    return c;
}

ClipPtr FxRenderer::renderStutterSpot (const RenderRequest& rq, const Spot& s) const
{
    const double sr = rq.sampleRate;
    const auto& p = rq.params;
    const float* v = rq.vocal->getReadPointer (0);
    const auto vocLen = (juce::int64) rq.vocal->getNumSamples();

    const auto rs = rq.resolve (s);
    const double rateBeats = stutterRateBeats (rs.stutterRate);
    const auto L = juce::jmax ((juce::int64) (0.02 * sr), beatsToSamples (rateBeats, rq.bpm, sr));
    const int N = juce::jlimit (1, 32, rs.stutterRepeats);
    const bool before = p.stutterPosition == 1;

    const auto ws = juce::jlimit ((juce::int64) 0, vocLen, s.wordStart);
    const auto we = juce::jlimit (ws, vocLen, s.wordEnd);
    const auto sliceLen = juce::jmin (L, we - ws);
    if (sliceLen < (juce::int64) (0.015 * sr))
        return nullptr;

    // first repeat, locked to the song's grid
    juce::int64 first;
    if (before)
        first = ws - (juce::int64) N * L;
    else
    {
        const double g = std::ceil (ppqAt (rq, we) / rateBeats - 0.3) * rateBeats;
        first = idxAtPpq (rq, g);
        if (first < we - L / 3)
            first += L;
    }

    auto c = std::make_shared<Clip>();
    c->start = first;
    c->audio.setSize (2, (int) (N * L + sliceLen));
    c->audio.clear();

    const auto fadeIn = (juce::int64) (0.0015 * sr);
    const auto fadeOut = juce::jmax ((juce::int64) (0.002 * sr), sliceLen / 8);

    for (int k = 0; k < N; ++k)
    {
        const float gain = before ? 0.55f + 0.45f * (float) (k + 1) / (float) N
                                  : std::pow (0.92f, (float) k);
        const float panL = (k % 2 == 0) ? 1.0f : 0.82f;
        const float panR = (k % 2 == 0) ? 0.82f : 1.0f;
        const auto dst = (juce::int64) k * L;

        for (juce::int64 i = 0; i < sliceLen; ++i)
        {
            const float g = gain * edgeFade (i, sliceLen - i, fadeIn, fadeOut);
            const float x = v[ws + i] * g;
            c->audio.addSample (0, (int) (dst + i), x * panL);
            c->audio.addSample (1, (int) (dst + i), x * panR);
        }
    }
    return c;
}

ClipPtr FxRenderer::renderReverbSpot (const RenderRequest& rq, const Spot& s) const
{
    const double sr = rq.sampleRate;
    const auto& p = rq.params;
    const auto& voc = *rq.vocal;
    const auto vocLen = (juce::int64) voc.getNumSamples();
    const auto rs = rq.resolve (s);
    const bool swell = rs.reverbMode == 0;
    const auto lenS = (juce::int64) (juce::jlimit (0.2f, 8.0f, rs.reverbLength) * sr);
    const auto after = (juce::int64) (0.03 * sr);

    const auto ws = juce::jlimit ((juce::int64) 0, vocLen, s.wordStart);
    const auto we = juce::jlimit (ws, juce::jmin (vocLen, ws + (juce::int64) (4.0 * sr)), s.wordEnd);
    const int wordLen = (int) (we - ws);
    if (wordLen < (int) (0.02 * sr))
        return nullptr;

    juce::Reverb rv;
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.55f + 0.44f * juce::jlimit (0.0f, 1.0f, p.reverbSize);
    rp.damping = 0.35f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    rp.freezeMode = 0.0f;
    rv.setSampleRate (sr);
    rv.setParameters (rp);
    rv.reset();
    const float level = 0.45f * rs.gain;

    const int n = wordLen + (int) lenS + (int) (0.25 * sr);
    juce::AudioBuffer<float> tmp (2, n);
    tmp.clear();
    writeWord (tmp, 0, voc, ws, we, sr, swell); // reversed word for swells
    rv.processStereo (tmp.getWritePointer (0), tmp.getWritePointer (1), n);

    Spot clipped = s;
    clipped.wordStart = ws;
    clipped.wordEnd = we;

    auto c = std::make_shared<Clip>();
    if (swell)
    {
        reverseBuffer (tmp); // tmp[j] now sits at vocal time (we - n + j)
        c->start = ws - lenS;
        const int outLen = (int) (lenS + after);
        c->audio.setSize (2, outLen);
        c->audio.clear();
        for (int i = 0; i < outLen; ++i)
        {
            const auto t = c->start + i;
            const auto j = t - (we - n);
            if (j < 0 || j >= n) continue;
            const float g = reverbWindow (true, clipped, t, lenS, after) * level;
            c->audio.setSample (0, i, tmp.getSample (0, (int) j) * g);
            c->audio.setSample (1, i, tmp.getSample (1, (int) j) * g);
        }
    }
    else
    {
        c->start = ws;
        c->audio.setSize (2, n);
        for (int i = 0; i < n; ++i)
        {
            const float g = reverbWindow (false, clipped, ws + i, lenS, after) * level;
            c->audio.setSample (0, i, tmp.getSample (0, i) * g);
            c->audio.setSample (1, i, tmp.getSample (1, i) * g);
        }
        trimTail (*c);
    }
    return c;
}
}
