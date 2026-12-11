#include "HostedSlot.h"

namespace lw
{
namespace
{
    struct OfflinePlayHead final : public juce::AudioPlayHead
    {
        double bpm = 120.0, ppqAtStart = 0.0, sr = 48000.0;
        juce::int64 startSample = 0, pos = 0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            const double ppq = ppqAtStart + (double) pos / sr * bpm / 60.0;
            info.setBpm (bpm);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            info.setTimeInSamples (startSample + pos);
            info.setTimeInSeconds ((double) (startSample + pos) / sr);
            info.setPpqPosition (ppq);
            info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
            info.setIsPlaying (true);
            info.setIsRecording (false);
            info.setIsLooping (false);
            return info;
        }
    };

    class PluginWindow final : public juce::DocumentWindow
    {
    public:
        PluginWindow (const juce::String& title, juce::AudioProcessorEditor* editor, std::function<void()> closeFn)
            : DocumentWindow (title, colours::panel, DocumentWindow::closeButton), onClose (std::move (closeFn))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            setAlwaysOnTop (true);
            centreWithSize (juce::jmax (200, getWidth()), juce::jmax (100, getHeight()));
            setVisible (true);
            toFront (true);
        }

        void closeButtonPressed() override
        {
            juce::MessageManager::callAsync ([fn = onClose] { if (fn) fn(); });
        }

    private:
        std::function<void()> onClose;
    };
}

HostedSlot::HostedSlot (juce::String slotName) : name (std::move (slotName)) {}

HostedSlot::~HostedSlot()
{
    unload();
}

void HostedSlot::configure (juce::AudioPluginInstance& p, double sr)
{
    // Ask for stereo in / stereo out on the main buses; fall back to whatever the plugin likes
    auto layout = p.getBusesLayout();
    if (layout.inputBuses.size() > 0)  layout.inputBuses.getReference (0)  = juce::AudioChannelSet::stereo();
    if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();

    if (! p.setBusesLayout (layout))
    {
        layout = p.getBusesLayout();
        if (layout.inputBuses.size() > 0) layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        p.setBusesLayout (layout); // ok if this fails too: we adapt to the channel count
    }

    p.setNonRealtime (true);
    p.setRateAndBufferSizeDetails (sr, blockSize);
    p.prepareToPlay (sr, blockSize);
}

void HostedSlot::load (juce::AudioPluginFormatManager& fm, const juce::PluginDescription& desc, double sr,
                       const juce::MemoryBlock& initialState, std::function<void (bool, juce::String)> done)
{
    std::weak_ptr<int> alive = aliveToken;

    fm.createPluginInstanceAsync (desc, sr, blockSize,
        [this, alive, &fm, desc, sr, initialState, done] (std::unique_ptr<juce::AudioPluginInstance> first, const juce::String& err1)
        {
            if (alive.expired())
                return;

            if (first == nullptr)
            {
                if (done) done (false, err1.isNotEmpty() ? err1 : "Could not open " + desc.name);
                return;
            }

            auto holder = std::make_shared<std::unique_ptr<juce::AudioPluginInstance>> (std::move (first));

            fm.createPluginInstanceAsync (desc, sr, blockSize,
                [this, alive, holder, desc, sr, initialState, done] (std::unique_ptr<juce::AudioPluginInstance> second, const juce::String& err2)
                {
                    if (alive.expired())
                        return;

                    if (second == nullptr)
                    {
                        if (done) done (false, err2.isNotEmpty() ? err2 : "Could not open " + desc.name);
                        return;
                    }

                    description = desc;
                    setInstances (std::move (*holder), std::move (second), sr, initialState);
                    if (done) done (true, {});
                });
        });
}

void HostedSlot::setInstances (std::unique_ptr<juce::AudioPluginInstance> edit,
                               std::unique_ptr<juce::AudioPluginInstance> render,
                               double sr, const juce::MemoryBlock& initialState)
{
    unload();

    currentSampleRate = sr;
    configure (*edit, sr);
    configure (*render, sr);

    if (initialState.getSize() > 0)
    {
        edit->setStateInformation (initialState.getData(), (int) initialState.getSize());
        render->setStateInformation (initialState.getData(), (int) initialState.getSize());
    }

    if (description.name.isEmpty())
        description = edit->getPluginDescription();

    edit->addListener (this);

    {
        const juce::ScopedLock sl (renderLock);
        editInstance = std::move (edit);
        renderInstance = std::move (render);
    }

    lastHash = hashOf (getState());
    changePending = false;
    paramDirty = false;
    loaded = true;
}

void HostedSlot::unload()
{
    closeEditor();
    loaded = false;

    std::unique_ptr<juce::AudioPluginInstance> e, r;
    {
        const juce::ScopedLock sl (renderLock);
        e = std::move (editInstance);
        r = std::move (renderInstance);
    }

    if (e != nullptr)
    {
        e->removeListener (this);
        e->releaseResources();
    }
    if (r != nullptr)
        r->releaseResources();

    const juce::ScopedLock pl (pendingLock);
    hasPendingState = false;
    pendingState.reset();
}

void HostedSlot::openEditor()
{
    if (! isLoaded() || editInstance == nullptr)
        return;

    if (window != nullptr)
    {
        window->toFront (true);
        return;
    }

    if (! editInstance->hasEditor())
        return;

    if (auto* ed = editInstance->createEditorAndMakeActive())
    {
        std::weak_ptr<int> alive = aliveToken;
        window = std::make_unique<PluginWindow> ("Vocal Realm  |  " + name + "  >  " + description.name, ed,
                                                 [this, alive] { if (! alive.expired()) closeEditor(); });
    }
}

void HostedSlot::closeEditor()
{
    window = nullptr; // deletes the plugin's editor with it
}

juce::MemoryBlock HostedSlot::getState() const
{
    juce::MemoryBlock mb;
    if (editInstance != nullptr)
        editInstance->getStateInformation (mb);
    return mb;
}

juce::int64 HostedSlot::hashOf (const juce::MemoryBlock& mb)
{
    // FNV-1a
    juce::uint64 h = 1469598103934665603ull;
    auto* d = static_cast<const juce::uint8*> (mb.getData());
    for (size_t i = 0; i < mb.getSize(); ++i)
    {
        h ^= d[i];
        h *= 1099511628211ull;
    }
    return (juce::int64) h;
}

bool HostedSlot::pollForChanges()
{
    if (! isLoaded())
        return false;

    const auto now = juce::Time::getMillisecondCounter();

    if (paramDirty.exchange (false))
    {
        changePending = true;
        changeTime = now;
    }

    // Some plugins don't report every change, so also compare their state while the window is open
    if (window != nullptr && now - lastHashCheck > 600)
    {
        lastHashCheck = now;
        const auto h = hashOf (getState());
        if (h != lastHash)
        {
            lastHash = h;
            changePending = true;
            changeTime = now;
        }
    }

    if (changePending && now - changeTime > 350)
    {
        changePending = false;
        auto st = getState();
        lastHash = hashOf (st);

        const juce::ScopedLock pl (pendingLock);
        pendingState = std::move (st);
        hasPendingState = true;
        return true;
    }

    return false;
}

bool HostedSlot::renderOffline (const juce::AudioBuffer<float>& send, juce::AudioBuffer<float>& out,
                                double sr, double bpm, double ppqAtStart, juce::int64 timelineStartSample,
                                const std::atomic<bool>& abort)
{
    const juce::ScopedLock sl (renderLock);

    auto* p = renderInstance.get();
    if (p == nullptr)
        return false;

    {
        juce::MemoryBlock st;
        {
            const juce::ScopedLock pl (pendingLock);
            if (hasPendingState)
            {
                st = pendingState;
                hasPendingState = false;
            }
        }
        if (st.getSize() > 0)
            p->setStateInformation (st.getData(), (int) st.getSize());
    }

    if (std::abs (p->getSampleRate() - sr) > 0.5)
    {
        p->releaseResources();
        p->setRateAndBufferSizeDetails (sr, blockSize);
        p->prepareToPlay (sr, blockSize);
    }

    p->reset();

    OfflinePlayHead ph;
    ph.bpm = bpm;
    ph.sr = sr;
    ph.ppqAtStart = ppqAtStart;
    ph.startSample = timelineStartSample;
    p->setPlayHead (&ph);

    const int total = send.getNumSamples();
    const int latency = juce::jmax (0, p->getLatencySamples());
    const int inCh = p->getMainBusNumInputChannels();
    const int outCh = p->getMainBusNumOutputChannels();
    const int bufCh = juce::jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels());

    out.setSize (2, total);
    out.clear();

    juce::AudioBuffer<float> block (bufCh, blockSize);
    juce::MidiBuffer midi;

    bool ok = true;
    const juce::ScopedLock cb (p->getCallbackLock());

    for (int pos = 0; pos < total + latency; pos += blockSize)
    {
        if (abort.load())
        {
            ok = false;
            break;
        }

        const int n = juce::jmin (blockSize, total + latency - pos);
        block.setSize (bufCh, n, false, false, true);
        block.clear();

        const int avail = juce::jlimit (0, n, total - pos);
        if (avail > 0)
        {
            if (inCh >= 2)
            {
                block.copyFrom (0, 0, send, 0, pos, avail);
                block.copyFrom (1, 0, send, juce::jmin (1, send.getNumChannels() - 1), pos, avail);
            }
            else if (inCh == 1)
            {
                block.copyFromWithRamp (0, 0, send.getReadPointer (0, pos), avail, 0.5f, 0.5f);
                if (send.getNumChannels() > 1)
                    block.addFrom (0, 0, send, 1, pos, avail, 0.5f);
            }
        }

        ph.pos = pos;
        midi.clear();
        p->processBlock (block, midi);

        // write output, shifted back by the plugin's latency
        const int dst = pos - latency;
        int srcOff = 0, dstPos = dst, count = n;
        if (dstPos < 0) { srcOff = -dstPos; count -= srcOff; dstPos = 0; }
        count = juce::jmin (count, total - dstPos);

        if (count > 0 && outCh > 0)
        {
            out.copyFrom (0, dstPos, block, 0, srcOff, count);
            out.copyFrom (1, dstPos, block, outCh > 1 ? 1 : 0, srcOff, count);
        }
    }

    p->setPlayHead (nullptr);
    return ok;
}
}
