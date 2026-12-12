#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Editor skeleton (shared template code, based on ReviComp 2A
// v1.0.1). Already wired: title (plugin name ONLY - no vendor name,
// standing rule), preset menu with factory + "User: <name>" presets
// and Save / Delete actions, A / ">" copy / B buttons (">" is ASCII
// on purpose: U+2192 showed as "..." in Studio One; width 28 px),
// ON/OFF toggle, version label bottom-right taken from the project
// version. Plugin-specific controls: nine hexagonal voice-select
// buttons (v1.2.0; clicking one also previews its voice, and a
// button lights up while its voice sounds), the selected voice's
// 8 knobs (attachments rebind on voice switch), a horizontal
// Master dB slider (v1.3.0, ReviChip-style), a Vel Sens knob
// and a small, quiet PANIC button (SPEC section 6).

// Hexagonal voice-select button (a nod to the hardware's pads; no
// logo, no trademark text). v1.1.0: the voice's primary MIDI note
// number is drawn under the name in small, faint text (set via
// setNoteText; the editor refreshes it when the note map changes).
// v1.2.0: clicking a pad also previews the voice (handled by the
// editor), and the pad lights up while its voice sounds. Visual
// scheme for the two states, kept clearly distinct:
//   - SELECTED (the voice being edited): solid blue fill.
//   - ACTIVITY (the voice is sounding, from DAW MIDI or a
//     preview): a warm amber overlay whose strength follows the
//     voice's output level, plus an amber glow border. A selected
//     pad keeps its blue fill and gains only the amber border, so
//     the two meanings never merge.
class HexButton final : public juce::Button
{
public:
    HexButton() : juce::Button ({}) {}
    void setNoteText (const juce::String& text) { noteText = text; repaint(); }
    void setActivityLevel (float level)
    {
        level = juce::jlimit (0.0f, 1.0f, level);
        if (std::abs (level - activity) > 0.02f || (level <= 0.001f) != (activity <= 0.001f))
        { activity = level; repaint(); }
    }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.5f);
        const float w = bounds.getWidth(), h = bounds.getHeight();
        const float x = bounds.getX(), y = bounds.getY();
        juce::Path hex;
        hex.startNewSubPath (x + 0.25f * w, y);
        hex.lineTo (x + 0.75f * w, y);
        hex.lineTo (x + w, y + 0.5f * h);
        hex.lineTo (x + 0.75f * w, y + h);
        hex.lineTo (x + 0.25f * w, y + h);
        hex.lineTo (x, y + 0.5f * h);
        hex.closeSubPath();
        const bool on = getToggleState();
        g.setColour (on ? juce::Colour (0xff4da3ff)
                        : (highlighted || down ? juce::Colour (0xff48484f) : juce::Colour (0xff333338)));
        g.fillPath (hex);
        // Activity: amber overlay following the output level.
        if (activity > 0.003f)
        {
            g.setColour (juce::Colour (0xffffb74d).withAlpha (0.55f * activity));
            g.fillPath (hex);
        }
        g.setColour (juce::Colour (0xff101013));
        g.strokePath (hex, juce::PathStrokeType (1.5f));
        if (activity > 0.003f)
        {
            g.setColour (juce::Colour (0xffffc46b).withAlpha (juce::jmin (1.0f, 0.25f + activity)));
            g.strokePath (hex, juce::PathStrokeType (2.5f));
        }
        // Name above the middle (up to two lines - "SNARE 2" wraps
        // inside the 88 px hexagon), note number below it.
        const auto area = getLocalBounds();
        const int midY = area.getY() + area.getHeight() / 2;
        g.setColour (on ? juce::Colours::white : juce::Colours::lightgrey);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawFittedText (getButtonText(), area.withY (midY - 24).withHeight (32),
                          juce::Justification::centred, 2);
        if (noteText.isNotEmpty())
        {
            g.setColour (on ? juce::Colour (0xffd6e9ff) : juce::Colour (0xff8e8e96));
            g.setFont (juce::FontOptions (9.5f));
            g.drawFittedText (noteText, area.withY (midY + 9).withHeight (13),
                              juce::Justification::centred, 1);
        }
    }
private:
    juce::String noteText;
    float activity = 0.0f;
};

// Preset menu trigger (v1.2.2 - replaces the v1.2.1
// PresetComboBox). A stock juce::ComboBox never fires onChange
// when the user re-selects the item that is already selected
// (setSelectedId suppresses the unchanged-id notification), so
// v1.2.1 showed the editor's own PopupMenu from an overridden
// ComboBox::showPopup(). That backfired: every user route to a
// ComboBox menu funnels through ComboBox::showPopupIfNotActive,
// which latches the private menuActive flag and only calls
// showPopup() while it is false; the STOCK showPopup clears the
// latch through comboBoxPopupMenuFinishedCallback ->
// hidePopup(), but the override never did, so after the first
// menu closed menuActive stayed true forever and no menu ever
// opened again (user report, v1.2.1 DAW check). This trigger is
// therefore a plain juce::Button - it carries NO popup state of
// any kind: every click (mouse, keys, accessibility) fires
// onClick, and the editor shows its own PopupMenu, which
// reports EVERY chosen id (including the currently shown
// preset) and 0 on dismiss. The paint code mimics the old
// ComboBox box: dark field, preset name on the left, chevron
// block on the right.
class PresetMenuButton final : public juce::Button
{
public:
    PresetMenuButton() : juce::Button ({}) {}
    void setDisplayedText (const juce::String& text) { displayedText = text; repaint(); }
    juce::String getDisplayedText() const { return displayedText; }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff2f3b46));
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (juce::Colour (0xff9aa4ac));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);
        // Chevron block on the right, like the ComboBox arrow.
        const float arrowW = 26.0f;
        g.setColour (highlighted || down ? juce::Colour (0xff4da3ff) : juce::Colour (0xff8e8e96));
        juce::Path arrow;
        const float cx = bounds.getRight() - arrowW * 0.5f, cy = bounds.getCentreY();
        arrow.addTriangle (cx - 5.0f, cy - 3.0f, cx + 5.0f, cy - 3.0f, cx, cy + 4.0f);
        g.fillPath (arrow);
        g.setColour (juce::Colours::whitesmoke);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (displayedText, getLocalBounds().withWidth ((int) (bounds.getWidth() - arrowW - 4)).reduced (8, 0),
                    juce::Justification::centredLeft, true);
    }
private:
    juce::String displayedText;
};

class ReviDrumVAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviDrumVAudioProcessorEditor (ReviDrumVAudioProcessor& processor);
    ~ReviDrumVAudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
    // Applies one preset-menu choice (factory / user / Save /
    // Delete item id, same ids as the menu carries). Called by
    // the editor's popup-result handler; public so the test
    // harness can drive the exact menu path headlessly.
    void applyPresetMenuChoice (int itemId);
    // The preset menu path (v1.2.2), public for the tests: the
    // trigger button's onClick calls openPresetMenu() and
    // nothing else - there is no latched "menu showing" state
    // anywhere, so it can be called any number of times and the
    // presenter is reached every time. The menu's async result
    // lands in handlePresetMenuResult() (0 = dismissed, change
    // nothing). getPresetMenuOpenCount() counts how often the
    // menu was actually presented.
    void openPresetMenu();
    void handlePresetMenuResult (int result);
    int getPresetMenuOpenCount() const noexcept { return presetMenuOpenCount; }
    // Test hook (same pattern as the DSP's test hooks): replaces
    // the code that physically shows the menu, so the headless
    // tests can capture the built menu and feed results back
    // through handlePresetMenuResult(). Production code never
    // installs one; the default presenter is PopupMenu::
    // showMenuAsync targeted at the trigger button.
    using PresetMenuPresenter = std::function<void (juce::PopupMenu, std::function<void (int)>)>;
    void setPresetMenuPresenter (PresetMenuPresenter presenter) { presetMenuPresenter = std::move (presenter); }
private:
    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int textBoxWidth, int textBoxHeight, bool big);
    int currentPresetMenuId();
    void rebuildPresetMenu(); void refreshPresetSelectionDisplay();
    void saveUserPresetFlow(); void deleteUserPresetFlow(); void updateABButtons();
    void selectVoice (int voice);
    void setNoteMap (int mapIndex);
    void updateNoteMapDisplay (bool force = false);
    ReviDrumVAudioProcessor& audioProcessor;
    juce::Label titleLabel, presetLabel, versionLabel;
    PresetMenuButton presetBox;
    int displayedPresetId = 0;   // menu id the trigger currently shows (1-based factory / userPresetIdBase+)
    int presetMenuOpenCount = 0;
    PresetMenuPresenter presetMenuPresenter;
    juce::ToggleButton powerToggle { "ON" };
    juce::TextButton abButtonA { "A" }, abCopyButton, abButtonB { "B" };
    juce::StringArray userPresetNames;
    juce::StringArray factoryPresetNames; // read from the preset parameter
    juce::String currentUserPresetName;
    struct SliderWithLabel { juce::Slider slider; juce::Label label; };
    // === PLUGIN-SPECIFIC ===
    HexButton voiceButtons[keisoplug::numDrumVoices];
    juce::Label editingLabel;
    SliderWithLabel voiceKnobs[ReviDrumVAudioProcessor::numVoiceParams];
    SliderWithLabel masterSlider, velSensSlider;
    juce::TextButton panicButton { "PANIC" };
    // Note-map toggle (v1.1.0): compact "NOTE MAP" label +
    // GM/UJAM buttons in the bottom strip. The faint summary
    // text lines were removed in the v1.3.0 layout rework (user
    // request 2026-12-12: the note numbers live on the hex pads
    // themselves, and the freed space went to the Master slider
    // and a full-size Vel Sens knob).
    juce::Label noteMapTitleLabel;
    juce::TextButton noteMapGMButton { "GM" }, noteMapUJAMButton { "UJAM" };
    int lastNoteMapDisplayed = -1;
    // Initially selected voice on first launch: KICK (v1.3.0,
    // user request recorded 2026-12-10 - it used to open on
    // TOM LOW).
    int selectedVoice = keisoplug::voiceKick;
    juce::Rectangle<int> hexPanel, knobPanel, masterPanel;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> voiceAttachments[ReviDrumVAudioProcessor::numVoiceParams];
    std::unique_ptr<SliderAttachment> masterAttachment, velSensAttachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviDrumVAudioProcessorEditor)
};
