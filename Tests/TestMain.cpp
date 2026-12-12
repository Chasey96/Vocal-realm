// Offline tests for Vocal Realm's detection, built-in effects and third-party plugin hosting.
#include <JuceHeader.h>
#include "VocalAnalyzer.h"
#include "FxRenderer.h"
#include "HostedSlot.h"
#include "UpdateChecker.h"

using namespace lw;

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) std::printf ("  PASS  %s\n", msg); else { std::printf ("  FAIL  %s\n", msg); ++failures; } } while (0)

#include "FakeVocal.h"

// Same idea as bestLag but on loudness envelopes, so the voice's pitch can't fool it
static juce::int64 envelopeLag (const juce::AudioBuffer<float>& vocal, juce::int64 ws, juce::int64 we,
                                const juce::AudioBuffer<float>& sig, juce::int64 sigStart, juce::int64 lagLo, juce::int64 lagHi)
{
    auto env = [] (std::vector<float>& e, auto getter, int n)
    {
        e.resize ((size_t) n);
        float y = 0.0f;
        const float a = 0.98f;
        for (int i = 0; i < n; ++i) { y = a * y + (1.0f - a) * std::abs (getter (i)); e[(size_t) i] = y; }
    };
    std::vector<float> ve, se;
    const int wn = (int) (we - ws);
    env (ve, [&] (int i) { return vocal.getSample (0, (int) ws + i); }, wn);
    env (se, [&] (int i) { return sig.getSample (0, i) + sig.getSample (1, i); }, sig.getNumSamples());

    double best = -1.0;
    juce::int64 bestL = -1;
    for (juce::int64 lag = lagLo; lag <= lagHi; ++lag)
    {
        double acc = 0.0;
        for (int i = 0; i < wn; i += 2)
        {
            const auto si = ws + i + lag - sigStart;
            if (si < 0 || si >= (juce::int64) se.size()) continue;
            acc += (double) ve[(size_t) i] * se[(size_t) si];
        }
        if (acc > best) { best = acc; bestL = lag; }
    }
    return bestL;
}

static juce::int64 firstAbove (const Clip& c, float thresh)
{
    for (int i = 0; i < c.audio.getNumSamples(); ++i)
        if (std::abs (c.audio.getSample (0, i)) > thresh || std::abs (c.audio.getSample (1, i)) > thresh)
            return c.start + i;
    return -1;
}

// Finds the lag (in samples) at which 'clip' best matches the vocal word starting at 'ws'
static juce::int64 bestLag (const juce::AudioBuffer<float>& vocal, juce::int64 ws, juce::int64 we,
                            const juce::AudioBuffer<float>& sig, juce::int64 sigStart, juce::int64 lagLo, juce::int64 lagHi)
{
    double best = -1.0;
    juce::int64 bestL = -1;
    for (juce::int64 lag = lagLo; lag <= lagHi; lag += 2)
    {
        double acc = 0.0;
        for (juce::int64 i = ws; i < we; i += 4)
        {
            const auto si = i + lag - sigStart;
            if (si < 0 || si >= sig.getNumSamples()) continue;
            acc += (double) vocal.getSample (0, (int) i) * (sig.getSample (0, (int) si) + sig.getSample (1, (int) si));
        }
        if (acc > best) { best = acc; bestL = lag; }
    }
    return bestL;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0, bpm = 140.0;
    juce::Random rnd (1234);

    std::printf ("\n== Detection ==\n");
    std::vector<Truth> truth;
    auto vocal = std::make_shared<juce::AudioBuffer<float>> (makeVocal (sr, 60.0, truth, rnd));

    VocalAnalyzer::Settings as;
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto lines = VocalAnalyzer::findLines (vocal->getReadPointer (0), vocal->getNumSamples(), sr, as);
    std::printf ("  analysis of 60 s took %.1f ms\n", juce::Time::getMillisecondCounterHiRes() - t0);
    std::printf ("  truth lines: %d, detected: %d\n", (int) truth.size(), (int) lines.size());
    CHECK (lines.size() == truth.size(), "every line detected, no extras");

    int goodStarts = 0, goodEnds = 0, goodLast = 0;
    for (size_t i = 0; i < juce::jmin (lines.size(), truth.size()); ++i)
    {
        const double tol = 0.06 * sr;
        if (std::abs ((double) (lines[i].start - truth[i].lineStart)) < tol) ++goodStarts;
        if (std::abs ((double) (lines[i].end - truth[i].lineEnd)) < tol * 1.5) ++goodEnds;
        if (std::abs ((double) (lines[i].lastWordStart - truth[i].lastWordStart)) < tol) ++goodLast;
    }
    std::printf ("  line starts within 60ms: %d/%d, ends within 90ms: %d/%d, last word start within 60ms: %d/%d\n",
                 goodStarts, (int) truth.size(), goodEnds, (int) truth.size(), goodLast, (int) truth.size());
    CHECK (goodStarts == (int) truth.size(), "line starts accurate");
    CHECK (goodEnds == (int) truth.size(), "line ends accurate");
    CHECK (goodLast >= (int) (truth.size() * 0.85), "last word found on >= 85% of lines");

    auto spots = VocalAnalyzer::makeDefaultSpots (lines, sr);
    int on[3] = {};
    for (auto& s : spots) if (s.enabled) ++on[(int) s.type];
    std::printf ("  default spots: %d throws, %d stutters, %d reverbs on (of %d)\n", on[0], on[1], on[2], (int) spots.size());
    CHECK (on[0] > 0 && on[1] > 0 && on[2] > 0, "all three effect types placed by default");

    // word-by-word detection
    {
        auto words = VocalAnalyzer::findWords (vocal->getReadPointer (0), vocal->getNumSamples(), sr, as);
        int total = 0, found = 0;
        for (auto& t : truth)
            for (auto& w : t.words)
            {
                ++total;
                for (auto& d : words)
                    if (std::abs ((double) (d.start - w.first)) < 0.05 * sr) { ++found; break; }
            }
        std::printf ("  words: %d real, %d detected, %d starts matched within 50 ms\n", total, (int) words.size(), found);
        CHECK (found >= (int) (total * 0.9), "at least 90%% of words found individually");
        CHECK ((int) words.size() <= (int) (total * 1.15), "few false word splits");
    }

    // density setting changes how much is placed
    {
        auto count = [&] (VocalAnalyzer::Density d) { int n = 0; for (auto& sp : VocalAnalyzer::makeDefaultSpots (lines, sr, d)) n += sp.enabled; return n; };
        const int l = count (VocalAnalyzer::Density::light), m = count (VocalAnalyzer::Density::normal), b = count (VocalAnalyzer::Density::busy);
        std::printf ("  auto amount: light %d, normal %d, busy %d effects\n", l, m, b);
        CHECK (l < m && m < b, "Light < Normal < Busy");
    }

    // sensitivity sweep should stay stable
    for (float sens : { 0.0f, 1.0f })
    {
        VocalAnalyzer::Settings s2; s2.sensitivity = sens;
        auto l2 = VocalAnalyzer::findLines (vocal->getReadPointer (0), vocal->getNumSamples(), sr, s2);
        std::printf ("  sensitivity %.1f -> %d lines\n", sens, (int) l2.size());
    }

    std::printf ("\n== Built-in effects ==\n");
    RenderRequest rq;
    rq.vocal = vocal;
    rq.sampleRate = sr;
    rq.bpm = bpm;
    rq.ppqAtVocalStart = 0.0;
    rq.vocalOffset = 0;
    rq.spots = spots;
    rq.params.throwFeedback = 0.4f;

    FxRenderer renderer;
    std::atomic<bool> abort { false };
    t0 = juce::Time::getMillisecondCounterHiRes();
    auto fx = renderer.render (rq, abort);
    std::printf ("  full render took %.1f ms\n", juce::Time::getMillisecondCounterHiRes() - t0);
    CHECK (fx != nullptr, "render finished");
    std::printf ("  clips: %d throw, %d stutter, %d reverb\n", (int) fx->stems[0].size(), (int) fx->stems[1].size(), (int) fx->stems[2].size());
    CHECK ((int) fx->stems[0].size() == on[0] && (int) fx->stems[1].size() == on[1] && (int) fx->stems[2].size() == on[2],
           "one clip per enabled spot");

    // Throw: first echo should sit one quarter note after the word
    const auto quarter = beatsToSamples (1.0, bpm, sr);
    {
        const Spot* s = nullptr;
        for (auto& sp : spots) if (sp.enabled && sp.type == FxType::throwFx) { s = &sp; break; }
        const auto& clip = *fx->stems[0].front();
        const auto lag = bestLag (*vocal, s->wordStart, s->wordEnd, clip.audio, clip.start, quarter - 2000, quarter + 2000);
        std::printf ("  throw echo lag: %lld samples (expected %lld)\n", (long long) lag, (long long) quarter);
        CHECK (std::abs ((double) (lag - quarter)) <= 48, "throw echo lands on the 1/4 note (within 1 ms)");
        CHECK (firstAbove (clip, 0.01f) >= s->wordStart + quarter - 200, "no dry word leaks into the throw (100% wet)");
    }

    // Stutter: repeats land on the 1/16 grid after the word
    {
        const auto sixteenth = beatsToSamples (0.25, bpm, sr);
        bool onGrid = true;
        for (auto& c : fx->stems[1])
        {
            const double ppq = (double) c->start / sr * bpm / 60.0;
            const double frac = ppq / 0.25 - std::round (ppq / 0.25);
            if (std::abs (frac) > 0.002) onGrid = false;
        }
        CHECK (onGrid, "stutter repeats locked to the 1/16 grid");
        CHECK (fx->stems[1].front()->audio.getNumSamples() >= 4 * sixteenth, "stutter has 4 repeats");
    }

    // Reverb swell: energy grows into the word and stops right after it starts
    {
        const Spot* s = nullptr;
        for (auto& sp : spots) if (sp.enabled && sp.type == FxType::reverb) { s = &sp; break; }
        const auto& c = *fx->stems[2].front();
        auto rmsAt = [&] (juce::int64 t)
        {
            double acc = 0; int cnt = 0;
            for (juce::int64 i = t - 2400; i < t; ++i)
            {
                const auto j = i - c.start;
                if (j < 0 || j >= c.audio.getNumSamples()) continue;
                acc += c.audio.getSample (0, (int) j) * c.audio.getSample (0, (int) j); ++cnt;
            }
            return cnt ? std::sqrt (acc / cnt) : 0.0;
        };
        const double early = rmsAt (s->wordStart - (juce::int64) (1.2 * sr));
        const double late = rmsAt (s->wordStart);
        std::printf ("  swell rms 1.2s before word: %.4f, right before word: %.4f, clip ends %.0f ms after word start\n",
                     early, late, (double) (c.end() - s->wordStart) / sr * 1000.0);
        CHECK (late > early * 3.0, "reverse reverb swells up into the word");
        CHECK (c.end() <= s->wordStart + (juce::int64) (0.035 * sr), "swell stops right as the word hits");
    }

    // Peak level sanity
    {
        float peak[3] = {};
        for (int k = 0; k < 3; ++k)
            for (auto& c : fx->stems[k])
                peak[k] = juce::jmax (peak[k], c->audio.getMagnitude (0, c->audio.getNumSamples()));
        std::printf ("  peaks: throw %.2f, stutter %.2f, reverb %.2f (vocal peak %.2f)\n",
                     peak[0], peak[1], peak[2], vocal->getMagnitude (0, vocal->getNumSamples()));
        CHECK (peak[0] < 1.5f && peak[1] < 1.5f && peak[2] < 1.5f && peak[2] > 0.05f, "effect levels sensible");
    }

    // Caching: changing only the duck should not recompute raw effects (fast)
    {
        rq.dirty = dirtyPost;
        rq.params.duck = 0.9f;
        t0 = juce::Time::getMillisecondCounterHiRes();
        auto fx2 = renderer.render (rq, abort);
        std::printf ("  post-only re-render took %.1f ms\n", juce::Time::getMillisecondCounterHiRes() - t0);
        CHECK (fx2 != nullptr, "cached re-render works");
        rq.params.duck = 0.5f;
        rq.dirty = dirtyAll;
    }

    // Per-section settings
    {
        RenderRequest one = rq;
        Spot* t = nullptr;
        for (auto& sp : one.spots) if (sp.enabled && sp.type == FxType::throwFx) { t = &sp; break; }
        one.spots = { *t };
        FxRenderer r1;
        auto base = r1.render (one, abort);

        one.params.duck = 0.0f;      // ducking dips echoes that overlap the word, which would skew the measurement
        one.spots[0].amount = 0.0f; // single echo so the timing is unambiguous
        auto single4 = r1.render (one, abort);
        one.spots[0].choice = 3; // 1/8 instead of the main 1/4
        auto eighth = r1.render (one, abort);
        one.spots[0].amount = -1.0f;
        one.params.duck = rq.params.duck;
        const auto& c8 = *eighth->stems[0].front();
        const auto lag8 = envelopeLag (*vocal, t->wordStart, t->wordEnd, c8.audio, c8.start, quarter / 2 - 2000, quarter / 2 + 2000);
        const auto& c4 = *single4->stems[0].front();
        const auto lag4 = envelopeLag (*vocal, t->wordStart, t->wordEnd, c4.audio, c4.start, quarter - 2000, quarter + 2000);
        std::printf ("  envelope check: main 1/4 lag %lld (expected %lld)\n", (long long) lag4, (long long) quarter);
        std::printf ("  section timing 1/8: echo lag %lld (expected %lld)\n", (long long) lag8, (long long) (quarter / 2));
        CHECK (std::abs ((double) (lag8 - quarter / 2)) <= 96 && std::abs ((double) (lag4 - quarter)) <= 96,
               "a section can have its own timing (within 2 ms)");

        one.spots[0].choice = -1;
        one.spots[0].levelDb = -6.0f;
        auto quiet = r1.render (one, abort);
        const float p0 = base->stems[0].front()->audio.getMagnitude (0, base->stems[0].front()->audio.getNumSamples());
        const float p1 = quiet->stems[0].front()->audio.getMagnitude (0, quiet->stems[0].front()->audio.getNumSamples());
        std::printf ("  section level -6 dB: peak %.3f -> %.3f (ratio %.3f)\n", p0, p1, p1 / p0);
        CHECK (std::abs (p1 / p0 - 0.501f) < 0.02f, "a section can have its own level");

        one.spots[0].levelDb = 0.0f;
        one.spots[0].amount = 0.8f; // more feedback
        auto longer = r1.render (one, abort);
        CHECK (longer->stems[0].front()->audio.getNumSamples() > base->stems[0].front()->audio.getNumSamples(),
               "a section can have its own feedback");

        // reverb: one section swells, another rings out as a tail
        RenderRequest rv = rq;
        std::vector<Spot> two;
        for (auto& sp : rv.spots) if (sp.enabled && sp.type == FxType::reverb && two.size() < 2) two.push_back (sp);
        two[1].choice = 1; // tail
        rv.spots = two;
        FxRenderer r2;
        auto mixed = r2.render (rv, abort);
        bool swellOk = false, tailOk = false;
        for (auto& c : mixed->stems[2])
        {
            if (c->spotId == two[0].id) swellOk = c->end() <= two[0].wordStart + (juce::int64) (0.035 * sr);
            if (c->spotId == two[1].id) tailOk = c->start >= two[1].wordStart && c->end() > two[1].wordEnd;
        }
        CHECK (swellOk && tailOk, "reverb sections can mix swells and tails");

        // stutter: own repeats
        RenderRequest st = rq;
        std::vector<Spot> s1;
        for (auto& sp : st.spots) if (sp.enabled && sp.type == FxType::stutter) { s1.push_back (sp); break; }
        s1[0].amount = 8;
        st.spots = s1;
        FxRenderer r3;
        auto stut = r3.render (st, abort);
        CHECK (stut->stems[1].front()->audio.getNumSamples() >= 8 * beatsToSamples (0.25, bpm, sr), "a section can have its own repeats");
    }

    // A highlighted multi-word section (a whole phrase) as a throw
    {
        RenderRequest ph = rq;
        Spot phrase;
        phrase.id = 9999;
        phrase.wordStart = truth[2].lineStart;
        phrase.wordEnd = truth[2].lineEnd;
        phrase.type = FxType::throwFx;
        ph.spots = { phrase };
        FxRenderer r4;
        auto f = r4.render (ph, abort);
        CHECK (f != nullptr && f->stems[0].size() == 1 && f->stems[0].front()->audio.getNumSamples() > (int) (phrase.wordEnd - phrase.wordStart),
               "a whole highlighted phrase can be thrown");
    }

    // Every throw style + timing renders without blowing up
    {
        bool fine = true;
        for (int style = 0; style < throwStyleNames().size(); ++style)
            for (int timing : { 0, 4, 9 })
            {
                rq.params.throwStyle = style;
                rq.params.throwTiming = timing;
                rq.params.throwFeedback = 0.9f;
                rq.dirty = dirtyThrow;
                auto f = renderer.render (rq, abort);
                for (auto& c : f->stems[0])
                {
                    const float m = c->audio.getMagnitude (0, c->audio.getNumSamples());
                    if (! std::isfinite (m) || m > 4.0f) fine = false;
                }
            }
        CHECK (fine, "all throw styles stable at max feedback");
        rq.params = FxParams();
        rq.dirty = dirtyAll;
    }

    // Abort works
    {
        std::atomic<bool> ab { true };
        FxRenderer r2;
        CHECK (r2.render (rq, ab) == nullptr, "render can be cancelled");
    }

    // 3-minute performance test
    {
        std::vector<Truth> t3;
        auto longVocal = std::make_shared<juce::AudioBuffer<float>> (makeVocal (sr, 180.0, t3, rnd));
        auto l3 = VocalAnalyzer::findLines (longVocal->getReadPointer (0), longVocal->getNumSamples(), sr, as);
        RenderRequest r3 = rq;
        r3.vocal = longVocal;
        r3.spots = VocalAnalyzer::makeDefaultSpots (l3, sr);
        for (auto& s : r3.spots) s.enabled = true; // worst case: every spot on
        FxRenderer rr;
        t0 = juce::Time::getMillisecondCounterHiRes();
        auto f3 = rr.render (r3, abort);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        size_t bytes = 0;
        for (auto& s : f3->stems) for (auto& c : s) bytes += (size_t) c->audio.getNumSamples() * 8;
        std::printf ("  3 min song, %d spots all on: render %.0f ms, effect audio in memory %.1f MB\n",
                     (int) r3.spots.size(), ms, bytes / 1048576.0);
        CHECK (ms < 4000.0, "3-minute song renders in under 4 s on this slow 2-core box");
    }

    std::printf ("\n== Updates ==\n");
    {
        CHECK (UpdateChecker::isNewer ("1.2.0", "1.1.0") && UpdateChecker::isNewer ("v1.10.0", "1.9.9")
               && ! UpdateChecker::isNewer ("1.1.0", "1.1.0") && ! UpdateChecker::isNewer ("1.0.9", "1.1"), "version comparison");

        const auto info = UpdateChecker::parseRelease (R"({"tag_name":"v1.2.0","html_url":"https://github.com/x/y/releases/tag/v1.2.0",
            "assets":[{"name":"notes.txt","browser_download_url":"https://e/notes.txt"},
                      {"name":"VocalRealm-Mac-1.2.0.zip","browser_download_url":"https://e/VocalRealm-Mac-1.2.0.zip"}]})");
        CHECK (info.version == "1.2.0" && info.downloadUrl == "https://e/VocalRealm-Mac-1.2.0.zip", "release info read from GitHub's answer");

        // a fake release zip laid out like the real one
        auto root = juce::File::createTempFile ("vr_update_test");
        root.createDirectory();
        auto stage = root.getChildFile ("stage/Vocal Realm 1.2.0");
        stage.getChildFile ("Vocal Realm.vst3/Contents/MacOS").createDirectory();
        stage.getChildFile ("Vocal Realm.vst3/Contents/MacOS/Vocal Realm").replaceWithText ("new vst3");
        stage.getChildFile ("Vocal Realm.component/Contents/MacOS").createDirectory();
        stage.getChildFile ("Vocal Realm.component/Contents/MacOS/Vocal Realm").replaceWithText ("new au");
        root.getChildFile ("stage/__MACOSX/Vocal Realm 1.2.0/Vocal Realm.vst3").createDirectory();
        juce::ZipFile::Builder zb;
        for (auto& f : root.getChildFile ("stage").findChildFiles (juce::File::findFiles, true))
            zb.addFile (f, 9, f.getRelativePathFrom (root.getChildFile ("stage")));
        auto zip = root.getChildFile ("release.zip");
        {
            juce::FileOutputStream os (zip);
            zb.writeToStream (os, nullptr);
        }

        auto vst3 = root.getChildFile ("Plug-Ins/VST3"), au = root.getChildFile ("Plug-Ins/Components");
        vst3.getChildFile ("Vocal Realm.vst3/Contents/MacOS").createDirectory();
        vst3.getChildFile ("Vocal Realm.vst3/Contents/MacOS/Vocal Realm").replaceWithText ("old vst3");
        vst3.getChildFile ("Vocal Realm.vst3/Contents/stale.txt").replaceWithText ("left over from the old version");

        juce::String msg;
        const bool ok = UpdateChecker::installFromZip (zip, root.getChildFile ("work"), vst3, au, msg);
        const auto v = vst3.getChildFile ("Vocal Realm.vst3/Contents/MacOS/Vocal Realm").loadFileAsString();
        const auto a = au.getChildFile ("Vocal Realm.component/Contents/MacOS/Vocal Realm").loadFileAsString();
        std::printf ("  install: ok=%d, vst3='%s', au='%s', stale file gone=%d %s\n", (int) ok, v.toRawUTF8(), a.toRawUTF8(),
                     (int) ! vst3.getChildFile ("Vocal Realm.vst3/Contents/stale.txt").exists(), msg.toRawUTF8());
        CHECK (ok && v == "new vst3" && a == "new au", "update replaces the VST3 and AU");
        CHECK (! vst3.getChildFile ("Vocal Realm.vst3/Contents/stale.txt").exists(), "old version's files are fully replaced");

        juce::String msg2;
        CHECK (! UpdateChecker::installFromZip (root.getChildFile ("missing.zip"), root.getChildFile ("work"), vst3, au, msg2)
               && vst3.getChildFile ("Vocal Realm.vst3/Contents/MacOS/Vocal Realm").loadFileAsString() == "new vst3",
               "a broken download leaves the installed plugin alone");
        root.deleteRecursively();
    }

    std::printf ("\n== Hosting a third-party plugin ==\n");
    if (argc > 1)
    {
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> found;
        vst3.findAllTypesForFile (found, argv[1]);
        CHECK (found.size() == 1, "test plugin found by scanner");

        if (found.size() == 1)
        {
            juce::String err;
            auto a = vst3.createInstanceFromDescription (*found[0], sr, HostedSlot::blockSize, err);
            auto b = vst3.createInstanceFromDescription (*found[0], sr, HostedSlot::blockSize, err);
            CHECK (a != nullptr && b != nullptr, "two instances created");

            HostedSlot slot ("Throw");
            slot.setInstances (std::move (a), std::move (b), sr, {});
            CHECK (slot.isLoaded(), "slot loaded");

            rq.throwHost = &slot;
            rq.reverbHost = &slot; // also use it as the reverb engine to test the reversed path
            rq.dirty = dirtyAll;
            FxRenderer hr;
            t0 = juce::Time::getMillisecondCounterHiRes();
            auto hf = hr.render (rq, abort);
            std::printf ("  hosted render took %.1f ms\n", juce::Time::getMillisecondCounterHiRes() - t0);
            CHECK (hf != nullptr && ! hf->stems[0].empty(), "hosted throw rendered");

            const Spot* s = nullptr;
            for (auto& sp : rq.spots) if (sp.enabled && sp.type == FxType::throwFx) { s = &sp; break; }
            for (auto& cp : hf->stems[0])
            {
                const auto& c = *cp;
                if (c.start <= s->wordStart && c.end() > s->wordEnd)
                {
                    const auto lag = bestLag (*vocal, s->wordStart, s->wordEnd, c.audio, c.start, quarter - 2000, quarter + 2000);
                    std::printf ("  hosted echo lag: %lld (expected %lld; plugin has 100 samples latency)\n", (long long) lag, (long long) quarter);
                    CHECK (std::abs ((double) (lag - quarter)) <= 4, "host tempo passed + latency compensated");
                    break;
                }
            }

            // reverse path: echo of a reversed run, reversed back, lands one quarter BEFORE the word
            {
                const Spot* r = nullptr;
                for (auto& sp : rq.spots) if (sp.enabled && sp.type == FxType::reverb) { r = &sp; break; }
                float energyBefore = 0, energyAfter = 0;
                for (auto& cp : hf->stems[2])
                    for (int i = 0; i < cp->audio.getNumSamples(); ++i)
                    {
                        const auto& c = *cp;
                        const auto t = c.start + i;
                        const float e = c.audio.getSample (0, i) * c.audio.getSample (0, i);
                        if (t >= r->wordStart - quarter - 3000 && t < r->wordStart) energyBefore += e;
                        if (t > r->wordStart + (juce::int64) (0.04 * sr) && t < r->wordStart + quarter) energyAfter += e;
                    }
                std::printf ("  hosted swell energy before word %.3f, after %.5f\n", energyBefore, energyAfter);
                CHECK (energyBefore > 0.01f && energyAfter < 1.0e-6f, "hosted reverse swell lands before the word only");
            }

            // The user turns a knob in the plugin's own window -> the render instance picks it up
            {
                auto* edit = slot.getEditInstance();
                edit->getParameters()[0]->setValueNotifyingHost (0.66f);
                bool changed = false;
                for (int i = 0; i < 20 && ! changed; ++i)
                {
                    juce::Thread::sleep (50);
                    changed = slot.pollForChanges();
                }
                CHECK (changed, "change in the plugin window detected");
                rq.dirty = dirtyThrow;
                auto hf2 = hr.render (rq, abort);
                size_t len1 = 0, len2 = 0;
                for (auto& c : hf->stems[0]) len1 += (size_t) c->audio.getNumSamples();
                for (auto& c : hf2->stems[0]) len2 += (size_t) c->audio.getNumSamples();
                std::printf ("  hosted throw audio: feedback 0 -> %zu samples, feedback 0.6 -> %zu samples\n", len1, len2);
                CHECK (len2 > len1, "plugin settings change the rendered effect");

                // toggling one builtin spot only re-renders that spot
                rq.throwHost = rq.reverbHost = nullptr;
                rq.dirty = 0;
                FxRenderer cr;
                cr.render (rq, abort);
                for (auto& sp : rq.spots) if (sp.type == FxType::throwFx) { sp.enabled = ! sp.enabled; break; }
                t0 = juce::Time::getMillisecondCounterHiRes();
                cr.render (rq, abort);
                const double toggleMs = juce::Time::getMillisecondCounterHiRes() - t0;
                std::printf ("  re-render after clicking one spot: %.1f ms\n", toggleMs);
                CHECK (toggleMs < 60.0, "single spot toggle is near-instant");
            }

            rq.throwHost = rq.reverbHost = nullptr;
        }
    }
    else
        std::printf ("  (skipped: no plugin path given)\n");

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
