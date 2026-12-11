// Minimal tempo-synced quarter-note echo (100% wet) that also reports 100 samples of latency.
// Used only to test that Vocal Realm hosts third-party plugins correctly.
#include <JuceHeader.h>

class TestEcho final : public juce::AudioProcessor
{
public:
    TestEcho() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                                  .withOutput ("Out", juce::AudioChannelSet::stereo(), true))
    {
        addParameter (feedback = new juce::AudioParameterFloat (juce::ParameterID { "fb", 1 }, "Feedback", 0.0f, 0.9f, 0.0f));
    }

    static constexpr int latency = 100;

    void prepareToPlay (double sr, int) override
    {
        rate = sr;
        line.setSize (2, (int) (sr * 4) + latency + 8);
        line.clear();
        w = 0;
        setLatencySamples (latency);
    }
    void releaseResources() override {}
    void reset() override { line.clear(); w = 0; }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto t = pos->getBpm())
                    bpm = *t;

        const int d = (int) std::llround (60.0 / bpm * rate) + latency;
        const int size = line.getNumSamples();
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const int rp = (w - d + size) % size;
                const float y = line.getSample (ch, rp);
                line.setSample (ch, w, b.getSample (ch, i) + feedback->get() * y);
                b.setSample (ch, i, y);
            }
            w = (w + 1) % size;
        }
    }

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "TestEcho"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& mb) override { juce::MemoryOutputStream (mb, false).writeFloat (feedback->get()); }
    void setStateInformation (const void* d, int n) override { if (n >= 4) *feedback = juce::MemoryInputStream (d, (size_t) n, false).readFloat(); }

private:
    juce::AudioParameterFloat* feedback = nullptr;
    juce::AudioBuffer<float> line;
    double rate = 48000.0;
    int w = 0;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestEcho(); }
