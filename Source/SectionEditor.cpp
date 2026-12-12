#include "SectionEditor.h"
#include "PluginProcessor.h"

using namespace lw;

//==============================================================================
DragTile::DragTile (VocalRealmProcessor& p, std::function<juce::File()> fn, juce::String t, juce::Colour c)
    : proc (p), exporter (std::move (fn)), text (std::move (t)), colour (c)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Drag into your DAW to drop this in as a WAV that starts at bar 1. Click to show the file.");
}

void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool over = isMouseOver();
    const bool ready = proc.getFxForUi() != nullptr;
    const float rad = juce::jmin (9.0f, r.getHeight() * 0.5f);

    g.setColour (colour.withAlpha (over ? 0.16f : 0.07f));
    g.fillRoundedRectangle (r, rad);
    g.setColour (colour.withAlpha (ready ? (over ? 0.9f : 0.45f) : 0.2f));
    g.drawRoundedRectangle (r, rad, 1.0f);

    // download arrow
    auto icon = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.3f);
    juce::Path arrow;
    arrow.startNewSubPath (icon.getCentreX(), icon.getY());
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 2.0f);
    arrow.startNewSubPath (icon.getX() + 1.5f, icon.getBottom() - icon.getHeight() * 0.42f);
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 2.0f);
    arrow.lineTo (icon.getRight() - 1.5f, icon.getBottom() - icon.getHeight() * 0.42f);
    arrow.startNewSubPath (icon.getX(), icon.getBottom());
    arrow.lineTo (icon.getRight(), icon.getBottom());
    g.setColour (ready ? colour : colours::textDim);
    g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setFont (labelFont (10.5f));
    g.setColour (ready ? colours::text : colours::textDim);
    g.drawText (text, r.withTrimmedRight (6.0f), juce::Justification::centredLeft);
}

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;

    dragging = true;
    const auto file = exporter();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

void DragTile::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() < 6 && e.mouseWasClicked())
    {
        const auto file = exporter();
        if (file.existsAsFile())
            file.revealToUser();
    }
    dragging = false;
}

//==============================================================================
namespace
{
    juce::String timeText (double secs)
    {
        const int m = (int) (secs / 60.0);
        return juce::String (m) + ":" + juce::String (secs - m * 60.0, 2).paddedLeft ('0', 5);
    }
}

SectionEditor::SectionEditor (VocalRealmProcessor& p, int id) : proc (p), spotId (id)
{
    title.setFont (uiFont (15.0f, true));
    addAndMakeVisible (title);
    timeLabel.setFont (uiFont (12.0f));
    timeLabel.setColour (juce::Label::textColourId, colours::textDim);
    timeLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (timeLabel);

    for (int k = 0; k < numFxTypes; ++k)
    {
        auto& b = typeButtons[k];
        b.setButtonText (fxName ((FxType) k).toUpperCase());
        b.setColour (juce::TextButton::buttonOnColourId, fxColour ((FxType) k));
        b.setClickingTogglesState (false);
        b.onClick = [this, k] { proc.setSpotType (spotId, (FxType) k); };
        addAndMakeVisible (b);
    }

    power.setTooltip ("Turn this section on or off");
    power.onClick = [this]
    {
        if (updating) return;
        proc.undoManager.beginNewTransaction ("Toggle section");
        proc.setSpotEnabled (spotId, power.getToggleState());
    };
    addAndMakeVisible (power);

    for (auto* l : { &levelLabel, &choiceLabel, &amountLabel })
    {
        l->setFont (labelFont (9.5f));
        l->setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (l);
    }
    levelLabel.setText ("LEVEL", juce::dontSendNotification);

    for (auto* sl : { &level, &amount })
    {
        sl->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        sl->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        sl->setColour (juce::Slider::textBoxTextColourId, colours::text);
        sl->setColour (juce::Slider::backgroundColourId, colours::outline);
    }
    level.setSliderStyle (juce::Slider::LinearHorizontal);
    level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    level.setRange (-30.0, 12.0, 0.1);
    level.setTextValueSuffix (" dB");
    level.setDoubleClickReturnValue (true, 0.0);
    level.onDragStart = [this] { proc.undoManager.beginNewTransaction ("Section level"); };
    level.onValueChange = [this] { if (! updating) proc.setSpotLevel (spotId, (float) level.getValue()); };
    addAndMakeVisible (level);

    amount.setSliderStyle (juce::Slider::LinearHorizontal);
    amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    amount.onDragStart = [this] { proc.undoManager.beginNewTransaction ("Section setting"); };
    addAndMakeVisible (amount);

    choice.onChange = [this]
    {
        if (updating) return;
        proc.undoManager.beginNewTransaction ("Section setting");
        proc.setSpotChoice (spotId, choice.getSelectedId() <= 1 ? -1 : choice.getSelectedId() - 2);
    };
    addAndMakeVisible (choice);

    deleteButton.setColour (juce::TextButton::buttonColourId, colours::danger.withAlpha (0.25f));
    deleteButton.onClick = [this]
    {
        proc.removeSpot (spotId);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    };
    addAndMakeVisible (deleteButton);

    drag = std::make_unique<DragTile> (proc, [this] { return proc.exportAudio (VocalRealmProcessor::ExportWhat::allFx, spotId); },
                                       "DRAG THIS SECTION", colours::text);
    addAndMakeVisible (*drag);

    proc.addChangeListener (this);
    setSize (340, 218);
    refresh();
}

SectionEditor::~SectionEditor()
{
    proc.removeChangeListener (this);
}

void SectionEditor::rebuildForType()
{
    const auto t = shownType;
    const auto col = fxColour (t);
    title.setText (fxName (t).toUpperCase() + " SECTION", juce::dontSendNotification);
    title.setColour (juce::Label::textColourId, col);
    power.setColour (juce::ToggleButton::tickColourId, col);
    level.setColour (juce::Slider::trackColourId, col.withAlpha (0.6f));
    level.setColour (juce::Slider::thumbColourId, col);
    amount.setColour (juce::Slider::trackColourId, col.withAlpha (0.6f));
    amount.setColour (juce::Slider::thumbColourId, col);
    choice.setColour (juce::Slider::rotarySliderFillColourId, col);

    auto mainText = [this] (const char* id) { return proc.apvts.getParameter (id)->getCurrentValueAsText(); };

    choice.clear (juce::dontSendNotification);
    juce::StringArray opts;
    if (t == FxType::throwFx)
    {
        choiceLabel.setText ("TIMING", juce::dontSendNotification);
        choice.addItem ("Main (" + mainText ("throwTiming") + ")", 1);
        opts = throwTimingNames();
        amountLabel.setText ("FEEDBACK", juce::dontSendNotification);
        amount.setRange (-0.1, 0.9, 0.01);
        amount.textFromValueFunction = [mainText] (double v) { return v < 0 ? "Main" : juce::String (juce::roundToInt (v * 100)) + "%"; };
        amount.onValueChange = [this] { if (! updating) proc.setSpotAmount (spotId, amount.getValue() < 0 ? -1.0f : (float) amount.getValue()); };
    }
    else if (t == FxType::stutter)
    {
        choiceLabel.setText ("RATE", juce::dontSendNotification);
        choice.addItem ("Main (" + mainText ("stutterRate") + ")", 1);
        opts = stutterRateNames();
        amountLabel.setText ("REPEATS", juce::dontSendNotification);
        amount.setRange (1.0, 16.0, 1.0);
        amount.textFromValueFunction = [] (double v) { return v < 2 ? juce::String ("Main") : juce::String ((int) v); };
        amount.onValueChange = [this] { if (! updating) proc.setSpotAmount (spotId, amount.getValue() < 2 ? -1.0f : (float) amount.getValue()); };
    }
    else
    {
        choiceLabel.setText ("MODE", juce::dontSendNotification);
        choice.addItem ("Main (" + mainText ("reverbMode") + ")", 1);
        opts = { "Reverse swell", "Tail" };
        amountLabel.setText ("LENGTH", juce::dontSendNotification);
        amount.setRange (0.0, 6.0, 0.05);
        amount.textFromValueFunction = [] (double v) { return v < 0.3 ? juce::String ("Main") : juce::String (v, 2) + " s"; };
        amount.onValueChange = [this] { if (! updating) proc.setSpotAmount (spotId, amount.getValue() < 0.3 ? -1.0f : (float) amount.getValue()); };
    }
    for (int i = 0; i < opts.size(); ++i)
        choice.addItem (opts[i], i + 2);

    amount.setDoubleClickReturnValue (true, amount.getMinimum());
    amount.updateText();
}

void SectionEditor::refresh()
{
    const auto s = proc.getSpot (spotId);
    if (s.id != spotId)
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
        return;
    }

    const juce::ScopedValueSetter<bool> svs (updating, true);
    if (s.type != shownType || title.getText().isEmpty())
    {
        shownType = s.type;
        rebuildForType();
    }

    for (int k = 0; k < numFxTypes; ++k)
        typeButtons[k].setToggleState ((int) s.type == k, juce::dontSendNotification);

    power.setToggleState (s.enabled, juce::dontSendNotification);
    level.setValue (s.levelDb, juce::dontSendNotification);
    choice.setSelectedId (s.choice < 0 ? 1 : s.choice + 2, juce::dontSendNotification);
    amount.setValue (s.amount < 0 ? amount.getMinimum() : s.amount, juce::dontSendNotification);
    amount.updateText();

    const double sr = proc.getVocalSampleRate();
    timeLabel.setText (timeText ((double) s.wordStart / sr) + "  to  " + timeText ((double) s.wordEnd / sr), juce::dontSendNotification);
}

void SectionEditor::paint (juce::Graphics& g)
{
    g.setColour (colours::surface2);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
}

void SectionEditor::resized()
{
    auto r = getLocalBounds().reduced (12, 10);

    auto top = r.removeFromTop (24);
    power.setBounds (top.removeFromLeft (40));
    top.removeFromLeft (8);
    timeLabel.setBounds (top.removeFromRight (130));
    title.setBounds (top);

    r.removeFromTop (8);
    auto types = r.removeFromTop (26);
    const int tw = (types.getWidth() - 12) / 3;
    for (auto& b : typeButtons)
    {
        b.setBounds (types.removeFromLeft (tw));
        types.removeFromLeft (6);
    }

    auto row = [&r] (juce::Label& l, juce::Component& c)
    {
        r.removeFromTop (8);
        auto line = r.removeFromTop (26);
        l.setBounds (line.removeFromLeft (72));
        c.setBounds (line);
    };
    row (levelLabel, level);
    row (choiceLabel, choice);
    row (amountLabel, amount);

    r.removeFromTop (12);
    auto bottom = r.removeFromTop (32);
    deleteButton.setBounds (bottom.removeFromRight (78));
    bottom.removeFromRight (8);
    drag->setBounds (bottom);
}
