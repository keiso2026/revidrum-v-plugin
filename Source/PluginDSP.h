#pragma once
#include <JuceHeader.h>
#include <cmath>

// =====================================================================
// ReviDrum V - drum voice engine (SPEC sections 2-3).
//
// Six voices share one analog-style module model, written from the
// SDS-V documentation and the offline prototype in
// ~/workspace/simmons-prototype/ (no third-party code, no samples):
//   Tone  : sine VCO + 0.18 x 2nd harmonic. Pitch starts Bend
//           semitones high and falls exponentially to the settled
//           Pitch, tau = 0.55 x Decay (SPEC 3.1, decision 4).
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
    numDrumVoices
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
inline const VoiceParams& defaultVoiceParams (int voice)
{
    static const VoiceParams table[numDrumVoices] = {
        {  48.0f, 16.0f, 0.30f, 2500.0f, 0.15f, 0.90f, 0.0f,  0.00f },  // Kick
        { 185.0f,  3.0f, 0.11f, 6500.0f, 0.72f, 0.70f, 0.0f,  0.00f },  // Snare
        { 165.0f, 12.0f, 0.42f, 3000.0f, 0.22f, 0.50f, 0.0f, -0.25f },  // Tom High
        { 124.0f, 12.0f, 0.48f, 2600.0f, 0.22f, 0.50f, 0.0f,  0.00f },  // Tom Mid
        {  92.0f, 12.0f, 0.55f, 2200.0f, 0.22f, 0.50f, 0.0f,  0.25f },  // Tom Low
        { 200.0f,  0.0f, 0.05f, 9000.0f, 1.00f, 0.30f, 0.0f,  0.00f },  // Hi-Hat
    };
    return table[juce::jlimit (0, numDrumVoices - 1, voice)];
}

// Per-type noise-decay ratio (SPEC 3.3): the noise branch's decay
// relative to the tone's. Snare noise outlives its tone.
inline float noiseDecayRatio (int voice)
{
    return voice == voiceSnare ? 1.6f : 0.7f;
}

// Open hat decay multiplier. SPEC section 4's table lists the hat
// Decay default as "0.05 C / 0.60 O", i.e. the open decay is the
// knob value x 12 (the section text's "x 8" would give 0.40 s and
// contradicts the table's 0.60 s; the table values win - see
// PROGRESS.md).
inline constexpr float hatOpenDecayMultiplier = 12.0f;

class PluginDSP
{
public:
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
            v.lp1.reset();
            v.lp2.reset();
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

    void setMaster (float percent01) { masterTarget = juce::jlimit (0.0f, 1.0f, percent01); }
    void setVelSens (float sens01)   { velSens = juce::jlimit (0.0f, 1.0f, sens01); }

    // Vel Sens curve (SPEC 3.4): sens 0 -> vel^2 (only hard hits
    // count), 0.5 -> linear, 1 -> every hit full. Default 0.75.
    static float shapeVelocity (float velocity, float sens01)
    {
        velocity = juce::jlimit (0.0f, 1.0f, velocity);
        if (velocity <= 0.0f) return 0.0f;
        return std::pow (velocity, 2.0f - 2.0f * juce::jlimit (0.0f, 1.0f, sens01));
    }

    // --- Playing ----------------------------------------------------
    void trigger (int voiceIndex, float velocity, bool openHat)
    {
        auto& v = voices[juce::jlimit (0, numDrumVoices - 1, voiceIndex)];
        const float shaped = shapeVelocity (velocity, velSens);

        // Retrigger while decaying: crossfade ~1 ms from the last
        // output sample to the new hit (no head click), and do NOT
        // reset the oscillator phase (standing rule).
        v.fadeFrom = v.lastMono;
        v.fadeLeft = v.active ? (int) std::lround (0.001 * sampleRate) : 0;

        v.capPitch     = v.current.pitch;
        v.capBend      = v.current.bend;
        v.capDecay     = v.current.decay;
        v.capNoiseTone = v.current.noiseTone;
        v.capNoiseMix  = v.current.noiseMix;
        v.capClick     = v.current.click;
        v.openHat      = openHat && voiceIndex == voiceHat;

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
        static const int baseSeeds[numDrumVoices] = { 11, 22, 33, 44, 55, 66 };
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
    }

    int getLatencySamples() const { return 0; }

private:
    struct Voice
    {
        VoiceParams target, current;
        bool active = false;
        bool openHat = false;
        double phase = 0.0;
        double timeSec = 0.0;
        // Captured at trigger time.
        float capPitch = 92.0f, capBend = 12.0f, capDecay = 0.55f;
        float capNoiseTone = 2200.0f, capNoiseMix = 0.22f, capClick = 0.5f;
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

    float renderVoice (int voiceIndex, Voice& v, double invSr)
    {
        const double t = v.timeSec;
        const double decay = (voiceIndex == voiceHat && v.openHat)
                                 ? (double) v.capDecay * (double) hatOpenDecayMultiplier
                                 : (double) v.capDecay;
        const float ampEnv = decayEnv (t, decay);

        // Deactivate once past the audible tail (the shaped
        // envelope is below -80 dB by 2 x decay).
        if (t > 2.05 * decay)
        {
            v.active = false;
            v.lastMono = 0.0f;
            return 0.0f;
        }

        // --- Tone: pitch falls from Pitch x 2^(Bend/12) to Pitch ---
        const double tauBend = std::max (0.55 * decay, 0.005);
        const double bendEnv = std::exp (-t / tauBend);
        const double freq = (double) v.capPitch
                          * std::pow (2.0, (double) (v.capBend * v.velBendScale) * bendEnv / 12.0);
        v.phase += juce::MathConstants<double>::twoPi * freq * invSr;
        if (v.phase > juce::MathConstants<double>::twoPi * 4096.0)
            v.phase = std::fmod (v.phase, juce::MathConstants<double>::twoPi);
        // Components WITHOUT the amp envelope (applied once, below);
        // the 2nd harmonic's weight follows the envelope, as in the
        // prototype.
        const float toneSig = (float) (std::sin (v.phase)
                                       + 0.18 * std::sin (2.0 * v.phase) * (double) ampEnv);

        // --- Noise through the swept filter pair ---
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
            const float sweep = 0.15f + 0.85f * std::pow (ampEnv, 0.35f);
            float fc = v.capNoiseTone * v.velBright * sweep;
            fc = juce::jlimit (40.0f, (float) (sampleRate * 0.45), fc);
            v.lp1.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
            v.lp2.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
            v.lp1.setCutoffFrequency (fc);
            v.lp2.setCutoffFrequency (fc);
            v.lp1.setResonance (0.707f);
            v.lp2.setResonance (0.707f);
            // Gain compensation so the noise branch stays comparable
            // in level across the Noise Tone range (filtered white
            // noise loses energy as the cutoff falls).
            const float comp = juce::jlimit (0.5f, 3.0f, 0.9f * std::sqrt (9000.0f / std::max (fc, 500.0f)));
            noiseOut = v.lp2.processSample (0, v.lp1.processSample (0, white)) * comp;
        }
        const float noiseSig = noiseOut * decayEnv (t, decay * (double) noiseDecayRatio (voiceIndex));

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
    double sampleRate = 44100.0;
    float masterTarget = 0.8f, masterCurrent = 0.8f;
    float velSens = 0.75f;
    int panicFadeLeft = 0;
};

} // namespace keisoplug
