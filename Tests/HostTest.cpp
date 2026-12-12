// End-to-end test: loads the built "Vocal Realm.vst3" exactly like a DAW would, plays a song through it,
// stops, lets it find the words, plays again and checks the effects come out. Then saves and restores.
#include <JuceHeader.h>
#include "FakeVocal.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) std::printf ("  PASS  %s\n", msg); else { std::printf ("  FAIL  %s\n", msg); ++failures; } } while (0)

struct TestPlayHead final : public juce::AudioPlayHead
{
    double bpm = 140.0, sr = 48000.0;
    juce::int64 pos = 0;
    bool playing = false;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm);
        i.setTimeInSamples (pos);
        i.setTimeInSeconds ((double) pos / sr);
        i.setPpqPosition ((double) pos / sr * bpm / 60.0);
        i.setIsPlaying (playing);
        i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return i;
    }
};

static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
}

// Plays [0, len) of 'song' through the plugin and returns the output
static juce::AudioBuffer<float> play (juce::AudioPluginInstance& p, TestPlayHead& ph, const juce::AudioBuffer<float>& song,
                                      bool realtimePacing)
{
    const int n = song.getNumSamples();
    juce::AudioBuffer<float> out (2, n);
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    ph.playing = true;
    int counter = 0;
    for (int pos = 0; pos < n; pos += 512)
    {
        const int len = juce::jmin (512, n - pos);
        block.setSize (2, len, false, false, true);
        block.copyFrom (0, 0, song, 0, pos, len);
        block.copyFrom (1, 0, song, 0, pos, len);
        ph.pos = pos;
        p.processBlock (block, midi);
        out.copyFrom (0, pos, block, 0, 0, len);
        out.copyFrom (1, pos, block, 1, 0, len);
        if (realtimePacing && (++counter % 16) == 0)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    ph.playing = false;
    return out;
}

static void idle (juce::AudioPluginInstance& p, TestPlayHead& ph, int ms)
{
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
    {
        block.clear();
        p.processBlock (block, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: VocalRealmHostTest <Vocal Realm.vst3>\n"); return 2; }

    const double sr = 48000.0;
    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> found;
    vst3.findAllTypesForFile (found, argv[1]);
    CHECK (found.size() == 1, "Vocal Realm VST3 found by a host scan");
    if (found.isEmpty()) return 1;
    std::printf ("  plugin: %s by %s, category: %s\n", found[0]->name.toRawUTF8(), found[0]->manufacturerName.toRawUTF8(),
                 found[0]->category.toRawUTF8());

    juce::String err;
    auto plugin = vst3.createInstanceFromDescription (*found[0], sr, 512, err);
    CHECK (plugin != nullptr, "plugin instance created");
    if (plugin == nullptr) { std::printf ("  error: %s\n", err.toRawUTF8()); return 1; }

    // mono-in/stereo-out and stereo/stereo should both work
    {
        auto layout = plugin->getBusesLayout();
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        CHECK (plugin->checkBusesLayoutSupported (layout), "mono vocal track (mono in, stereo out) supported");
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        CHECK (plugin->setBusesLayout (layout), "stereo in/out set");
    }

    TestPlayHead ph;
    plugin->setPlayHead (&ph);
    plugin->prepareToPlay (sr, 512);

    std::vector<Truth> truth;
    juce::Random rnd (99);
    auto song = makeVocal (sr, 40.0, truth, rnd);

    auto findParam = [] (juce::AudioPluginInstance& p, const juce::String& name) -> juce::AudioProcessorParameter*
    {
        for (auto* prm : p.getParameters()) if (prm->getName (64) == name) return prm;
        return nullptr;
    };

    std::printf ("\n== Manual mode (the default): nothing is added on its own ==\n");
    {
        auto manual = vst3.createInstanceFromDescription (*found[0], sr, 512, err);
        TestPlayHead mph;
        manual->setPlayHead (&mph);
        manual->prepareToPlay (sr, 512);
        auto* dens = findParam (*manual, "Auto Effects");
        CHECK (dens != nullptr && dens->getCurrentValueAsText() == "Manual", "Auto Effects defaults to Manual");
        idle (*manual, mph, 200);
        play (*manual, mph, song, true);
        idle (*manual, mph, 3000);
        auto out = play (*manual, mph, song, false);
        float diff = 0.0f;
        for (int i = 0; i < song.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (out.getSample (0, i) - song.getSample (0, i)));
        std::printf ("  after capture in Manual, max difference from the dry vocal: %.6f\n", diff);
        CHECK (diff < 1.0e-4f, "Manual: the vocal is untouched until you add effects yourself");
        manual->releaseResources();
    }

    // the rest of the tests use the suggestions
    if (auto* dens = findParam (*plugin, "Auto Effects"))
        dens->setValueNotifyingHost (dens->getValueForText ("Normal"));

    std::printf ("\n== First play-through (capture) ==\n");
    idle (*plugin, ph, 200);
    auto pass1 = play (*plugin, ph, song, true);
    float maxDiff = 0.0f;
    for (int i = 0; i < song.getNumSamples(); ++i)
        maxDiff = juce::jmax (maxDiff, std::abs (pass1.getSample (0, i) - song.getSample (0, i)));
    std::printf ("  max difference from the dry vocal while listening: %.6f\n", maxDiff);
    CHECK (maxDiff < 1.0e-4f, "vocal passes through untouched while capturing");

    std::printf ("\n== Stop, let it find the words ==\n");
    const auto t0 = juce::Time::getMillisecondCounter();
    idle (*plugin, ph, 3000);
    std::printf ("  (waited %u ms)\n", juce::Time::getMillisecondCounter() - t0);

    std::printf ("\n== Second play-through (effects) ==\n");
    auto pass2 = play (*plugin, ph, song, false);
    double fxEnergy = 0.0, fxInPauses = 0.0;
    std::vector<bool> inLine ((size_t) song.getNumSamples(), false);
    for (auto& t : truth)
        for (auto i = t.lineStart; i < t.lineEnd && i < song.getNumSamples(); ++i)
            inLine[(size_t) i] = true;
    float fxPeak = 0.0f;
    for (int i = 0; i < song.getNumSamples(); ++i)
    {
        const float d = pass2.getSample (0, i) - song.getSample (0, i);
        fxEnergy += d * d;
        fxPeak = juce::jmax (fxPeak, std::abs (d));
        if (! inLine[(size_t) i]) fxInPauses += d * d;
    }
    std::printf ("  effect energy: %.2f (%.0f%% of it lands in the gaps between lines), peak %.2f\n",
                 fxEnergy, 100.0 * fxInPauses / juce::jmax (1.0e-9, fxEnergy), fxPeak);
    CHECK (fxEnergy > 1.0, "effects are playing back");
    CHECK (fxInPauses / fxEnergy > 0.3, "a good part of the effects fill the gaps (throws ring out between lines)");
    CHECK (fxPeak < 1.5f, "no runaway levels");

    // offline bounce (much faster than real time) must give the same result
    {
        plugin->setNonRealtime (true);
        auto bounce = play (*plugin, ph, song, false);
        plugin->setNonRealtime (false);
        float diff = 0.0f;
        for (int i = 0; i < song.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (bounce.getSample (1, i) - pass2.getSample (1, i)));
        std::printf ("  bounce vs real-time max difference: %.7f\n", diff);
        CHECK (diff < 1.0e-5f, "offline bounce matches real-time playback");
    }

    // FX solo removes the dry vocal
    {
        auto* solo = findParam (*plugin, "FX Solo");
        CHECK (solo != nullptr, "FX Solo parameter exposed to the DAW");
        if (solo != nullptr)
        {
            solo->setValueNotifyingHost (1.0f);
            auto soloOut = play (*plugin, ph, song, false);
            solo->setValueNotifyingHost (0.0f);
            double e = 0.0, dryLeak = 0.0;
            for (int i = 0; i < song.getNumSamples(); ++i)
            {
                const float expectFx = pass2.getSample (0, i) - song.getSample (0, i);
                e += soloOut.getSample (0, i) * soloOut.getSample (0, i);
                dryLeak = juce::jmax (dryLeak, (double) std::abs (soloOut.getSample (0, i) - expectFx));
            }
            std::printf ("  solo output energy %.2f, deviation from pure FX %.5f\n", e, dryLeak);
            CHECK (dryLeak < 0.02, "FX Solo plays only the effects");
        }
    }

    // DAW automation: switch every effect off half-way through the song, like drawing automation in Ableton
    {
        auto* on1 = findParam (*plugin, "Delay On");
        auto* on2 = findParam (*plugin, "Stutter On");
        auto* on3 = findParam (*plugin, "Reverb On");
        CHECK (on1 != nullptr && on2 != nullptr && on3 != nullptr, "effect on/off are automatable parameters");
        const int n = song.getNumSamples(), half = n / 2;
        juce::AudioBuffer<float> out (2, n), block (2, 512);
        juce::MidiBuffer midi;
        ph.playing = true;
        for (int pos = 0; pos < n; pos += 512)
        {
            if (pos >= half && on1->getValue() > 0.5f)
            {
                on1->setValueNotifyingHost (0.0f); on2->setValueNotifyingHost (0.0f); on3->setValueNotifyingHost (0.0f);
            }
            const int len = juce::jmin (512, n - pos);
            block.setSize (2, len, false, false, true);
            block.copyFrom (0, 0, song, 0, pos, len);
            block.copyFrom (1, 0, song, 0, pos, len);
            ph.pos = pos;
            plugin->processBlock (block, midi);
            out.copyFrom (0, pos, block, 0, 0, len);
        }
        ph.playing = false;
        double before = 0, after = 0;
        for (int i = 0; i < n; ++i)
        {
            const float d = out.getSample (0, i) - song.getSample (0, i);
            if (i < half) before += d * d; else if (i > half + 2048) after += d * d;
        }
        std::printf ("  effect energy before the automation point %.2f, after %.6f\n", before, after);
        CHECK (before > 1.0 && after < 1.0e-6, "automation takes effect right at that point in the song (live, no re-render)");
        on1->setValueNotifyingHost (1.0f); on2->setValueNotifyingHost (1.0f); on3->setValueNotifyingHost (1.0f);
        idle (*plugin, ph, 100);
    }

    std::printf ("\n== Save the session, open it again ==\n");
    idle (*plugin, ph, 200); // VST3 delivers parameter changes to the plugin with the next audio blocks
    juce::MemoryBlock state;
    plugin->getStateInformation (state);
    std::printf ("  saved state: %d bytes\n", (int) state.getSize());
    CHECK (state.getSize() > 200 && state.getSize() < 200000, "state is small (vocal saved to a file, not inside the project)");

    auto plugin2 = vst3.createInstanceFromDescription (*found[0], sr, 512, err);
    TestPlayHead ph2;
    plugin2->setPlayHead (&ph2);
    plugin2->prepareToPlay (sr, 512);
    plugin2->setStateInformation (state.getData(), (int) state.getSize());
    idle (*plugin2, ph2, 2500);
    for (int i = 0; i < plugin->getParameters().size(); ++i)
    {
        auto* a = plugin->getParameters()[i]; auto* b = plugin2->getParameters()[i];
        if (std::abs (a->getValue() - b->getValue()) > 1.0e-4f)
            std::printf ("  param differs: %s  %s vs %s\n", a->getName (40).toRawUTF8(), a->getCurrentValueAsText().toRawUTF8(), b->getCurrentValueAsText().toRawUTF8());
    }
    auto pass3 = play (*plugin2, ph2, song, false);
    float restoreDiff = 0.0f;
    for (int i = 0; i < song.getNumSamples(); ++i)
        restoreDiff = juce::jmax (restoreDiff, std::abs (pass3.getSample (0, i) - pass2.getSample (0, i)));
    std::printf ("  reopened session vs original max difference: %.7f\n", restoreDiff);
    {
        double e3 = 0; juce::int64 firstDiff = -1;
        for (int i = 0; i < song.getNumSamples(); ++i)
        {
            const float d = pass3.getSample (0, i) - song.getSample (0, i);
            e3 += d * d;
            if (firstDiff < 0 && std::abs (pass3.getSample (0, i) - pass2.getSample (0, i)) > 1.0e-4f) firstDiff = i;
        }
        std::printf ("  reopened FX energy %.2f (original %.2f), first difference at %.3f s\n", e3, fxEnergy, firstDiff / sr);
    }
    CHECK (restoreDiff < 1.0e-5f, "reopened project sounds exactly the same");

    // parameter count / names a DAW sees
    std::printf ("  parameters visible to the DAW: %d\n", plugin->getParameters().size());

    plugin2->releaseResources();
    plugin->releaseResources();
    plugin2 = nullptr;
    plugin = nullptr;
    pump (200);

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL HOST TESTS PASSED" : "HOST TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
