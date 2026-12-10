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
//
// v1.1.0 (user request, 2026-12-10): the processor also inherits
// juce::AsyncUpdater so MIDI program changes received on the audio
// thread can be applied on the message thread (see processBlock /
// applyPendingProgramChange in the .cpp).
class ReviDrumVAudioProcessor final : public juce::AudioProcessor,
                                      public juce::AsyncUpdater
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
    // GUI preview (v1.2.0): the editor calls this when a hex pad is
    // clicked. It only stores the voice index in an atomic;
    // processBlock consumes it at the start of the next block and
    // triggers the voice (velocity 0.85, default articulation:
    // hat = Closed, cymbal = Crash). It is not MIDI, is never
    // recorded, and touches no parameter or preset state.
    void requestPreview (int voice) { pendingPreview.store (juce::jlimit (0, keisoplug::numDrumVoices - 1, voice)); }
    // Per-voice activity level for the hex pads' highlight
    // (v1.2.0), written by the audio thread inside the DSP.
    float getVoiceActivity (int v) const { return dsp.getActivityLevel (v); }
    keisoplug::PluginDSP& getDSPForTest() { return dsp; }
    bool isVoiceActive (int v) const { return dsp.isVoiceActive (v); }
    int getNoteMap() const { return noteMapParameter != nullptr ? (int) noteMapParameter->load() : 0; }
    // Applies a program change recorded by processBlock. Called by
    // handleAsyncUpdate() on the message thread; the test harness
    // calls it directly to perform the same deferred step.
    void applyPendingProgramChange();
    // GUI preset-menu re-selection (v1.2.1 bugfix): choosing the
    // factory preset that is ALREADY current changes no parameter
    // value, so the processBlock change poll (applyPresetIfChanged)
    // would never re-apply it. The editor calls this right after
    // setting the preset parameter from the menu; the next
    // processBlock then applies that preset once more.
    void requestPresetReapply (int index) { pendingPresetReapply.store (juce::jlimit (0, 11, index)); }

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
    // v1.1.0, append-only: existing IDs above are unchanged.
    static constexpr const char* noteMapParameterID = "noteMap";
    enum NoteMapIndex { noteMapGM = 0, noteMapUJAM = 1 };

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
    // Switchable MIDI note map (SPEC 3.5; v1.1.0, extended in
    // v1.2.0): returns the voice index for a note under the given
    // map (noteMapGM / noteMapUJAM), or -1 for an unmapped note;
    // articulation receives the voice's articulation for the note
    // (keisoplug::Articulation: hat 42 = Closed / 44 = Semi-open /
    // 46 = Open, cymbal 49 = Crash / 51 = Ride, else artDefault).
    static int voiceForNote (int noteNumber, int& articulation, int noteMap);
    // All note numbers that trigger a voice under the given map,
    // in display order (the first is the "primary" note shown on
    // the GUI's hex buttons). The hat lists closed, semi, open.
    static juce::Array<int> notesForVoice (int voice, int noteMap);

private:
    void handleAsyncUpdate() override;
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
    std::atomic<float>* noteMapParameter = nullptr;
    // Program change requested on the audio thread (v1.1.0):
    // processBlock only stores the number here and calls
    // triggerAsyncUpdate(); the preset parameter is set on the
    // message thread in applyPendingProgramChange(). -1 = none.
    std::atomic<int> pendingProgram { -1 };
    // Editor-requested re-application of the current factory
    // preset (v1.2.1); consumed by applyPresetIfChanged().
    std::atomic<int> pendingPresetReapply { -1 };
    // GUI preview request (v1.2.0): written by requestPreview()
    // from the message thread, consumed at block start in
    // processBlock. -1 = none.
    std::atomic<int> pendingPreview { -1 };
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
