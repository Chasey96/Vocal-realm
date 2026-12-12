#pragma once

#include "PluginProcessor.h"
#include "LookAndFeel.h"
#include "WaveformView.h"
#include "SectionEditor.h"
#include "UpdateChecker.h"

//==============================================================================
struct Knob final : public juce::Component
{
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& name,
          juce::Colour, bool bipolar = false);
    void resized() override;

    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

struct Choice final : public juce::Component
{
    Choice (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& name, juce::Colour);
    void resized() override;

    juce::ComboBox box;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

/** Round play / stop button for the in-plugin preview. */
struct TransportButton final : public juce::Button
{
    TransportButton() : juce::Button ("Play") {}
    bool playing = false;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float d = juce::jmin (r.getWidth(), r.getHeight());
        auto c = juce::Rectangle<float> (d, d).withCentre (r.getCentre());
        auto fill = isEnabled() ? lw::colours::text : lw::colours::line;
        if (over) fill = fill.brighter (0.1f);
        if (down) fill = fill.darker (0.1f);
        g.setColour (fill);
        g.fillEllipse (c);
        g.setColour (lw::colours::bg);
        if (playing)
            g.fillRoundedRectangle (juce::Rectangle<float> (d * 0.32f, d * 0.32f).withCentre (c.getCentre()), 2.0f);
        else
        {
            juce::Path tri;
            const float s = d * 0.36f;
            const auto ctr = c.getCentre().translated (d * 0.04f, 0.0f);
            tri.addTriangle (ctr.x - s * 0.45f, ctr.y - s * 0.55f, ctr.x - s * 0.45f, ctr.y + s * 0.55f, ctr.x + s * 0.6f, ctr.y);
            g.fillPath (tri);
        }
    }
};

class VocalRealmEditor;

/** One effect section: Throw, Stutter or Reverb. */
class FxPanel final : public juce::Component
{
public:
    FxPanel (VocalRealmEditor&, VocalRealmProcessor&, lw::FxType);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showEngineMenu();

    VocalRealmEditor& editor;
    VocalRealmProcessor& proc;
    lw::FxType type;
    juce::Colour colour;

    juce::ToggleButton power;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttachment;
    juce::Label title, count;
    juce::TextButton engineButton, editButton, allOnButton { "ALL ON" }, allOffButton { "ALL OFF" };
    std::vector<std::unique_ptr<Choice>> choices;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<juce::String> builtInOnly; // param ids that don't apply to a hosted plugin
    DragTile drag;
};

//==============================================================================
class VocalRealmEditor final : public juce::AudioProcessorEditor,
                               public juce::FileDragAndDropTarget,
                               private juce::ChangeListener,
                               private juce::Timer
{
public:
    explicit VocalRealmEditor (VocalRealmProcessor&);
    ~VocalRealmEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { fileHover = false; repaint(); }

    void openPluginManager();

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshAll();
    void chooseFile();

    VocalRealmProcessor& proc;
    lw::VRLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    juce::TextButton captureButton, loadButton { "LOAD FILE" }, pluginsButton { "MY PLUGINS" },
                     undoButton { "UNDO" }, redoButton { "REDO" }, soloButton { "FX SOLO" }, redetectButton { "FIND WORDS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAttachment;
    juce::Label status, hint, bpmLabel, timeLabel;
    TransportButton playButton;
    juce::TextButton loopButton { "LOOP" };
    void togglePlay();
    void updateLoop();
    juce::Rectangle<int> detectArea, outputArea, exportArea;

    WaveformView waveform;
    FxPanel throwPanel, stutterPanel, reverbPanel;

    Knob sensitivity, lineGap, duck, dryLevel, fxLevel;
    Choice density;
    DragTile allFx, vocalPlusFx;

    // update notice
    UpdateChecker updates;
    juce::Label updateLabel;
    juce::TextButton updateButton { "INSTALL" }, updateLater { "LATER" };
    juce::TextButton checkUpdatesButton { "UPDATES" };
    UpdateChecker::Info update;
    bool installing = false;
    void showUpdate (const UpdateChecker::Info&);
    void checkForUpdatesNow();
    void askToInstall (const UpdateChecker::Info&);
    void startInstall (const UpdateChecker::Info&);
    void showMessage (const juce::String& title, const juce::String& text);

    std::unique_ptr<juce::DocumentWindow> pluginManager;
    std::unique_ptr<juce::FileChooser> chooser;
    bool fileHover = false;
    int logoArea = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalRealmEditor)
};
