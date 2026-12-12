#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace lw;

namespace ids
{
    static const juce::Identifier spots ("SPOTS"), spot ("SPOT"), engine ("ENGINE");
    static const juce::Identifier id ("id"), ws ("s"), we ("e"), type ("t"), on ("on"),
                                  level ("lv"), choice ("ch"), amount ("am"), autoPlaced ("au");
    static const juce::Identifier desc ("desc"), state ("state");
    static const juce::Identifier sessionFile ("sessionFile"), vocalOffset ("vocalOffset"), vocalSr ("vocalSr"),
                                  vocalPpq ("vocalPpq"), vocalBpm ("vocalBpm"), bpmOverride ("bpmOverride");
}

namespace
{
    bool isDetectionParam (const juce::String& id) { return id == "sensitivity" || id == "minPause" || id == "density"; }

    bool isLiveOnlyParam (const juce::String& id)
    {
        return id.endsWith ("Mix") || id.endsWith ("On") || id == "dry" || id == "fxLevel" || id == "fxSolo";
    }

    juce::String formatTime (double seconds)
    {
        const int m = (int) (seconds / 60.0);
        return juce::String (m) + ":" + juce::String (seconds - m * 60.0, 1).paddedLeft ('0', 4);
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout VocalRealmProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + "%"; });
    auto tone = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
    {
        if (std::abs (v) < 0.01f) return String ("Flat");
        return (v < 0 ? String ("Dark ") : String ("Bright ")) + String (juce::roundToInt (std::abs (v) * 100.0f));
    });
    auto db = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
    {
        return v <= -59.9f ? String ("-inf") : String (v, 1) + " dB";
    });
    auto secs = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " s"; });
    auto ms = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " ms"; });

    auto pid = [] (const char* s) { return ParameterID { s, 1 }; };

    // Throw
    p.push_back (std::make_unique<AudioParameterBool>   (pid ("throwOn"), "Delay On", true));
    p.push_back (std::make_unique<AudioParameterChoice> (pid ("throwTiming"), "Delay Timing", throwTimingNames(), 6));
    p.push_back (std::make_unique<AudioParameterChoice> (pid ("throwStyle"), "Delay Style", throwStyleNames(), 0));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("throwFeedback"), "Delay Feedback", NormalisableRange<float> (0.0f, 0.9f), 0.42f, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("throwTone"), "Delay Tone", NormalisableRange<float> (-1.0f, 1.0f), -0.15f, tone));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("throwWidth"), "Delay Width", NormalisableRange<float> (0.0f, 1.0f), 0.8f, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("throwMix"), "Delay Mix", NormalisableRange<float> (0.0f, 1.0f), 0.7f, pct));

    // Stutter
    p.push_back (std::make_unique<AudioParameterBool>   (pid ("stutterOn"), "Stutter On", true));
    p.push_back (std::make_unique<AudioParameterChoice> (pid ("stutterRate"), "Stutter Rate", stutterRateNames(), 3));
    p.push_back (std::make_unique<AudioParameterInt>    (pid ("stutterRepeats"), "Stutter Repeats", 2, 16, 4));
    p.push_back (std::make_unique<AudioParameterChoice> (pid ("stutterPosition"), "Stutter Position", StringArray { "After word", "Before word" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("stutterTone"), "Stutter Tone", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, tone));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("stutterMix"), "Stutter Mix", NormalisableRange<float> (0.0f, 1.0f), 0.65f, pct));

    // Reverb
    p.push_back (std::make_unique<AudioParameterBool>   (pid ("reverbOn"), "Reverb On", true));
    p.push_back (std::make_unique<AudioParameterChoice> (pid ("reverbMode"), "Reverb Mode", StringArray { "Reverse swell", "Tail" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("reverbLength"), "Reverb Length", NormalisableRange<float> (0.3f, 6.0f, 0.0f, 0.5f), 1.6f, secs));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("reverbSize"), "Reverb Size", NormalisableRange<float> (0.0f, 1.0f), 0.75f, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("reverbTone"), "Reverb Tone", NormalisableRange<float> (-1.0f, 1.0f), 0.1f, tone));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("reverbMix"), "Reverb Mix", NormalisableRange<float> (0.0f, 1.0f), 0.7f, pct));

    // Global
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("duck"), "Ducking", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("sensitivity"), "Sensitivity", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    p.push_back (std::make_unique<AudioParameterChoice> (pid ("density"), "Auto Effects", StringArray { "Manual", "Light", "Normal", "Busy" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("minPause"), "Line Gap", NormalisableRange<float> (120.0f, 1500.0f, 1.0f, 0.5f), 300.0f, ms));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("dry"), "Vocal Level", NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), 0.0f, db));
    p.push_back (std::make_unique<AudioParameterFloat>  (pid ("fxLevel"), "FX Level", NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), 0.0f, db));
    p.push_back (std::make_unique<AudioParameterBool>   (pid ("fxSolo"), "FX Solo", false));

    return { p.begin(), p.end() };
}

//==============================================================================
VocalRealmProcessor::VocalRealmProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "VocalRealm", createLayout())
{
    captureChunks = std::make_unique<std::atomic<float*>[]> ((size_t) numChunks);
    for (int i = 0; i < numChunks; ++i)
        captureChunks[(size_t) i].store (nullptr);

    pThrowOn    = apvts.getRawParameterValue ("throwOn");
    pThrowMix   = apvts.getRawParameterValue ("throwMix");
    pStutterOn  = apvts.getRawParameterValue ("stutterOn");
    pStutterMix = apvts.getRawParameterValue ("stutterMix");
    pReverbOn   = apvts.getRawParameterValue ("reverbOn");
    pReverbMix  = apvts.getRawParameterValue ("reverbMix");
    pDry        = apvts.getRawParameterValue ("dry");
    pFxLevel    = apvts.getRawParameterValue ("fxLevel");
    pFxSolo     = apvts.getRawParameterValue ("fxSolo");

    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            apvts.addParameterListener (rp->getParameterID(), this);

    apvts.state.getOrCreateChildWithName (ids::spots, nullptr);
    apvts.state.addListener (this);

    juce::PropertiesFile::Options opt;
    opt.applicationName = "Vocal Realm";
    opt.folderName = "Vocal Realm";
    opt.filenameSuffix = ".settings";
    opt.osxLibrarySubFolder = "Application Support";
    opt.storageFormat = juce::PropertiesFile::storeAsXML;
    appProperties.setStorageParameters (opt);

    juce::addDefaultFormatsToManager (formatManager);
    reloadPluginList();

    captureArmed = true;
    status = Status::armed;

    renderThread.startThread (juce::Thread::Priority::low);
    startTimerHz (30);
}

VocalRealmProcessor::~VocalRealmProcessor()
{
    stopTimer();
    apvts.state.removeListener (this);

    renderThread.signalThreadShouldExit();
    renderThread.abortCurrent();
    renderThread.wake.signal();
    renderThread.stopThread (5000);

    throwSlot.unload();
    reverbSlot.unload();

    {
        const juce::SpinLock::ScopedLockType sl (fxLock);
        liveFx.reset();
    }
    captureArmed = false;
    freeCaptureChunks();
}

bool VocalRealmProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
        return false;
    return in.size() <= out.size();
}

void VocalRealmProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fxScratch.setSize (2, juce::jmax (512, samplesPerBlock), false, false, true);
    if (captureArmed && capMax.load() < 0)
        captureSampleRate = sampleRate;
}

//==============================================================================
void VocalRealmProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    for (int ch = numIn; ch < numOut; ++ch)
    {
        if (numIn > 0) buffer.copyFrom (ch, 0, buffer, 0, 0, n);
        else           buffer.clear (ch, 0, n);
    }

    // ---- where are we in the song ----------------------------------------------
    bool playing = false;
    juce::int64 t = -1;
    juce::Optional<double> ppq;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying() || pos->getIsRecording();
            if (auto ts = pos->getTimeInSamples()) t = *ts;
            if (auto b = pos->getBpm()) lastHostBpm = *b;
            ppq = pos->getPpqPosition();
        }
    }
    // Hosts rendering offline (bounce) report position too; treat non-realtime as playing
    if (isNonRealtime() && t >= 0)
        playing = true;

    hostPlaying = playing;
    lastTimeInSamples = t;
    lastBlockMs = juce::Time::getMillisecondCounter();

    // ---- capture the vocal ----------------------------------------------------------
    const bool armed = captureArmed.load();
    if (armed && playing && t >= 0 && numIn > 0)
    {
        if (capRefSample.load() < 0 && ppq.hasValue())
        {
            capRefPpq = *ppq;
            capRefSample = t;
            lastHostHadPpq = true;
        }

        const float* a = buffer.getReadPointer (0);
        const float* b = numIn > 1 ? buffer.getReadPointer (1) : a;
        int missed = 0;
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 idx = t + i;
            const juce::int64 chunk = idx / chunkSize;
            if (chunk >= numChunks) break;
            float* c = captureChunks[(size_t) chunk].load (std::memory_order_acquire);
            if (c == nullptr && isNonRealtime())
                c = allocateChunk ((int) chunk); // offline bounce: allocating here can't cause dropouts
            if (c == nullptr) { ++missed; continue; }
            c[idx % chunkSize] = numIn > 1 ? 0.5f * (a[i] + b[i]) : a[i];
        }
        if (missed > 0) capMissed += missed;

        const auto lo = capMin.load(), hi = capMax.load();
        if (lo < 0 || t < lo) capMin = t;
        if (t + n - 1 > hi)   capMax = t + n - 1;
    }

    // ---- dry vocal -------------------------------------------------------------------
    const bool solo = pFxSolo->load() > 0.5f;
    const float targetDry = solo ? 0.0f : juce::Decibels::decibelsToGain (pDry->load(), -59.9f);
    for (int ch = 0; ch < numOut; ++ch)
        buffer.applyGainRamp (ch, 0, n, smoothedDry, targetDry);
    smoothedDry = targetDry;

    // ---- effects ------------------------------------------------------------------------
    const float targetFx = juce::Decibels::decibelsToGain (pFxLevel->load(), -59.9f);
    if (! armed && playing && t >= 0)
    {
        const juce::SpinLock::ScopedTryLockType sl (fxLock);
        if (sl.isLocked() && liveFx != nullptr && std::abs (liveFx->sampleRate - getSampleRate()) < 1.0)
        {
            const float gains[numFxTypes] = {
                pThrowOn->load()   > 0.5f ? 2.0f * juce::square (pThrowMix->load())   : 0.0f,
                pStutterOn->load() > 0.5f ? 2.0f * juce::square (pStutterMix->load()) : 0.0f,
                pReverbOn->load()  > 0.5f ? 2.0f * juce::square (pReverbMix->load())  : 0.0f };

            for (int done = 0; done < n;)
            {
                const int len = juce::jmin (n - done, fxScratch.getNumSamples());
                fxScratch.clear (0, len);
                const juce::int64 from = t + done - liveFx->vocalOffset;
                for (int k = 0; k < numFxTypes; ++k)
                    liveFx->mixInto (k, fxScratch, 0, from, len, gains[k]);

                const float g0 = smoothedFx + (targetFx - smoothedFx) * (float) done / (float) n;
                const float g1 = smoothedFx + (targetFx - smoothedFx) * (float) (done + len) / (float) n;
                if (numOut >= 2)
                {
                    buffer.addFromWithRamp (0, done, fxScratch.getReadPointer (0), len, g0, g1);
                    buffer.addFromWithRamp (1, done, fxScratch.getReadPointer (1), len, g0, g1);
                }
                else if (numOut == 1)
                {
                    buffer.addFromWithRamp (0, done, fxScratch.getReadPointer (0), len, g0 * 0.5f, g1 * 0.5f);
                    buffer.addFromWithRamp (0, done, fxScratch.getReadPointer (1), len, g0 * 0.5f, g1 * 0.5f);
                }
                done += len;
            }
        }
    }
    smoothedFx = targetFx;
}

//==============================================================================
// Capture

void VocalRealmProcessor::ensureCaptureChunks()
{
    const double sr = juce::jmax (8000.0, getSampleRate() > 0 ? getSampleRate() : 48000.0);
    const auto pos = juce::jmax ((juce::int64) 0, lastTimeInSamples.load());
    const auto first = juce::jmax ((juce::int64) 0, (pos - (juce::int64) sr) / chunkSize);
    const auto last = juce::jmin ((juce::int64) numChunks - 1, (pos + (juce::int64) (sr * 60.0)) / chunkSize);

    for (auto c = first; c <= last; ++c)
        if (captureChunks[(size_t) c].load() == nullptr)
            allocateChunk ((int) c);
}

float* VocalRealmProcessor::allocateChunk (int index)
{
    auto* mem = new float[(size_t) chunkSize];
    std::fill (mem, mem + chunkSize, 0.0f);
    float* expected = nullptr;
    if (captureChunks[(size_t) index].compare_exchange_strong (expected, mem, std::memory_order_acq_rel))
        return mem;
    delete[] mem; // someone else got there first
    return expected;
}

void VocalRealmProcessor::freeCaptureChunks()
{
    for (int i = 0; i < numChunks; ++i)
        delete[] captureChunks[(size_t) i].exchange (nullptr);
}

void VocalRealmProcessor::armCapture()
{
    renderThread.abortCurrent();
    {
        std::shared_ptr<const RenderedFx> old;
        const juce::SpinLock::ScopedLockType sl (fxLock);
        std::swap (old, liveFx);
    }
    capMin = -1;
    capMax = -1;
    capRefSample = -1;
    capMissed = 0;
    captureSampleRate = getSampleRate() > 0 ? getSampleRate() : 48000.0;
    ensureCaptureChunks();
    captureArmed = true;
    status = Status::armed;
    stoppedSince = 0;
    sendChangeMessage();
}

void VocalRealmProcessor::cancelCapture()
{
    captureArmed = false;
    juce::Thread::sleep (30); // let a running audio block finish writing
    freeCaptureChunks();
    capMin = capMax = -1;
    status = vocal != nullptr ? Status::ready : Status::empty;
    requestRender();
    sendChangeMessage();
}

juce::int64 VocalRealmProcessor::getCaptureLength() const noexcept
{
    const auto lo = capMin.load(), hi = capMax.load();
    return (lo >= 0 && hi > lo) ? hi - lo : 0;
}

void VocalRealmProcessor::finishCapture()
{
    const double sr = captureSampleRate;
    const auto lo = capMin.load(), hi = capMax.load() + 1;

    // find where the singing actually is, and keep a little air around it
    const float thresh = 0.0003f; // about -70 dBFS
    juce::int64 first = -1, last = -1;
    for (auto i = lo; i < hi; ++i)
    {
        const auto* c = captureChunks[(size_t) (i / chunkSize)].load();
        if (c != nullptr && std::abs (c[i % chunkSize]) > thresh) { first = i; break; }
    }
    for (auto i = hi - 1; i >= lo && first >= 0; --i)
    {
        const auto* c = captureChunks[(size_t) (i / chunkSize)].load();
        if (c != nullptr && std::abs (c[i % chunkSize]) > thresh) { last = i; break; }
    }

    if (first < 0 || last <= first)
    {
        freeCaptureChunks();
        capMin = capMax = -1;
        captureArmed = true;
        ensureCaptureChunks();
        status = Status::armed;
        sendChangeMessage();
        return;
    }

    const auto a = juce::jmax (lo, first - (juce::int64) (0.5 * sr));
    const auto b = juce::jmin (hi, last + (juce::int64) (0.5 * sr));
    auto buf = std::make_shared<juce::AudioBuffer<float>> (1, (int) (b - a));
    auto* d = buf->getWritePointer (0);
    for (auto i = a; i < b; ++i)
    {
        const auto* c = captureChunks[(size_t) (i / chunkSize)].load();
        d[i - a] = c != nullptr ? c[i % chunkSize] : 0.0f;
    }

    const double bpm = lastHostBpm.load();
    double ppqStart = 0.0;
    if (capRefSample.load() >= 0)
        ppqStart = capRefPpq.load() + (double) (a - capRefSample.load()) / sr * bpm / 60.0;
    else
        ppqStart = (double) a / sr * bpm / 60.0;

    freeCaptureChunks();
    capMin = capMax = -1;

    setVocal (buf, sr, a, ppqStart, bpm);
    sessionFile = getUserFolder().getChildFile ("Sessions").getChildFile (juce::Uuid().toString() + ".wav");
    saveSessionAudio();
    analyzeAndPlaceSpots (false);
    undoManager.clearUndoHistory();
    requestRender (dirtyAll);
}

//==============================================================================
void VocalRealmProcessor::setVocal (std::shared_ptr<juce::AudioBuffer<float>> buf, double sr, juce::int64 offset, double ppqAtStart, double bpm)
{
    vocal = std::move (buf);
    vocalSampleRate = sr;
    vocalOffset = offset;
    vocalPpqAtStart = ppqAtStart;
    vocalBpm = bpm;

    const int n = vocal->getNumSamples();
    const auto hop = RenderedFx::overviewHop;
    vocalOverview.assign ((size_t) (n / hop + 1), 0.0f);
    const float* d = vocal->getReadPointer (0);
    for (int i = 0; i < n; ++i)
    {
        auto& v = vocalOverview[(size_t) (i / hop)];
        v = juce::jmax (v, std::abs (d[i]));
    }

    VocalAnalyzer::Settings ws;
    ws.sensitivity = apvts.getRawParameterValue ("sensitivity")->load();
    ws.minPauseMs = apvts.getRawParameterValue ("minPause")->load();
    words = VocalAnalyzer::findWords (d, n, sr, ws);

    status = Status::ready;
    sendChangeMessage();
}

void VocalRealmProcessor::analyzeAndPlaceSpots (bool undoable)
{
    if (vocal == nullptr)
        return;

    VocalAnalyzer::Settings s;
    s.sensitivity = apvts.getRawParameterValue ("sensitivity")->load();
    s.minPauseMs = apvts.getRawParameterValue ("minPause")->load();
    auto lines = VocalAnalyzer::findLines (vocal->getReadPointer (0), vocal->getNumSamples(), vocalSampleRate, s);
    words = VocalAnalyzer::findWords (vocal->getReadPointer (0), vocal->getNumSamples(), vocalSampleRate, s);

    // Your own sections (anything you added or touched) are always kept; only auto suggestions are replaced
    std::vector<Spot> spots;
    for (auto& sp : getSpots())
        if (! sp.autoPlaced)
            spots.push_back (sp);

    const int densityIndex = (int) apvts.getRawParameterValue ("density")->load(); // 0 = Manual
    if (densityIndex > 0)
    {
        for (auto sp : VocalAnalyzer::makeDefaultSpots (lines, vocalSampleRate, (VocalAnalyzer::Density) (densityIndex - 1)))
        {
            sp.id = nextSpotId++;
            spots.push_back (sp);
        }
    }
    setSpots (spots, undoable);
}

void VocalRealmProcessor::redetect()
{
    undoManager.beginNewTransaction ("Detect words");
    analyzeAndPlaceSpots (true);
}

double VocalRealmProcessor::getBpm() const noexcept
{
    return bpmOverride > 0.0 ? bpmOverride : vocalBpm;
}

void VocalRealmProcessor::setBpmOverride (double bpm)
{
    bpmOverride = bpm > 0.0 ? juce::jlimit (30.0, 300.0, bpm) : 0.0;
    if (bpmOverride <= 0.0)
        vocalBpm = lastHostBpm.load();
    requestRender();
    sendChangeMessage();
}

juce::int64 VocalRealmProcessor::getPlayPositionInVocal() const noexcept
{
    const auto t = lastTimeInSamples.load();
    return t < 0 ? -1 : t - vocalOffset;
}

juce::String VocalRealmProcessor::getStatusText() const
{
    switch (status)
    {
        case Status::empty:
        case Status::armed:
            return "Press play in your DAW and let the vocal run once. Or drop a WAV, AIFF, FLAC or MP3 here.";
        case Status::capturing:
            return "Listening... " + formatTime ((double) getCaptureLength() / captureSampleRate)
                   + " captured. Stop the song when you're done.";
        case Status::working:
            return "Finding the words...";
        case Status::missingFile:
            return "The saved vocal for this session was not found. Hit Capture and play the song again.";
        case Status::ready:
            break;
    }

    int counts[numFxTypes] = {};
    for (auto& s : getSpots())
        if (s.enabled)
            ++counts[(int) s.type];

    juce::String t = "Vocal " + formatTime (vocal != nullptr ? vocal->getNumSamples() / vocalSampleRate : 0.0)
                   + "   |   " + juce::String ((int) words.size()) + " words found   |   ";
    if (counts[0] + counts[1] + counts[2] == 0)
        t += "Highlight a word or section, then add a Delay, Stutter or Reverb";
    else
        t += juce::String (counts[0]) + " Delays   " + juce::String (counts[1]) + " Stutters   " + juce::String (counts[2]) + " Reverbs";
    if (std::abs (vocalSampleRate - getSampleRate()) > 1.0 && getSampleRate() > 0)
        t += "   |   Sample rate changed: re-capture";
    return t;
}

//==============================================================================
// Spots

juce::ValueTree VocalRealmProcessor::spotsTree()
{
    return apvts.state.getOrCreateChildWithName (ids::spots, nullptr);
}

std::vector<Spot> VocalRealmProcessor::getSpots() const
{
    std::vector<Spot> out;
    auto tree = apvts.state.getChildWithName (ids::spots);
    for (auto c : tree)
    {
        Spot s;
        s.id = c[ids::id];
        s.wordStart = (juce::int64) c[ids::ws];
        s.wordEnd = (juce::int64) c[ids::we];
        s.type = (FxType) juce::jlimit (0, 2, (int) c[ids::type]);
        s.enabled = c[ids::on];
        s.levelDb = (float) c.getProperty (ids::level, 0.0f);
        s.choice = (int) c.getProperty (ids::choice, -1);
        s.amount = (float) c.getProperty (ids::amount, -1.0f);
        s.autoPlaced = (bool) c.getProperty (ids::autoPlaced, false);
        out.push_back (s);
    }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.wordStart < b.wordStart; });
    return out;
}

void VocalRealmProcessor::setSpots (const std::vector<Spot>& spots, bool undoable)
{
    auto* um = undoable ? &undoManager : nullptr;
    auto tree = spotsTree();
    tree.removeAllChildren (um);
    for (auto& s : spots)
    {
        juce::ValueTree c (ids::spot);
        c.setProperty (ids::id, s.id, nullptr);
        c.setProperty (ids::ws, s.wordStart, nullptr);
        c.setProperty (ids::we, s.wordEnd, nullptr);
        c.setProperty (ids::type, (int) s.type, nullptr);
        c.setProperty (ids::on, s.enabled, nullptr);
        c.setProperty (ids::level, s.levelDb, nullptr);
        c.setProperty (ids::choice, s.choice, nullptr);
        c.setProperty (ids::amount, s.amount, nullptr);
        c.setProperty (ids::autoPlaced, s.autoPlaced, nullptr);
        tree.appendChild (c, um);
    }
    spotsChanged = true;
}

void VocalRealmProcessor::makeMine (juce::ValueTree& c)
{
    // once you touch a section it's yours: auto effects will never replace or remove it
    if ((bool) c.getProperty (ids::autoPlaced, false))
        c.setProperty (ids::autoPlaced, false, &undoManager);
}

void VocalRealmProcessor::toggleSpot (int id)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    undoManager.beginNewTransaction ("Toggle section");
    makeMine (c);
    c.setProperty (ids::on, ! (bool) c[ids::on], &undoManager);
}

void VocalRealmProcessor::setSpotType (int id, FxType t)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    undoManager.beginNewTransaction ("Change section");
    makeMine (c);
    if ((int) c[ids::type] != (int) t)
    {
        c.setProperty (ids::choice, -1, &undoManager);
        c.setProperty (ids::amount, -1.0f, &undoManager);
    }
    c.setProperty (ids::type, (int) t, &undoManager);
    c.setProperty (ids::on, true, &undoManager);
}

void VocalRealmProcessor::removeSpot (int id)
{
    auto tree = spotsTree();
    auto c = tree.getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    undoManager.beginNewTransaction ("Remove section");
    tree.removeChild (c, &undoManager);
}

int VocalRealmProcessor::addSpot (juce::int64 wordStart, juce::int64 wordEnd, FxType t)
{
    undoManager.beginNewTransaction ("Add section");
    const int newId = nextSpotId++;
    juce::ValueTree c (ids::spot);
    c.setProperty (ids::id, newId, nullptr);
    c.setProperty (ids::ws, wordStart, nullptr);
    c.setProperty (ids::we, wordEnd, nullptr);
    c.setProperty (ids::type, (int) t, nullptr);
    c.setProperty (ids::on, true, nullptr);
    c.setProperty (ids::level, 0.0f, nullptr);
    c.setProperty (ids::choice, -1, nullptr);
    c.setProperty (ids::amount, -1.0f, nullptr);
    c.setProperty (ids::autoPlaced, false, nullptr);
    spotsTree().appendChild (c, &undoManager);
    return newId;
}

void VocalRealmProcessor::setSpotEnabled (int id, bool on)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    makeMine (c);
    c.setProperty (ids::on, on, &undoManager);
}

void VocalRealmProcessor::setSpotRange (int id, juce::int64 start, juce::int64 end)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid() || end - start < 64) return;
    makeMine (c);
    c.setProperty (ids::ws, start, &undoManager);
    c.setProperty (ids::we, end, &undoManager);
}

void VocalRealmProcessor::setSpotLevel (int id, float db)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    makeMine (c);
    c.setProperty (ids::level, juce::jlimit (-30.0f, 12.0f, db), &undoManager);
}

void VocalRealmProcessor::setSpotChoice (int id, int choice)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    makeMine (c);
    c.setProperty (ids::choice, choice, &undoManager);
}

void VocalRealmProcessor::setSpotAmount (int id, float amount)
{
    auto c = spotsTree().getChildWithProperty (ids::id, id);
    if (! c.isValid()) return;
    makeMine (c);
    c.setProperty (ids::amount, amount, &undoManager);
}

lw::Spot VocalRealmProcessor::getSpot (int id) const
{
    for (auto& s : getSpots())
        if (s.id == id)
            return s;
    return {};
}

void VocalRealmProcessor::setAllSpots (FxType t, bool enabled)
{
    undoManager.beginNewTransaction (enabled ? "All on" : "All off");
    for (auto c : spotsTree())
    {
        if ((int) c[ids::type] == (int) t)
        {
            makeMine (c);
            c.setProperty (ids::on, enabled, &undoManager);
        }
    }
}

void VocalRealmProcessor::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&)
{
    if (t.hasType (ids::spot))
        spotsChanged = true;
}

void VocalRealmProcessor::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree&)
{
    if (parent.hasType (ids::spots))
        spotsChanged = true;
}

void VocalRealmProcessor::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree&, int)
{
    if (parent.hasType (ids::spots))
        spotsChanged = true;
}

//==============================================================================
// Parameters, timer, rendering

void VocalRealmProcessor::parameterChanged (const juce::String& id, float)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (isDetectionParam (id))
    {
        lastDetectChange = now;
        detectWanted = true;
    }
    else if (! isLiveOnlyParam (id))
    {
        lastParamChange = now;
        renderWanted = true;
    }
}

FxParams VocalRealmProcessor::readFxParams() const
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    FxParams p;
    p.throwTiming     = (int) get ("throwTiming");
    p.throwStyle      = (int) get ("throwStyle");
    p.throwFeedback   = get ("throwFeedback");
    p.throwTone       = get ("throwTone");
    p.throwWidth      = get ("throwWidth");
    p.stutterRate     = (int) get ("stutterRate");
    p.stutterRepeats  = (int) get ("stutterRepeats");
    p.stutterPosition = (int) get ("stutterPosition");
    p.stutterTone     = get ("stutterTone");
    p.reverbMode      = (int) get ("reverbMode");
    p.reverbLength    = get ("reverbLength");
    p.reverbSize      = get ("reverbSize");
    p.reverbTone      = get ("reverbTone");
    p.duck            = get ("duck");
    return p;
}

float VocalRealmProcessor::mixGain (const char* id) const
{
    return 2.0f * juce::square (apvts.getRawParameterValue (id)->load());
}

void VocalRealmProcessor::requestRender (juce::uint32 dirtyBits)
{
    renderWanted = false;
    if (vocal == nullptr)
        return;

    RenderRequest r;
    r.vocal = vocal;
    r.sampleRate = vocalSampleRate;
    r.bpm = getBpm();
    r.ppqAtVocalStart = vocalPpqAtStart;
    r.vocalOffset = vocalOffset;
    r.spots = getSpots();
    r.params = readFxParams();
    r.throwHost = throwSlot.isLoaded() ? &throwSlot : nullptr;
    r.reverbHost = reverbSlot.isLoaded() ? &reverbSlot : nullptr;
    r.dirty = dirtyBits;

    renderBusy = true;
    renderThread.request (std::move (r));
    sendChangeMessage();
}

void VocalRealmProcessor::RenderThread::request (lw::RenderRequest r)
{
    {
        const juce::ScopedLock sl (lock);
        if (hasPending)
            r.dirty |= pending.dirty;
        pending = std::move (r);
        hasPending = true;
        abortFlag = true;
    }
    wake.signal();
}

void VocalRealmProcessor::RenderThread::run()
{
    while (! threadShouldExit())
    {
        wake.wait (250);

        for (;;)
        {
            lw::RenderRequest r;
            {
                const juce::ScopedLock sl (lock);
                if (! hasPending || threadShouldExit())
                    break;
                r = std::move (pending);
                pending = {};
                hasPending = false;
                abortFlag = false;
            }

            auto result = renderer.render (r, abortFlag);

            if (result != nullptr)
                owner.renderFinished (std::move (result));
            else
            {
                const juce::ScopedLock sl (lock);
                if (hasPending)
                    pending.dirty |= r.dirty; // carry over what still needs doing
            }
        }

        const juce::ScopedLock sl (lock);
        if (! hasPending)
            owner.renderBusy = false;
    }
}

void VocalRealmProcessor::renderFinished (std::unique_ptr<RenderedFx> res)
{
    std::shared_ptr<const RenderedFx> fx (std::move (res));
    std::shared_ptr<const RenderedFx> forUi;
    {
        const juce::SpinLock::ScopedLockType sl (fxLock);
        std::swap (liveFx, fx);
        forUi = liveFx;
    }
    fx.reset(); // old result freed here, never on the audio thread

    std::weak_ptr<int> alive = aliveToken;
    juce::MessageManager::callAsync ([this, alive, forUi]
    {
        if (alive.expired()) return;
        uiFx = forUi;
        sendChangeMessage();
    });
}

void VocalRealmProcessor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();

    // ---- capture ----------------------------------------------------------------------
    if (captureArmed)
    {
        ensureCaptureChunks();

        const bool hasData = capMax.load() > capMin.load() && capMin.load() >= 0;
        const bool playingNow = isHostPlaying();
        if (hasData && playingNow)
        {
            if (status != Status::capturing)
                status = Status::capturing;
            stoppedSince = 0;
            sendChangeMessage(); // live counter
        }
        else if (hasData && ! playingNow)
        {
            if (stoppedSince == 0)
                stoppedSince = now;
            else if (now - stoppedSince > 350)
            {
                if (getCaptureLength() > (juce::int64) captureSampleRate)
                {
                    captureArmed = false; // the audio thread stops writing from its next block
                    status = Status::working;
                    sendChangeMessage();
                    stoppedSince = 0;
                    std::weak_ptr<int> alive = aliveToken;
                    juce::Timer::callAfterDelay (120, [this, alive] { if (! alive.expired()) finishCapture(); });
                }
                else
                {
                    // too short to be a real take: keep listening
                    capMin = capMax = -1;
                    capRefSample = -1;
                    stoppedSince = 0;
                }
            }
        }
        return;
    }

    // ---- follow the song's tempo ----------------------------------------------------------
    if (vocal != nullptr && bpmOverride <= 0.0 && isHostPlaying() && std::abs (lastHostBpm.load() - vocalBpm) > 0.01)
    {
        vocalBpm = lastHostBpm.load();
        renderWanted = true;
        sendChangeMessage();
    }

    // ---- third-party plugin windows ------------------------------------------------------
    if (throwSlot.pollForChanges())  { pendingDirty |= dirtyThrow;  renderWanted = true; }
    if (reverbSlot.pollForChanges()) { pendingDirty |= dirtyReverb; renderWanted = true; }

    if (detectWanted && now - lastDetectChange > 250)
    {
        detectWanted = false;
        redetect();
    }

    if (spotsChanged.exchange (false))
    {
        renderWanted = true;
        sendChangeMessage();
    }

    if (renderWanted && now - lastParamChange > 30)
        requestRender (pendingDirty.exchange (0));

    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        undoManager.beginNewTransaction();

    static bool wasBusy = false;
    if (wasBusy != renderBusy.load())
    {
        wasBusy = renderBusy.load();
        sendChangeMessage();
    }
}

//==============================================================================
// Third-party engines

void VocalRealmProcessor::reloadPluginList()
{
    if (auto xml = getSettings()->getXmlValue ("pluginList"))
        knownPlugins.recreateFromXml (*xml);
}

void VocalRealmProcessor::savePluginList()
{
    if (auto xml = knownPlugins.createXml())
    {
        getSettings()->setValue ("pluginList", xml.get());
        getSettings()->saveIfNeeded();
    }
}

juce::File VocalRealmProcessor::getDeadMansPedalFile() const
{
    return getUserFolder().getChildFile ("Settings").getChildFile ("PluginsThatCrashedWhileScanning.txt");
}

void VocalRealmProcessor::useBuiltIn (FxType t)
{
    renderThread.abortCurrent();
    getSlot (t).unload();
    renderWanted = true;
    sendChangeMessage();
}

void VocalRealmProcessor::usePlugin (FxType t, const juce::PluginDescription& desc, std::function<void (bool, juce::String)> done)
{
    renderThread.abortCurrent();
    const double sr = vocal != nullptr ? vocalSampleRate : (getSampleRate() > 0 ? getSampleRate() : 48000.0);
    std::weak_ptr<int> alive = aliveToken;

    getSlot (t).load (formatManager, desc, sr, {}, [this, alive, t, done] (bool ok, juce::String err)
    {
        if (alive.expired()) return;
        if (ok)
        {
            pendingDirty |= (t == FxType::reverb ? dirtyReverb : dirtyThrow);
            renderWanted = true;
        }
        sendChangeMessage();
        if (done) done (ok, err);
    });
}

void VocalRealmProcessor::restoreEngine (FxType t, const juce::ValueTree& e)
{
    auto xml = juce::parseXML (e[ids::desc].toString());
    if (xml == nullptr)
        return;

    juce::PluginDescription desc;
    if (! desc.loadFromXml (*xml))
        return;

    juce::MemoryBlock state;
    state.fromBase64Encoding (e[ids::state].toString());

    const double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
    std::weak_ptr<int> alive = aliveToken;
    getSlot (t).load (formatManager, desc, sr, state, [this, alive, t] (bool ok, juce::String)
    {
        if (alive.expired()) return;
        if (ok)
        {
            pendingDirty |= (t == FxType::reverb ? dirtyReverb : dirtyThrow);
            renderWanted = true;
        }
        sendChangeMessage();
    });
}

//==============================================================================
// Save / load

juce::File VocalRealmProcessor::getUserFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Vocal Realm");
}

void VocalRealmProcessor::saveSessionAudio()
{
    if (vocal == nullptr || sessionFile == juce::File())
        return;

    auto buf = vocal;
    auto file = sessionFile;
    const double sr = vocalSampleRate;
    juce::Thread::launch ([buf, file, sr]
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
        if (os == nullptr) return;
        juce::WavAudioFormat wav;
        auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (32)
                        .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        if (auto w = wav.createWriterFor (os, opts))
            w->writeFromAudioSampleBuffer (*buf, 0, buf->getNumSamples());
    });
}

void VocalRealmProcessor::loadSessionAudio (const juce::File& file)
{
    status = Status::working;
    std::weak_ptr<int> alive = aliveToken;
    const double sr = vocalSampleRate;
    const auto offset = vocalOffset;
    const double ppq = vocalPpqAtStart, bpm = vocalBpm;

    juce::Thread::launch ([this, alive, file, sr, offset, ppq, bpm]
    {
        std::shared_ptr<juce::AudioBuffer<float>> buf;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (file) })
        {
            buf = std::make_shared<juce::AudioBuffer<float>> (1, (int) r->lengthInSamples);
            r->read (buf.get(), 0, (int) r->lengthInSamples, 0, true, false);
        }

        juce::MessageManager::callAsync ([this, alive, buf, sr, offset, ppq, bpm]
        {
            if (alive.expired()) return;
            if (buf == nullptr)
            {
                status = Status::missingFile;
                captureArmed = false;
                sendChangeMessage();
                return;
            }
            captureArmed = false;
            setVocal (buf, sr, offset, ppq, bpm);
            requestRender (dirtyAll);
        });
    });
}

void VocalRealmProcessor::loadAudioFile (const juce::File& file)
{
    status = Status::working;
    sendChangeMessage();

    std::weak_ptr<int> alive = aliveToken;
    const double targetSr = getSampleRate() > 0 ? getSampleRate() : 0.0;
    const double bpm = lastHostBpm.load();

    juce::Thread::launch ([this, alive, file, targetSr, bpm]
    {
        std::shared_ptr<juce::AudioBuffer<float>> mono;
        double sr = targetSr;

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (file) })
        {
            const int len = (int) juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * 60 * 30));
            juce::AudioBuffer<float> raw ((int) juce::jmax (1u, r->numChannels), len);
            r->read (&raw, 0, len, 0, true, true);

            juce::AudioBuffer<float> m (1, len);
            m.clear();
            for (int ch = 0; ch < raw.getNumChannels(); ++ch)
                m.addFrom (0, 0, raw, ch, 0, len, 1.0f / (float) raw.getNumChannels());

            if (sr <= 0.0) sr = r->sampleRate;

            if (std::abs (sr - r->sampleRate) > 0.5)
            {
                const double ratio = r->sampleRate / sr;
                const int outLen = (int) ((double) len / ratio);
                mono = std::make_shared<juce::AudioBuffer<float>> (1, outLen);
                juce::WindowedSincInterpolator interp;
                interp.process (ratio, m.getReadPointer (0), mono->getWritePointer (0), outLen);
            }
            else
                mono = std::make_shared<juce::AudioBuffer<float>> (std::move (m));
        }

        juce::MessageManager::callAsync ([this, alive, mono, sr, bpm, file]
        {
            if (alive.expired()) return;
            if (mono == nullptr || mono->getNumSamples() < (int) (sr * 0.5))
            {
                status = vocal != nullptr ? Status::ready : Status::armed;
                sendChangeMessage();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Vocal Realm",
                                                        "Could not read " + file.getFileName());
                return;
            }

            captureArmed = false;
            freeCaptureChunks();
            {
                std::shared_ptr<const RenderedFx> old;
                const juce::SpinLock::ScopedLockType sl (fxLock);
                std::swap (old, liveFx);
            }
            setVocal (mono, sr, 0, 0.0, bpm);
            sessionFile = getUserFolder().getChildFile ("Sessions").getChildFile (juce::Uuid().toString() + ".wav");
            saveSessionAudio();
            analyzeAndPlaceSpots (false);
            undoManager.clearUndoHistory();
            requestRender (dirtyAll);
        });
    });
}

void VocalRealmProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto st = apvts.copyState();
    st.setProperty (ids::sessionFile, vocal != nullptr ? sessionFile.getFullPathName() : juce::String(), nullptr);
    st.setProperty (ids::vocalOffset, vocalOffset, nullptr);
    st.setProperty (ids::vocalSr, vocalSampleRate, nullptr);
    st.setProperty (ids::vocalPpq, vocalPpqAtStart, nullptr);
    st.setProperty (ids::vocalBpm, vocalBpm, nullptr);
    st.setProperty (ids::bpmOverride, bpmOverride, nullptr);

    for (int i = st.getNumChildren(); --i >= 0;)
        if (st.getChild (i).hasType (ids::engine))
            st.removeChild (i, nullptr);

    for (auto t : { FxType::throwFx, FxType::reverb })
    {
        auto& slot = getSlot (t);
        if (! slot.isLoaded()) continue;
        juce::ValueTree e (ids::engine);
        e.setProperty (ids::type, (int) t, nullptr);
        if (auto xml = slot.getDescription().createXml())
            e.setProperty (ids::desc, xml->toString(), nullptr);
        e.setProperty (ids::state, slot.getState().toBase64Encoding(), nullptr);
        st.appendChild (e, nullptr);
    }

    if (auto xml = st.createXml())
        copyXmlToBinary (*xml, destData);
}

void VocalRealmProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr)
        return;

    auto st = juce::ValueTree::fromXml (*xml);
    if (! st.hasType (apvts.state.getType()))
        return;

    auto apply = [this, st]() mutable
    {
        std::vector<juce::ValueTree> engines;
        for (int i = st.getNumChildren(); --i >= 0;)
        {
            if (st.getChild (i).hasType (ids::engine))
            {
                engines.push_back (st.getChild (i).createCopy());
                st.removeChild (i, nullptr);
            }
        }

        const juce::File file (st[ids::sessionFile].toString());
        vocalOffset = (juce::int64) st[ids::vocalOffset];
        vocalSampleRate = (double) st.getProperty (ids::vocalSr, 48000.0);
        vocalPpqAtStart = (double) st[ids::vocalPpq];
        vocalBpm = (double) st.getProperty (ids::vocalBpm, 120.0);
        bpmOverride = (double) st[ids::bpmOverride];
        for (auto id : { ids::sessionFile, ids::vocalOffset, ids::vocalSr, ids::vocalPpq, ids::vocalBpm, ids::bpmOverride })
            st.removeProperty (id, nullptr);

        apvts.replaceState (st);
        detectWanted = false; // keep the saved spots exactly as they were

        int maxId = 0;
        for (auto c : spotsTree())
            maxId = juce::jmax (maxId, (int) c[ids::id]);
        nextSpotId = maxId + 1;

        undoManager.clearUndoHistory();

        throwSlot.unload();
        reverbSlot.unload();
        for (auto& e : engines)
            restoreEngine ((FxType) (int) e[ids::type], e);

        if (file.getFullPathName().isNotEmpty())
        {
            captureArmed = false;
            freeCaptureChunks();
            sessionFile = file;
            loadSessionAudio (file);
        }
        sendChangeMessage();
    };

    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        apply();
    else
    {
        std::weak_ptr<int> alive = aliveToken;
        juce::MessageManager::callAsync ([alive, apply]() mutable { if (! alive.expired()) apply(); });
    }
}

//==============================================================================
// Export

juce::File VocalRealmProcessor::exportAudio (ExportWhat what, int onlySpotId)
{
    auto fx = uiFx;
    if (fx == nullptr || vocal == nullptr)
        return {};

    // one section only: keep just its clip
    if (onlySpotId >= 0)
    {
        const auto spot = getSpot (onlySpotId);
        auto single = std::make_shared<RenderedFx> ();
        single->sampleRate = fx->sampleRate;
        single->vocalOffset = fx->vocalOffset;
        single->vocalLength = fx->vocalLength;
        const int k = (int) spot.type;
        for (auto& c : fx->stems[k])
        {
            if (c->spotId == onlySpotId)
                single->stems[k].push_back (c);
            else if (c->spotId < 0 && c->start <= spot.wordEnd && c->end() >= spot.wordStart)
            {
                // a hosted plugin run covering several sections: cut out this section's part
                juce::int64 a = spot.wordStart, b = c->end();
                if (spot.type == FxType::reverb && spot.choice != 1 && (spot.choice == 0 || readFxParams().reverbMode == 0))
                    a = spot.wordStart - (juce::int64) (8.0 * fx->sampleRate);
                for (auto& other : getSpots())
                    if (other.enabled && other.type == spot.type && other.wordStart > spot.wordStart)
                        b = juce::jmin (b, other.wordStart - (spot.type == FxType::reverb ? (juce::int64) (0.05 * fx->sampleRate) : 0));
                a = juce::jmax (a, c->start);
                if (b <= a) continue;
                auto part = std::make_shared<Clip>();
                part->start = a;
                part->spotId = onlySpotId;
                part->audio.setSize (2, (int) (b - a));
                for (int ch = 0; ch < 2; ++ch)
                    part->audio.copyFrom (ch, 0, c->audio, juce::jmin (ch, c->audio.getNumChannels() - 1), (int) (a - c->start), (int) (b - a));
                single->stems[k].push_back (part);
            }
        }
        fx = single;
        what = (ExportWhat) k;
    }

    static const char* names[] = { "Delays", "Stutters", "Reverbs", "All FX", "Vocal and FX" };
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    auto file = getUserFolder().getChildFile ("Exports")
                    .getChildFile (juce::String ("Vocal Realm ") + (onlySpotId >= 0 ? juce::String ("Section ") : juce::String())
                                   + names[(int) what] + " " + stamp + ".wav");
    file.getParentDirectory().createDirectory();

    const double sr = fx->sampleRate;
    const auto offset = fx->vocalOffset;
    juce::int64 endProject = offset + fx->lastSample() + (juce::int64) (0.25 * sr);
    if (what == ExportWhat::vocalPlusFx)
        endProject = juce::jmax (endProject, offset + vocal->getNumSamples());

    std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
    if (os == nullptr)
        return {};
    juce::WavAudioFormat wav;
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24);
    auto writer = wav.createWriterFor (os, opts);
    if (writer == nullptr)
        return {};

    const float gains[numFxTypes] = { mixGain ("throwMix"), mixGain ("stutterMix"), mixGain ("reverbMix") };
    const bool on[numFxTypes] = { pThrowOn->load() > 0.5f, pStutterOn->load() > 0.5f, pReverbOn->load() > 0.5f };
    const float dryGain = juce::Decibels::decibelsToGain (pDry->load(), -59.9f);
    const float fxGain = juce::Decibels::decibelsToGain (pFxLevel->load(), -59.9f);

    constexpr int block = 32768;
    juce::AudioBuffer<float> buf (2, block);
    const float* v = vocal->getReadPointer (0);

    // Files start at the very beginning of the song (bar 1), so they line up when dropped at the start
    for (juce::int64 pos = 0; pos < endProject; pos += block)
    {
        const int n = (int) juce::jmin ((juce::int64) block, endProject - pos);
        buf.clear();
        const auto from = pos - offset;

        if ((int) what < numFxTypes)
            fx->mixInto ((int) what, buf, 0, from, n, gains[(int) what]);
        else
        {
            const float master = what == ExportWhat::vocalPlusFx ? fxGain : 1.0f;
            for (int k = 0; k < numFxTypes; ++k)
                if (on[k])
                    fx->mixInto (k, buf, 0, from, n, gains[k] * master);

            if (what == ExportWhat::vocalPlusFx)
            {
                for (int i = 0; i < n; ++i)
                {
                    const auto vi = from + i;
                    if (vi >= 0 && vi < vocal->getNumSamples())
                    {
                        buf.addSample (0, i, v[vi] * dryGain);
                        buf.addSample (1, i, v[vi] * dryGain);
                    }
                }
            }
        }
        writer->writeFromAudioSampleBuffer (buf, 0, n);
    }

    writer.reset();
    return file;
}

//==============================================================================
juce::AudioProcessorEditor* VocalRealmProcessor::createEditor()
{
    return new VocalRealmEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalRealmProcessor();
}
