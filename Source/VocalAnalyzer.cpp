#include "VocalAnalyzer.h"
#include <algorithm>
#include <cmath>

namespace lw
{
namespace
{
    struct Run { int a, b; }; // frame indices, inclusive-exclusive

    // Finds the frame of the deepest dip within [lo, hi) that is clearly lower than the
    // loudest frames on both sides. Returns -1 if no real dip exists.
    int findDip (const std::vector<float>& db, int lo, int hi, int segA, int segB, float minDepth, bool preferLast)
    {
        lo = std::max (lo, segA + 1);
        hi = std::min (hi, segB - 1);
        int best = -1;
        float bestScore = 0.0f;

        for (int i = lo; i < hi; ++i)
        {
            if (! (db[(size_t) i] <= db[(size_t) i - 1] && db[(size_t) i] <= db[(size_t) i + 1]))
                continue;

            float leftMax = -200.0f, rightMax = -200.0f;
            for (int j = std::max (segA, i - 25); j < i; ++j)          leftMax  = std::max (leftMax,  db[(size_t) j]);
            for (int j = i + 1; j < std::min (segB, i + 25); ++j)      rightMax = std::max (rightMax, db[(size_t) j]);

            const float depth = std::min (leftMax, rightMax) - db[(size_t) i];
            if (depth < minDepth)
                continue;

            // Prefer dips nearer the line edge we care about, but still weigh depth
            const float pos = (float) (i - lo) / (float) std::max (1, hi - lo);
            const float score = depth * (preferLast ? (0.6f + 0.4f * pos) : (1.0f - 0.4f * pos));

            if (score > bestScore)
            {
                bestScore = score;
                best = i;
            }
        }
        return best;
    }
}

namespace
{
    struct Envelope
    {
        int hop = 1, numFrames = 0;
        std::vector<float> sm;     // smoothed dB per 10 ms frame
        std::vector<Run> runs;     // voiced regions
    };

    bool analyse (const float* x, int n, double sr, float sensitivity, Envelope& env)
    {
        if (x == nullptr || n < (int) (sr * 0.2))
            return false;

        const int hop = std::max (1, (int) std::round (sr * 0.010)); // 10 ms frames
        const int win = hop * 2;
        const int numFrames = n / hop;
        if (numFrames < 10)
            return false;

        // ---- RMS envelope in dB ------------------------------------------------
        std::vector<float> db ((size_t) numFrames);
        for (int f = 0; f < numFrames; ++f)
        {
            const int a = f * hop;
            const int b = std::min (n, a + win);
            double sum = 0.0;
            for (int i = a; i < b; ++i)
                sum += (double) x[i] * x[i];
            const double rms = std::sqrt (sum / std::max (1, b - a));
            db[(size_t) f] = (float) (20.0 * std::log10 (rms + 1.0e-9));
        }

        // light smoothing
        std::vector<float> sm (db);
        for (int f = 1; f + 1 < numFrames; ++f)
            sm[(size_t) f] = 0.25f * db[(size_t) f - 1] + 0.5f * db[(size_t) f] + 0.25f * db[(size_t) f + 1];

        // ---- threshold relative to the loud parts of the vocal --------------
        std::vector<float> sorted (sm);
        std::sort (sorted.begin(), sorted.end());
        const float p95 = sorted[(size_t) (0.95 * (numFrames - 1))];
        const float sens = juce::jlimit (0.0f, 1.0f, sensitivity);
        const float thrOn = std::max (-62.0f, p95 - (14.0f + 22.0f * sens));
        const float thrOff = thrOn - 4.0f;

        // ---- voiced runs with hysteresis -----------------------------------------
        std::vector<Run> runs;
        {
            bool on = false;
            int start = 0;
            for (int f = 0; f < numFrames; ++f)
            {
                const float v = sm[(size_t) f];
                if (! on && v > thrOn)       { on = true; start = f; }
                else if (on && v < thrOff)   { on = false; runs.push_back ({ start, f }); }
            }
            if (on) runs.push_back ({ start, numFrames });
        }

        // merge tiny gaps (stops / consonants inside words), drop clicks
        {
            std::vector<Run> merged;
            for (auto r : runs)
            {
                if (! merged.empty() && r.a - merged.back().b < 6) // < 60 ms
                    merged.back().b = r.b;
                else
                    merged.push_back (r);
            }
            runs.clear();
            for (auto r : merged)
                if (r.b - r.a >= 5) // >= 50 ms
                    runs.push_back (r);
        }


        env.hop = hop;
        env.numFrames = numFrames;
        env.sm = std::move (sm);
        env.runs = std::move (runs);
        return ! env.runs.empty();
    }
}

std::vector<VocalAnalyzer::Line> VocalAnalyzer::findLines (const float* x, int n, double sr, const Settings& s)
{
    std::vector<Line> lines;
    Envelope env;
    if (! analyse (x, n, sr, s.sensitivity, env))
        return lines;

    const int hop = env.hop;
    const auto& sm = env.sm;
    const auto& runs = env.runs;

    // ---- group runs into lines ------------------------------------------------
    const int pauseFrames = std::max (5, (int) std::round (s.minPauseMs / 10.0f));
    std::vector<Run> lineRuns;
    std::vector<int> pausesBefore;
    {
        Run cur = runs.front();
        int prevEnd = 0;
        int curPause = runs.front().a;
        for (size_t i = 1; i < runs.size(); ++i)
        {
            if (runs[i].a - cur.b < pauseFrames)
                cur.b = runs[i].b;
            else
            {
                lineRuns.push_back (cur);
                pausesBefore.push_back (curPause);
                prevEnd = cur.b;
                curPause = runs[i].a - prevEnd;
                cur = runs[i];
            }
        }
        lineRuns.push_back (cur);
        pausesBefore.push_back (curPause);
    }

    for (size_t li = 0; li < lineRuns.size(); ++li)
    {
        const auto r = lineRuns[li];
        const int len = r.b - r.a;
        if (len < 18) // lines shorter than 180 ms are breaths / noise
            continue;

        // Last word: the last clear dip in the final 0.12 .. 0.9 s of the line
        int lastStart = findDip (sm, r.b - 90, r.b - 12, r.a, r.b, 5.0f, true);
        if (lastStart < 0)
            lastStart = std::max (r.a, r.b - 45);

        // First word: first clear dip in 0.12 .. 0.7 s after the start
        int firstEnd = findDip (sm, r.a + 12, r.a + 70, r.a, r.b, 5.0f, false);
        if (firstEnd < 0)
            firstEnd = std::min (r.b, r.a + 40);

        Line line;
        line.start = (juce::int64) r.a * hop;
        line.end = std::min ((juce::int64) n, (juce::int64) r.b * hop + hop * 2); // short release
        line.lastWordStart = (juce::int64) lastStart * hop;
        line.firstWordEnd = (juce::int64) firstEnd * hop;
        line.pauseBefore = (juce::int64) pausesBefore[li] * hop;
        lines.push_back (line);
    }

    return lines;
}

std::vector<Word> VocalAnalyzer::findWords (const float* x, int n, double sr, const Settings& s)
{
    std::vector<Word> words;
    Envelope env;
    if (! analyse (x, n, sr, s.sensitivity, env))
        return words;

    const auto& sm = env.sm;
    const int minLen = 8; // 80 ms

    for (auto r : env.runs)
    {
        // candidate split points: local minima that dip clearly below both sides
        std::vector<int> cuts;
        for (int i = r.a + minLen; i < r.b - minLen; ++i)
        {
            if (! (sm[(size_t) i] <= sm[(size_t) i - 1] && sm[(size_t) i] <= sm[(size_t) i + 1]))
                continue;
            float l = -200.0f, rr = -200.0f;
            for (int j = std::max (r.a, i - 15); j < i; ++j)              l  = std::max (l,  sm[(size_t) j]);
            for (int j = i + 1; j < std::min (r.b, i + 16); ++j)          rr = std::max (rr, sm[(size_t) j]);
            if (std::min (l, rr) - sm[(size_t) i] < 4.5f)
                continue;
            if (! cuts.empty() && i - cuts.back() < minLen)
            {
                if (sm[(size_t) i] < sm[(size_t) cuts.back()]) cuts.back() = i; // keep the deeper one
                continue;
            }
            cuts.push_back (i);
        }

        int start = r.a;
        for (int c : cuts)
        {
            words.push_back ({ (juce::int64) start * env.hop, (juce::int64) c * env.hop });
            start = c;
        }
        words.push_back ({ (juce::int64) start * env.hop,
                           std::min ((juce::int64) n, (juce::int64) r.b * env.hop + env.hop * 2) });
    }
    return words;
}

std::vector<Spot> VocalAnalyzer::makeDefaultSpots (const std::vector<Line>& lines, double sr, Density density)
{
    std::vector<Spot> spots;
    int nextId = 1;
    const auto secs = [sr] (double t) { return (juce::int64) (t * sr); };

    for (size_t i = 0; i < lines.size(); ++i)
    {
        const auto& l = lines[i];
        const juce::int64 pauseAfter = (i + 1 < lines.size()) ? lines[i + 1].start - l.end : secs (4.0);

        // Reverse swell into the first word of a line
        Spot swell;
        swell.id = nextId++;
        swell.wordStart = l.start;
        swell.wordEnd = l.firstWordEnd;
        swell.type = FxType::reverb;

        // Last word of the line: throws, with stutters mixed in
        Spot end;
        end.id = nextId++;
        end.wordStart = l.lastWordStart;
        end.wordEnd = l.end;

        switch (density)
        {
            case Density::light:
                swell.enabled = l.pauseBefore > secs (1.5) || i == 0;
                end.type = (i % 8 == 7) ? FxType::stutter : FxType::throwFx;
                end.enabled = pauseAfter > secs (0.9) || end.type == FxType::stutter;
                break;

            case Density::busy:
                swell.enabled = l.pauseBefore > secs (1.0) || i % 2 == 0;
                end.type = (i % 3 == 2) ? FxType::stutter : FxType::throwFx;
                end.enabled = true;
                break;

            case Density::normal:
            default:
                swell.enabled = l.pauseBefore > secs (1.2) || i % 4 == 0;
                end.type = (i % 4 == 3) ? FxType::stutter : FxType::throwFx;
                // only where there's room for the effect to be heard
                end.enabled = pauseAfter > secs (0.45) || i % 2 == 1;
                break;
        }

        swell.autoPlaced = end.autoPlaced = true;
        spots.push_back (swell);
        spots.push_back (end);
    }

    return spots;
}
}
