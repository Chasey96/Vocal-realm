#pragma once

#include "Common.h"
#include "VocalAnalyzer.h"
#include "FxRenderer.h"
#include "HostedSlot.h"
#include "LiveFx.h"
#include <atomic>

class VocalRealmProcessor final : public juce::AudioProcessor,
                                  public juce::ChangeBroadcaster,
                                  private juce::AudioProcessorValueTreeState::Listener,
                                  private juce::ValueTree::Listener,
                                  private juce::Timer
{
public:
    VocalRealmProcessor();
    ~VocalRealmProcessor() override;

    // ---- AudioProcessor ----------------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "Vocal Realm"; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- parameters / undo ---------------------------------------------------------
    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- state the editor shows (message thread) ---------------------------------
    enum class Status { empty, armed, capturing, working, ready, missingFile };
    Status getStatus() const noexcept               { return status; }
    juce::String getStatusText() const;
    bool isRendering() const noexcept               { return renderBusy.load(); }

    // ---- in-plugin preview: play the vocal + effects from any point while the DAW is stopped ----
    void startPreview (juce::int64 fromVocalSample);
    void stopPreview();
    bool isPreviewing() const noexcept              { return previewPlaying.load(); }
    void setPreviewPosition (juce::int64 vocalSample);  // where play starts from
    juce::int64 getPreviewCursor() const noexcept   { return previewCursor.load(); }
    void setPreviewLoop (juce::int64 start, juce::int64 end); // end <= start: no loop
    bool isLearningNewPart() const noexcept         { return extendingNow; }

    void armCapture();
    void cancelCapture();
    void loadAudioFile (const juce::File&);

    std::shared_ptr<const juce::AudioBuffer<float>> getVocal() const { return vocal; }
    const std::vector<float>& getVocalOverview() const { return vocalOverview; }
    std::shared_ptr<const lw::RenderedFx> getFxForUi() const { return uiFx; }
    double getVocalSampleRate() const noexcept      { return vocalSampleRate; }
    juce::int64 getVocalOffset() const noexcept     { return vocalOffset; }
    double getVocalPpqAtStart() const noexcept      { return vocalPpqAtStart; }
    double getBpm() const noexcept;
    bool isBpmFromHost() const noexcept             { return bpmOverride <= 0.0; }
    void setBpmOverride (double bpm);               // 0 = follow the host

    /** Current play position relative to vocal[0], or -1 when unknown. */
    juce::int64 getPlayPositionInVocal() const noexcept;
    bool isHostPlaying() const noexcept
    {
        // a host that stops calling us (end of a bounce, some DAWs when stopped) counts as stopped
        return hostPlaying.load() && juce::Time::getMillisecondCounter() - lastBlockMs.load() < 300;
    }
    juce::int64 getCaptureLength() const noexcept;  // while capturing

    // ---- spots -------------------------------------------------------------------
    std::vector<lw::Spot> getSpots() const;
    void toggleSpot (int id);
    void setSpotType (int id, lw::FxType);
    void removeSpot (int id);
    int addSpot (juce::int64 wordStart, juce::int64 wordEnd, lw::FxType);
    void setSpotEnabled (int id, bool);
    void setSpotRange (int id, juce::int64 start, juce::int64 end);
    void setSpotLevel (int id, float db);
    void setSpotChoice (int id, int choice);   // -1 = follow the main knob
    void setSpotAmount (int id, float amount); // < 0 = follow the main knob
    lw::Spot getSpot (int id) const;
    const std::vector<lw::Word>& getWords() const   { return words; }
    void setAllSpots (lw::FxType, bool enabled);
    void redetect();

    // ---- third-party effect engines --------------------------------------------------
    lw::HostedSlot& getSlot (lw::FxType t)          { return t == lw::FxType::reverb ? reverbSlot : throwSlot; }
    void useBuiltIn (lw::FxType);
    void usePlugin (lw::FxType, const juce::PluginDescription&, std::function<void (bool, juce::String)> done);
    juce::AudioPluginFormatManager& getFormatManager() { return formatManager; }
    juce::KnownPluginList& getKnownPlugins()        { return knownPlugins; }
    juce::PropertiesFile* getSettings()             { return appProperties.getUserSettings(); }
    juce::File getDeadMansPedalFile() const;
    void reloadPluginList();
    void savePluginList();

    // ---- export ------------------------------------------------------------------
    enum class ExportWhat { throws = 0, stutters = 1, reverbs = 2, allFx = 3, vocalPlusFx = 4 };
    juce::File exportAudio (ExportWhat, int onlySpotId = -1);
    static juce::File getUserFolder();

private:
    // listeners
    void parameterChanged (const juce::String& id, float) override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void valueTreeRedirected (juce::ValueTree&) override { spotsChanged = true; }
    void timerCallback() override;

    // helpers
    juce::ValueTree spotsTree();
    void setSpots (const std::vector<lw::Spot>&, bool undoable);
    void setVocal (std::shared_ptr<juce::AudioBuffer<float>>, double sr, juce::int64 offset, double ppqAtStart, double bpm);
    void analyzeAndPlaceSpots (bool undoable);
    void requestRender (juce::uint32 dirtyBits = 0);
    void renderFinished (std::unique_ptr<lw::RenderedFx>);
    void finishCapture();
    void ensureCaptureChunks();
    void makeMine (juce::ValueTree& spot);
    float* allocateChunk (int index);
    void freeCaptureChunks();
    void saveSessionAudio();
    void loadSessionAudio (const juce::File&);
    lw::FxParams readFxParams() const;
    lw::LiveParams readLiveParams() const;
    void mergeCapture();
    bool chunksInUse() const;
    float mixGain (const char* id) const;
    void restoreEngine (lw::FxType, const juce::ValueTree& engineState);

    // ---- render thread ---------------------------------------------------------------
    struct RenderThread final : public juce::Thread
    {
        explicit RenderThread (VocalRealmProcessor& p) : Thread ("Vocal Realm render"), owner (p) {}
        void request (lw::RenderRequest r);
        void abortCurrent() { abortFlag = true; }
        void run() override;

        VocalRealmProcessor& owner;
        lw::FxRenderer renderer;
        juce::CriticalSection lock;
        lw::RenderRequest pending;
        bool hasPending = false;
        std::atomic<bool> abortFlag { false };
        juce::WaitableEvent wake;
    };

    // ---- audio thread data ---------------------------------------------------------
    juce::SpinLock fxLock;
    std::shared_ptr<const lw::RenderedFx> liveFx;   // swapped by the render thread
    juce::AudioBuffer<float> fxScratch;

    static constexpr int chunkSize = 1 << 16;
    static constexpr int numChunks = 5400; // ~2 hours at 48 kHz, 30 min at 192 kHz
    std::unique_ptr<std::atomic<float*>[]> captureChunks;
    std::atomic<bool> captureArmed { false };
    std::atomic<juce::int64> capMin { -1 }, capMax { -1 };
    std::atomic<juce::int64> capRefSample { -1 };
    std::atomic<double> capRefPpq { 0.0 };
    std::atomic<int> capMissed { 0 };
    double captureSampleRate = 48000.0;

    std::atomic<juce::int64> lastTimeInSamples { -1 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<juce::uint32> lastBlockMs { 0 };
    std::atomic<double> lastHostBpm { 120.0 };
    std::atomic<bool> lastHostHadPpq { false };
    juce::uint32 stoppedSince = 0;

    std::atomic<float>* pThrowOn = nullptr;   std::atomic<float>* pThrowMix = nullptr;
    std::atomic<float>* pStutterOn = nullptr; std::atomic<float>* pStutterMix = nullptr;
    std::atomic<float>* pReverbOn = nullptr;  std::atomic<float>* pReverbMix = nullptr;
    std::atomic<float>* pDry = nullptr;       std::atomic<float>* pFxLevel = nullptr;
    std::atomic<float>* pFxSolo = nullptr;
    std::atomic<float>* pThrowTone = nullptr; std::atomic<float>* pStutterTone = nullptr;
    std::atomic<float>* pReverbTone = nullptr; std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pDuck = nullptr;
    lw::LiveFx liveStage;                       // audio thread only
    juce::int64 expectedNextPos = -1;           // audio thread only
    juce::AudioBuffer<float> stemScratch[lw::numFxTypes];
    std::vector<float> scScratch;

    // in-plugin preview
    std::atomic<bool> previewPlaying { false };
    std::atomic<juce::int64> previewPos { 0 }, previewCursor { 0 }, loopStart { -1 }, loopEnd { -1 };

    // learning new parts of the song after the first capture
    std::atomic<bool> extendAllowed { false };
    std::atomic<juce::int64> extendStart { 0 }, extendEnd { 0 };
    std::atomic<double> extendSampleRate { 0.0 };
    bool extendingNow = false;
    bool vocalFromFile = false;
    float smoothedDry = 1.0f, smoothedFx = 1.0f;

    // ---- message-thread data ---------------------------------------------------------
    Status status = Status::armed;
    std::shared_ptr<juce::AudioBuffer<float>> vocal;
    std::vector<float> vocalOverview;
    std::vector<lw::Word> words;
    double vocalSampleRate = 48000.0;
    juce::int64 vocalOffset = 0;
    double vocalPpqAtStart = 0.0;
    double vocalBpm = 120.0;
    double bpmOverride = 0.0;
    juce::File sessionFile;
    std::shared_ptr<const lw::RenderedFx> uiFx;

    std::atomic<juce::uint32> pendingDirty { 0 };
    std::atomic<bool> renderWanted { false }, detectWanted { false }, spotsChanged { false };
    std::atomic<bool> renderBusy { false };
    juce::uint32 lastParamChange = 0, lastDetectChange = 0;
    bool suppressSpotEvents = false;
    int nextSpotId = 1;

    juce::ApplicationProperties appProperties;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    lw::HostedSlot throwSlot { "Delay" }, reverbSlot { "Reverb" };

    RenderThread renderThread { *this };
    std::shared_ptr<int> aliveToken { std::make_shared<int> (0) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalRealmProcessor)
};
