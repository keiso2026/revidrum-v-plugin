#include "PluginProcessor.h"
#include "PluginEditor.h"

// =====================================================================
// ReviDrum V processor. Common parts (snapshots, A/B, state, bypass
// crossfade) follow the shared template; the PLUGIN-SPECIFIC parts
// are the parameter layout, the factory preset values, the
// switchable MIDI note maps (GM / UJAM, v1.1.0) and pushing
// parameters into the drum engine.
// =====================================================================

namespace
{
float logSkew (float min, float max)
{
    const double mid = std::sqrt ((double) min * (double) max);
    return (float) (std::log (0.5) / std::log ((mid - min) / ((double) max - min)));
}
juce::NormalisableRange<float> logRange (float min, float max, float interval = 0.0f)
{
    return juce::NormalisableRange<float> (min, max, interval, logSkew (min, max));
}
juce::String noteNameForFreq (float freq)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (freq <= 0.0f) return {};
    const int n = (int) std::lround (69.0 + 12.0 * std::log2 ((double) freq / 440.0));
    return juce::String (names[juce::jlimit (0, 127, n) % 12]) + juce::String (n / 12 - 1);
}
juce::AudioParameterFloatAttributes pitchAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int)
        {
            return juce::String ((int) std::lround (v)) + " Hz (" + noteNameForFreq (v) + ")";
        });
}
juce::AudioParameterFloatAttributes hzAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int)
        {
            if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " kHz";
            return juce::String ((int) std::lround (v)) + " Hz";
        });
}
juce::AudioParameterFloatAttributes secAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("s")
        .withStringFromValueFunction ([] (float v, int)
        {
            if (v < 1.0f) return juce::String ((int) std::lround (v * 1000.0f)) + " ms";
            return juce::String (v, 2) + " s";
        });
}
juce::AudioParameterFloatAttributes pctAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " %"; });
}
juce::AudioParameterFloatAttributes levelAttributes()
{
    // SPEC section 4: Level is -inf..+6 dB. -60 dB is the parameter
    // floor and is displayed (and treated) as -inf / mute.
    return juce::AudioParameterFloatAttributes().withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int)
        {
            if (v <= -59.5f) return juce::String ("-inf");
            return juce::String (v, 1) + " dB";
        });
}
juce::AudioParameterFloatAttributes panAttributes()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int)
        {
            if (std::abs (v) < 0.01f) return juce::String ("C");
            if (v < 0.0f) return "L" + juce::String ((int) std::lround (-v * 100.0f));
            return "R" + juce::String ((int) std::lround (v * 100.0f));
        });
}
} // namespace

const char* ReviDrumVAudioProcessor::voicePrefix (int voice)
{
    static const char* prefixes[keisoplug::numDrumVoices] = { "kick", "snare", "tomH", "tomM", "tomL", "hat",
                                                              "snare2", "rim", "cymbal" };   // v1.2.0, append-only
    return prefixes[juce::jlimit (0, keisoplug::numDrumVoices - 1, voice)];
}
const char* ReviDrumVAudioProcessor::voiceSuffix (int paramIndex)
{
    static const char* suffixes[numVoiceParams] = { "Pitch", "Bend", "Decay", "NoiseTone",
                                                    "NoiseMix", "Click", "Level", "Pan" };
    return suffixes[juce::jlimit (0, numVoiceParams - 1, paramIndex)];
}
juce::String ReviDrumVAudioProcessor::voiceDisplayName (int voice)
{
    static const char* names[keisoplug::numDrumVoices] = { "Kick", "Snare", "Tom High", "Tom Mid", "Tom Low", "Hi-Hat",
                                                           "Snare 2", "Rimshot", "Cymbal" };
    return names[juce::jlimit (0, keisoplug::numDrumVoices - 1, voice)];
}
int ReviDrumVAudioProcessor::voiceForNote (int noteNumber, int& articulation, int noteMap)
{
    articulation = keisoplug::artDefault;
    // Notes shared by both maps, including all v1.2.0 additions:
    // rimshot 37, the second snare on 40 (v1.1 had 40 as a snare
    // alternate; it is now the independent Snare 2 voice), the
    // semi-open hat on 44 and the cymbal on 49 / 51.
    switch (noteNumber)
    {
        case 35: case 36: return keisoplug::voiceKick;
        case 37: return keisoplug::voiceRim;
        case 38: return keisoplug::voiceSnare;
        case 40: return keisoplug::voiceSnare2;
        case 42: return keisoplug::voiceHat;
        case 44: articulation = keisoplug::artSemi; return keisoplug::voiceHat;
        case 46: articulation = keisoplug::artAlt;  return keisoplug::voiceHat;
        case 49: return keisoplug::voiceCymbal;
        case 51: articulation = keisoplug::artAlt;  return keisoplug::voiceCymbal;
        default: break;
    }
    if (noteMap == noteMapUJAM)
    {
        // UJAM map (SPEC 3.5, v1.1.0): like GM except the toms sit
        // on consecutive notes - Low 41, Mid 43, High 45. Notes
        // 47 / 48 / 50 trigger nothing in this map.
        switch (noteNumber)
        {
            case 45: return keisoplug::voiceTomHigh;
            case 43: return keisoplug::voiceTomMid;
            case 41: return keisoplug::voiceTomLow;
            default: return -1;
        }
    }
    // GM map (SPEC 3.5, v1.1.0): the toms have their main note
    // plus the usual GM alternate (floor/mid/high tom pairs).
    switch (noteNumber)
    {
        case 48: case 50: return keisoplug::voiceTomHigh;
        case 45: case 47: return keisoplug::voiceTomMid;
        case 41: case 43: return keisoplug::voiceTomLow;
        default: return -1;
    }
}

juce::Array<int> ReviDrumVAudioProcessor::notesForVoice (int voice, int noteMap)
{
    const bool ujam = noteMap == noteMapUJAM;
    switch (voice)
    {
        case keisoplug::voiceKick:    return { 35, 36 };
        case keisoplug::voiceSnare:   return { 38 };
        case keisoplug::voiceSnare2:  return { 40 };
        case keisoplug::voiceRim:     return { 37 };
        case keisoplug::voiceTomHigh: return ujam ? juce::Array<int> { 45 } : juce::Array<int> { 48, 50 };
        case keisoplug::voiceTomMid:  return ujam ? juce::Array<int> { 43 } : juce::Array<int> { 45, 47 };
        case keisoplug::voiceTomLow:  return ujam ? juce::Array<int> { 41 } : juce::Array<int> { 41, 43 };
        case keisoplug::voiceHat:     return { 42, 44, 46 };
        case keisoplug::voiceCymbal:  return { 49, 51 };
        default:                      return {};
    }
}

ReviDrumVAudioProcessor::ReviDrumVAudioProcessor()
 : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
   apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    bypassParameter = apvts.getRawParameterValue (bypassParameterID);
    masterParameter = apvts.getRawParameterValue (masterParameterID);
    velSensParameter = apvts.getRawParameterValue (velSensParameterID);
    presetParameter = apvts.getRawParameterValue (presetParameterID);
    noteMapParameter = apvts.getRawParameterValue (noteMapParameterID);
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
        for (int i = 0; i < numVoiceParams; ++i)
            voiceParameters[v][i] = apvts.getRawParameterValue (voiceParamID (v, i));
}
ReviDrumVAudioProcessor::~ReviDrumVAudioProcessor()
{
    cancelPendingUpdate();   // AsyncUpdater: no callback after destruction
}

juce::AudioProcessorValueTreeState::ParameterLayout ReviDrumVAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { bypassParameterID, 1 }, "Bypass", false));

    // Per-voice parameters (SPEC section 4). Pitch ranges differ per
    // voice; every other range is shared.
    static const float pitchMin[keisoplug::numDrumVoices] = { 25.0f, 80.0f, 60.0f, 45.0f, 35.0f, 80.0f,
                                                              80.0f, 100.0f, 150.0f };   // Snare 2 / Rim / Cymbal (v1.2.0)
    static const float pitchMax[keisoplug::numDrumVoices] = { 120.0f, 400.0f, 330.0f, 250.0f, 200.0f, 400.0f,
                                                              400.0f, 800.0f, 800.0f };
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
    {
        const auto& def = keisoplug::defaultVoiceParams (v);
        const auto name = voiceDisplayName (v);
        auto addParam = [&] (int idx, const juce::String& label, juce::NormalisableRange<float> range,
                             float defaultValue, juce::AudioParameterFloatAttributes attrs)
        {
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { voiceParamID (v, idx), 1 }, name + " " + label, range, defaultValue, attrs));
        };
        addParam (idxPitch, "Pitch", logRange (pitchMin[v], pitchMax[v], 0.1f), def.pitch, pitchAttributes());
        addParam (idxBend, "Bend", juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), def.bend,
                  juce::AudioParameterFloatAttributes().withLabel ("st")
                      .withStringFromValueFunction ([] (float val, int) { return juce::String (val, 1) + " st"; }));
        // v1.2.1: the Cymbal's Decay range extends to 4.0 s (its
        // default rose to 2.2 s - crash cymbals ring for seconds,
        // which the shared 1.5 s cap made impossible). This is a
        // deliberate, user-requested change: the normalised
        // mapping of this ONE parameter differs from v1.2.0, so
        // an old project's cymbal Decay reads back differently.
        addParam (idxDecay, "Decay", v == keisoplug::voiceCymbal ? logRange (0.03f, 4.00f, 0.001f)
                                                                 : logRange (0.03f, 1.50f, 0.001f),
                  def.decay, secAttributes());
        addParam (idxNoiseTone, "Noise Tone", logRange (400.0f, 12000.0f, 1.0f), def.noiseTone, hzAttributes());
        addParam (idxNoiseMix, "Noise/Tone", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), def.noiseMix * 100.0f, pctAttributes());
        addParam (idxClick, "Click", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), def.click * 100.0f, pctAttributes());
        addParam (idxLevel, "Level", juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), def.levelDb, levelAttributes());
        addParam (idxPan, "Pan", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), def.pan, panAttributes());
    }

    // Master (v1.3.0, user request): a pure final trim. It is
    // excluded from factory presets, user presets and A/B
    // snapshots (see captureParameterSnapshot). A follow-up in
    // the same v1.3.0 round changed it from a 0..100 % knob to
    // a ReviChip-style dB slider: -24..+12 dB in 0.1 dB steps,
    // default 0 dB, adjustable both ways. The kit loudness
    // differences the presets used to express via Master
    // (80 % / 85 %) now live in the per-voice Levels - see SPEC
    // section 14. DAW project state still stores/restores
    // Master normally (but see the unit-change compatibility
    // note in SPEC section 14: an old project's stored
    // normalised value maps onto this dB range).
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { masterParameterID, 1 }, "Master",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { velSensParameterID, 1 }, "Vel Sens",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 75.0f, pctAttributes()));

    // Factory preset selector. The editor reads these names back from
    // this parameter, so this list is the single source of truth.
    // v1.1.0: display names carry their MIDI program number as an
    // "NNN: " prefix (program change 0 selects "001: ...", etc.).
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { presetParameterID, 1 }, "Preset", juce::StringArray {
        "001: Prototype 2026", "002: Classic 81", "003: Deep Pew", "004: Tight Studio",
        "005: Big Ballad", "006: Electro Disco", "007: Loose & Dark", "008: All Noise",
        "009: Sub Kick", "010: Minimal Electro", "011: Timpani Toms", "012: Init Kit"
    }, 0));

    // Note Map (v1.1.0, append-only - added after every v1.0
    // parameter, no existing ID changed). A global setting: it is
    // persisted in the plugin state but deliberately EXCLUDED from
    // preset / snapshot application (see captureParameterSnapshot).
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { noteMapParameterID, 1 }, "Note Map",
        juce::StringArray { "GM", "UJAM" }, noteMapGM));
    return layout;
}

void ReviDrumVAudioProcessor::setParameterValue (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}
void ReviDrumVAudioProcessor::setParameterValue (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

// Snapshots cover EVERY parameter except the preset selector,
// the Note Map and (v1.3.0) Master, so the per-voice parameters
// are included automatically. The Note Map is a global setting
// (v1.1.0) and Master is a final trim the user sets by hand
// (v1.3.0, user request): factory presets, user presets and
// A/B switching must never change either, so both are excluded
// here at capture time AND skipped again at apply time (the
// apply-side skip also makes pre-v1.3.0 user presets / A/B
// slots that still contain a stored Master value harmless -
// it is simply ignored on load). DAW project state is separate
// and still stores/restores Master normally.
keisoplug::ParameterSnapshot ReviDrumVAudioProcessor::captureParameterSnapshot()
{
    keisoplug::ParameterSnapshot s; s.initialised = true;
    for (auto* p : getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
    { if (rp->paramID == presetParameterID || rp->paramID == noteMapParameterID || rp->paramID == masterParameterID) continue; s.values[rp->paramID] = rp->convertFrom0to1 (rp->getValue()); }
    return s;
}
void ReviDrumVAudioProcessor::applyParameterSnapshot (const keisoplug::ParameterSnapshot& s)
{
    if (! s.initialised) return;
    for (auto* p : getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
    { if (rp->paramID == noteMapParameterID || rp->paramID == masterParameterID) continue; auto it = s.values.find (rp->paramID); if (it != s.values.end()) rp->setValueNotifyingHost (rp->convertTo0to1 (it->second)); }
}
void ReviDrumVAudioProcessor::setActiveABSlot (int slot) { slot = juce::jlimit (0, 1, slot); if (slot == activeABSlot) return; auto cur = captureParameterSnapshot(); (activeABSlot == 0 ? abSlotA : abSlotB) = cur; activeABSlot = slot; auto& inc = (slot == 0 ? abSlotA : abSlotB); if (! inc.initialised) inc = cur; else applyParameterSnapshot (inc); }
void ReviDrumVAudioProcessor::copyABSlotAToB() { if (activeABSlot == 0 || ! abSlotA.initialised) abSlotA = captureParameterSnapshot(); abSlotB = abSlotA; }
bool ReviDrumVAudioProcessor::saveUserPreset (const juce::String& n) { return keisoplug::saveUserPreset (n, captureParameterSnapshot()); }
bool ReviDrumVAudioProcessor::loadUserPreset (const juce::String& n) { keisoplug::ParameterSnapshot s; if (! keisoplug::loadUserPreset (n, s)) return false; applyParameterSnapshot (s); return true; }

void ReviDrumVAudioProcessor::applyPresetIfChanged()
{
    const int p = (int) presetParameter->load();
    if (lastPreset < 0) { lastPreset = p; pendingPresetReapply.exchange (-1); return; }
    // v1.2.1: an explicit re-apply request for the current preset
    // (the editor's menu re-selection) applies it even though the
    // preset parameter value itself did not change. A request for
    // any other index is stale (the parameter moved on) and is
    // dropped; the normal change path below handles that case, so
    // a preset is still applied exactly once per change.
    const bool reapply = pendingPresetReapply.exchange (-1) == p;
    if (p == lastPreset && ! reapply) return;
    lastPreset = p;
    applyFactoryPreset (p);
}

// MIDI program change -> factory preset (v1.1.0). Threading route:
// processBlock (audio thread) ONLY writes the program number to
// the pendingProgram atomic and calls triggerAsyncUpdate(), which
// is documented as safe to call from any thread. The actual preset
// change happens here, on the message thread, by setting the
// preset CHOICE parameter with setValueNotifyingHost - exactly
// what the editor's preset menu does. The next processBlock then
// applies the values through the usual applyPresetIfChanged() /
// applyFactoryPreset() path, so a program change is
// indistinguishable from a menu selection (GUI selector, state
// and parameters all stay in sync). Programs 0..11 select factory
// presets 001..012; 12..127 are ignored. User presets have no
// program numbers. The Note Map is not touched.
void ReviDrumVAudioProcessor::applyPendingProgramChange()
{
    const int prog = pendingProgram.exchange (-1);
    if (prog < 0 || prog > 11)
        return;
    if (auto* p = apvts.getParameter (presetParameterID))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) prog));
}
void ReviDrumVAudioProcessor::handleAsyncUpdate()
{
    applyPendingProgramChange();
}

// =====================================================================
// Factory presets (SPEC section 5). A preset sets ALL voices plus
// Vel Sens (a whole kit) - but NOT Master (v1.3.0, user request:
// Master is a final trim that preset changes never touch). Built
// by starting from the SPEC section 4 defaults and overriding the
// fields each kit changes.
// v1.3.0 rebalance: presets used to carry Master 80 % (eight
// kits) or 85 % (004 / 006 / 009 / 010). That gain now lives in
// the per-voice Levels: the section 4 default Level is -1.9 dB
// (20*log10(0.80) = -1.94 dB, on the 0.1 dB grid), which covers
// the 80 % kits as-is. The four 85 % kits (20*log10(0.85) =
// -1.41 dB, i.e. -1.4 dB) call offsetKitLevels(k, +0.5f) right
// after defaultKit() to lift every voice from -1.9 to -1.4 dB;
// any explicit Level assignments after that call are final
// values. Voices muted at -60 dB stay muted (the offset helper
// skips them, and the explicit -60 assignments come after it).
// At Master 0 dB every kit therefore sounds as it did before
// (within the 0.04 dB rounding). Full table: SPEC section 14.
// v1.2.1 (user request): every preset's TOM decays were scaled
// to ~75 % of their v1.2.0 values (the factory decays felt too
// long); presets 001 / 009 / 010 / 012 take their tom decays
// from the section 4 defaults, which were shortened the same way
// (Tom High / Mid / Low 0.42 / 0.48 / 0.55 -> 0.35 / 0.40 / 0.45).
// No other preset value changed.
// v1.2.1 (user report): SNARE 2 was a near-copy of SNARE in
// every preset (in 003 / 005 / 007 / 008 within 5 Hz). The
// pairs were redesigned so each kit has a deliberate division
// of roles - SNARE is the main backbeat, SNARE 2 a contrasting
// second snare (usually higher, tighter, brighter and drier;
// 003 gets a deeper, fatter second snare instead). The two
// voices' DEFAULTS were also separated (Snare 2: 210/3/0.09/
// 6500/72/70 -> 235/2/0.075/7800/58/85), which covers presets
// 001 / 009 / 011 / 012. A regression test asserts the pairs
// can never silently re-duplicate. Cymbal decays were also
// lengthened towards the new 2.2 s default (crash-oriented
// kits 1.8-2.6 s; Tight Studio keeps a shorter 0.9 s).
// =====================================================================
namespace
{
struct KitPreset
{
    keisoplug::VoiceParams v[keisoplug::numDrumVoices];
    float velSens = 75.0f;   // no Master field since v1.3.0 (see above)
};
KitPreset defaultKit()
{
    KitPreset k;
    for (int i = 0; i < keisoplug::numDrumVoices; ++i) k.v[i] = keisoplug::defaultVoiceParams (i);
    return k;
}
// v1.3.0: shift every non-muted voice's Level by the same dB
// amount (used by the four ex-Master-85 % kits, +0.5 dB on top
// of the -1.9 dB default Level). Muted voices (-60 dB floor)
// are never offset, and the result is clamped to the Level
// parameter range (-60..+6 dB).
void offsetKitLevels (KitPreset& k, float offsetDb)
{
    for (auto& p : k.v)
        if (p.levelDb > -59.5f)
            p.levelDb = juce::jlimit (-60.0f, 6.0f, p.levelDb + offsetDb);
}
void setVoice (KitPreset& k, int voice, float pitch, float bend, float decay,
               float noiseTone, float noiseMixPct, float clickPct)
{
    auto& p = k.v[voice];
    p.pitch = pitch; p.bend = bend; p.decay = decay; p.noiseTone = noiseTone;
    p.noiseMix = noiseMixPct / 100.0f; p.click = clickPct / 100.0f;
}
const std::array<KitPreset, 12>& kitPresets()
{
    using namespace keisoplug;
    static const std::array<KitPreset, 12> presets = []
    {
        std::array<KitPreset, 12> all;
        // 1. Prototype 2026 - the section 4 defaults, unchanged
        // (v1.2.0: the three new voices also sit at their defaults).
        all[0] = defaultKit();
        // 2. Classic 81 - moderate bend (8 st toms), brighter snare.
        { auto k = defaultKit();
          setVoice (k, voiceKick, 55, 12, 0.28f, 2800, 12, 80);
          setVoice (k, voiceSnare, 190, 2, 0.13f, 7500, 65, 60);
          setVoice (k, voiceTomHigh, 175, 8, 0.30f, 3200, 20, 45); k.v[voiceTomHigh].pan = -0.30f;
          setVoice (k, voiceTomMid, 132, 8, 0.35f, 2800, 20, 45);
          setVoice (k, voiceTomLow, 98, 8, 0.39f, 2400, 20, 45);  k.v[voiceTomLow].pan = 0.30f;
          setVoice (k, voiceHat, 200, 0, 0.05f, 9500, 100, 25);
          setVoice (k, voiceSnare2, 240, 2, 0.095f, 8200, 55, 75); k.v[voiceSnare2].pan = 0.10f;
          setVoice (k, voiceRim, 330, 0, 0.05f, 5200, 45, 95);
          setVoice (k, voiceCymbal, 340, 2, 2.00f, 7500, 45, 55);
          all[1] = k; }
        // 3. Deep Pew - toms Bend 20-24 st, long decays.
        { auto k = defaultKit();
          setVoice (k, voiceKick, 50, 18, 0.35f, 2400, 15, 85);
          setVoice (k, voiceSnare, 180, 4, 0.12f, 6000, 70, 65);
          setVoice (k, voiceTomHigh, 180, 24, 0.53f, 3000, 25, 50); k.v[voiceTomHigh].pan = -0.35f;
          setVoice (k, voiceTomMid, 135, 22, 0.60f, 2600, 25, 50);
          setVoice (k, voiceTomLow, 100, 20, 0.68f, 2200, 25, 50);  k.v[voiceTomLow].pan = 0.35f;
          setVoice (k, voiceSnare2, 150, 5, 0.17f, 4800, 78, 55);
          setVoice (k, voiceRim, 300, 0, 0.06f, 4800, 50, 90);
          setVoice (k, voiceCymbal, 300, 3, 2.40f, 6000, 55, 50);
          all[2] = k; }
        // 4. Tight Studio - short decays, low click, bend 5 st.
        // (v1.3.0: was Master 85 % -> Levels -1.4 dB.)
        { auto k = defaultKit(); offsetKitLevels (k, 0.5f);
          setVoice (k, voiceKick, 60, 6, 0.15f, 3000, 10, 50);
          setVoice (k, voiceSnare, 200, 1, 0.07f, 7000, 60, 40);
          setVoice (k, voiceTomHigh, 170, 5, 0.15f, 3200, 15, 30); k.v[voiceTomHigh].pan = -0.20f;
          setVoice (k, voiceTomMid, 130, 5, 0.17f, 2800, 15, 30);
          setVoice (k, voiceTomLow, 95, 5, 0.19f, 2400, 15, 30);  k.v[voiceTomLow].pan = 0.20f;
          setVoice (k, voiceHat, 200, 0, 0.04f, 9000, 100, 20);
          setVoice (k, voiceSnare2, 255, 1, 0.05f, 8600, 48, 70);
          setVoice (k, voiceRim, 340, 0, 0.04f, 5500, 40, 80);
          setVoice (k, voiceCymbal, 360, 1, 0.90f, 8000, 40, 40);
          all[3] = k; }
        // 5. Big Ballad - low tunings, long tom decays, soft click, wide pans.
        { auto k = defaultKit();
          setVoice (k, voiceKick, 42, 14, 0.45f, 2000, 18, 60);
          setVoice (k, voiceSnare, 170, 3, 0.18f, 5500, 75, 50);
          setVoice (k, voiceTomHigh, 150, 10, 0.60f, 2600, 25, 40); k.v[voiceTomHigh].pan = -0.50f;
          setVoice (k, voiceTomMid, 112, 10, 0.68f, 2300, 25, 40);  k.v[voiceTomMid].pan = -0.15f;
          setVoice (k, voiceTomLow, 82, 10, 0.75f, 2000, 25, 40);   k.v[voiceTomLow].pan = 0.45f;
          setVoice (k, voiceHat, 200, 0, 0.06f, 9000, 100, 30);
          setVoice (k, voiceSnare2, 205, 2, 0.12f, 6800, 62, 65); k.v[voiceSnare2].pan = -0.10f;
          setVoice (k, voiceRim, 310, 0, 0.06f, 4500, 50, 85);
          setVoice (k, voiceCymbal, 310, 2, 2.60f, 6500, 50, 45);  k.v[voiceCymbal].pan = 0.15f;
          all[4] = k; }
        // 6. Electro Disco - high kick, short snare, hat forward
        // (hat +3 dB over the kit base; v1.3.0: was Master 85 %,
        // so the base is -1.4 dB and the hat lands at +1.6 dB).
        { auto k = defaultKit(); offsetKitLevels (k, 0.5f);
          setVoice (k, voiceKick, 70, 10, 0.22f, 3200, 10, 95);
          setVoice (k, voiceSnare, 210, 2, 0.09f, 8000, 68, 75);
          setVoice (k, voiceTomHigh, 175, 9, 0.26f, 3000, 20, 50);
          setVoice (k, voiceTomMid, 132, 9, 0.30f, 2600, 20, 50);
          setVoice (k, voiceTomLow, 98, 9, 0.34f, 2200, 20, 50);
          setVoice (k, voiceHat, 200, 0, 0.045f, 9500, 100, 35); k.v[voiceHat].levelDb = 1.6f;   // +3.0 dB pre-v1.3.0
          setVoice (k, voiceSnare2, 265, 2, 0.06f, 9200, 52, 90);
          setVoice (k, voiceRim, 350, 0, 0.045f, 5800, 42, 100);
          setVoice (k, voiceCymbal, 370, 2, 1.80f, 8500, 42, 60);
          all[5] = k; }
        // 7. Loose & Dark - Noise Tone halved, long kick, bend 10 st.
        { auto k = defaultKit();
          setVoice (k, voiceKick, 48, 10, 0.50f, 1250, 15, 70);
          setVoice (k, voiceSnare, 185, 3, 0.16f, 3250, 72, 55);
          setVoice (k, voiceTomHigh, 165, 10, 0.45f, 1500, 22, 40);
          setVoice (k, voiceTomMid, 124, 10, 0.53f, 1300, 22, 40);
          setVoice (k, voiceTomLow, 92, 10, 0.60f, 1100, 22, 40);
          setVoice (k, voiceHat, 200, 0, 0.05f, 4500, 100, 25);
          setVoice (k, voiceSnare2, 225, 3, 0.11f, 4600, 60, 70);
          setVoice (k, voiceRim, 300, 0, 0.06f, 2600, 48, 80);
          setVoice (k, voiceCymbal, 290, 2, 2.30f, 3800, 55, 40);
          all[6] = k; }
        // 8. All Noise - Noise/Tone 90 %+ on toms and snare.
        { auto k = defaultKit();
          setVoice (k, voiceKick, 48, 12, 0.30f, 2500, 60, 40);
          setVoice (k, voiceSnare, 185, 3, 0.14f, 6500, 95, 40);
          setVoice (k, voiceTomHigh, 165, 8, 0.32f, 3000, 92, 40);
          setVoice (k, voiceTomMid, 124, 8, 0.36f, 2600, 92, 40);
          setVoice (k, voiceTomLow, 92, 8, 0.41f, 2200, 90, 40);
          setVoice (k, voiceSnare2, 240, 2, 0.10f, 7800, 88, 60);
          setVoice (k, voiceRim, 320, 0, 0.07f, 6000, 90, 50);
          setVoice (k, voiceCymbal, 330, 2, 2.20f, 7000, 92, 35);
          all[7] = k; }
        // 9. Sub Kick - kick 36 Hz / Bend 20 st, toms low in the mix.
        // (v1.3.0: was Master 85 %; Levels below are the old
        // values -1.4 dB, the kick sits at the -1.4 dB base.)
        { auto k = defaultKit(); offsetKitLevels (k, 0.5f);
          setVoice (k, voiceKick, 36, 20, 0.50f, 1800, 20, 80);
          k.v[voiceSnare].levelDb = -7.4f;    // -6.0 pre-v1.3.0
          k.v[voiceTomHigh].levelDb = -13.4f; // -12.0
          k.v[voiceTomMid].levelDb = -13.4f;
          k.v[voiceTomLow].levelDb = -13.4f;
          k.v[voiceHat].levelDb = -7.4f;
          k.v[voiceSnare2].levelDb = -7.4f;
          k.v[voiceRim].levelDb = -10.4f;     // -9.0
          k.v[voiceCymbal].levelDb = -10.4f;
          all[8] = k; }
        // 10. Minimal Electro - kick / snare / hat only, the rest muted.
        // (v1.3.0: was Master 85 % -> sounding voices at -1.4 dB;
        // the muted voices stay at -60 dB, un-offset.)
        { auto k = defaultKit(); offsetKitLevels (k, 0.5f);
          setVoice (k, voiceKick, 65, 12, 0.25f, 2800, 12, 90);
          setVoice (k, voiceSnare, 195, 2, 0.10f, 7200, 70, 70);
          k.v[voiceTomHigh].levelDb = -60.0f;
          k.v[voiceTomMid].levelDb = -60.0f;
          k.v[voiceTomLow].levelDb = -60.0f;
          setVoice (k, voiceSnare2, 240, 2, 0.07f, 8000, 58, 85); k.v[voiceSnare2].levelDb = -60.0f;
          k.v[voiceRim].levelDb = -60.0f;
          k.v[voiceCymbal].levelDb = -60.0f;
          all[9] = k; }
        // 11. Timpani Toms - tom bend 2 st, long decays, low noise.
        { auto k = defaultKit();
          setVoice (k, voiceKick, 45, 8, 0.35f, 2000, 10, 60);
          setVoice (k, voiceTomHigh, 196, 2, 0.68f, 1800, 8, 35); k.v[voiceTomHigh].pan = -0.30f;
          setVoice (k, voiceTomMid, 147, 2, 0.75f, 1600, 8, 35);
          setVoice (k, voiceTomLow, 110, 2, 0.83f, 1400, 8, 35);  k.v[voiceTomLow].pan = 0.30f;
          // v1.3.0: was Master 80 %, so these are the old
          // -9.0 dB values with the -1.9 dB offset applied
          // (kick / toms already sit at the -1.9 dB default).
          k.v[voiceSnare].levelDb = -10.9f;
          k.v[voiceHat].levelDb = -10.9f;
          k.v[voiceSnare2].levelDb = -10.9f;
          k.v[voiceRim].levelDb = -10.9f;
          k.v[voiceCymbal].levelDb = -10.9f;
          all[10] = k; }
        // 12. Init Kit - section 4 defaults with Bend 6 st, Click 40 %.
        { auto k = defaultKit();
          for (int i = 0; i < numDrumVoices; ++i) { k.v[i].bend = 6.0f; k.v[i].click = 0.40f; }
          k.v[voiceHat].bend = 0.0f;   // hat Bend is unused; keep it at 0
          k.v[voiceRim].bend = 0.0f;   // rimshot has no pitch fall
          k.v[voiceCymbal].bend = 2.0f;   // cymbal keeps only its slight drift
          all[11] = k; }
        return all;
    }();
    return presets;
}
} // namespace

void ReviDrumVAudioProcessor::applyFactoryPreset (int index)
{
    const auto& pr = kitPresets()[(size_t) juce::jlimit (0, 11, index)];
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
    {
        setParameterValue (voiceParamID (v, idxPitch), pr.v[v].pitch);
        setParameterValue (voiceParamID (v, idxBend), pr.v[v].bend);
        setParameterValue (voiceParamID (v, idxDecay), pr.v[v].decay);
        setParameterValue (voiceParamID (v, idxNoiseTone), pr.v[v].noiseTone);
        setParameterValue (voiceParamID (v, idxNoiseMix), pr.v[v].noiseMix * 100.0f);
        setParameterValue (voiceParamID (v, idxClick), pr.v[v].click * 100.0f);
        setParameterValue (voiceParamID (v, idxLevel), pr.v[v].levelDb);
        setParameterValue (voiceParamID (v, idxPan), pr.v[v].pan);
    }
    // Master is deliberately NOT set here (v1.3.0): factory
    // presets never touch it.
    setParameterValue (velSensParameterID, pr.velSens);
    presetJustApplied = true;
}

void ReviDrumVAudioProcessor::pushParametersToDSP()
{
    for (int v = 0; v < keisoplug::numDrumVoices; ++v)
    {
        keisoplug::VoiceParams p;
        p.pitch     = voiceParameters[v][idxPitch]->load();
        p.bend      = voiceParameters[v][idxBend]->load();
        p.decay     = voiceParameters[v][idxDecay]->load();
        p.noiseTone = voiceParameters[v][idxNoiseTone]->load();
        p.noiseMix  = voiceParameters[v][idxNoiseMix]->load() / 100.0f;
        p.click     = voiceParameters[v][idxClick]->load() / 100.0f;
        p.levelDb   = voiceParameters[v][idxLevel]->load();
        p.pan       = voiceParameters[v][idxPan]->load();
        dsp.setVoiceParams (v, p);
    }
    dsp.setMasterDb (masterParameter->load());
    dsp.setVelSens (velSensParameter->load() / 100.0f);
}

void ReviDrumVAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    currentSampleRate = sr;
    dsp.prepare (sr, samplesPerBlock);
    smoothedBypassGain.reset (sr, 0.04);
    smoothedBypassGain.setCurrentAndTargetValue (bypassParameter->load() > 0.5f ? 0.0f : 1.0f);
    lastPreset = -1;
    setLatencySamples (dsp.getLatencySamples());
}
void ReviDrumVAudioProcessor::releaseResources() {}
bool ReviDrumVAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ReviDrumVAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    applyPresetIfChanged();
    pushParametersToDSP();
    if (presetJustApplied) { dsp.snapParameters(); presetJustApplied = false; }
    if (panicRequested.exchange (false))
        dsp.panic();

    // GUI preview (v1.2.0): consumed at block start (not
    // sample-accurate within the block - the request comes from a
    // mouse click, so block granularity is inaudible). Velocity
    // 0.85, default articulation. Not MIDI: nothing is recorded
    // and no parameter or preset state changes.
    if (const int preview = pendingPreview.exchange (-1); preview >= 0)
        dsp.triggerWithArticulation (preview, 0.85f, keisoplug::artDefault);

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    smoothedBypassGain.setTargetValue (bypassParameter->load() > 0.5f ? 0.0f : 1.0f);
    const int noteMap = (int) noteMapParameter->load();

    int pos = 0;
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        const int at = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (at > pos) { dsp.processRange (buffer, pos, at - pos); pos = at; }

        if (msg.isNoteOn())
        {
            int articulation = keisoplug::artDefault;
            const int voice = voiceForNote (msg.getNoteNumber(), articulation, noteMap);
            if (voice >= 0)
                dsp.triggerWithArticulation (voice, msg.getFloatVelocity(), articulation);
        }
        else if (msg.isProgramChange())
        {
            // Audio thread: record only. The preset is applied on
            // the message thread (applyPendingProgramChange).
            pendingProgram.store (msg.getProgramChangeNumber());
            triggerAsyncUpdate();
        }
        else if (msg.isController()
                 && (msg.getControllerNumber() == 120 || msg.getControllerNumber() == 123))
        {
            dsp.panic();   // all sound off / all notes off
        }
        // Note-offs are ignored: one-shot voices (SPEC 3.5).
    }
    dsp.processRange (buffer, pos, numSamples - pos);

    // Bypass crossfade (~40 ms, smoothed above). The DSP ran either
    // way, so voices keep decaying while bypassed (SPEC section 3).
    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getWritePointer (1);
    for (int n = 0; n < numSamples; ++n)
    {
        const float g = smoothedBypassGain.getNextValue();
        outL[n] *= g;
        outR[n] *= g;
    }
}
juce::AudioProcessorEditor* ReviDrumVAudioProcessor::createEditor() { return new ReviDrumVAudioProcessorEditor (*this); }
void ReviDrumVAudioProcessor::getStateInformation (juce::MemoryBlock& dest) { if (auto state = apvts.copyState(); state.isValid()) { juce::ValueTree ab ("ABState"); ab.setProperty ("activeSlot", activeABSlot, nullptr); ab.setProperty ("slotA", keisoplug::snapshotToJSONString (abSlotA), nullptr); ab.setProperty ("slotB", keisoplug::snapshotToJSONString (abSlotB), nullptr); state.addChild (ab, -1, nullptr); std::unique_ptr<juce::XmlElement> xml (state.createXml()); copyXmlToBinary (*xml, dest); } }
void ReviDrumVAudioProcessor::setStateInformation (const void* data, int size) { std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size)); if (xml != nullptr && xml->hasTagName (apvts.state.getType())) { auto tree = juce::ValueTree::fromXml (*xml); auto ab = tree.getChildWithName ("ABState"); abSlotA = {}; abSlotB = {}; activeABSlot = 0; if (ab.isValid()) { abSlotA = keisoplug::snapshotFromJSONString (ab.getProperty ("slotA", "").toString()); abSlotB = keisoplug::snapshotFromJSONString (ab.getProperty ("slotB", "").toString()); activeABSlot = juce::jlimit (0, 1, (int) ab.getProperty ("activeSlot", 0)); } apvts.replaceState (tree); lastPreset = -1; } }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ReviDrumVAudioProcessor(); }
