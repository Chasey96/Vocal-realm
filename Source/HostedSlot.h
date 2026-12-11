#pragma once

#include "Common.h"
#include <atomic>
#include <memory>

namespace lw
{
    /** Holds a third-party plugin (e.g. a delay or reverb the user owns) used as an effect engine.

        Two instances are created: one the user tweaks in its own window, and one that is used to
        render audio offline on a background thread. Changes made in the window are copied over to
        the render instance and trigger a re-render. */
    class HostedSlot : private juce::AudioProcessorListener
    {
    public:
        explicit HostedSlot (juce::String slotName);
        ~HostedSlot() override;

        static constexpr int blockSize = 512;

        // ---- message thread -------------------------------------------------
        void load (juce::AudioPluginFormatManager&, const juce::PluginDescription&, double sampleRate,
                   const juce::MemoryBlock& initialState, std::function<void (bool ok, juce::String error)> done);

        /** Installs already-created instances (used by load() and by the test harness). */
        void setInstances (std::unique_ptr<juce::AudioPluginInstance> editInstance,
                           std::unique_ptr<juce::AudioPluginInstance> renderInstance,
                           double sampleRate, const juce::MemoryBlock& initialState);

        void unload();
        bool isLoaded() const noexcept                   { return loaded.load(); }
        juce::PluginDescription getDescription() const   { return description; }
        juce::String getPluginName() const               { return isLoaded() ? description.name : juce::String(); }

        void openEditor();
        void closeEditor();
        bool isEditorOpen() const noexcept               { return window != nullptr; }

        juce::MemoryBlock getState() const;
        juce::AudioPluginInstance* getEditInstance() const noexcept { return editInstance.get(); }

        /** Call regularly (e.g. 10 Hz). Returns true once the user has finished changing the plugin,
            after which the new settings have been queued for the render instance. */
        bool pollForChanges();

        // ---- render thread ----------------------------------------------------
        /** Processes 'send' through the plugin from start to end. 'out' is resized to match.
            Latency of the plugin is compensated. Returns false if aborted or not loaded. */
        bool renderOffline (const juce::AudioBuffer<float>& send, juce::AudioBuffer<float>& out,
                            double sampleRate, double bpm, double ppqAtStart, juce::int64 timelineStartSample,
                            const std::atomic<bool>& abort);

    private:
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { paramDirty = true; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override  { paramDirty = true; }

        static void configure (juce::AudioPluginInstance&, double sampleRate);
        static juce::int64 hashOf (const juce::MemoryBlock&);

        juce::String name;
        juce::PluginDescription description;
        std::unique_ptr<juce::AudioPluginInstance> editInstance, renderInstance;
        std::atomic<bool> loaded { false };
        juce::CriticalSection renderLock;

        juce::CriticalSection pendingLock;
        juce::MemoryBlock pendingState;
        bool hasPendingState = false;

        std::atomic<bool> paramDirty { false };
        bool changePending = false;
        juce::uint32 changeTime = 0, lastHashCheck = 0;
        juce::int64 lastHash = 0;
        double currentSampleRate = 48000.0;

        std::unique_ptr<juce::DocumentWindow> window;
        std::shared_ptr<int> aliveToken { std::make_shared<int> (0) };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HostedSlot)
    };
}
