#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Editor skeleton (shared template code, based on ReviComp 2A
// v1.0.1). Already wired: title (plugin name ONLY - no vendor name,
// standing rule), preset menu with factory + "User: <name>" presets
// and Save / Delete actions, A / ">" copy / B buttons (">" is ASCII
// on purpose: U+2192 showed as "..." in Studio One; width 28 px),
// ON/OFF toggle, version label bottom-right taken from the project
// version. Plugin-specific controls: six hexagonal voice-select
// buttons, the selected voice's 8 knobs (attachments rebind on
// voice switch), Master / Vel Sens knobs and a PANIC button
// (SPEC section 6).

// Hexagonal voice-select button (a nod to the hardware's pads; no
// logo, no trademark text). v1.1.0: the voice's primary MIDI note
// number is drawn under the name in small, faint text (set via
// setNoteText; the editor refreshes it when the note map changes).
class HexButton final : public juce::Button
{
public:
    HexButton() : juce::Button ({}) {}
    void setNoteText (const juce::String& text) { noteText = text; repaint(); }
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
        g.setColour (juce::Colour (0xff101013));
        g.strokePath (hex, juce::PathStrokeType (1.5f));
        // Name centred slightly above the middle, note number below
        // it. The hexagon is 133 x 84, so the two lines (~18 + ~14
        // px) sit comfortably inside the flat middle band.
        const auto area = getLocalBounds();
        g.setColour (on ? juce::Colours::white : juce::Colours::lightgrey);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawFittedText (getButtonText(), area.withY (area.getY() + (int) (area.getHeight() * 0.5f) - 19).withHeight (20),
                          juce::Justification::centred, 1);
        if (noteText.isNotEmpty())
        {
            g.setColour (on ? juce::Colour (0xffd6e9ff) : juce::Colour (0xff8e8e96));
            g.setFont (juce::FontOptions (10.5f));
            g.drawFittedText (noteText, area.withY (area.getY() + (int) (area.getHeight() * 0.5f) + 2).withHeight (14),
                              juce::Justification::centred, 1);
        }
    }
private:
    juce::String noteText;
};

class ReviDrumVAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviDrumVAudioProcessorEditor (ReviDrumVAudioProcessor& processor);
    ~ReviDrumVAudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
private:
    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int textBoxWidth, int textBoxHeight, bool big);
    void rebuildPresetMenu(); void refreshPresetSelectionDisplay(); void handlePresetSelection();
    void saveUserPresetFlow(); void deleteUserPresetFlow(); void updateABButtons();
    void selectVoice (int voice);
    void setNoteMap (int mapIndex);
    void updateNoteMapDisplay (bool force = false);
    ReviDrumVAudioProcessor& audioProcessor;
    juce::Label titleLabel, presetLabel, versionLabel;
    juce::ComboBox presetBox;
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
    // Note-map block (v1.1.0): GM/UJAM toggle + faint summary of
    // the current map, in the master row's empty right area.
    juce::Label noteMapTitleLabel, noteMapLine1, noteMapLine2, noteMapLine3;
    juce::TextButton noteMapGMButton { "GM" }, noteMapUJAMButton { "UJAM" };
    int lastNoteMapDisplayed = -1;
    int selectedVoice = keisoplug::voiceTomLow;
    juce::Rectangle<int> hexPanel, knobPanel, masterPanel;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> voiceAttachments[ReviDrumVAudioProcessor::numVoiceParams];
    std::unique_ptr<SliderAttachment> masterAttachment, velSensAttachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviDrumVAudioProcessorEditor)
};
