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
    slider.setColour (juce::Slider::textBoxTextColourId, colours::textDim);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (180);
    addAndMakeVisible (slider);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (uiFont (10.5f, true));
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
    label.setFont (uiFont (10.5f, true));
    label.setColour (juce::Label::textColourId, colours::textDim);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, id, box);
}

void Choice::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (14).withTrimmedLeft (2));
    box.setBounds (r.removeFromTop (26));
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
    title.setFont (uiFont (16.0f, true));
    title.setColour (juce::Label::textColourId, colour);
    addAndMakeVisible (title);

    count.setFont (uiFont (12.0f));
    count.setColour (juce::Label::textColourId, colours::textDim);
    count.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (count);

    for (auto* b : { &allOnButton, &allOffButton })
    {
        b->setColour (juce::TextButton::buttonColourId, colours::panel);
        addAndMakeVisible (b);
    }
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
        engineButton.setColour (juce::TextButton::buttonColourId, hosted ? colour.withAlpha (0.25f) : colours::panelHi);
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
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (colours::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

    // accent bar across the top
    juce::ColourGradient grad (colour, r.getX(), 0.0f, colour.withAlpha (0.0f), r.getRight(), 0.0f, false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r.withHeight (3.0f).reduced (10.0f, 0.0f), 1.5f);
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 10);

    auto top = r.removeFromTop (28);
    power.setBounds (top.removeFromLeft (26));
    top.removeFromLeft (4);
    allOffButton.setBounds (top.removeFromRight (58).reduced (0, 3));
    top.removeFromRight (4);
    allOnButton.setBounds (top.removeFromRight (52).reduced (0, 3));
    count.setBounds (top.removeFromRight (56));
    title.setBounds (top);

    r.removeFromTop (6);
    auto eng = r.removeFromTop (28);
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

    auto chRow = r.removeFromTop (42);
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

    status.setFont (uiFont (13.5f));
    status.setColour (juce::Label::textColourId, colours::text);
    addAndMakeVisible (status);

    hint.setFont (uiFont (12.0f));
    hint.setColour (juce::Label::textColourId, colours::textDim);
    addAndMakeVisible (hint);
    waveform.onHint = [this] (const juce::String& h) { hint.setText (h, juce::dontSendNotification); };

    bpmLabel.setFont (uiFont (13.0f, true));
    bpmLabel.setJustificationType (juce::Justification::centred);
    bpmLabel.setColour (juce::Label::backgroundColourId, colours::panelHi);
    bpmLabel.setColour (juce::Label::outlineColourId, colours::outline);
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
    updateButton.onClick = [this] { juce::URL (update.downloadUrl).launchInDefaultBrowser(); };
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
    setResizeLimits (960, 640, 2200, 1400);
    setSize (1140, 760);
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

void VocalRealmEditor::showUpdate (const UpdateChecker::Info& info)
{
    update = info;
    const bool show = info.version.isNotEmpty();
    updateLabel.setText (show ? "Vocal Realm " + info.version + " is out. Download it, then run the installer again." : juce::String(),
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
    captureButton.setColour (juce::TextButton::buttonOnColourId, colours::throwCol);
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

    // logo
    auto logo = juce::Rectangle<float> (20.0f, 12.0f + (float) logoArea, 260.0f, 34.0f);
    g.setFont (uiFont (25.0f, true));
    const float vocalW = (float) juce::GlyphArrangement::getStringWidthInt (uiFont (25.0f, true), "VOCAL ");
    g.setColour (text);
    g.drawText ("VOCAL", logo, juce::Justification::centredLeft);
    juce::ColourGradient grad (throwCol, logo.getX() + vocalW, 0.0f, reverbCol, logo.getX() + vocalW + 100.0f, 0.0f, false);
    grad.addColour (0.5, stutterCol);
    g.setGradientFill (grad);
    g.drawText ("REALM", logo.withTrimmedLeft (vocalW), juce::Justification::centredLeft);

    g.setColour (textDim);
    g.setFont (uiFont (10.5f, true));
    g.drawText ("DELAYS  /  STUTTERS  /  SWELLS        CHASEY ENT", 21, 44 + logoArea, 360, 14, juce::Justification::centredLeft);

    if (updateLabel.isVisible())
    {
        g.setColour (stutterCol);
        g.fillRect (0, 0, getWidth(), 34);
    }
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

    // header
    auto header = r.removeFromTop (64).withTrimmedTop (14).withTrimmedBottom (14);
    logoArea = r.getY() - 64;
    header.removeFromLeft (juce::jmin (300, header.getWidth() / 3));
    {
        // buttons shrink a little on small windows
        const int wanted[] = { 92, 84, 64, 64, 112, 98, 112 };
        juce::Component* comps[] = { &bpmLabel, &soloButton, &redoButton, &undoButton, &pluginsButton, &loadButton, &captureButton };
        int total = 0;
        for (int w : wanted) total += w + 8;
        const float scale = juce::jmin (1.0f, (float) header.getWidth() / (float) total);
        for (int i = 0; i < 7; ++i)
        {
            comps[i]->setBounds (header.removeFromRight ((int) ((float) wanted[i] * scale)));
            header.removeFromRight ((int) (8.0f * scale));
        }
    }

    status.setBounds (r.removeFromTop (24));
    r.removeFromTop (4);

    // footer
    auto footer = r.removeFromBottom (92).withTrimmedBottom (12);
    r.removeFromBottom (10);

    // effect panels
    auto panels = r.removeFromBottom (juce::jlimit (250, 300, getHeight() / 3));
    r.removeFromBottom (10);
    const int pw = (panels.getWidth() - 20) / 3;
    throwPanel.setBounds (panels.removeFromLeft (pw));
    panels.removeFromLeft (10);
    stutterPanel.setBounds (panels.removeFromLeft (pw));
    panels.removeFromLeft (10);
    reverbPanel.setBounds (panels);

    hint.setBounds (r.removeFromBottom (20));
    waveform.setBounds (r);

    // footer: detection + levels on the left, export on the right
    const int knobW = footer.getWidth() < 1000 ? 74 : 84;
    const int leftNeeds = knobW * 5 + 6 + 100 + 104 + 24;
    const int tilesW = juce::jlimit (190, 360, footer.getWidth() - leftNeeds - 12);
    auto tiles = footer.removeFromRight (tilesW);
    if (tilesW >= 300)
    {
        auto tileRow = tiles.withSizeKeepingCentre (tiles.getWidth(), 34);
        allFx.setBounds (tileRow.removeFromLeft ((tileRow.getWidth() - 12) / 2));
        tileRow.removeFromLeft (12);
        vocalPlusFx.setBounds (tileRow);
    }
    else
    {
        auto col = tiles.withSizeKeepingCentre (tiles.getWidth(), 70);
        allFx.setBounds (col.removeFromTop (32));
        col.removeFromTop (6);
        vocalPlusFx.setBounds (col.removeFromTop (32));
    }

    for (auto* k : { &sensitivity, &lineGap })
        k->setBounds (footer.removeFromLeft (knobW));
    footer.removeFromLeft (6);
    density.setBounds (footer.removeFromLeft (100).withSizeKeepingCentre (100, 42));
    redetectButton.setBounds (footer.removeFromLeft (104).withSizeKeepingCentre (92, 30));
    footer.removeFromLeft (juce::jmax (0, juce::jmin (24, footer.getWidth() - knobW * 3)));
    for (auto* k : { &duck, &dryLevel, &fxLevel })
        k->setBounds (footer.removeFromLeft (knobW));
}
