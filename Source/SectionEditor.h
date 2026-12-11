#pragma once

#include "Common.h"
#include "LookAndFeel.h"

class VocalRealmProcessor;

/** Drag this into the DAW to drop rendered audio in as a WAV. Click to show the file instead. */
class DragTile final : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragTile (VocalRealmProcessor&, std::function<juce::File()> exporter, juce::String text, juce::Colour);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    VocalRealmProcessor& proc;
    std::function<juce::File()> exporter;
    juce::String text;
    juce::Colour colour;
    bool dragging = false;
};

/** The pop-up with one section's own settings. */
class SectionEditor final : public juce::Component, private juce::ChangeListener
{
public:
    SectionEditor (VocalRealmProcessor&, int spotId);
    ~SectionEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();
    void rebuildForType();

    VocalRealmProcessor& proc;
    const int spotId;
    lw::FxType shownType = lw::FxType::throwFx;

    juce::Label title, timeLabel, levelLabel, choiceLabel, amountLabel;
    juce::TextButton typeButtons[lw::numFxTypes];
    juce::ToggleButton power;
    juce::Slider level, amount;
    juce::ComboBox choice;
    juce::TextButton deleteButton { "DELETE" };
    std::unique_ptr<DragTile> drag;
    bool updating = false;
};
