// Headless DSP tests for ReviDrum V (SPEC section 9 + the shared
// template's generic checks, adapted to an instrument: there is no
// audio input, so the template's "bypass == dry input" check becomes
// "bypass silences the voices", and the snapshot / A/B / user-preset
// checks use the Master parameter instead of Mix).
//
// Measurement notes (interpretations, also recorded in PROGRESS.md):
//  - Click energy is measured through a 1.5 kHz one-pole highpass:
//    the click IS a highpassed burst by definition (SPEC section 2),
//    and the raw first-5 ms energy of a low drum is dominated by the
//    tone's first quarter cycle, which says nothing about the click.
//  - The silence check runs the five drum voices plus the CLOSED
//    hat at maximum Decay. The open hat at maximum Decay is a
//    12 x 1.5 s = 18 s wash by design (SPEC section 4 multiplier),
//    so it cannot be below -80 dB at 2 s and is excluded.
//  - Determinism compares two fresh engine instances rendering the
//    same hit sequence (SPEC 3.2: seeds are per-voice counters from
//    a reset state).
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/ParameterSnapshot.h"
#include "../Source/PluginDSP.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double SR = 48000.0;
int failures = 0; int checks = 0;
void check (bool ok, const char* what) { ++checks; std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }
void info (const char* fmt, double a, double b = 0.0, double c = 0.0) { std::printf ("  [info] "); std::printf (fmt, a, b, c); std::printf ("\n"); }
void setParam (ReviDrumVAudioProcessor& p, const char* id, float v) { if (auto* pr = p.getValueTreeState().getParameter (id)) pr->setValueNotifyingHost (pr->convertTo0to1 (v)); }
void setParam (ReviDrumVAudioProcessor& p, const juce::String& id, float v) { if (auto* pr = p.getValueTreeState().getParameter (id)) pr->setValueNotifyingHost (pr->convertTo0to1 (v)); }
float getParam (ReviDrumVAudioProcessor& p, const char* id) { return p.getValueTreeState().getRawParameterValue (id)->load(); }
float getParam (ReviDrumVAudioProcessor& p, const juce::String& id) { return p.getValueTreeState().getRawParameterValue (id)->load(); }

using namespace keisoplug;

// --- Direct engine rendering ---------------------------------------
std::vector<float> renderEngine (PluginDSP& dsp, double seconds, int channel = 0)
{
    const int total = (int) std::lround (seconds * SR);
    std::vector<float> out ((size_t) total, 0.0f);
    juce::AudioBuffer<float> buf (2, 512);
    int done = 0;
    while (done < total)
    {
        const int n = std::min (512, total - done);
        buf.clear();
        dsp.processRange (buf, 0, n);
        for (int i = 0; i < n; ++i) out[(size_t) (done + i)] = buf.getSample (channel, i);
        done += n;
    }
    return out;
}

PluginDSP makeEngine (int voice, const VoiceParams& params, float velSens = 0.5f)
{
    PluginDSP dsp;
    dsp.prepare (SR, 512);
    dsp.setVelSens (velSens);
    dsp.setVoiceParams (voice, params);
    dsp.snapParameters();
    return dsp;
}

// --- Measurement helpers -------------------------------------------
double fftPeakFreq (const float* data, int numSamples, double loHz, double hiHz)
{
    int order = 0; while ((1 << order) < numSamples) ++order;
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) 2 * N, 0.0f);
    for (int i = 0; i < numSamples; ++i)
        buf[(size_t) i] = data[i] * (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (numSamples - 1)));
    fft.performFrequencyOnlyForwardTransform (buf.data());
    const int bLo = std::max (1, (int) std::ceil (loHz * N / SR));
    const int bHi = std::min (N / 2 - 1, (int) std::floor (hiHz * N / SR));
    int best = bLo; float bestVal = -1.0f;
    for (int b = bLo; b <= bHi; ++b)
        if (buf[(size_t) b] > bestVal) { bestVal = buf[(size_t) b]; best = b; }
    return best * SR / N;
}

double bandPowerDb (const float* data, int numSamples, double loHz, double hiHz)
{
    int order = 0; while ((1 << order) < numSamples) ++order;
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) 2 * N, 0.0f);
    for (int i = 0; i < numSamples; ++i) buf[(size_t) i] = data[i];
    fft.performFrequencyOnlyForwardTransform (buf.data());
    const int bLo = std::max (1, (int) std::ceil (loHz * N / SR));
    const int bHi = std::min (N / 2 - 1, (int) std::floor (hiHz * N / SR));
    double sum = 0.0;
    for (int b = bLo; b <= bHi; ++b) sum += (double) buf[(size_t) b] * buf[(size_t) b];
    return 10.0 * std::log10 (sum + 1.0e-20);
}

// Single-bin DFT power (dB) at an exact frequency.
double binPowerDb (const float* data, int numSamples, double freq)
{
    double re = 0.0, im = 0.0;
    for (int i = 0; i < numSamples; ++i)
    {
        const double ph = 2.0 * juce::MathConstants<double>::pi * freq * i / SR;
        re += data[i] * std::cos (ph);
        im -= data[i] * std::sin (ph);
    }
    return 10.0 * std::log10 (re * re + im * im + 1.0e-20);
}

double peakOf (const std::vector<float>& x, double fromSec, double toSec)
{
    double p = 0.0;
    const int a = (int) std::lround (fromSec * SR), b = std::min ((int) x.size(), (int) std::lround (toSec * SR));
    for (int i = a; i < b; ++i) p = std::max (p, (double) std::abs (x[(size_t) i]));
    return p;
}
double rmsOf (const std::vector<float>& x, double fromSec, double toSec)
{
    double s = 0.0; int n = 0;
    const int a = (int) std::lround (fromSec * SR), b = std::min ((int) x.size(), (int) std::lround (toSec * SR));
    for (int i = a; i < b; ++i) { s += (double) x[(size_t) i] * x[(size_t) i]; ++n; }
    return std::sqrt (s / std::max (1, n));
}

// --- Processor-level rendering --------------------------------------
struct ProcRender { std::vector<float> l; double peak = 0.0; bool finite = true; };
// Renders blocks; notes (note, velocity, atSecond) are injected
// sample-accurately relative to the start of the render.
ProcRender renderProcessor (ReviDrumVAudioProcessor& proc, double seconds,
                            std::vector<std::pair<int, float>> notesAtStart = {})
{
    const int bs = 512;
    const int blocks = (int) std::ceil (seconds * SR / bs);
    ProcRender r;
    juce::AudioBuffer<float> buf (2, bs);
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0)
            for (auto& nv : notesAtStart)
                midi.addEvent (juce::MidiMessage::noteOn (1, nv.first, nv.second), 0);
        buf.clear();
        proc.processBlock (buf, midi);
        for (int n = 0; n < bs; ++n)
        {
            const float s = buf.getSample (0, n);
            if (! std::isfinite (s)) r.finite = false;
            r.peak = std::max (r.peak, (double) std::abs (s));
            r.l.push_back (s);
        }
    }
    return r;
}
void settle (ReviDrumVAudioProcessor& proc, double seconds = 0.1)
{
    juce::AudioBuffer<float> buf (2, 512);
    const int blocks = (int) std::ceil (seconds * SR / 512);
    for (int b = 0; b < blocks; ++b) { juce::MidiBuffer m; buf.clear(); proc.processBlock (buf, m); }
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    using P = ReviDrumVAudioProcessor;

    // ================= Generic template checks =================
    {
        P p;
        int count = 0;
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.getValueTreeState().getParameter (P::presetParameterID))) count = choice->choices.size();
        check (count == 12, "factory presets == 12 (SPEC section 5)");
    }
    {
        // APVTS defaults == SPEC section 4 (factory preset 1 values).
        P p;
        check (std::abs (getParam (p, P::voiceParamID (voiceKick, P::idxPitch)) - 48.0f) < 0.01f, "default Kick Pitch == 48 Hz");
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxPitch)) - 92.0f) < 0.01f, "default Tom Low Pitch == 92 Hz");
        check (std::abs (getParam (p, P::voiceParamID (voiceSnare, P::idxNoiseMix)) - 72.0f) < 0.01f, "default Snare Noise/Tone == 72 %");
        check (std::abs (getParam (p, P::masterParameterID) - 80.0f) < 0.01f, "default Master == 80 %");
        check (std::abs (getParam (p, P::velSensParameterID) - 75.0f) < 0.01f, "default Vel Sens == 75 %");
    }
    {
        // Active path: finite, non-silent (kick via MIDI).
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        auto r = renderProcessor (p, 0.5, { { 36, 1.0f } });
        check (r.finite, "active path output is finite (no NaN/inf)");
        check (r.peak > 0.1, "active path output is not silent (kick)");
    }
    {
        // Bypass silences the output (instrument adaptation of the
        // template's dry-only check); the DSP keeps running.
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::bypassParameterID, 1.0f);
        settle (p, 0.3);
        auto r = renderProcessor (p, 0.5, { { 36, 1.0f } });
        check (peakOf (r.l, 0.15, 0.45) < 0.01, "bypassed output is silent after the crossfade");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::masterParameterID, 33.0f);
        auto snap = p.captureParameterSnapshot();
        setParam (p, P::masterParameterID, 77.0f);
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::masterParameterID) - 33.0f) < 0.01f, "snapshot round-trip restores values");
        // Snapshots include per-voice parameters too.
        setParam (p, P::voiceParamID (voiceKick, P::idxPitch), 60.0f);
        snap = p.captureParameterSnapshot();
        setParam (p, P::voiceParamID (voiceKick, P::idxPitch), 40.0f);
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::voiceParamID (voiceKick, P::idxPitch)) - 60.0f) < 0.05f, "snapshot round-trip covers voice parameters");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::masterParameterID, 25.0f);
        p.copyABSlotAToB();
        check (p.getABSlot (1).initialised, "A/B copy initialises slot B");
        setParam (p, P::masterParameterID, 60.0f);
        p.setActiveABSlot (1);
        check (std::abs (getParam (p, P::masterParameterID) - 25.0f) < 0.01f, "switching to B restores the copied values");
        p.setActiveABSlot (0);
        check (std::abs (getParam (p, P::masterParameterID) - 60.0f) < 0.01f, "switching back to A restores A's edits");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        const juce::String name = "Template Self Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::masterParameterID, 42.0f);
        check (p.saveUserPreset (name), "user preset save");
        check (p.userPresetExists (name), "user preset exists after save");
        setParam (p, P::masterParameterID, 5.0f);
        check (p.loadUserPreset (name) && std::abs (getParam (p, P::masterParameterID) - 42.0f) < 0.01f, "user preset load restores values");
        check (p.deleteUserPreset (name), "user preset delete");
    }
    {
        // Factory preset application: Deep Pew sets Tom Low Bend 20.
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        setParam (p, P::presetParameterID, 2.0f);
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 20.0f) < 0.05f, "factory preset Deep Pew applies (Tom Low Bend == 20 st)");
        check (std::abs (getParam (p, P::voiceParamID (voiceTomHigh, P::idxBend)) - 24.0f) < 0.05f, "factory preset Deep Pew applies (Tom High Bend == 24 st)");
    }
    {
        // MIDI map: unmapped note is silent, hat note sounds.
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        auto r1 = renderProcessor (p, 0.3, { { 60, 1.0f } });
        check (r1.peak < 1.0e-6, "unmapped MIDI note 60 is ignored");
        auto r2 = renderProcessor (p, 0.3, { { 46, 1.0f } });
        check (r2.peak > 0.05, "MIDI note 46 (open hat) sounds");
    }
    {
        // PANIC silences a sounding voice.
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        auto r1 = renderProcessor (p, 0.15, { { 41, 1.0f } });
        check (r1.peak > 0.1, "tom sounds before PANIC");
        p.requestPanic();
        auto r2 = renderProcessor (p, 0.4);
        check (peakOf (r2.l, 0.05, 0.35) < 1.0e-4, "PANIC silences all voices");
    }

    // ================= SPEC section 9 DSP tests =================
    {
        // Tom Low pitch fall (full section 4 defaults).
        auto dsp = makeEngine (voiceTomLow, defaultVoiceParams (voiceTomLow));
        dsp.trigger (voiceTomLow, 1.0f, false);
        auto x = renderEngine (dsp, 0.7);
        const double early = fftPeakFreq (x.data(), (int) (0.060 * SR), 30, 800);
        const double late = fftPeakFreq (x.data() + (int) (0.350 * SR), (int) (0.250 * SR), 30, 800);
        info ("Tom Low FFT peak early %.1f Hz, late %.1f Hz", early, late);
        check (early >= 160.0 && early <= 210.0, "Tom Low pitch fall: early FFT peak in 160..210 Hz");
        check (late >= 80.0 && late <= 110.0, "Tom Low pitch fall: late FFT peak in 80..110 Hz");
    }
    {
        // Kick pitch fall: early peak clearly above the settled peak.
        auto dsp = makeEngine (voiceKick, defaultVoiceParams (voiceKick));
        dsp.trigger (voiceKick, 1.0f, false);
        auto x = renderEngine (dsp, 0.6);
        const double early = fftPeakFreq (x.data() + (int) (0.005 * SR), (int) (0.045 * SR), 20, 600);
        const double late = fftPeakFreq (x.data() + (int) (0.250 * SR), (int) (0.200 * SR), 20, 600);
        info ("Kick FFT peak early %.1f Hz, settled %.1f Hz", early, late);
        check (early > late * 1.3, "Kick pitch fall: early peak clearly above settled peak");
        check (late >= 35.0 && late <= 75.0, "Kick settled pitch near 48 Hz");
    }
    {
        // Decay accuracy: tone-only voice, time to -40 dB == Decay.
        auto params = defaultVoiceParams (voiceTomLow);
        params.bend = 0.0f; params.noiseMix = 0.0f; params.click = 0.0f; params.decay = 0.5f; params.pan = 0.0f;
        auto dsp = makeEngine (voiceTomLow, params);
        dsp.trigger (voiceTomLow, 1.0f, false);
        auto x = renderEngine (dsp, 1.2);
        const int win = (int) (0.010 * SR);
        double initial = 0.0;
        for (int i = 0; i < win; ++i) initial = std::max (initial, (double) std::abs (x[(size_t) i]));
        double t40 = -1.0;
        for (int s = 0; s + win <= (int) x.size(); s += win / 2)
        {
            double pk = 0.0;
            for (int i = s; i < s + win; ++i) pk = std::max (pk, (double) std::abs (x[(size_t) i]));
            if (pk < 0.01 * initial) { t40 = s / SR; break; }
        }
        info ("Decay 0.50 s knob: measured time to -40 dB = %.3f s", t40);
        check (t40 > 0.5 * 0.85 && t40 < 0.5 * 1.15, "Decay accuracy: time to -40 dB within +/-15 % of the knob");
    }
    {
        // Noise/Tone extremes (snare, bend 0 so the fundamental is steady).
        auto base = defaultVoiceParams (voiceSnare);
        base.bend = 0.0f; base.click = 0.0f; base.pan = 0.0f;
        auto toneParams = base; toneParams.noiseMix = 0.0f;
        auto noiseParams = base; noiseParams.noiseMix = 1.0f;
        auto dspA = makeEngine (voiceSnare, toneParams);
        dspA.trigger (voiceSnare, 1.0f, false);
        auto a = renderEngine (dspA, 0.3);
        auto dspB = makeEngine (voiceSnare, noiseParams);
        dspB.trigger (voiceSnare, 1.0f, false);
        auto b = renderEngine (dspB, 0.3);
        const double bandA = bandPowerDb (a.data(), (int) a.size(), 3000, 6000);
        const double bandB = bandPowerDb (b.data(), (int) b.size(), 3000, 6000);
        const double fundA = binPowerDb (a.data(), (int) a.size(), 185.0);
        const double fundB = binPowerDb (b.data(), (int) b.size(), 185.0);
        info ("Noise band 3-6 kHz: tone-only %.1f dB, noise-only %.1f dB", bandA, bandB);
        info ("185 Hz fundamental: tone-only %.1f dB, noise-only %.1f dB", fundA, fundB);
        check (bandA <= bandB - 30.0, "Noise/Tone 0 %: noise band at least 30 dB below the 100 % render");
        check (fundB <= fundA - 30.0, "Noise/Tone 100 %: tone fundamental at least 30 dB below the 0 % render");
    }
    {
        // Click: highpassed energy in the first 5 ms (see header note).
        auto base = defaultVoiceParams (voiceKick);
        base.bend = 0.0f; base.noiseMix = 0.0f; base.pan = 0.0f;
        auto hpEnergy = [] (const std::vector<float>& x)
        {
            const int n = (int) (0.005 * SR);
            const float alpha = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 1500.0 / SR));
            float lp = 0.0f; double e = 0.0;
            for (int i = 0; i < n; ++i) { lp += alpha * (x[(size_t) i] - lp); const float hp = x[(size_t) i] - lp; e += (double) hp * hp; }
            return e;
        };
        auto p0 = base; p0.click = 0.0f;
        auto dsp0 = makeEngine (voiceKick, p0);
        dsp0.trigger (voiceKick, 1.0f, false);
        auto x0 = renderEngine (dsp0, 0.1);
        auto p1 = base; p1.click = 1.0f;
        auto dsp1 = makeEngine (voiceKick, p1);
        dsp1.trigger (voiceKick, 1.0f, false);
        auto x1 = renderEngine (dsp1, 0.1);
        const double ratioDb = 10.0 * std::log10 ((hpEnergy (x1) + 1.0e-12) / (hpEnergy (x0) + 1.0e-12));
        info ("Click first-5 ms highpassed energy ratio: %.1f dB", ratioDb);
        check (ratioDb >= 6.0, "Click 100 % is at least 6 dB above Click 0 % in the first 5 ms");
    }
    {
        // Velocity: hard hit bends deeper than a soft hit (Tom Low).
        auto params = defaultVoiceParams (voiceTomLow);
        params.noiseMix = 0.0f; params.click = 0.0f; params.pan = 0.0f;
        auto measureRatio = [&] (float vel)
        {
            auto dsp = makeEngine (voiceTomLow, params);   // velSens 0.5 = linear
            dsp.trigger (voiceTomLow, vel, false);
            auto x = renderEngine (dsp, 0.7);
            const double e = fftPeakFreq (x.data(), (int) (0.060 * SR), 30, 800);
            const double l = fftPeakFreq (x.data() + (int) (0.350 * SR), (int) (0.250 * SR), 30, 800);
            return e / l;
        };
        const double hard = measureRatio (1.0f);
        const double soft = measureRatio (0.3f);
        info ("Tom Low bend ratio (early/late): hard %.2f, soft %.2f", hard, soft);
        check (hard > soft + 0.15, "Velocity: hard hit bends measurably deeper than a soft hit");
    }
    {
        // Hat choke: open hat stopped by a closed hat.
        auto dsp = makeEngine (voiceHat, defaultVoiceParams (voiceHat));
        dsp.trigger (voiceHat, 1.0f, true);
        auto open = renderEngine (dsp, 0.1);
        const double openPeak = peakOf (open, 0.0, 0.1);
        dsp.trigger (voiceHat, 1.0f, false);
        auto closed = renderEngine (dsp, 0.25);
        const double closedHit = peakOf (closed, 0.0, 0.02);
        const double after = rmsOf (closed, 0.060, 0.080);
        info ("Hat choke: open peak %.3f, closed hit peak %.3f, RMS 60-80 ms after choke %.5f", openPeak, closedHit, after);
        check (openPeak > 0.05, "open hat sounds");
        check (closedHit > 0.05, "closed hat hit sounds at the choke");
        check (after < openPeak * 0.01, "Hat choke: below -40 dB within 80 ms of the closed trigger");
    }
    {
        // Retrigger: no head click (slope at the retrigger no larger
        // than the voice's own attack slope).
        auto dsp = makeEngine (voiceTomLow, defaultVoiceParams (voiceTomLow));
        dsp.trigger (voiceTomLow, 1.0f, false);
        auto first = renderEngine (dsp, 0.15);
        dsp.trigger (voiceTomLow, 1.0f, false);
        auto second = renderEngine (dsp, 0.3);
        auto maxSlope = [] (const std::vector<float>& x, int a, int b)
        {
            double m = 0.0;
            for (int i = std::max (1, a); i < std::min (b, (int) x.size()); ++i)
                m = std::max (m, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1]));
            return m;
        };
        const double attackSlope = maxSlope (first, 0, (int) (0.020 * SR));
        const double retriggerSlope = maxSlope (second, 0, (int) (0.006 * SR));
        info ("Retrigger slope %.4f vs first-hit attack slope %.4f", retriggerSlope, attackSlope);
        check (retriggerSlope <= attackSlope * 1.2 + 1.0e-4, "Retrigger produces no head click");
    }
    {
        // Silence: below -80 dBFS 2 s after the trigger at maximum
        // Decay (five drums + closed hat; see header note).
        bool allSilent = true;
        for (int v = 0; v < numDrumVoices; ++v)
        {
            auto params = defaultVoiceParams (v);
            params.decay = 1.5f;
            auto dsp = makeEngine (v, params);
            dsp.trigger (v, 1.0f, false);
            auto x = renderEngine (dsp, 2.6);
            const double tail = peakOf (x, 2.0, 2.6);
            std::printf ("  [info] Silence voice %d: peak 2.0-2.6 s = %.6f\n", v, tail);
            if (tail >= 1.0e-4) allSilent = false;
        }
        check (allSilent, "Silence: every voice below -80 dBFS 2 s after trigger at max Decay");
    }
    {
        // Determinism: two fresh engines, same hits, bit-identical.
        auto renderSeq = [] ()
        {
            PluginDSP dsp;
            dsp.prepare (SR, 512);
            dsp.setVelSens (0.75f);
            dsp.snapParameters();
            dsp.trigger (voiceKick, 0.9f, false);
            dsp.trigger (voiceTomLow, 1.0f, false);
            return renderEngine (dsp, 0.5);
        };
        auto a = renderSeq();
        auto b = renderSeq();
        check (a == b, "Determinism: two renders of the same hits are bit-identical");
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
