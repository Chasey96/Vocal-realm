#pragma once

#include "Common.h"

namespace lw
{
    /** Finds vocal lines (phrases separated by pauses) and the first / last word of each. */
    class VocalAnalyzer
    {
    public:
        struct Settings
        {
            float sensitivity = 0.5f;   // 0..1, higher = picks up quieter words
            float minPauseMs  = 300.0f; // silence needed to end a line
        };

        struct Line
        {
            juce::int64 start = 0, end = 0;          // whole line
            juce::int64 firstWordEnd = 0;            // first word = [start, firstWordEnd]
            juce::int64 lastWordStart = 0;           // last word  = [lastWordStart, end]
            juce::int64 pauseBefore = 0;             // silence before this line (samples)
        };

        static std::vector<Line> findLines (const float* mono, int numSamples, double sr, const Settings&);

        /** Splits the vocal into individual words (used for word-by-word selection and snapping). */
        static std::vector<Word> findWords (const float* mono, int numSamples, double sr, const Settings&);

        enum class Density { light = 0, normal = 1, busy = 2 };

        /** Turns lines into effect sections with a musical default pattern. */
        static std::vector<Spot> makeDefaultSpots (const std::vector<Line>&, double sr, Density = Density::normal);
    };
}
