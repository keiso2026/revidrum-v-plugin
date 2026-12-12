#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>

// =====================================================================
// ReviDrum V - drum voice engine (SPEC sections 2-3).
//
// Nine voices (v1.2.0 added Snare 2, Rimshot and Cymbal to the
// original six) share one analog-style module model, written from
// the SDS-V documentation and the offline prototype in
// ~/workspace/simmons-prototype/ (no third-party code, no samples).
// The cymbal is the exception: it uses a metallic partial-cluster
// engine instead of the single VCO (see renderCymbal).
//   Tone  : variable-triangle VCO (v1.2.0 hardware character:
//           the hardware oscillator is a triangle, not a sine),
//           through gentle velocity-dependent soft clipping and
//           a fixed 6.5 kHz one-pole lowpass (op-amp bandwidth
//           limit). Pitch starts Bend semitones high and falls
//           exponentially to the settled Pitch, tau = 0.55 x
//           Decay (SPEC 3.1, decision 4), plus the trigger
//           circuit's ~19 ms attack pulse. On the snare card the
//           voice's own noise FM-modulates the tone and the
//           noise cutoff (depth ~50 % on hard hits).
//   Noise : deterministic white noise through two cascaded 2-pole
//           lowpass sections (SSM2044-style 4-pole approximation);
//           the cutoff starts at Noise Tone x velocity brightness
//           and sweeps down as the amp envelope falls (SPEC 3.2).
//           The hat uses the same sections as highpasses instead.
//   Click : 3 ms highpassed-noise burst at the attack (SPEC 2).
//
// Amp envelope shape: the SPEC's own tests (section 9) require BOTH
// "time to -40 dB == Decay knob (+/-15 %)" AND "below -80 dBFS 2 s
// after the trigger at maximum Decay (1.5 s)". A pure exponential
// with tau = Decay (the offline prototype's exp(-t/Decay)^1.6)
// cannot satisfy both at once (it reaches -40 dB only at
// 2.88 x Decay and only -53 dB at 2 s for Decay = 1.5 s). The amp
// envelope is therefore shaped as exp(-ln(100) x (t/Decay)^2.5):
// exactly -40 dB at t = Decay, and -82 dB at t = 2 s for
// Decay = 1.5 s. The noise branch envelope uses the same family
// with the per-type decay ratio of SPEC 3.3, and the amp envelope
// multiplies the whole voice, so the silence bound holds for
// every voice. See PROGRESS.md for the measured verification.
// =====================================================================
namespace keisoplug
{

enum DrumVoice
{
    voiceKick = 0,
    voiceSnare,
    voiceTomHigh,
    voiceTomMid,
    voiceTomLow,
    voiceHat,
    // v1.2.0, append-only (existing indices unchanged):
    voiceSnare2,
    voiceRim,
    voiceCymbal,
    numDrumVoices
};

// Articulation selector for the multi-articulation voices
// (v1.2.0). Hat: artDefault = Closed, artAlt = Open, artSemi =
// Semi-open. Cymbal: artDefault = Crash, artAlt = Ride. All other
// voices ignore it. (The legacy bool trigger() maps false ->
// artDefault, true -> artAlt, so the hat's open flag still works.)
enum Articulation
{
    artDefault = 0,
    artAlt = 1,
    artSemi = 2
};

// One voice's knob set (plain values, as in SPEC section 4).
// noiseMix / click are 0..1 here (the parameters are 0..100 %).
struct VoiceParams
{
    float pitch     = 92.0f;    // Hz, settled pitch
    float bend      = 12.0f;    // semitones, downward
    float decay     = 0.55f;    // seconds to -40 dB
    float noiseTone = 2200.0f;  // Hz
    float noiseMix  = 0.22f;    // 0 = tone only, 1 = noise only
    float click     = 0.5f;     // 0..1
    float levelDb   = 0.0f;     // -60 (shown as -inf) .. +6 dB
    float pan       = 0.0f;     // -1..1
};

// SPEC section 4 defaults (== factory preset 1 "Prototype 2026" and
// the offline prototype's values). The hat's Pitch/Bend exist as
// parameters but are unused by the engine (SPEC section 4).
// v1.3.0 (user request): Master is no longer part of any preset
// and is a dB slider defaulting to 0 dB as a pure final trim. The old
// default Master of 80 % (-1.94 dB) is therefore baked into
// every voice's default Level below (0.0 -> -1.9 dB, rounded to
// the Level parameter's 0.1 dB grid), so the default kit sounds
// the same at Master 0 dB as it did at Master 80 %. See SPEC
// section 14 for the full rebalance table.
inline const VoiceParams& defaultVoiceParams (int voice)
{
    static const VoiceParams table[numDrumVoices] = {
        {  48.0f, 16.0f, 0.30f, 2500.0f, 0.15f, 0.90f, -1.9f,  0.00f },  // Kick
        { 185.0f,  3.0f, 0.11f, 6500.0f, 0.72f, 0.70f, -1.9f,  0.00f },  // Snare
        { 165.0f, 12.0f, 0.35f, 3000.0f, 0.22f, 0.50f, -1.9f, -0.25f },  // Tom High (Decay 0.42 -> 0.35 in v1.2.1)
        { 124.0f, 12.0f, 0.40f, 2600.0f, 0.22f, 0.50f, -1.9f,  0.00f },  // Tom Mid  (Decay 0.48 -> 0.40 in v1.2.1)
        {  92.0f, 12.0f, 0.45f, 2200.0f, 0.22f, 0.50f, -1.9f,  0.25f },  // Tom Low  (Decay 0.55 -> 0.45 in v1.2.1)
        { 200.0f,  0.0f, 0.05f, 9000.0f, 1.00f, 0.30f, -1.9f,  0.00f },  // Hi-Hat
        // v1.2.0 voices:
        { 235.0f,  2.0f, 0.075f, 7800.0f, 0.58f, 0.85f, -1.9f,  0.00f },  // Snare 2 (v1.2.1: clearly distinct from Snare - higher crack, tighter, brighter, drier; was 210/3/0.09/6500/72/70 in v1.2.0, a near-copy of Snare)
        { 320.0f,  0.0f, 0.05f, 5000.0f, 0.45f, 1.00f, -1.9f,  0.00f },  // Rimshot (short, click-heavy)
        { 330.0f,  2.0f, 2.20f, 7000.0f, 0.50f, 0.60f, -1.9f,  0.00f },  // Cymbal (partial-cluster base 330 Hz; Decay 1.20 -> 2.20 in v1.2.1 - crashes ring for seconds)
    };
    return table[juce::jlimit (0, numDrumVoices - 1, voice)];
}

// Per-type noise-decay ratio (SPEC 3.3): the noise branch's decay
// relative to the tone's. Snare noise outlives its tone.
inline float noiseDecayRatio (int voice)
{
    return (voice == voiceSnare || voice == voiceSnare2) ? 1.6f : 0.7f;
}

// Snare-card voices (v1.2.0): Snare and Snare 2 get the snare
// card's resonant, unswept, noise-modulated filter/tone
// treatment. The Rimshot deliberately does NOT - it keeps the
// plain module character (swept plain lowpass, no modulation),
// so it stays clean and short.
inline bool isSnareCard (int voice)
{
    return voice == voiceSnare || voice == voiceSnare2;
}

// Attack pulse depth in semitones at velocity 1.0 (v1.2.0): the
// trigger circuit's short pitch pulse (up to +3 octaves on the
// hardware; tau ~6 ms, gone by ~19 ms). Snare family / rim sit
// at the top for the stick snap; kick and toms lower; the hat
// (noise only) and the cymbal (its own engine) have none.
inline float attackPulseDepth (int voice)
{
    switch (voice)
    {
        case voiceSnare: case voiceSnare2: case voiceRim: return 36.0f;
        case voiceKick: case voiceTomHigh: case voiceTomMid: case voiceTomLow: return 24.0f;
        default: return 0.0f;
    }
}

// Open hat decay multiplier. v1.2.0 used x 12 (SPEC section 4's
// table value "0.05 C / 0.60 O" won over the section text's
// "x 8"). v1.2.1 (user request, 2026-12-10): the factory decay
// times felt too long overall, so the open hat is shortened to
// x 8 - 0.40 s at the default 0.05 s knob. The knob values
// themselves are unchanged, so Closed / Semi are unaffected.
inline constexpr float hatOpenDecayMultiplier = 8.0f;

// Semi-open hat (v1.2.0, note 44): decay multiplier between Closed
// (x 1) and Open (x 8 since v1.2.1) - the knob value x 4
// (default 0.05 s -> 0.20 s semi-open, 0.40 s open).
inline constexpr float hatSemiDecayMultiplier = 4.0f;

// Cymbal articulations (v1.2.0). Crash and Ride share one voice
// and differ in PITCH as well as decay (user request): Crash is
// lower and longer, Ride is higher and shorter, both relative to
// the knob values.
inline constexpr float cymbalCrashPitchRatio = 0.80f;
inline constexpr float cymbalCrashDecayRatio = 1.00f;
inline constexpr float cymbalRidePitchRatio  = 1.30f;
inline constexpr float cymbalRideDecayRatio  = 0.65f;
// Cymbal partial cluster (v1.2.1 engine - replaces the v1.2.0
// six-partial cluster, which read as a generic metal hit rather
// than a cymbal). 28 inharmonic partials are log-spread from the
// base frequency up to ~22x with a deterministic scatter
// (fixed-seed LCG: the table is identical on every run and
// platform, there is no runtime randomness in the ratios).
// Higher partials are quieter and decay faster; the low cluster
// sustains. Five partials get a near-twin a fraction of a
// percent away with matched decay: their interference beating
// (a few Hz) is the cymbal's shimmer - it comes from the
// partial structure itself, not from any LFO. Amplitudes are
// normalised so the cluster sums to ~3.2 (the v1.2.0 cluster's
// sum), keeping the voice's overall level comparable.
inline constexpr int cymbalNumPartials = 28;
struct CymbalPartial { float ratio, amp, decayRatio; };
inline const CymbalPartial* cymbalPartialTable()
{
    static const auto table = []
    {
        std::array<CymbalPartial, cymbalNumPartials> t {};
        juce::uint32 seed = 0x2545F491u;
        auto frand = [&seed]
        {
            seed = seed * 1664525u + 1013904223u;
            return (float) ((seed >> 9) & 0x7FFFFFu) / 8388608.0f;
        };
        for (int i = 0; i < cymbalNumPartials; ++i)
        {
            const float f = (float) i / (float) (cymbalNumPartials - 1);
            float ratio = std::exp (std::log (22.0f) * std::pow (f, 1.12f));
            ratio *= 0.97f + 0.06f * frand();
            if (i == 0) ratio = 1.0f;
            float amp = 1.0f / (1.0f + 0.85f * std::log2 (ratio));
            amp *= 0.82f + 0.36f * frand();
            const float dr = 1.12f * std::pow (ratio, -0.52f) * (0.85f + 0.30f * frand());
            t[(size_t) i] = { ratio, amp, juce::jlimit (0.06f, 1.0f, dr) };
        }
        t[0].decayRatio = 1.0f;
        // Beating pairs: slots 5 / 10 / 15 / 20 / 25 become
        // near-twins of the partial just below them.
        for (int dst : { 5, 10, 15, 20, 25 })
        {
            const auto src = t[(size_t) (dst - 1)];
            t[(size_t) dst] = { src.ratio * (1.004f + 0.009f * frand()), src.amp * 0.85f, src.decayRatio };
        }
        float sumAmp = 0.0f;
        for (const auto& p : t) sumAmp += p.amp;
        const float norm = 3.2f / sumAmp;
        for (auto& p : t) p.amp *= norm;
        return t;
    }();
    return table.data();
}

class PluginDSP
{
public:
    // The activity levels live behind a unique_ptr so the engine
    // stays movable (std::atomic is not); the test harness moves
    // engines out of a factory function.
    PluginDSP() : activity (new std::atomic<float>[numDrumVoices])
    {
        for (int i = 0; i < numDrumVoices; ++i)
            activity[(size_t) i].store (0.0f);
    }

    void prepare (double newSampleRate, int /*maxBlockSize*/)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        for (auto& v : voices)
        {
            juce::dsp::ProcessSpec spec { sampleRate, 4096, 1 };
            v.lp1.prepare (spec);
            v.lp2.prepare (spec);
        }
        reset();
    }

    void reset()
    {
        for (int i = 0; i < numDrumVoices; ++i)
        {
            auto& v = voices[i];
            v.target = defaultVoiceParams (i);
            v.current = v.target;
            v.active = false;
            v.phase = 0.0;
            v.timeSec = 0.0;
            v.triggerCount = 0;
            v.fadeLeft = 0;
            v.lastMono = 0.0f;
            v.toneLpState = 0.0f;
            v.modPrev = 0.0f;
            v.modLpState = 0.0f;
            v.lp1.reset();
            v.lp2.reset();
            activity[(size_t) i].store (0.0f);
        }
        panicFadeLeft = 0;
        masterCurrent = masterTarget;
    }

    // --- Parameters -------------------------------------------------
    // Targets are pushed by the processor once per block; the
    // "current" values glide toward them with a ~5 ms time constant
    // so turning a knob while a voice sounds cannot click. A trigger
    // captures the current values (the hit is made from the knob
    // positions at hit time). Level / Pan act live (mixer-style).
    void setVoiceParams (int voice, const VoiceParams& params)
    {
        voices[juce::jlimit (0, numDrumVoices - 1, voice)].target = params;
    }

    const VoiceParams& getVoiceParams (int voice) const
    {
        return voices[juce::jlimit (0, numDrumVoices - 1, voice)].target;
    }

    // Make the current values jump to the targets (used after a
    // factory preset change and by the tests).
    void snapParameters()
    {
        for (auto& v : voices)
            v.current = v.target;
        masterCurrent = masterTarget;
    }

    // Master is a dB trim (v1.3.0 follow-up, mirroring
    // ReviChip 77): -24..+12 dB, default 0 dB. The smoothed
    // value below remains the linear gain.
    void setMasterDb (float masterDb)
    {
        masterTarget = (float) std::pow (10.0, (double) juce::jlimit (-24.0f, 12.0f, masterDb) / 20.0);
    }
    void setVelSens (float sens01)   { velSens = juce::jlimit (0.0f, 1.0f, sens01); }

    // Test hooks (v1.2.0): let the DSP tests render with the
    // trigger attack pulse / the snare noise modulation disabled
    // for comparison. Not user controls; the plugin never
    // changes them.
    bool attackPulseEnabled = true;
    bool snareModEnabled = true;

    // Vel Sens curve (SPEC 3.4): sens 0 -> vel^2 (only hard hits
    // count), 0.5 -> linear, 1 -> every hit full. Default 0.75.
    static float shapeVelocity (float velocity, float sens01)
    {
        velocity = juce::jlimit (0.0f, 1.0f, velocity);
        if (velocity <= 0.0f) return 0.0f;
        return std::pow (velocity, 2.0f - 2.0f * juce::jlimit (0.0f, 1.0f, sens01));
    }

    // --- Playing ----------------------------------------------------
    // Legacy entry point (v1.0/v1.1 callers and tests): the bool is
    // the hat's open flag; it maps to artAlt.
    void trigger (int voiceIndex, float velocity, bool openHat)
    {
        triggerWithArticulation (voiceIndex, velocity, openHat ? artAlt : artDefault);
    }

    void triggerWithArticulation (int voiceIndex, float velocity, int articulation)
    {
        auto& v = voices[juce::jlimit (0, numDrumVoices - 1, voiceIndex)];
        const float shaped = shapeVelocity (velocity, velSens);

        // Retrigger while decaying: crossfade ~1 ms from the last
        // output sample to the new hit (no head click), and do NOT
        // reset the oscillator phase (standing rule). Because each
        // articulation lives on the SAME voice, a new articulation
        // also chokes the previous one (hat closed/semi/open and
        // cymbal crash/ride alike).
        v.fadeFrom = v.lastMono;
        v.fadeLeft = v.active ? (int) std::lround (0.001 * sampleRate) : 0;

        v.capPitch     = v.current.pitch;
        v.capBend      = v.current.bend;
        v.capDecay     = v.current.decay;
        v.capNoiseTone = v.current.noiseTone;
        v.capNoiseMix  = v.current.noiseMix;
        v.capClick     = v.current.click;
        v.articulation = articulation;

        // Effective pitch / decay for this hit (v1.2.0): the hat's
        // articulations scale the decay, the cymbal's scale both.
        float pitchMul = 1.0f, decayMul = 1.0f;
        if (voiceIndex == voiceHat)
        {
            decayMul = articulation == artAlt  ? hatOpenDecayMultiplier
                     : articulation == artSemi ? hatSemiDecayMultiplier : 1.0f;
        }
        else if (voiceIndex == voiceCymbal)
        {
            if (articulation == artAlt) { pitchMul = cymbalRidePitchRatio;  decayMul = cymbalRideDecayRatio; }
            else                        { pitchMul = cymbalCrashPitchRatio; decayMul = cymbalCrashDecayRatio; }
        }
        v.capPitchEff = v.capPitch * pitchMul;
        v.capDecayEff = v.capDecay * decayMul;

        // Cymbal hit setup (v1.2.1 engine): per-partial values are
        // precomputed here so the render loop stays simple.
        if (voiceIndex == voiceCymbal)
        {
            const auto* table = cymbalPartialTable();
            const bool ride = articulation == artAlt;
            // Velocity brightness: soft hits tilt the cluster
            // darker (high partials pulled down exponentially).
            const float tilt = 0.38f * (1.0f - shaped);
            for (int i = 0; i < cymbalNumPartials; ++i)
            {
                float amp = table[i].amp * std::exp (-(table[i].ratio - 1.0f) * tilt);
                float decayRatio = table[i].decayRatio;
                // Ride ping: the three lowest partials - the
                // defined "ping" cluster around the base - are
                // emphasised and ring a little longer. The Crash
                // instead lets the whole cluster erupt at once.
                if (ride && i < 3) { amp *= 1.6f; decayRatio = juce::jmin (1.15f, decayRatio * 1.25f); }
                v.cymRatio[i] = table[i].ratio;
                v.cymAmp[i] = amp;
                v.cymInvDecay[i] = 1.0f / std::max (0.01f, v.capDecayEff * decayRatio);
            }
            // Wash setup: Noise Tone is the highpass cutoff,
            // scaled by velocity (soft hits are darker); a
            // one-pole lowpass at 2x the cutoff band-shapes the
            // top; the Ride's wash level sits below the Crash's.
            v.cymWashCutoff = juce::jlimit (800.0f, 16000.0f, v.capNoiseTone * (0.55f + 0.45f * shaped));
            v.cymWashLpAlpha = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi
                                        * (double) juce::jlimit (1000.0f, 16000.0f, v.cymWashCutoff * 2.0f) / sampleRate));
            v.cymWashLevel = ride ? 0.55f : 1.0f;
            v.cymWashLpState = 0.0f;
        }

        // Hardware character (v1.2.0): the attack pulse depth is
        // fixed per voice type and scaled by the shaped velocity
        // at render time; the snare modulation depth is ~50 % on
        // hard hits and near zero on soft hits (shaped^2 curve).
        v.capVelShaped = shaped;
        v.capAttackDepth = attackPulseEnabled ? attackPulseDepth (voiceIndex) : 0.0f;
        v.capModDepth = (isSnareCard (voiceIndex) && snareModEnabled) ? shaped * shaped : 0.0f;
        v.modPrev = 0.0f;

        // Velocity behaviour (SPEC 3.4): level ^1.2 for every voice;
        // bend depth and noise brightness scale with velocity on
        // Kick / Toms (the hardware behaviour). Snare and Hat keep
        // fixed bend / brightness.
        v.velLevel = std::pow (shaped, 1.2f);
        const bool velSensitive = voiceIndex == voiceKick || voiceIndex == voiceTomHigh
                               || voiceIndex == voiceTomMid || voiceIndex == voiceTomLow;
        v.velBendScale = velSensitive ? 0.35f + 0.65f * shaped : 1.0f;
        v.velBright    = velSensitive ? 0.50f + 0.50f * shaped : 1.0f;

        // Deterministic noise (SPEC 3.2): the same hit sequence
        // after a reset renders bit-identically.
        static const int baseSeeds[numDrumVoices] = { 11, 22, 33, 44, 55, 66, 77, 88, 99 };
        const int count = v.triggerCount++;
        v.rngNoise.setSeed ((juce::uint32) (baseSeeds[voiceIndex] + count * 7919));
        v.rngClick.setSeed ((juce::uint32) (baseSeeds[voiceIndex] * 3 + count * 104729));
        v.clickLpState = 0.0f;
        v.clickTimeSec = 0.0;
        v.timeSec = 0.0;
        v.active = true;
    }

    // PANIC: silence every voice with a ~1 ms ramp (no click), then
    // deactivate. The next trigger starts from silence.
    void panic()
    {
        panicFadeLeft = (int) std::lround (0.001 * sampleRate);
        if (panicFadeLeft <= 0)
            for (auto& v : voices) v.active = false;
    }

    bool isVoiceActive (int voice) const
    {
        return voices[juce::jlimit (0, numDrumVoices - 1, voice)].active;
    }

    // Per-voice activity level for the GUI's pad highlight
    // (v1.2.0): the audio thread stores the voice's peak output
    // (post Level, pre-pan), decaying with a ~120 ms time constant
    // between blocks; the editor polls it on its timer. 0 = silent.
    float getActivityLevel (int voice) const
    {
        return activity[(size_t) juce::jlimit (0, numDrumVoices - 1, voice)].load();
    }

    // --- Rendering --------------------------------------------------
    // Renders the voices additively into the (pre-cleared) buffer,
    // applying per-voice Level / Pan, the Master gain and the
    // safety soft clipper (SPEC 3.6).
    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        processRange (buffer, 0, numSamples);
    }

    void processRange (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
    {
        if (numSamples <= 0 || buffer.getNumChannels() < 2)
            return;
        float* outL = buffer.getWritePointer (0);
        float* outR = buffer.getWritePointer (1);
        const double invSr = 1.0 / sampleRate;
        const float smoothK = (float) (1.0 - std::exp (-1.0 / (0.005 * sampleRate)));
        const int panicTotal = std::max (1, (int) std::lround (0.001 * sampleRate));
        float blockPeak[numDrumVoices] = {};

        for (int n = startSample; n < startSample + numSamples; ++n)
        {
            masterCurrent += (masterTarget - masterCurrent) * smoothK;
            float sumL = 0.0f, sumR = 0.0f;
            for (int i = 0; i < numDrumVoices; ++i)
            {
                auto& v = voices[i];
                v.current.pitch     += (v.target.pitch     - v.current.pitch)     * smoothK;
                v.current.bend      += (v.target.bend      - v.current.bend)      * smoothK;
                v.current.decay     += (v.target.decay     - v.current.decay)     * smoothK;
                v.current.noiseTone += (v.target.noiseTone - v.current.noiseTone) * smoothK;
                v.current.noiseMix  += (v.target.noiseMix  - v.current.noiseMix)  * smoothK;
                v.current.click     += (v.target.click     - v.current.click)     * smoothK;
                v.current.levelDb   += (v.target.levelDb   - v.current.levelDb)   * smoothK;
                v.current.pan       += (v.target.pan       - v.current.pan)       * smoothK;
                if (! v.active)
                    continue;
                const float m = renderVoice (i, v, invSr);
                const float gain = juce::Decibels::decibelsToGain (v.current.levelDb);
                blockPeak[i] = std::max (blockPeak[i], std::abs (m * gain));
                const float pan = juce::jlimit (-1.0f, 1.0f, v.current.pan);
                sumL += m * gain * std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
                sumR += m * gain * std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
            }
            float l = sumL * masterCurrent;
            float r = sumR * masterCurrent;
            if (panicFadeLeft > 0)
            {
                const float g = (float) panicFadeLeft / (float) panicTotal;
                l *= g; r *= g;
                if (--panicFadeLeft == 0)
                    for (auto& v : voices) v.active = false;
            }
            outL[n] += softClip (l);
            outR[n] += softClip (r);
        }

        // Activity levels for the GUI highlight: instant attack on
        // this range's peak, ~120 ms decay otherwise.
        const float actDecay = (float) std::exp (-(numSamples * invSr) / 0.120);
        for (int i = 0; i < numDrumVoices; ++i)
        {
            const float prev = activity[(size_t) i].load (std::memory_order_relaxed);
            activity[(size_t) i].store (std::max (blockPeak[i], prev * actDecay),
                                        std::memory_order_relaxed);
        }
    }

    int getLatencySamples() const { return 0; }

private:
    struct Voice
    {
        VoiceParams target, current;
        bool active = false;
        int articulation = artDefault;
        double phase = 0.0;
        double cymPhase[cymbalNumPartials] = {};   // cymbal engine only
        // Cymbal hit setup, computed at trigger time (v1.2.1):
        // per-partial ratio, amplitude (velocity brightness tilt
        // and the Ride ping boost included) and inverse decay
        // time, so the render loop needs no std::pow - the
        // shaped envelope's u^2.5 is evaluated as u*u*sqrt(u).
        float cymRatio[cymbalNumPartials] = {};
        float cymAmp[cymbalNumPartials] = {};
        float cymInvDecay[cymbalNumPartials] = {};
        float cymWashCutoff = 7000.0f;   // velocity-scaled at trigger
        float cymWashLpState = 0.0f;
        float cymWashLpAlpha = 0.0f;
        float cymWashLevel = 1.0f;       // Ride sits lower than Crash
        double timeSec = 0.0;
        // Captured at trigger time.
        float capPitch = 92.0f, capBend = 12.0f, capDecay = 0.55f;
        float capNoiseTone = 2200.0f, capNoiseMix = 0.22f, capClick = 0.5f;
        // Effective values after the articulation ratios (v1.2.0).
        float capPitchEff = 92.0f, capDecayEff = 0.55f;
        // Hardware-character captures (v1.2.0): shaped velocity,
        // attack-pulse depth (semitones), snare modulation depth.
        float capVelShaped = 1.0f, capAttackDepth = 0.0f, capModDepth = 0.0f;
        float toneLpState = 0.0f;   // tone-branch bandwidth limit
        float modPrev = 0.0f;       // last sample's snare modulator
        float modLpState = 0.0f;    // band-limited modulator path
        float velLevel = 1.0f, velBendScale = 1.0f, velBright = 1.0f;
        int triggerCount = 0;
        juce::Random rngNoise { 11 }, rngClick { 33 };
        juce::dsp::StateVariableTPTFilter<float> lp1, lp2;
        float clickLpState = 0.0f;
        double clickTimeSec = 0.0;
        float fadeFrom = 0.0f;
        int fadeLeft = 0;
        float lastMono = 0.0f;
    };

    // Shaped decay envelope: exactly -40 dB (0.01) at t == decaySec
    // and <= -80 dB shortly after t == 2 x decaySec. See header.
    static float decayEnv (double t, double decaySec)
    {
        if (decaySec <= 0.001) return 0.0f;
        const double u = t / decaySec;
        const double e = -4.605170185988092 /* ln(100) */ * std::pow (u, 2.5);
        return e < -30.0 ? 0.0f : (float) std::exp (e);
    }

    // Safety soft clipper (SPEC 3.6): linear up to 0.8, tanh knee
    // above; a guard for stacked voices, not a sound-design stage.
    static float softClip (float x)
    {
        const float ax = std::abs (x);
        if (ax <= 0.8f) return x;
        const float s = x < 0.0f ? -1.0f : 1.0f;
        return s * (0.8f + 0.2f * std::tanh ((ax - 0.8f) / 0.2f));
    }

    // Cymbal engine (v1.2.1 - replaces the v1.2.0 six-partial
    // cluster, which the user found read as a generic metal hit
    // rather than a cymbal). 28 inharmonic partials with beating
    // pairs (cymbalPartialTable above) plus a band-shaped noise
    // wash. The knob mapping differs from the drum modules:
    // Pitch = the cluster's base frequency, Bend = a slight
    // downward drift of the whole cluster (same bend-envelope
    // shape as the drums), Noise Tone = the wash's highpass
    // cutoff. Balance over time: the partials dominate the
    // attack (each has its own decay - high partials die fast,
    // the low cluster sustains), while the wash decays on the
    // full Decay time like the lowest partials but starts from a
    // ~4 ms fade-in, so its SHARE grows through the tail - the
    // wash carries the tail. Crash = the full cluster erupts at
    // once, Decay at face value; Ride = an emphasised low
    // "ping" cluster, a quieter wash and the shorter decay
    // ratio (all set up at trigger time).
    float renderCymbal (Voice& v, double invSr)
    {
        const double t = v.timeSec;
        const double decay = (double) v.capDecayEff;

        if (t > 2.05 * decay)
        {
            v.active = false;
            v.lastMono = 0.0f;
            return 0.0f;
        }

        // --- Partial cluster with a slight downward drift ---
        const double tauBend = std::max (0.55 * decay, 0.005);
        const double drift = std::pow (2.0, (double) v.capBend * std::exp (-t / tauBend) / 12.0);
        const double maxFreq = sampleRate * 0.45;
        float partials = 0.0f;
        for (int i = 0; i < cymbalNumPartials; ++i)
        {
            const double freq = juce::jlimit (20.0, maxFreq,
                (double) v.capPitchEff * (double) v.cymRatio[i] * drift);
            v.cymPhase[i] += juce::MathConstants<double>::twoPi * freq * invSr;
            if (v.cymPhase[i] > juce::MathConstants<double>::twoPi * 4096.0)
                v.cymPhase[i] = std::fmod (v.cymPhase[i], juce::MathConstants<double>::twoPi);
            // The shared shaped decay envelope (as decayEnv),
            // evaluated without std::pow: u^2.5 == u*u*sqrt(u),
            // with the per-partial inverse decay precomputed at
            // trigger time.
            const double u = t * (double) v.cymInvDecay[i];
            const double e = -4.605170185988092 * u * u * std::sqrt (u);
            const float env = e < -30.0 ? 0.0f : (float) std::exp (e);
            partials += v.cymAmp[i] * (float) std::sin (v.cymPhase[i]) * env;
        }
        partials *= 0.45f;   // cluster amps sum to ~3.2, as in v1.2.0

        // --- Wash: highpass pair at the (velocity-scaled) Noise
        // Tone cutoff, one-pole lowpass above it, ~4 ms fade-in,
        // decaying on the full Decay time ---
        const float white = v.rngNoise.nextFloat() * 2.0f - 1.0f;
        v.lp1.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        v.lp2.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        v.lp1.setCutoffFrequency (v.cymWashCutoff);
        v.lp2.setCutoffFrequency (v.cymWashCutoff);
        v.lp1.setResonance (0.707f);
        v.lp2.setResonance (0.707f);
        float washSig = v.lp2.processSample (0, v.lp1.processSample (0, white));
        v.cymWashLpState += v.cymWashLpAlpha * (washSig - v.cymWashLpState);
        const float noiseSig = v.cymWashLpState
                             * decayEnv (t, decay)
                             * (float) (1.0 - std::exp (-t / 0.004))
                             * v.cymWashLevel;

        // --- Click: same 3 ms burst as the drums ---
        float clickSig = 0.0f;
        if (v.clickTimeSec < 0.003 && v.capClick > 0.0f)
        {
            const float cw = v.rngClick.nextFloat() * 2.0f - 1.0f;
            const float alpha = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 1200.0 * invSr));
            v.clickLpState += alpha * (cw - v.clickLpState);
            clickSig = (cw - v.clickLpState) * (float) std::exp (-v.clickTimeSec / 0.0012) * v.capClick * 1.5f;
        }
        v.clickTimeSec += invSr;

        float out = ((partials * (1.0f - v.capNoiseMix) + noiseSig * v.capNoiseMix)
                        * (1.0f - 0.5f * v.capClick) + clickSig) * v.velLevel;

        if (v.fadeLeft > 0)
        {
            const int total = std::max (1, (int) std::lround (0.001 * sampleRate));
            const float k = 1.0f - (float) v.fadeLeft / (float) total;
            out = v.fadeFrom * (1.0f - k) + out * k;
            --v.fadeLeft;
        }
        if (std::abs (out) < 1.0e-18f) out = 0.0f;
        v.lastMono = out;
        v.timeSec += invSr;
        return out;
    }

    float renderVoice (int voiceIndex, Voice& v, double invSr)
    {
        if (voiceIndex == voiceCymbal)
            return renderCymbal (v, invSr);

        const double t = v.timeSec;
        const double decay = (double) v.capDecayEff;
        const float ampEnv = decayEnv (t, decay);

        // Deactivate once past the audible tail (the shaped
        // envelope is below -80 dB by 2 x decay).
        if (t > 2.05 * decay)
        {
            v.active = false;
            v.lastMono = 0.0f;
            return 0.0f;
        }

        const bool snareCard = isSnareCard (voiceIndex);

        // --- Noise FIRST (the snare card's modulation source is
        // its own filtered noise, so the noise branch runs before
        // the tone branch). Filter behaviour per card (v1.2.0,
        // from the published SDS-V card settings):
        //   Snare / Snare 2: resonant lowpass (TPT R = 0.30,
        //     approx. Q 1.7 - the card's ~60 % resonance), NO
        //     dynamic sweep (card sweep = 0 %), and the cutoff is
        //     modulated by the noise itself (see Tone below).
        //   Kick / Toms / Rim: plain lowpass (R = 0.707, no
        //     resonance, no modulation), cutoff sweeping down
        //     with the envelope (the ~75 % sweep behaviour).
        //   Hat: highpass pair, as before.
        const float white = v.rngNoise.nextFloat() * 2.0f - 1.0f;
        float noiseOut = 0.0f;
        if (voiceIndex == voiceHat)
        {
            // Hat: noise only, highpassed (SPEC 3.3). Noise Tone is
            // the brightness: the highpass cutoff is the knob x 0.8
            // (default 9000 Hz knob -> 7.2 kHz cutoff).
            const float fc = juce::jlimit (800.0f, 16000.0f, v.capNoiseTone * 0.8f);
            v.lp1.setType (juce::dsp::StateVariableTPTFilterType::highpass);
            v.lp2.setType (juce::dsp::StateVariableTPTFilterType::highpass);
            v.lp1.setCutoffFrequency (fc);
            v.lp2.setCutoffFrequency (fc);
            v.lp1.setResonance (0.707f);
            v.lp2.setResonance (0.707f);
            noiseOut = v.lp2.processSample (0, v.lp1.processSample (0, white));
        }
        else
        {
            const float sweep = snareCard ? 1.0f
                                          : 0.15f + 0.85f * std::pow (ampEnv, 0.35f);
            float fcBase = v.capNoiseTone * v.velBright * sweep;
            // Snare cutoff modulation: driven by the PREVIOUS
            // sample's modulator value (causal, no algebraic loop).
            float fc = fcBase;
            if (snareCard)
                fc *= 1.0f + 0.5f * v.capModDepth * v.modPrev;
            fc = juce::jlimit (40.0f, (float) (sampleRate * 0.45), fc);
            v.lp1.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
            v.lp2.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
            v.lp1.setCutoffFrequency (fc);
            v.lp2.setCutoffFrequency (fc);
            const float res = snareCard ? 0.30f : 0.707f;
            v.lp1.setResonance (res);
            v.lp2.setResonance (res);
            // Gain compensation so the noise branch stays comparable
            // in level across the Noise Tone range (filtered white
            // noise loses energy as the cutoff falls). Based on the
            // unmodulated fc so the modulation does not pump.
            const float comp = juce::jlimit (0.5f, 3.0f, 0.9f * std::sqrt (9000.0f / std::max (fcBase, 500.0f)));
            noiseOut = v.lp2.processSample (0, v.lp1.processSample (0, white)) * comp;
        }
        const float noiseSig = noiseOut * decayEnv (t, decay * (double) noiseDecayRatio (voiceIndex));
        // The snare modulator for THIS sample (used by the tone
        // branch below, and by the cutoff on the next sample).
        // The modulation path is band-limited to ~800 Hz - a
        // VCO / filter control input does not follow the full
        // noise bandwidth, and it is the band-limited wobble
        // that reads as rasp; the raw wideband noise would
        // mostly average out in the oscillator's phase.
        const float modAlpha = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 800.0 * invSr));
        v.modLpState += modAlpha * (noiseOut - v.modLpState);
        const float modSig = snareCard ? juce::jlimit (-1.0f, 1.0f, v.modLpState * 3.0f) : 0.0f;
        v.modPrev = modSig;

        // --- Tone: variable triangle through the circuit's soft
        // clipping and bandwidth limit (v1.2.0; the hardware tone
        // oscillator is a triangle, not the prototype's sine).
        // Pitch falls from Pitch x 2^(Bend/12) to Pitch (the Bend
        // envelope), PLUS the trigger circuit's attack pulse: a
        // short pitch blip (tau ~6 ms, gone by ~19 ms) whose depth
        // is velocity-dependent - an attack thickener, not a
        // pitch change. On the snare card the noise also FM-
        // modulates the instantaneous frequency (depth ~50 % on
        // hard hits, ~0 on soft hits), which makes the tone raspy.
        const double tauBend = std::max (0.55 * decay, 0.005);
        const double bendEnv = std::exp (-t / tauBend);
        const double attackSt = (double) v.capAttackDepth * (double) v.capVelShaped
                              * std::exp (-t / 0.006);
        double freq = (double) v.capPitchEff
                    * std::pow (2.0, ((double) (v.capBend * v.velBendScale) * bendEnv + attackSt) / 12.0);
        if (snareCard)
            freq *= 1.0 + 0.5 * (double) v.capModDepth * (double) modSig;
        freq = juce::jlimit (5.0, sampleRate * 0.45, freq);
        v.phase += juce::MathConstants<double>::twoPi * freq * invSr;
        if (v.phase > juce::MathConstants<double>::twoPi * 4096.0)
            v.phase = std::fmod (v.phase, juce::MathConstants<double>::twoPi);
        // Triangle (quarter-cycle offset so it starts at a zero
        // crossing), then gentle saturation - harder hits clip
        // more and grow harmonics - then a fixed one-pole lowpass
        // at 6.5 kHz for the op-amp bandwidth limit. No amp
        // envelope here (applied once at the mix).
        const double cyc = v.phase / juce::MathConstants<double>::twoPi + 0.25;
        const double tt = cyc - std::floor (cyc);
        const double tri = tt < 0.5 ? 4.0 * tt - 1.0 : 3.0 - 4.0 * tt;
        const double drive = 1.2 + 2.0 * (double) v.velLevel;
        const double sat = std::tanh (drive * tri) / std::tanh (drive);
        const float lpAlpha = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 6500.0 * invSr));
        v.toneLpState += lpAlpha * ((float) sat - v.toneLpState);
        const float toneSig = v.toneLpState;

        // --- Click: 3 ms highpassed noise burst ---
        float clickSig = 0.0f;
        if (v.clickTimeSec < 0.003 && v.capClick > 0.0f)
        {
            const float cw = v.rngClick.nextFloat() * 2.0f - 1.0f;
            const float alpha = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 1200.0 * invSr));
            v.clickLpState += alpha * (cw - v.clickLpState);
            const float hp = cw - v.clickLpState;
            clickSig = hp * (float) std::exp (-v.clickTimeSec / 0.0012) * v.capClick * 1.5f;
        }
        v.clickTimeSec += invSr;

        // --- Mix (prototype formula), amp envelope applied once ---
        float body;
        if (voiceIndex == voiceHat)
            body = noiseSig + clickSig;
        else
            body = (toneSig * (1.0f - v.capNoiseMix) + noiseSig * v.capNoiseMix)
                       * (1.0f - 0.5f * v.capClick)
                 + clickSig;
        float out = body * ampEnv * v.velLevel;

        // Retrigger crossfade from the previous output sample.
        if (v.fadeLeft > 0)
        {
            const int total = std::max (1, (int) std::lround (0.001 * sampleRate));
            const float k = 1.0f - (float) v.fadeLeft / (float) total;
            out = v.fadeFrom * (1.0f - k) + out * k;
            --v.fadeLeft;
        }
        if (std::abs (out) < 1.0e-18f) out = 0.0f;   // denormal flush
        v.lastMono = out;
        v.timeSec += invSr;
        return out;
    }

    Voice voices[numDrumVoices];
    std::unique_ptr<std::atomic<float>[]> activity;
    double sampleRate = 44100.0;
    float masterTarget = 1.0f, masterCurrent = 1.0f;   // linear gain; Master defaults to 0 dB
    float velSens = 0.75f;
    int panicFadeLeft = 0;
};

} // namespace keisoplug
