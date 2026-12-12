#include "PluginEditor.h"

using namespace lw;

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& id, const juce::String& name,
            juce::Colour c, bool bipolar)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxTextColourId, colours::text);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (180);
    addAndMakeVisible (slider);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (labelFont (9.5f));
    label.setColour (juce::Label::textColourId, colours::textDim);
    label.setJustificationType (juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    if (auto* p = state.getParameter (id))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (14));
    slider.setBounds (r);
}

Choice::Choice (juce::AudioProcessorValueTreeState& state, const juce::String& id, const juce::String& name, juce::Colour c)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
        box.addItemList (p->choices, 1);
    box.setColour (juce::Slider::rotarySliderFillColourId, c);
    addAndMakeVisible (box);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (labelFont (9.5f));
    label.setColour (juce::Label::textColourId, colours::textDim);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, id, box);
}

void Choice::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (15).withTrimmedLeft (2));
    box.setBounds (r.removeFromTop (28));
}

//==============================================================================
FxPanel::FxPanel (VocalRealmEditor& ed, VocalRealmProcessor& p, FxType t)
    : editor (ed), proc (p), type (t), colour (fxColour (t)),
      drag (p, [&p, t] { return p.exportAudio ((VocalRealmProcessor::ExportWhat) (int) t); },
            t == FxType::throwFx ? "DRAG DELAYS" : t == FxType::stutter ? "DRAG STUTTERS" : "DRAG REVERBS", fxColour (t))
{
    auto& s = proc.apvts;
    const juce::String prefix = t == FxType::throwFx ? "throw" : t == FxType::stutter ? "stutter" : "reverb";

    power.setColour (juce::ToggleButton::tickColourId, colour);
    power.setTooltip ("Turn the whole " + fxName (t) + " section on or off");
    powerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, prefix + "On", power);
    addAndMakeVisible (power);

    title.setText (fxName (t).toUpperCase() + (t == FxType::reverb ? "" : "S"), juce::dontSendNotification);
    if (t == FxType::reverb) title.setText ("REVERB", juce::dontSendNotification);
    title.setFont (uiFontBold (15.0f));
    title.setColour (juce::Label::textColourId, colour);
    addAndMakeVisible (title);

    count.setFont (uiFont (12.0f, true));
    count.setColour (juce::Label::textColourId, colours::textDim);
    count.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (count);

    for (auto* b : { &allOnButton, &allOffButton })
        addAndMakeVisible (b);
    allOnButton.setTooltip ("Turn on every " + fxName (t) + " spot");
    allOffButton.setTooltip ("Turn off every " + fxName (t) + " spot");
    allOnButton.onClick = [this] { proc.setAllSpots (type, true); };
    allOffButton.onClick = [this] { proc.setAllSpots (type, false); };

    engineButton.onClick = [this] { showEngineMenu(); };
    editButton.setButtonText ("OPEN");
    editButton.setTooltip ("Open the plugin's own window. Changes you make there update the effects.");
    editButton.onClick = [this] { proc.getSlot (type).openEditor(); };
    addAndMakeVisible (engineButton);
    addAndMakeVisible (editButton);

    auto addChoice = [&] (const char* id, const char* name) { choices.push_back (std::make_unique<Choice> (s, id, name, colour)); addAndMakeVisible (*choices.back()); };
    auto addKnob = [&] (const char* id, const char* name, bool bipolar = false) { knobs.push_back (std::make_unique<Knob> (s, id, name, colour, bipolar)); addAndMakeVisible (*knobs.back()); };

    switch (t)
    {
        case FxType::throwFx:
            addChoice ("throwTiming", "Timing");
            addChoice ("throwStyle", "Style");
            addKnob ("throwFeedback", "Feedback");
            addKnob ("throwTone", "Tone", true);
            addKnob ("throwWidth", "Width");
            addKnob ("throwMix", "Mix");
            builtInOnly = { "Timing", "Style", "Feedback", "Width" };
            engineButton.setTooltip ("Use the built-in delay, or any delay plugin you own (H-Delay, EchoBoy, ...)");
            break;
        case FxType::stutter:
            addChoice ("stutterRate", "Rate");
            addChoice ("stutterPosition", "Position");
            addKnob ("stutterRepeats", "Repeats");
            addKnob ("stutterTone", "Tone", true);
            addKnob ("stutterMix", "Mix");
            engineButton.setTooltip ("Stutters chop your own vocal, so they always use the built-in chopper");
            break;
        case FxType::reverb:
            addChoice ("reverbMode", "Mode");
            addKnob ("reverbLength", "Length");
            addKnob ("reverbSize", "Size");
            addKnob ("reverbTone", "Tone", true);
            addKnob ("reverbMix", "Mix");
            builtInOnly = { "Size" };
            engineButton.setTooltip ("Use the built-in reverb, or any reverb plugin you own (Valhalla, ...)");
            break;
    }

    addAndMakeVisible (drag);
    refresh();
}

void FxPanel::refresh()
{
    int on = 0, total = 0;
    for (auto& sp : proc.getSpots())
        if (sp.type == type) { ++total; if (sp.enabled) ++on; }
    count.setText (juce::String (on) + " on", juce::dontSendNotification);

    auto& slot = proc.getSlot (type);
    const bool hosted = type != FxType::stutter && slot.isLoaded();

    if (type == FxType::stutter)
    {
        engineButton.setButtonText ("BUILT-IN CHOPPER");
        engineButton.setEnabled (false);
        editButton.setVisible (false);
    }
    else
    {
        engineButton.setButtonText (hosted ? "PLUGIN:  " + slot.getPluginName() : "ENGINE:  BUILT-IN");
        engineButton.setColour (juce::TextButton::buttonColourId, hosted ? colour.withAlpha (0.22f) : colours::surface2);
        editButton.setVisible (hosted);
    }

    for (auto& c : choices)
    {
        const auto name = c->label.getText();
        bool off = false;
        for (auto& b : builtInOnly) if (b.equalsIgnoreCase (name)) off = true;
        c->setEnabled (! (hosted && off));
        c->box.setTooltip (hosted && off ? "Set this inside the plugin" : juce::String());
    }
    for (auto& k : knobs)
    {
        const auto name = k->label.getText();
        bool off = false;
        for (auto& b : builtInOnly) if (b.equalsIgnoreCase (name)) off = true;
        k->setEnabled (! (hosted && off));
        k->slider.setTooltip (hosted && off ? "Set this inside the plugin" : juce::String());
    }
    resized();
    repaint();
}

void FxPanel::showEngineMenu()
{
    proc.reloadPluginList();

    juce::Array<juce::PluginDescription> effects;
    for (auto& d : proc.getKnownPlugins().getTypes())
        if (! d.isInstrument)
            effects.add (d);

    auto& slot = proc.getSlot (type);
    juce::PopupMenu m;
    m.addItem (100000, "Built-in " + juce::String (type == FxType::reverb ? "reverb" : "delay"), true, ! slot.isLoaded());
    m.addSeparator();

    if (effects.isEmpty())
        m.addItem (-1, "No plugins found yet", false);
    else
    {
        juce::PopupMenu plugins;
        juce::KnownPluginList::addToMenu (plugins, effects, juce::KnownPluginList::sortByManufacturer,
                                          slot.isLoaded() ? slot.getDescription().createIdentifierString() : juce::String());
        m.addSubMenu ("Use one of my plugins", plugins);
    }
    m.addSeparator();
    m.addItem (100001, "Find my plugins (scan)...");

    juce::Component::SafePointer<FxPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&engineButton), [safe, effects] (int result)
    {
        if (safe == nullptr || result == 0) return;
        auto& self = *safe;

        if (result == 100000)
            self.proc.useBuiltIn (self.type);
        else if (result == 100001)
            self.editor.openPluginManager();
        else
        {
            const int idx = juce::KnownPluginList::getIndexChosenByMenu (effects, result);
            if (juce::isPositiveAndBelow (idx, effects.size()))
            {
                self.engineButton.setButtonText ("LOADING...");
                self.proc.usePlugin (self.type, effects.getReference (idx), [safe] (bool ok, juce::String err)
                {
                    if (safe == nullptr) return;
                    safe->refresh();
                    if (ok)
                        safe->proc.getSlot (safe->type).openEditor();
                    else
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Vocal Realm",
                                                                "That plugin could not be opened.\n" + err);
                });
            }
        }
    });
}

void FxPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::ColourGradient bgGrad (colours::surface.brighter (0.03f), 0.0f, r.getY(), colours::surface, 0.0f, r.getBottom(), false);
    g.setGradientFill (bgGrad);
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);

    // soft glow of the section colour in the top corner
    juce::ColourGradient glow (colour.withAlpha (0.10f), r.getX() + 30.0f, r.getY(), colour.withAlpha (0.0f), r.getX() + 30.0f, r.getY() + 90.0f, true);
    g.setGradientFill (glow);
    g.fillRoundedRectangle (r.withHeight (90.0f), 14.0f);

    juce::ColourGradient grad (colour, r.getX() + 14.0f, 0.0f, colour.withAlpha (0.0f), r.getRight() - 14.0f, 0.0f, false);
    g.setGradientFill (grad);
    g.fillRect (r.getX() + 14.0f, r.getY(), r.getWidth() - 28.0f, 2.0f);
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 12);

    auto top = r.removeFromTop (28);
    power.setBounds (top.removeFromLeft (40));
    top.removeFromLeft (6);
    allOffButton.setBounds (top.removeFromRight (58).reduced (0, 3));
    top.removeFromRight (4);
    allOnButton.setBounds (top.removeFromRight (52).reduced (0, 3));
    count.setBounds (top.removeFromRight (44));
    title.setBounds (top);

    r.removeFromTop (8);
    auto eng = r.removeFromTop (30);
    if (editButton.isVisible())
    {
        editButton.setBounds (eng.removeFromRight (60));
        eng.removeFromRight (6);
    }
    engineButton.setBounds (eng);

    r.removeFromTop (8);
    auto drg = r.removeFromBottom (30);
    drag.setBounds (drg);
    r.removeFromBottom (8);

    auto chRow = r.removeFromTop (44);
    const int cw = (chRow.getWidth() - 8 * ((int) choices.size() - 1)) / juce::jmax (1, (int) choices.size());
    for (auto& c : choices)
    {
        c->setBounds (chRow.removeFromLeft (cw));
        chRow.removeFromLeft (8);
    }

    r.removeFromTop (4);
    const int kw = r.getWidth() / juce::jmax (1, (int) knobs.size());
    for (auto& k : knobs)
        k->setBounds (r.removeFromLeft (kw));
}

//==============================================================================
namespace
{
    class PluginManagerContent final : public juce::Component
    {
    public:
        explicit PluginManagerContent (VocalRealmProcessor& p) : proc (p)
        {
            p.getDeadMansPedalFile().getParentDirectory().createDirectory();
            list = std::make_unique<juce::PluginListComponent> (p.getFormatManager(), p.getKnownPlugins(),
                                                                p.getDeadMansPedalFile(), p.getSettings(), true);
            addAndMakeVisible (*list);

            info.setText ("Scan once so Vocal Realm can see your delays and reverbs. Then pick one from the Engine menu "
                          "in the Delays or Reverb section.", juce::dontSendNotification);
            info.setFont (uiFont (13.0f));
            info.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (info);

            for (auto* f : p.getFormatManager().getFormats())
            {
                auto* b = buttons.add (new juce::TextButton ("SCAN " + f->getName().toUpperCase()));
                b->setColour (juce::TextButton::buttonColourId, colours::throwCol.withAlpha (0.25f));
                b->onClick = [this, f] { list->scanFor (*f); };
                addAndMakeVisible (b);
            }
            setSize (720, 520);
        }

        ~PluginManagerContent() override { proc.savePluginList(); }

        void paint (juce::Graphics& g) override { g.fillAll (colours::bg); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (34);
            for (auto* b : buttons)
            {
                b->setBounds (top.removeFromLeft (150));
                top.removeFromLeft (8);
            }
            r.removeFromTop (6);
            info.setBounds (r.removeFromTop (36));
            r.removeFromTop (6);
            list->setBounds (r);
        }

    private:
        VocalRealmProcessor& proc;
        std::unique_ptr<juce::PluginListComponent> list;
        juce::OwnedArray<juce::TextButton> buttons;
        juce::Label info;
    };

    class PluginManagerWindow final : public juce::DocumentWindow
    {
    public:
        PluginManagerWindow (VocalRealmProcessor& p, juce::LookAndFeel& lf, std::function<void()> closeFn)
            : DocumentWindow ("Vocal Realm  |  My plugins", colours::bg, DocumentWindow::closeButton), onClose (std::move (closeFn))
        {
            setLookAndFeel (&lf);
            setUsingNativeTitleBar (true);
            setContentOwned (new PluginManagerContent (p), true);
            setResizable (true, false);
            setAlwaysOnTop (true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        ~PluginManagerWindow() override { setLookAndFeel (nullptr); }

        void closeButtonPressed() override { juce::MessageManager::callAsync ([fn = onClose] { if (fn) fn(); }); }

    private:
        std::function<void()> onClose;
    };
}

//==============================================================================
VocalRealmEditor::VocalRealmEditor (VocalRealmProcessor& p)
    : AudioProcessorEditor (p), proc (p), waveform (p),
      throwPanel (*this, p, FxType::throwFx), stutterPanel (*this, p, FxType::stutter), reverbPanel (*this, p, FxType::reverb),
      sensitivity (p.apvts, "sensitivity", "Sensitivity", colours::text),
      lineGap (p.apvts, "minPause", "Line gap", colours::text),
      duck (p.apvts, "duck", "Ducking", colours::reverbCol),
      dryLevel (p.apvts, "dry", "Vocal", colours::vocal),
      fxLevel (p.apvts, "fxLevel", "FX", colours::throwCol),
      density (p.apvts, "density", "Auto effects", colours::text),
      allFx (p, [&p] { return p.exportAudio (VocalRealmProcessor::ExportWhat::allFx); }, "DRAG ALL FX", colours::text),
      vocalPlusFx (p, [&p] { return p.exportAudio (VocalRealmProcessor::ExportWhat::vocalPlusFx); }, "DRAG VOCAL + FX", colours::vocal)
{
    setLookAndFeel (&lnf);

    for (auto* b : { &captureButton, &loadButton, &pluginsButton, &undoButton, &redoButton, &soloButton, &redetectButton })
        addAndMakeVisible (b);

    captureButton.setTooltip ("Listen to the vocal again. Press it, then play your song once.");
    captureButton.onClick = [this]
    {
        if (proc.getStatus() == VocalRealmProcessor::Status::armed || proc.getStatus() == VocalRealmProcessor::Status::capturing)
            proc.cancelCapture();
        else
            proc.armCapture();
        refreshAll();
    };

    loadButton.setTooltip ("Load a vocal file instead of playing the song (WAV, AIFF, FLAC, MP3)");
    loadButton.onClick = [this] { chooseFile(); };

    pluginsButton.setTooltip ("Find the delays and reverbs you own so you can use them for delays and swells");
    pluginsButton.onClick = [this] { openPluginManager(); };

    undoButton.onClick = [this] { proc.undoManager.undo(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); };
    undoButton.setTooltip ("Undo (Cmd+Z)");
    redoButton.setTooltip ("Redo (Cmd+Shift+Z)");

    soloButton.setClickingTogglesState (true);
    soloButton.setColour (juce::TextButton::buttonOnColourId, colours::stutterCol);
    soloButton.setTooltip ("Hear only the effects, without the vocal");
    soloAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "fxSolo", soloButton);

    redetectButton.setTooltip ("Find the words again with the current Sensitivity and Line gap. Your own sections are kept.");
    redetectButton.onClick = [this] { proc.redetect(); };

    status.setFont (uiFont (13.0f));
    status.setColour (juce::Label::textColourId, colours::textDim);
    addAndMakeVisible (status);

    playButton.setTooltip ("Play your vocal with its effects from the marker (Space). Click the ruler to move the marker. "
                           "While your DAW plays, Vocal Realm follows it instead.");
    playButton.onClick = [this] { togglePlay(); };
    addAndMakeVisible (playButton);

    timeLabel.setFont (uiFont (15.0f, true));
    timeLabel.setColour (juce::Label::textColourId, colours::text);
    timeLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (timeLabel);

    loopButton.setClickingTogglesState (true);
    loopButton.setColour (juce::TextButton::buttonOnColourId, colours::text);
    loopButton.setTooltip ("Loop the highlighted section while previewing");
    loopButton.onClick = [this] { updateLoop(); };
    addAndMakeVisible (loopButton);

    hint.setFont (uiFont (12.0f));
    hint.setJustificationType (juce::Justification::centredLeft);
    hint.setColour (juce::Label::textColourId, colours::textDim);
    addAndMakeVisible (hint);
    waveform.onHint = [this] (const juce::String& h) { hint.setText (h, juce::dontSendNotification); };
    waveform.onTogglePlay = [this] { togglePlay(); };
    waveform.onSelectionChanged = [this] { updateLoop(); };

    bpmLabel.setFont (uiFont (13.0f, true));
    bpmLabel.setJustificationType (juce::Justification::centred);
    bpmLabel.setColour (juce::Label::backgroundColourId, colours::surface2);
    bpmLabel.setColour (juce::Label::outlineColourId, colours::line);
    bpmLabel.setEditable (false, true);
    bpmLabel.setTooltip ("Tempo used for delays and stutters. It follows your DAW. Double-click to type your own, or type 0 to follow the DAW again.");
    bpmLabel.onTextChange = [this]
    {
        proc.setBpmOverride (bpmLabel.getText().retainCharacters ("0123456789.").getDoubleValue());
        refreshAll();
    };
    addAndMakeVisible (bpmLabel);

    addAndMakeVisible (waveform);
    addAndMakeVisible (throwPanel);
    addAndMakeVisible (stutterPanel);
    addAndMakeVisible (reverbPanel);

    for (auto* k : { &sensitivity, &lineGap, &duck, &dryLevel, &fxLevel })
        addAndMakeVisible (k);
    sensitivity.slider.setTooltip ("Higher finds quieter words. Changing it finds the words again (your own sections are kept).");
    lineGap.slider.setTooltip ("How long a pause has to be to end a line. Changing it finds the words again.");
    duck.slider.setTooltip ("Pushes the delays and reverbs down while you're rapping, so the words stay clear");
    addAndMakeVisible (density);
    density.box.setTooltip ("Manual: Vocal Realm only finds the words and you place every effect yourself. "
                            "Light / Normal / Busy: it also suggests effects. Sections you added or changed are never replaced.");
    addAndMakeVisible (allFx);
    addAndMakeVisible (vocalPlusFx);

    updateLabel.setFont (uiFont (13.0f, true));
    updateLabel.setColour (juce::Label::textColourId, colours::bg);
    updateButton.setColour (juce::TextButton::buttonColourId, colours::bg);
    updateLater.setColour (juce::TextButton::buttonColourId, colours::stutterCol.darker (0.2f));
    updateLater.setColour (juce::TextButton::textColourOffId, colours::bg);
    updateButton.onClick = [this] { startInstall (update); };

    checkUpdatesButton.setTooltip ("Check for a new version of Vocal Realm and install it");
    checkUpdatesButton.onClick = [this] { checkForUpdatesNow(); };
    addAndMakeVisible (checkUpdatesButton);
    updateLater.onClick = [this]
    {
        updates.skipVersion (*proc.getSettings(), update.version);
        showUpdate ({});
    };
    for (auto* c : std::initializer_list<juce::Component*> { &updateLabel, &updateButton, &updateLater })
        addChildComponent (c);

    juce::Component::SafePointer<VocalRealmEditor> safeThis (this);
    updates.checkIfDue (*proc.getSettings(), [safeThis] (UpdateChecker::Info info)
    {
        if (safeThis != nullptr)
            safeThis->showUpdate (info);
    });

    proc.addChangeListener (this);

    setResizable (true, true);
    setResizeLimits (1000, 720, 2200, 1400);
    setSize (1180, 800);
    setWantsKeyboardFocus (true);

    refreshAll();
    startTimerHz (30);
}

VocalRealmEditor::~VocalRealmEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    pluginManager = nullptr;
    setLookAndFeel (nullptr);
}

void VocalRealmEditor::showMessage (const juce::String& title, const juce::String& text)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::NoIcon)
                                      .withTitle (title)
                                      .withMessage (text)
                                      .withButton ("OK")
                                      .withAssociatedComponent (this),
                                  nullptr);
}

void VocalRealmEditor::checkForUpdatesNow()
{
    if (installing) return;
    checkUpdatesButton.setButtonText ("CHECKING...");
    checkUpdatesButton.setEnabled (false);

    juce::Component::SafePointer<VocalRealmEditor> safe (this);
    updates.checkNow (*proc.getSettings(), [safe] (UpdateChecker::Info info, bool ok)
    {
        if (safe == nullptr) return;
        auto& self = *safe;
        self.checkUpdatesButton.setButtonText ("UPDATES");
        self.checkUpdatesButton.setEnabled (true);

        if (UpdateChecker::repo().isEmpty())
            self.showMessage ("Updates", "This copy of Vocal Realm was built without an update source.");
        else if (! ok)
            self.showMessage ("Updates", "Couldn't reach the update server. Check your internet connection and try again.");
        else if (UpdateChecker::isNewer (info.version, UpdateChecker::currentVersion()))
            self.askToInstall (info);
        else
            self.showMessage ("You're up to date", "You have the latest version: Vocal Realm " + UpdateChecker::currentVersion() + ".");
    });
}

void VocalRealmEditor::askToInstall (const UpdateChecker::Info& info)
{
    showUpdate (info);
    juce::Component::SafePointer<VocalRealmEditor> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::NoIcon)
                                      .withTitle ("Vocal Realm " + info.version + " is available")
                                      .withMessage ("You have " + UpdateChecker::currentVersion() + ". Install the new version now? "
                                                    "It takes a few seconds; restart Ableton afterwards to use it. Your projects stay as they are.")
                                      .withButton ("Install")
                                      .withButton ("Not now")
                                      .withAssociatedComponent (this),
                                  [safe, info] (int result)
                                  {
                                      if (safe != nullptr && result == 1)
                                          safe->startInstall (info);
                                  });
}

void VocalRealmEditor::startInstall (const UpdateChecker::Info& info)
{
    if (installing || ! info.isValid()) return;
    installing = true;
    checkUpdatesButton.setEnabled (false);
    checkUpdatesButton.setButtonText ("INSTALLING...");
    updateButton.setEnabled (false);

    juce::Component::SafePointer<VocalRealmEditor> safe (this);
    updates.install (info,
        [safe] (float p)
        {
            if (safe == nullptr) return;
            const auto txt = "INSTALLING " + juce::String (juce::roundToInt (p * 100.0f)) + "%";
            safe->checkUpdatesButton.setButtonText (txt);
            safe->updateButton.setButtonText (juce::String (juce::roundToInt (p * 100.0f)) + "%");
        },
        [safe, info] (bool ok, juce::String message)
        {
            if (safe == nullptr) return;
            auto& self = *safe;
            self.installing = false;
            self.checkUpdatesButton.setEnabled (true);
            self.checkUpdatesButton.setButtonText ("UPDATES");
            self.updateButton.setEnabled (true);
            self.updateButton.setButtonText ("INSTALL");
            if (ok)
            {
                self.showUpdate ({});
                self.showMessage ("Update installed", message);
            }
            else
            {
                self.showMessage ("Update didn't finish", message + "\n\nYou can also download it from the release page in your browser.");
                juce::URL (info.pageUrl.isNotEmpty() ? info.pageUrl : info.downloadUrl).launchInDefaultBrowser();
            }
        });
}

void VocalRealmEditor::togglePlay()
{
    if (proc.isPreviewing())
    {
        proc.stopPreview();
    }
    else if (proc.getVocal() != nullptr && ! proc.isHostPlaying())
    {
        juce::int64 a = 0, b = 0;
        if (loopButton.getToggleState() && waveform.getSelection (a, b))
        {
            proc.setPreviewLoop (a, b);
            proc.startPreview (a);
        }
        else
        {
            proc.setPreviewLoop (-1, -1);
            proc.startPreview (proc.getPreviewCursor());
        }
    }
    playButton.playing = proc.isPreviewing();
    playButton.repaint();
}

void VocalRealmEditor::updateLoop()
{
    juce::int64 a = 0, b = 0;
    if (loopButton.getToggleState() && waveform.getSelection (a, b))
        proc.setPreviewLoop (a, b);
    else
        proc.setPreviewLoop (-1, -1);
}

void VocalRealmEditor::showUpdate (const UpdateChecker::Info& info)
{
    update = info;
    const bool show = info.version.isNotEmpty();
    updateLabel.setText (show ? "Vocal Realm " + info.version + " is out. Install it with one click, then restart Ableton." : juce::String(),
                         juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &updateLabel, &updateButton, &updateLater })
        c->setVisible (show);
    resized();
    repaint();
}

void VocalRealmEditor::openPluginManager()
{
    if (pluginManager != nullptr)
    {
        pluginManager->toFront (true);
        return;
    }
    juce::Component::SafePointer<VocalRealmEditor> safe (this);
    pluginManager = std::make_unique<PluginManagerWindow> (proc, lnf, [safe]
    {
        if (safe != nullptr)
            safe->pluginManager = nullptr;
    });
}

void VocalRealmEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a vocal", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3");
    juce::Component::SafePointer<VocalRealmEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (f.existsAsFile())
            safe->proc.loadAudioFile (f);
    });
}

bool VocalRealmEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3"))
            return true;
    return false;
}

void VocalRealmEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileHover = false;
    for (auto& f : files)
    {
        juce::File file (f);
        if (file.hasFileExtension ("wav;aif;aiff;flac;mp3"))
        {
            proc.loadAudioFile (file);
            break;
        }
    }
    repaint();
}

bool VocalRealmEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey)
    {
        togglePlay();
        return true;
    }
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo();
        else                                proc.undoManager.undo();
        return true;
    }
    return false;
}

void VocalRealmEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshAll();
}

void VocalRealmEditor::refreshAll()
{
    using S = VocalRealmProcessor::Status;
    const auto st = proc.getStatus();
    const bool listening = st == S::armed || st == S::capturing;

    captureButton.setButtonText (listening ? (proc.getVocal() != nullptr ? "CANCEL" : "LISTENING") : "CAPTURE");
    captureButton.setToggleState (listening, juce::dontSendNotification);
    captureButton.setColour (juce::TextButton::buttonOnColourId, colours::danger);
    captureButton.setEnabled (! (listening && proc.getVocal() == nullptr));

    status.setText (proc.getStatusText(), juce::dontSendNotification);

    const double bpm = proc.getBpm();
    if (! bpmLabel.isBeingEdited())
        bpmLabel.setText (juce::String (bpm, std::abs (bpm - std::round (bpm)) < 0.001 ? 0 : 1) + " BPM" + (proc.isBpmFromHost() ? "" : " *"),
                          juce::dontSendNotification);

    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    redetectButton.setEnabled (proc.getVocal() != nullptr && ! listening);

    waveform.refresh();
    throwPanel.refresh();
    stutterPanel.refresh();
    reverbPanel.refresh();
    allFx.repaint();
    vocalPlusFx.repaint();
}

void VocalRealmEditor::timerCallback()
{
    waveform.updatePlayhead();

    {
        const double sr = proc.getVocalSampleRate();
        const auto pos = proc.getPlayPositionInVocal();
        juce::String t = "0:00.0";
        if (proc.getVocal() != nullptr && pos >= 0)
        {
            const double secs = (double) (pos + proc.getVocalOffset()) / sr; // song time, like your DAW
            const int m = (int) (secs / 60.0);
            t = juce::String (m) + ":" + juce::String (secs - m * 60.0, 1).paddedLeft ('0', 4);
        }
        if (proc.isHostPlaying()) t += "   DAW";
        if (timeLabel.getText() != t) timeLabel.setText (t, juce::dontSendNotification);
        playButton.setEnabled (proc.getVocal() != nullptr && ! proc.isHostPlaying());
        if (playButton.playing != proc.isPreviewing())
        {
            playButton.playing = proc.isPreviewing();
            playButton.repaint();
        }
    }

    if (proc.getStatus() == VocalRealmProcessor::Status::capturing || proc.getStatus() == VocalRealmProcessor::Status::armed)
    {
        status.setText (proc.getStatusText(), juce::dontSendNotification);
        waveform.repaint();
    }

    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
}

void VocalRealmEditor::paint (juce::Graphics& g)
{
    using namespace colours;
    g.fillAll (bg);

    // subtle top glow
    juce::ColourGradient glow (throwCol.withAlpha (0.05f), 0.0f, 0.0f, reverbCol.withAlpha (0.05f), (float) getWidth(), 0.0f, false);
    g.setGradientFill (glow);
    g.fillRect (0, logoArea, getWidth(), 66);
    g.setColour (line);
    g.fillRect (0, logoArea + 66, getWidth(), 1);

    if (updateLabel.isVisible())
    {
        g.setColour (stutterCol);
        g.fillRect (0, 0, getWidth(), 34);
    }

    // wordmark
    auto logo = juce::Rectangle<float> (20.0f, 14.0f + (float) logoArea, 220.0f, 26.0f);
    const auto f = uiFontBold (22.0f).withExtraKerningFactor (0.04f);
    g.setFont (f);
    const float vocalW = (float) juce::GlyphArrangement::getStringWidthInt (f, "VOCAL ");
    g.setColour (text);
    g.drawText ("VOCAL", logo, juce::Justification::centredLeft);
    juce::ColourGradient grad (throwCol, logo.getX() + vocalW, 0.0f, reverbCol, logo.getX() + vocalW + 90.0f, 0.0f, false);
    grad.addColour (0.5, stutterCol);
    g.setGradientFill (grad);
    g.drawText ("REALM", logo.withTrimmedLeft (vocalW), juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (labelFont (9.0f));
    g.drawText ("BY CHASEY ENT    V" + UpdateChecker::currentVersion(), 21, 42 + logoArea, 220, 12, juce::Justification::centredLeft);

    // footer groups
    auto group = [&g] (juce::Rectangle<int> area, const char* name)
    {
        if (area.isEmpty()) return;
        g.setColour (surface.withAlpha (0.7f));
        g.fillRoundedRectangle (area.toFloat(), 12.0f);
        g.setColour (line);
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 12.0f, 1.0f);
        g.setColour (textDim.withAlpha (0.8f));
        g.setFont (labelFont (9.0f));
        g.drawText (name, area.getX() + 12, area.getY() + 7, 120, 11, juce::Justification::centredLeft);
    };
    group (detectArea, "WORDS");
    group (outputArea, "OUTPUT");
    group (exportArea, "EXPORT");
}

void VocalRealmEditor::paintOverChildren (juce::Graphics& g)
{

    if (! fileHover)
        return;
    g.setColour (colours::bg.withAlpha (0.7f));
    g.fillRect (getLocalBounds());
    g.setColour (colours::throwCol);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (8.0f), 12.0f, 2.0f);
    g.setFont (uiFont (24.0f, true));
    g.drawText ("Drop to load this vocal", getLocalBounds(), juce::Justification::centred);
}

void VocalRealmEditor::resized()
{
    auto full = getLocalBounds();
    if (updateLabel.isVisible())
    {
        auto banner = full.removeFromTop (34).reduced (16, 4);
        updateLater.setBounds (banner.removeFromRight (70));
        banner.removeFromRight (8);
        updateButton.setBounds (banner.removeFromRight (100));
        updateLabel.setBounds (banner);
    }
    auto r = full.reduced (16, 0);

    // header: logo | transport | actions
    auto header = r.removeFromTop (66).reduced (0, 15);
    logoArea = r.getY() - 66;
    header.removeFromLeft (juce::jmin (210, header.getWidth() / 5));
    {
        auto tr = header.removeFromLeft (230);
        playButton.setBounds (tr.removeFromLeft (36).withSizeKeepingCentre (36, 36));
        tr.removeFromLeft (10);
        loopButton.setBounds (tr.removeFromRight (58).withSizeKeepingCentre (58, 28));
        timeLabel.setBounds (tr);
    }
    {
        const int wanted[] = { 88, 80, 60, 60, 92, 108, 92, 104 };
        juce::Component* comps[] = { &bpmLabel, &soloButton, &redoButton, &undoButton, &checkUpdatesButton, &pluginsButton, &loadButton, &captureButton };
        int total = 0;
        for (int w : wanted) total += w + 8;
        const float scale = juce::jmin (1.0f, (float) header.getWidth() / (float) total);
        for (int i = 0; i < 8; ++i)
        {
            comps[i]->setBounds (header.removeFromRight ((int) ((float) wanted[i] * scale)).withSizeKeepingCentre ((int) ((float) wanted[i] * scale), 32));
            header.removeFromRight ((int) (8.0f * scale));
        }
    }

    r.removeFromTop (8);
    status.setBounds (r.removeFromTop (22));
    r.removeFromTop (4);

    // footer groups
    auto footer = r.removeFromBottom (122).withTrimmedBottom (14);
    r.removeFromBottom (12);

    auto panels = r.removeFromBottom (juce::jlimit (262, 310, getHeight() / 3));
    r.removeFromBottom (12);
    const int pw = (panels.getWidth() - 24) / 3;
    throwPanel.setBounds (panels.removeFromLeft (pw));
    panels.removeFromLeft (12);
    stutterPanel.setBounds (panels.removeFromLeft (pw));
    panels.removeFromLeft (12);
    reverbPanel.setBounds (panels);

    hint.setBounds (r.removeFromBottom (22).withTrimmedLeft (4));
    waveform.setBounds (r);

    const int knobW = footer.getWidth() < 1000 ? 70 : 78;
    const int detectW = knobW * 2 + 104 + 104 + 24;
    const int outputW = knobW * 3 + 24;
    detectArea = footer.removeFromLeft (detectW);
    footer.removeFromLeft (12);
    outputArea = footer.removeFromLeft (outputW);
    footer.removeFromLeft (12);
    exportArea = footer; // export fills the rest of the row

    {
        auto d = detectArea.reduced (12, 0).withTrimmedTop (20).withTrimmedBottom (4);
        sensitivity.setBounds (d.removeFromLeft (knobW));
        lineGap.setBounds (d.removeFromLeft (knobW));
        d.removeFromLeft (6);
        density.setBounds (d.removeFromLeft (100).withSizeKeepingCentre (100, 44));
        d.removeFromLeft (4);
        redetectButton.setBounds (d.removeFromLeft (96).withSizeKeepingCentre (96, 30));
    }
    {
        auto o = outputArea.reduced (12, 0).withTrimmedTop (20).withTrimmedBottom (4);
        for (auto* k : { &duck, &dryLevel, &fxLevel })
            k->setBounds (o.removeFromLeft (knobW));
    }
    {
        auto e = exportArea.reduced (12, 0).withTrimmedTop (18).withTrimmedBottom (8);
        if (e.getWidth() >= 300)
        {
            auto row = e.withSizeKeepingCentre (juce::jmin (e.getWidth(), 460), 36);
            allFx.setBounds (row.removeFromLeft ((row.getWidth() - 10) / 2));
            row.removeFromLeft (10);
            vocalPlusFx.setBounds (row);
        }
        else
        {
            auto col = e.withSizeKeepingCentre (e.getWidth(), 64);
            allFx.setBounds (col.removeFromTop (30));
            col.removeFromTop (4);
            vocalPlusFx.setBounds (col.removeFromTop (30));
        }
    }
}
