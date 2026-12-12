#include "PluginProcessor.h"
#include "PluginEditor.h"
// Layout budget - VERIFY ARITHMETICALLY before every build (FM Synth
// lesson: a knob row once overflowed the window by ~140 px).
// Window 880x480 (SPEC section 6), padding 16 -> inner 848 wide,
// y 16..464:
//   title 30 + gap 6 + selector row 28 + gap 10 + hex row 84
//   + gap 8 + "Editing:" label 22 + gap 6 + voice knob row 118
//   (label 18 + slider 100 incl. 20 px text box) + gap 10
//   + master row 118 = 456 <= 464, 24 px spare at the bottom;
//   the version label sits at the very bottom-right (y 464..478),
//   clear of the master row (ends y 456).
//   Selector row: preset label 56 + gap 6 + trigger 240 = 302 from
//   the left; ON toggle 76 + gap 8 + A 26 + 4 + copy 28 + 4 + B 26
//   = 172 from the right; 302 + 172 = 474 <= 848.
//   Hex row (v1.2.0, nine voices): 9 buttons x 88 + 8 gaps x 7
//   = 792 + 56 = 848 exactly.
//   Voice knob row: 8 cells x 106 = 848 exactly.
//   Bottom strip (v1.3.0 layout rework, user request
//   2026-12-12: the note-map explanatory text was removed and
//   the strip redistributed - the v1.3.0 Master slider had
//   squeezed Vel Sens into a 46 px knob in a cramped 212 px
//   block): Master block 444 + gap 28 + Vel Sens cell 106
//   + gap 36 + note-map block 134 + gap 36 + PANIC 64
//   = 848 exactly.
//   Master block (444 x 118): label 18 + gap 6 + slider 34
//   = 58, vertically centred (30 px top offset); the slider
//   carries an 80 px dB textbox on the right (ReviChip-style),
//   leaving a ~350 px track.
//   Vel Sens cell (106 x 118): label 18 + slider 100, exactly
//   the voice-knob cell above it, so the knob is full size.
//   Note-map block (134 x 118): "NOTE MAP" label 18 + gap 8
//   + toggle row 30 = 56, vertically centred (31 px offset);
//   GM 56 + gap 6 + UJAM 72 = 134.
//   PANIC (64 x 26, small and quiet since v1.2.0): far right,
//   vertically centred (46 px offset).
//   Hex buttons are 88 x 84: name (12 pt bold, up to two lines)
//   + note number (9.5 pt) stack to ~45 px centred, inside the
//   hexagon's middle band (checked on the v1.2.0 capture).
ReviDrumVAudioProcessorEditor::ReviDrumVAudioProcessorEditor (ReviDrumVAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& apvts = audioProcessor.getValueTreeState();
    // Factory preset names come from the preset parameter itself, so
    // the menu can never drift from the processor's list.
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ReviDrumVAudioProcessor::presetParameterID)))
        factoryPresetNames = choice->choices;
    titleLabel.setText (JucePlugin_Name, juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::whitesmoke);
    titleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (titleLabel);
    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    rebuildPresetMenu();
    // v1.2.2: the preset trigger is a plain button (see
    // PresetMenuButton in the header). Its onClick calls
    // openPresetMenu() and nothing else - no popup state is
    // latched anywhere, so the menu opens on every click.
    presetBox.onClick = [this] { openPresetMenu(); };
    for (auto* b : { &abButtonA, &abButtonB })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (*b);
    }
    abButtonA.onClick = [this] { audioProcessor.setActiveABSlot (0); updateABButtons(); };
    abButtonB.onClick = [this] { audioProcessor.setActiveABSlot (1); updateABButtons(); };
    // ">" ASCII at 28 px wide - do NOT change back to U+2192: it
    // rendered as "..." in Studio One (ReviComp 2A bug, fixed v1.0.1).
    abCopyButton.setButtonText (">");
    abCopyButton.setTitle ("Copy A to B"); abCopyButton.setTooltip ("Copy A to B");
    abCopyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    abCopyButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    abCopyButton.onClick = [this] { audioProcessor.copyABSlotAToB(); updateABButtons(); };
    addAndMakeVisible (abCopyButton);
    updateABButtons();
    powerToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
    powerToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
    powerToggle.setToggleState (apvts.getRawParameterValue (ReviDrumVAudioProcessor::bypassParameterID)->load() < 0.5f, juce::dontSendNotification);
    powerToggle.onClick = [this]
    {
        const bool on = powerToggle.getToggleState();
        if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviDrumVAudioProcessor::bypassParameterID))
        { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 (on ? 0.0f : 1.0f)); param->endChangeGesture(); }
    };
    addAndMakeVisible (powerToggle);
    // === PLUGIN-SPECIFIC: voice hex buttons, voice knobs, master row ===
    static const char* hexText[keisoplug::numDrumVoices] = { "KICK", "SNARE", "TOM H", "TOM M", "TOM L", "HAT",
                                                             "SNARE 2", "RIM", "CYMBAL" };
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
    {
        voiceButtons[v].setButtonText (hexText[v]);
        voiceButtons[v].setClickingTogglesState (true);
        voiceButtons[v].setRadioGroupId (100);
        // Clicking a pad selects the voice AND previews it
        // (v1.2.0): the preview goes through the processor's
        // atomic request, consumed at the next block start.
        voiceButtons[v].onClick = [this, v] { selectVoice (v); audioProcessor.requestPreview (v); };
        addAndMakeVisible (voiceButtons[v]);
    }
    editingLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    editingLabel.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (editingLabel);
    static const char* knobNames[ReviDrumVAudioProcessor::numVoiceParams] =
        { "Pitch", "Bend", "Decay", "Noise Tone", "Noise/Tone", "Click", "Level", "Pan" };
    for (int i = 0; i < ReviDrumVAudioProcessor::numVoiceParams; ++i)
        setupRotarySlider (voiceKnobs[i].slider, voiceKnobs[i].label, knobNames[i], 96, 20, false);
    // Master (v1.3.0 follow-up): a horizontal dB slider like
    // ReviChip 77's - LinearHorizontal, value textbox on the
    // right, blue track. The parameter is -24..+12 dB,
    // default 0 dB (see PluginProcessor.cpp).
    masterSlider.slider.setSliderStyle (juce::Slider::LinearHorizontal);
    masterSlider.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 20);
    masterSlider.slider.setColour (juce::Slider::trackColourId, juce::Colour (0xff4da3ff));
    masterSlider.slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    masterSlider.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (masterSlider.slider);
    masterSlider.label.setText ("Master", juce::dontSendNotification);
    masterSlider.label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    masterSlider.label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (masterSlider.label);
    // Vel Sens: same rotary cell as the voice knobs (label on
    // top, 96 px textbox below) since the v1.3.0 layout rework
    // gave it a full-size 106 px cell again.
    setupRotarySlider (velSensSlider.slider, velSensSlider.label, "Vel Sens", 96, 20, false);
    masterAttachment = std::make_unique<SliderAttachment> (apvts, ReviDrumVAudioProcessor::masterParameterID, masterSlider.slider);
    velSensAttachment = std::make_unique<SliderAttachment> (apvts, ReviDrumVAudioProcessor::velSensParameterID, velSensSlider.slider);
    // PANIC (v1.2.0): noticeably smaller and visually quieter -
    // muted dark red-grey with soft text instead of the old
    // 110 x 40 bright-red block (pending user request, PROGRESS).
    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff4a3436));
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffc9b8b8));
    panicButton.onClick = [this] { audioProcessor.requestPanic(); };
    addAndMakeVisible (panicButton);
    // === Note-map toggle (v1.1.0): label + GM/UJAM buttons.
    // The faint summary text is gone (v1.3.0 layout rework);
    // note numbers are on the hex pads. ===
    noteMapTitleLabel.setText ("NOTE MAP", juce::dontSendNotification);
    noteMapTitleLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    noteMapTitleLabel.setColour (juce::Label::textColourId, juce::Colour (0xffa8a8b0));
    noteMapTitleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (noteMapTitleLabel);
    for (auto* b : { &noteMapGMButton, &noteMapUJAMButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        b->setClickingTogglesState (true);
        b->setRadioGroupId (200);
        addAndMakeVisible (*b);
    }
    noteMapGMButton.onClick = [this] { setNoteMap (ReviDrumVAudioProcessor::noteMapGM); };
    noteMapUJAMButton.onClick = [this] { setNoteMap (ReviDrumVAudioProcessor::noteMapUJAM); };
    updateNoteMapDisplay (true);
    selectVoice (selectedVoice);
    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);
    setSize (880, 480); // SPEC section 6 (budget comment above)
    startTimerHz (30);   // ~30 ms: also polls the pads' activity levels (v1.2.0)
}
ReviDrumVAudioProcessorEditor::~ReviDrumVAudioProcessorEditor() { stopTimer(); }

void ReviDrumVAudioProcessorEditor::selectVoice (int voice)
{
    selectedVoice = juce::jlimit (0, keisoplug::numDrumVoices - 1, voice);
    auto& apvts = audioProcessor.getValueTreeState();
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
        voiceButtons[v].setToggleState (v == selectedVoice, juce::dontSendNotification);
    editingLabel.setText ("Editing: " + ReviDrumVAudioProcessor::voiceDisplayName (selectedVoice).toUpperCase(),
                          juce::dontSendNotification);
    // Rebind the 8 knobs to the selected voice's parameters.
    // The old attachment must be destroyed BEFORE the new one is
    // created (v1.2.1 bugfix): a SliderParameterAttachment's
    // constructor pushes the NEW parameter's value into the
    // slider with sendNotificationSync, and while the OLD
    // attachment is still registered as a slider listener it
    // receives that notification and writes the new voice's value
    // into the OLD voice's parameter. With the plain
    // unique_ptr assignment below (construct-then-destroy), every
    // voice switch overwrote the previous voice's parameters with
    // the newly selected voice's values - the user's edits were
    // lost and parameters changed "on their own" on switching.
    // Resetting first leaves no listener attached during the new
    // attachment's initial update, so switching writes nothing.
    for (int i = 0; i < ReviDrumVAudioProcessor::numVoiceParams; ++i)
    {
        voiceAttachments[i].reset();
        voiceAttachments[i] = std::make_unique<SliderAttachment> (
            apvts, ReviDrumVAudioProcessor::voiceParamID (selectedVoice, i), voiceKnobs[i].slider);
    }
    // Hi-Hat: Pitch / Bend exist as parameters but are unused -
    // show the knobs disabled with "-" values (SPEC section 6).
    const bool isHat = selectedVoice == keisoplug::voiceHat;
    for (int i : { ReviDrumVAudioProcessor::idxPitch, ReviDrumVAudioProcessor::idxBend })
    {
        voiceKnobs[i].slider.setEnabled (! isHat);
        voiceKnobs[i].label.setColour (juce::Label::textColourId,
                                       isHat ? juce::Colours::grey : juce::Colours::lightgrey);
        if (isHat)
            voiceKnobs[i].slider.textFromValueFunction = [] (double) { return juce::String ("-"); };
    }
    repaint();
}
void ReviDrumVAudioProcessorEditor::setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int tw, int th, bool)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, tw, th);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffffb74d));
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3a3a));
    slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}
void ReviDrumVAudioProcessorEditor::timerCallback()
{
    const bool on = audioProcessor.getValueTreeState().getRawParameterValue (ReviDrumVAudioProcessor::bypassParameterID)->load() < 0.5f;
    if (powerToggle.getToggleState() != on) powerToggle.setToggleState (on, juce::dontSendNotification);
    updateABButtons();
    updateNoteMapDisplay();
    // Pad activity highlight (v1.2.0): levels are written by the
    // audio thread in the DSP; polling them here is read-only.
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
        voiceButtons[v].setActivityLevel (audioProcessor.getVoiceActivity (v));
    if (currentUserPresetName.isEmpty()) refreshPresetSelectionDisplay();
}
void ReviDrumVAudioProcessorEditor::setNoteMap (int mapIndex)
{
    if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviDrumVAudioProcessor::noteMapParameterID))
    { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 ((float) mapIndex)); param->endChangeGesture(); }
    updateNoteMapDisplay (true);
}
void ReviDrumVAudioProcessorEditor::updateNoteMapDisplay (bool force)
{
    const int map = audioProcessor.getNoteMap();
    if (! force && map == lastNoteMapDisplayed) return;
    lastNoteMapDisplayed = map;
    noteMapGMButton.setToggleState (map == ReviDrumVAudioProcessor::noteMapGM, juce::dontSendNotification);
    noteMapUJAMButton.setToggleState (map == ReviDrumVAudioProcessor::noteMapUJAM, juce::dontSendNotification);
    // Hex buttons: primary note number under the voice name
    // (the only note display since the v1.3.0 layout rework
    // removed the summary text block).
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
    {
        const auto notes = ReviDrumVAudioProcessor::notesForVoice (v, map);
        voiceButtons[v].setNoteText (notes.isEmpty() ? juce::String() : "NOTE " + juce::String (notes.getFirst()));
    }
}
namespace { constexpr int userPresetIdBase = 1000; constexpr int saveActionId = 9001; constexpr int deleteActionId = 9002; }
void ReviDrumVAudioProcessorEditor::openPresetMenu()
{
    // The editor's own preset menu: same items and ids as the
    // menu has always carried, with the currently shown item
    // ticked. A PopupMenu reports EVERY chosen id - including
    // the currently shown preset - and reports 0 when
    // dismissed, so re-selecting applies and cancelling changes
    // nothing (the v1.2.1 behaviour, kept). v1.2.2: this is
    // reached from a plain button click, with no ComboBox
    // menuActive latch in between (see the header), so it runs
    // on every click, indefinitely.
    juce::PopupMenu menu;
    const int currentId = currentPresetMenuId();
    for (int i = 0; i < factoryPresetNames.size(); ++i)
        menu.addItem (i + 1, factoryPresetNames[i], true, currentId == i + 1);
    if (! userPresetNames.isEmpty())
    {
        menu.addSeparator();
        menu.addSectionHeader ("User Presets");
        for (int i = 0; i < userPresetNames.size(); ++i)
            menu.addItem (userPresetIdBase + i, "User: " + userPresetNames[i], true, currentId == userPresetIdBase + i);
    }
    menu.addSeparator();
    menu.addItem (saveActionId, "Save Current as User Preset...");
    menu.addItem (deleteActionId, "Delete User Preset...");
    ++presetMenuOpenCount;
    juce::Component::SafePointer<ReviDrumVAudioProcessorEditor> safeThis (this);
    auto callback = [safeThis] (int result)
    {
        if (auto* self = safeThis.getComponent())
            self->handlePresetMenuResult (result);
    };
    if (presetMenuPresenter != nullptr)
        presetMenuPresenter (menu, callback);   // test hook only
    else
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBox), callback);
}
void ReviDrumVAudioProcessorEditor::handlePresetMenuResult (int result)
{
    if (result == 0) return;   // dismissed: change nothing
    displayedPresetId = result;
    applyPresetMenuChoice (result);
    refreshPresetSelectionDisplay();
}
int ReviDrumVAudioProcessorEditor::currentPresetMenuId()
{
    if (currentUserPresetName.isNotEmpty()) { const int idx = userPresetNames.indexOf (currentUserPresetName); if (idx >= 0) return userPresetIdBase + idx; currentUserPresetName.clear(); }
    const int fi = (int) audioProcessor.getValueTreeState().getRawParameterValue (ReviDrumVAudioProcessor::presetParameterID)->load();
    return juce::jlimit (0, factoryPresetNames.size() - 1, fi) + 1;
}
void ReviDrumVAudioProcessorEditor::rebuildPresetMenu()
{
    // v1.2.2: the menu items live only in openPresetMenu()'s
    // PopupMenu now (the trigger button holds no item list), so
    // rebuilding just refreshes the names and the display.
    userPresetNames = audioProcessor.getUserPresetNames();
    refreshPresetSelectionDisplay();
}
void ReviDrumVAudioProcessorEditor::refreshPresetSelectionDisplay()
{
    displayedPresetId = currentPresetMenuId();
    juce::String text;
    if (displayedPresetId >= userPresetIdBase && displayedPresetId < userPresetIdBase + userPresetNames.size())
        text = "User: " + userPresetNames[displayedPresetId - userPresetIdBase];
    else if (displayedPresetId >= 1 && displayedPresetId <= factoryPresetNames.size())
        text = factoryPresetNames[displayedPresetId - 1];
    presetBox.setDisplayedText (text);
}
void ReviDrumVAudioProcessorEditor::applyPresetMenuChoice (int id)
{
    if (id >= 1 && id <= factoryPresetNames.size())
    {
        currentUserPresetName.clear();
        if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviDrumVAudioProcessor::presetParameterID))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) (id - 1)));
            param->endChangeGesture();
            // If this preset was already current, setting the
            // parameter changed nothing, so the processor's
            // change poll would never re-apply it: request the
            // re-apply explicitly (v1.2.1 bugfix). When the value
            // DID change, the request is harmless - the poll
            // applies the preset exactly once either way.
            audioProcessor.requestPresetReapply (id - 1);
        }
        return;
    }
    if (id >= userPresetIdBase && id < userPresetIdBase + userPresetNames.size()) { const auto name = userPresetNames[id - userPresetIdBase]; if (audioProcessor.loadUserPreset (name)) currentUserPresetName = name; refreshPresetSelectionDisplay(); return; }
    if (id == saveActionId) { saveUserPresetFlow(); return; }
    if (id == deleteActionId) { deleteUserPresetFlow(); return; }
}
void ReviDrumVAudioProcessorEditor::saveUserPresetFlow()
{
    auto* window = new juce::AlertWindow ("Save User Preset", "Enter a name for the current settings:", juce::AlertWindow::NoIcon);
    window->addTextEditor ("name", currentUserPresetName);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        const auto name = keisoplug::sanitiseUserPresetName (window->getTextEditorContents ("name"));
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        auto doSave = [this, name] { if (audioProcessor.saveUserPreset (name)) currentUserPresetName = name; rebuildPresetMenu(); };
        if (audioProcessor.userPresetExists (name) && name != currentUserPresetName)
            juce::AlertWindow::showOkCancelBox (juce::AlertWindow::QuestionIcon, "Overwrite User Preset?", "A user preset named \"" + name + "\" already exists. Overwrite it?", "Overwrite", "Cancel", nullptr, juce::ModalCallbackFunction::create ([this, doSave] (int c) { if (c == 1) doSave(); else refreshPresetSelectionDisplay(); }));
        else doSave();
    }), true);
}
void ReviDrumVAudioProcessorEditor::deleteUserPresetFlow()
{
    if (userPresetNames.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::InfoIcon, "Delete User Preset", "There are no user presets to delete."); refreshPresetSelectionDisplay(); return; }
    auto* window = new juce::AlertWindow ("Delete User Preset", "Choose the user preset to delete:", juce::AlertWindow::NoIcon);
    window->addComboBox ("presetList", userPresetNames);
    if (currentUserPresetName.isNotEmpty()) if (auto* box = window->getComboBoxComponent ("presetList")) box->setSelectedItemIndex (userPresetNames.indexOf (currentUserPresetName), juce::dontSendNotification);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        juce::String name;
        if (auto* box = window->getComboBoxComponent ("presetList")) { const int idx = box->getSelectedItemIndex(); if (idx >= 0 && idx < userPresetNames.size()) name = userPresetNames[idx]; }
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        juce::AlertWindow::showOkCancelBox (juce::AlertWindow::WarningIcon, "Delete User Preset?", "Delete the user preset \"" + name + "\"? This cannot be undone.", "Delete", "Cancel", nullptr, juce::ModalCallbackFunction::create ([this, name] (int c) { if (c == 1) { audioProcessor.deleteUserPreset (name); if (currentUserPresetName == name) currentUserPresetName.clear(); } rebuildPresetMenu(); }));
    }), true);
}
void ReviDrumVAudioProcessorEditor::updateABButtons()
{
    const bool aActive = audioProcessor.getActiveABSlot() == 0;
    if (abButtonA.getToggleState() != aActive) abButtonA.setToggleState (aActive, juce::dontSendNotification);
    if (abButtonB.getToggleState() == aActive) abButtonB.setToggleState (! aActive, juce::dontSendNotification);
}
void ReviDrumVAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202024));
    g.setColour (juce::Colour (0xff26262c));
    for (auto panel : { hexPanel, knobPanel, masterPanel })
        if (! panel.isEmpty()) g.fillRoundedRectangle (panel.toFloat(), 6.0f);
}
void ReviDrumVAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16); // 848 wide, 448 high at 880x480
    titleLabel.setBounds (area.removeFromTop (30)); area.removeFromTop (6);
    auto selectorRow = area.removeFromTop (28);
    powerToggle.setBounds (selectorRow.removeFromRight (76)); selectorRow.removeFromRight (8);
    abButtonB.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (4);
    abCopyButton.setBounds (selectorRow.removeFromRight (28)); selectorRow.removeFromRight (4);
    abButtonA.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (8);
    presetLabel.setBounds (selectorRow.removeFromLeft (56)); selectorRow.removeFromLeft (6);
    presetBox.setBounds (selectorRow.removeFromLeft (240));
    area.removeFromTop (10);
    auto hexRow = area.removeFromTop (84);
    hexPanel = hexRow.expanded (4, 2);
    {
        // Nine pads in display order: 9 x 88 + 8 x 7 = 848.
        // v1.2.2 (user request): the toms run LOW / MID / HIGH
        // left to right (HIGH and LOW swapped vs v1.2.0). This
        // is display order ONLY - the array is indexed by voice,
        // so selection, preview, activity and the note numbers
        // follow the voice, not the position.
        static const int displayOrder[keisoplug::numDrumVoices] = {
            keisoplug::voiceKick, keisoplug::voiceSnare, keisoplug::voiceSnare2, keisoplug::voiceRim,
            keisoplug::voiceTomLow, keisoplug::voiceTomMid, keisoplug::voiceTomHigh,
            keisoplug::voiceHat, keisoplug::voiceCymbal
        };
        int x = hexRow.getX();
        for (int v : displayOrder)
        {
            voiceButtons[v].setBounds (x, hexRow.getY(), 88, 84);
            x += 88 + 7;
        }
    }
    area.removeFromTop (8);
    editingLabel.setBounds (area.removeFromTop (22));
    area.removeFromTop (6);
    auto knobRow = area.removeFromTop (118);
    knobPanel = knobRow.expanded (4, 2);
    for (int i = 0; i < ReviDrumVAudioProcessor::numVoiceParams; ++i)
    {
        auto col = knobRow.removeFromLeft (106);
        voiceKnobs[i].label.setBounds (col.removeFromTop (18));
        voiceKnobs[i].slider.setBounds (col.removeFromTop (100));
    }
    area.removeFromTop (10);
    auto masterRow = area.removeFromTop (118);
    masterPanel = masterRow.expanded (4, 2);
    {
        // Bottom strip (v1.3.0 layout rework; budget comment at
        // the top): Master slider block | Vel Sens knob cell |
        // NOTE MAP label + GM/UJAM toggle | PANIC at the far
        // right. Master / note-map / PANIC are vertically
        // centred in the 118 px strip; Vel Sens fills it like a
        // voice-knob cell.
        auto masterBlock = masterRow.removeFromLeft (444);
        masterBlock.removeFromTop (30);
        masterSlider.label.setBounds (masterBlock.removeFromTop (18));
        masterBlock.removeFromTop (6);
        masterSlider.slider.setBounds (masterBlock.removeFromTop (34));
        masterRow.removeFromLeft (28);
        auto velCell = masterRow.removeFromLeft (106);
        velSensSlider.label.setBounds (velCell.removeFromTop (18));
        velSensSlider.slider.setBounds (velCell.removeFromTop (100));
        masterRow.removeFromLeft (36);
        auto mapBlock = masterRow.removeFromLeft (134);
        mapBlock.removeFromTop (31);
        noteMapTitleLabel.setBounds (mapBlock.removeFromTop (18));
        mapBlock.removeFromTop (8);
        auto toggleRow = mapBlock.removeFromTop (30);
        noteMapGMButton.setBounds (toggleRow.removeFromLeft (56));
        toggleRow.removeFromLeft (6);
        noteMapUJAMButton.setBounds (toggleRow.removeFromLeft (72));
        masterRow.removeFromLeft (36);
        // PANIC (v1.2.0): 64 x 26, small and quiet, far right,
        // vertically centred in the strip.
        panicButton.setBounds (masterRow.removeFromLeft (64).withHeight (26).withY (masterRow.getY() + 46));
    }
    versionLabel.setBounds (getWidth() - 8 - 70, getHeight() - 16, 70, 14);
}
