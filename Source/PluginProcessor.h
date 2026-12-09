#pragma once
#include <JuceHeader.h>
#include "ParameterSnapshot.h"
#include "PluginDSP.h"

// ReviDrum V processor. Instrument adaptation of the shared template
// (as in ReviChip 77 / 89): no audio input, sample-accurate MIDI
// handling and voice management live here in the PLUGIN-SPECIFIC
// sections, the synthesis itself in PluginDSP.h. Common parts kept
// from the template: APVTS, user presets, A/B comparison slots
// persisted in the DAW state, factory preset hook, ~40 ms bypass
// crossfade with the DSP running while bypassed. There are no
// Mix / Output parameters - an instrument's globals are Master and
// Vel Sens (SPEC sections 3.6 / 3.4).
class ReviDrumVAudioProcessor final : public juce::AudioProcessor
{
public:
    ReviDrumVAudioProcessor(); ~ReviDrumVAudioProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    // Editor / test hooks.
    void requestPanic() { panicRequested.store (true); }
    keisoplug::PluginDSP& getDSPForTest() { return dsp; }
    bool isVoiceActive (int v) const { return dsp.isVoiceActive (v); }

    keisoplug::ParameterSnapshot captureParameterSnapshot();
    void applyParameterSnapshot (const keisoplug::ParameterSnapshot& snapshot);
    int getActiveABSlot() const { return activeABSlot; }
    void setActiveABSlot (int slot);
    void copyABSlotAToB();
    const keisoplug::ParameterSnapshot& getABSlot (int slot) const { return slot == 1 ? abSlotB : abSlotA; }
    juce::StringArray getUserPresetNames() const { return keisoplug::listUserPresetNames(); }
    bool userPresetExists (const juce::String& name) const { return keisoplug::userPresetExists (name); }
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name) { return keisoplug::deleteUserPreset (name); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Standard parameter IDs (identifiers: never change after shipping).
    static constexpr const char* bypassParameterID = "bypass";
    static constexpr const char* masterParameterID = "master";
    static constexpr const char* velSensParameterID = "velSens";
    static constexpr const char* presetParameterID = "preset";

    // === PLUGIN-SPECIFIC: per-voice parameter IDs ===
    // Voice order matches keisoplug::DrumVoice. Suffix order:
    enum VoiceParamIndex { idxPitch = 0, idxBend, idxDecay, idxNoiseTone,
                           idxNoiseMix, idxClick, idxLevel, idxPan, numVoiceParams };
    static const char* voicePrefix (int voice);
    static const char* voiceSuffix (int paramIndex);
    static juce::String voiceParamID (int voice, int paramIndex)
    {
        return juce::String (voicePrefix (voice)) + voiceSuffix (paramIndex);
    }
    static juce::String voiceDisplayName (int voice);
    // Fixed MIDI map (SPEC 3.5): returns the voice index, or -1 for
    // an unmapped note; openHat is set for note 46.
    static int voiceForNote (int noteNumber, bool& openHat);

private:
    void applyPresetIfChanged();
    void applyFactoryPreset (int index);
    void setParameterValue (const char* parameterID, float plainValue);
    void setParameterValue (const juce::String& parameterID, float plainValue);
    void pushParametersToDSP();

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* bypassParameter = nullptr;
    std::atomic<float>* masterParameter = nullptr;
    std::atomic<float>* velSensParameter = nullptr;
    std::atomic<float>* presetParameter = nullptr;
    std::atomic<float>* voiceParameters[keisoplug::numDrumVoices][numVoiceParams] = {};

    int lastPreset = -1;
    bool presetJustApplied = false;
    std::atomic<bool> panicRequested { false };
    keisoplug::ParameterSnapshot abSlotA, abSlotB; int activeABSlot = 0;
    double currentSampleRate = 44100.0;
    keisoplug::PluginDSP dsp;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedBypassGain;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviDrumVAudioProcessor)
};
