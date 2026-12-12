// Renders the editor to PNG files (no window needed), to check the layout and look.
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FakeVocal.h"
#include "WaveformView.h"
#include "SectionEditor.h"

static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
}

static void shot (juce::Component& c, const juce::String& path, float scale = 1.0f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    juce::File f (path);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", path.toRawUTF8(), img.getWidth(), img.getHeight());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String outDir = argc > 1 ? argv[1] : "/tmp";

    auto proc = std::make_unique<VocalRealmProcessor>();
    proc->setRateAndBufferSizeDetails (48000.0, 512);
    proc->prepareToPlay (48000.0, 512);

    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
        ed->setSize (1180, 800);
        pump (100);
        shot (*ed, outDir + "/ui_empty.png");
    }

    // ---- learning a new part of the song without starting over -----------------
    {
        struct PH : juce::AudioPlayHead
        {
            juce::int64 pos = 0; bool playing = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i; i.setBpm (140.0); i.setTimeInSamples (pos); i.setPpqPosition ((double) pos / 48000.0 * 140.0 / 60.0);
                i.setIsPlaying (playing); return i;
            }
        } ph;
        std::vector<Truth> tr;
        juce::Random r2 (11);
        auto song = makeVocal (48000.0, 40.0, tr, r2);
        auto p2 = std::make_unique<VocalRealmProcessor>();
        p2->setRateAndBufferSizeDetails (48000.0, 512);
        p2->prepareToPlay (48000.0, 512);
        p2->setPlayHead (&ph);
        auto playRange = [&] (int from, int to)
        {
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            ph.playing = true;
            int count = 0;
            for (int pos = from; pos < to; pos += 512)
            {
                const int len = juce::jmin (512, to - pos);
                b.setSize (2, len, false, false, true);
                b.copyFrom (0, 0, song, 0, pos, len); b.copyFrom (1, 0, song, 0, pos, len);
                ph.pos = pos;
                p2->processBlock (b, m);
                if (++count % 8 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }
            ph.playing = false;
            const auto end = juce::Time::getMillisecondCounter() + 2500;
            while (juce::Time::getMillisecondCounter() < end)
            {
                b.clear(); p2->processBlock (b, m);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            }
        };
        const int n = song.getNumSamples();
        playRange (n / 2, n);                       // play the second half first
        const auto len1 = p2->getVocal() != nullptr ? p2->getVocal()->getNumSamples() : 0;
        const auto off1 = p2->getVocalOffset();
        const int mine = p2->addSpot ((juce::int64) (5.0 * 48000), (juce::int64) (5.4 * 48000), lw::FxType::throwFx);
        const auto mineAbs = off1 + (juce::int64) (5.0 * 48000);
        playRange (0, n / 2);                       // then the first half: should be added, not start over
        const auto len2 = p2->getVocal() != nullptr ? p2->getVocal()->getNumSamples() : 0;
        const auto off2 = p2->getVocalOffset();
        const auto s = p2->getSpot (mine);
        std::printf ("LEARN first capture %.1fs at %.1fs, after playing earlier part %.1fs at %.1fs, my section still at %.2fs (was %.2fs) -> %s\n",
                     len1 / 48000.0, off1 / 48000.0, len2 / 48000.0, off2 / 48000.0, (off2 + s.wordStart) / 48000.0, mineAbs / 48000.0,
                     (len2 > len1 + 48000 * 15 && off2 < off1 && s.id == mine && std::abs ((double) (off2 + s.wordStart - mineAbs)) < 2.0) ? "OK" : "PROBLEM");

        // in-plugin preview: DAW stopped, play from a chosen point
        p2->setPlayHead (nullptr);
        const auto at = (juce::int64) (10.0 * 48000);
        p2->setPreviewPosition (at);
        p2->startPreview (at);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        double e = 0, match = 0;
        for (int k = 0; k < 40; ++k)
        {
            b.clear(); p2->processBlock (b, m);
            for (int i = 0; i < 512; ++i)
            {
                e += b.getSample (0, i) * b.getSample (0, i);
                const auto vi = at + k * 512 + i;
                match += b.getSample (0, i) * p2->getVocal()->getSample (0, (int) vi);
            }
        }
        std::printf ("PREVIEW energy %.3f, follows the vocal at 10 s: %s, position now %.2fs\n", e,
                     (e > 0.01 && match > 0) ? "OK" : "PROBLEM", p2->getPlayPositionInVocal() / 48000.0);
        p2->stopPreview();
        p2 = nullptr;
    }

    // load a fake 50 s vocal as if dropped onto the plugin
    std::vector<Truth> truth;
    juce::Random rnd (7);
    auto vocal = makeVocal (48000.0, 50.0, truth, rnd);
    juce::File wavFile ("/tmp/vr_fake_vocal.wav");
    wavFile.deleteFile();
    {
        std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream());
        juce::WavAudioFormat wav;
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (vocal, 0, vocal.getNumSamples());
    }
    proc->loadAudioFile (wavFile);
    for (int i = 0; i < 100 && (proc->getFxForUi() == nullptr || proc->isRendering()); ++i)
        pump (100);
    std::printf ("status: %s\n", proc->getStatusText().toRawUTF8());

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    ed->setSize (1180, 800);
    pump (300);
    shot (*ed, outDir + "/ui_ready.png");

    ed->setSize (1000, 720);
    pump (100);
    shot (*ed, outDir + "/ui_small.png");

    ed->setSize (1600, 1000);
    pump (100);
    shot (*ed, outDir + "/ui_large.png");

    // simulate dragging across the vocal to highlight a section
    {
        WaveformView* wv = nullptr;
        for (auto* c : ed->getChildren())
            if (auto* w = dynamic_cast<WaveformView*> (c)) wv = w;

        auto src = juce::Desktop::getInstance().getMainMouseSource();
        auto ev = [&] (float x, float y, juce::Point<float> down, bool dragged)
        {
            return juce::MouseEvent (src, { x, y }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                     wv, wv, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, dragged);
        };
        const float y = (float) wv->getHeight() * 0.7f;
        const juce::Point<float> down (300.0f, y);
        wv->mouseDown (ev (300.0f, y, down, false));
        wv->mouseDrag (ev (420.0f, y, down, true));
        wv->mouseDrag (ev (520.0f, y, down, true));
        wv->mouseUp (ev (520.0f, y, down, true));
        pump (200);
        shot (*ed, outDir + "/ui_highlight.png");

        const auto before = proc->getSpots().size();
        std::function<void (juce::Component&)> clickThrow = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (auto* b = dynamic_cast<juce::TextButton*> (ch))
                    if (b->getButtonText() == "+ DELAY" && b->isVisible()) { b->triggerClick(); return; }
                clickThrow (*ch);
            }
        };
        clickThrow (*wv);
        pump (600);
        std::printf ("sections before %d, after + THROW %d\n", (int) before, (int) proc->getSpots().size());

        // your own sections must survive finding words again and switching the auto setting
        {
            const int mine = (int) proc->getSpots().size();
            proc->redetect();
            pump (300);
            const int afterFind = (int) proc->getSpots().size();
            auto* dens = proc->apvts.getParameter ("density");
            dens->setValueNotifyingHost (dens->getValueForText ("Busy"));
            pump (800);
            int auto_ = 0, own = 0;
            for (auto& sp : proc->getSpots()) (sp.autoPlaced ? auto_ : own)++;
            dens->setValueNotifyingHost (dens->getValueForText ("Manual"));
            pump (800);
            const int afterManual = (int) proc->getSpots().size();
            std::printf ("PROTECT mine=%d afterFind=%d busy(auto=%d own=%d) backToManual=%d -> %s\n", mine, afterFind, auto_, own, afterManual,
                         (afterFind == mine && own == mine && auto_ > 0 && afterManual == mine) ? "OK" : "PROBLEM");
        }

        // open the new section's settings
        int newest = -1;
        for (auto& sp : proc->getSpots()) newest = juce::jmax (newest, sp.id);
        proc->setSpotChoice (newest, 4);      // 1/8 dotted for this section only
        proc->setSpotLevel (newest, -3.0f);
        pump (300);
        auto se = std::make_unique<SectionEditor> (*proc, newest);
        ed->addAndMakeVisible (*se);
        se->setTopLeftPosition (330, 120);
        pump (300);
        shot (*se, outDir + "/ui_section_panel.png", 2.0f);
        ed->removeChildComponent (se.get());
    }

    // a hosted plugin on the throw slot
    if (argc > 2)
    {
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> found;
        vst3.findAllTypesForFile (found, argv[2]);
        juce::String err;
        auto a = vst3.createInstanceFromDescription (*found[0], 48000.0, 512, err);
        auto b = vst3.createInstanceFromDescription (*found[0], 48000.0, 512, err);
        proc->getSlot (lw::FxType::throwFx).setInstances (std::move (a), std::move (b), 48000.0, {});
        proc->sendSynchronousChangeMessage();
        ed->setSize (1180, 800);
        pump (1500);
        shot (*ed, outDir + "/ui_hosted.png");
    }

    ed = nullptr;
    proc = nullptr;
    pump (100);
    return 0;
}
