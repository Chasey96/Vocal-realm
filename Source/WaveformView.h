#pragma once

#include "Common.h"
#include "LookAndFeel.h"

class VocalRealmProcessor;

/** The vocal timeline. Drag across it to highlight a section, then add a Throw, Stutter or Reverb.
    Click a section's tag to turn it on/off, drag its edges to resize, click the gear for its own settings. */
class WaveformView final : public juce::Component
{
public:
    explicit WaveformView (VocalRealmProcessor&);
    ~WaveformView() override;

    void refresh();                 // sections / audio changed
    void updatePlayhead();          // called by the editor's timer

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void (const juce::String&)> onHint;
    std::function<void()> onTogglePlay;          // Space
    std::function<void()> onSelectionChanged;

    bool getSelection (juce::int64& start, juce::int64& end) const
    {
        start = selStart; end = selEnd;
        return hasSelection;
    }

    void openSettings (int spotId);

private:
    struct ActionBar;
    enum class DragMode { none, highlight, resizeStart, resizeEnd, tagClick, scrub };

    double xToSample (float x) const;
    float sampleToX (double s) const;
    int spotAt (juce::Point<float>) const;
    juce::Rectangle<float> tagBounds (const lw::Spot&) const;
    juce::Rectangle<float> gearBounds (const lw::Spot&) const;
    juce::Rectangle<float> waveArea() const;
    juce::Rectangle<float> wordLane() const;
    const lw::Word* wordAt (double sample) const;
    juce::int64 snap (double sample, bool isStart, bool freeDrag) const;
    void zoomAround (float x, double factor);
    void clampView();
    void setSelection (juce::int64 a, juce::int64 b);
    void clearSelection();
    void applyToSelection (lw::FxType);
    bool selectionHas (lw::FxType) const;
    void updateActionBar();
    void showEmptyMenu (juce::Point<float>);
    void drawOverview (juce::Graphics&, const std::vector<float>&, juce::Rectangle<float>, juce::Colour) const;
    void drawGrid (juce::Graphics&, juce::Rectangle<float>) const;
    void hintFor (juce::Point<float>);

    VocalRealmProcessor& proc;
    std::vector<lw::Spot> spots;
    double viewStart = 0.0, viewLength = 1.0; // in vocal samples
    juce::int64 totalLength = 0;
    float lastPlayX = -1.0f;
    int hoverId = -1;

    DragMode dragMode = DragMode::none;
    int dragSpotId = -1;
    double dragAnchor = 0.0;
    bool hasSelection = false;
    juce::int64 selStart = 0, selEnd = 0;
    std::unique_ptr<ActionBar> actionBar;
};
