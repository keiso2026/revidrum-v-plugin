// Headless DSP tests for ReviDrum V (SPEC section 9 + the shared
// template's generic checks, adapted to an instrument: there is no
// audio input, so the template's "bypass == dry input" check becomes
// "bypass silences the voices", and the snapshot / A/B / user-preset
// checks use the Vel Sens parameter instead of Mix - Master was
// the probe until v1.3.0, when it was excluded from presets and
// snapshots altogether).
//
// Measurement notes (interpretations, also recorded in PROGRESS.md):
//  - Click energy is measured through a 1.5 kHz one-pole highpass:
//    the click IS a highpassed burst by definition (SPEC section 2),
//    and the raw first-5 ms energy of a low drum is dominated by the
//    tone's first quarter cycle, which says nothing about the click.
//  - The silence check runs every voice (nine since v1.2.0) at
//    maximum Decay with the CLOSED hat articulation. The open
//    hat at maximum Decay is an 8 x 1.5 s = 12 s wash by design
//    (multiplier x8 since v1.2.1; it was x12 in v1.2.0)
//    (SPEC section 4 multiplier), so it cannot be below -80 dB
//    at 2 s and is excluded.
//  - Determinism compares two fresh engine instances rendering the
//    same hit sequence (SPEC 3.2: seeds are per-voice counters from
//    a reset state).
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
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

// Stereo variant of renderProcessor (v1.1.0 note-map tests tell the
// tom voices apart by their default pans: High L25, Mid C, Low R25,
// constant-power, so the L/R energy ratios are ~2.24 / 1.0 / 0.45).
struct ProcRenderLR { std::vector<float> l, r; double peak = 0.0; };
ProcRenderLR renderProcessorLR (ReviDrumVAudioProcessor& proc, double seconds, int note)
{
    const int bs = 512;
    const int blocks = (int) std::ceil (seconds * SR / bs);
    ProcRenderLR r;
    juce::AudioBuffer<float> buf (2, bs);
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
        buf.clear();
        proc.processBlock (buf, midi);
        for (int n = 0; n < bs; ++n)
        {
            const float sl = buf.getSample (0, n), srch = buf.getSample (1, n);
            r.peak = std::max (r.peak, (double) std::max (std::abs (sl), std::abs (srch)));
            r.l.push_back (sl);
            r.r.push_back (srch);
        }
    }
    return r;
}
double energyOf (const std::vector<float>& x) { double s = 0.0; for (float f : x) s += (double) f * f; return s; }

// Sends one MIDI program change through processBlock (which only
// records it on the audio thread), then performs the deferred
// message-thread step by calling the same function handleAsyncUpdate
// calls, then lets processBlock apply the preset values.
void sendProgramChange (ReviDrumVAudioProcessor& proc, int program)
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::programChange (1, program), 0);
    buf.clear();
    proc.processBlock (buf, midi);
    proc.applyPendingProgramChange();
    settle (proc);
}

// Time for the 10 ms window peak to fall below 1 % (-40 dB) of the
// initial window peak (same method as the v1.0 decay check).
double measureT40 (const std::vector<float>& x)
{
    const int win = (int) (0.010 * SR);
    if ((int) x.size() < win) return -1.0;
    double initial = 0.0;
    for (int i = 0; i < win; ++i) initial = std::max (initial, (double) std::abs (x[(size_t) i]));
    if (initial <= 0.0) return -1.0;
    for (int s = 0; s + win <= (int) x.size(); s += win / 2)
    {
        double pk = 0.0;
        for (int i = s; i < s + win; ++i) pk = std::max (pk, (double) std::abs (x[(size_t) i]));
        if (pk < 0.01 * initial) return s / SR;
    }
    return -1.0;
}

// Magnitude-weighted mean frequency (spectral centroid) over a band.
double spectralCentroid (const float* data, int numSamples, double loHz, double hiHz)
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
    double num = 0.0, den = 0.0;
    for (int b = bLo; b <= bHi; ++b) { const double f = b * SR / N; num += f * buf[(size_t) b]; den += buf[(size_t) b]; }
    return den > 0.0 ? num / den : 0.0;
}

// Fraction of the FFT power in [fLo, fHi] that sits in the
// carrier core (+/- tol Hz around the fundamental). Used by the
// snare-modulation test (v1.2.0 hardware character): noise FM
// diffuses the tone's phase, moving power OUT of the core into
// a broad low pedestal - the core fraction drops.
double carrierCoreFraction (const float* data, int numSamples, double fund,
                            double fLo, double fHi, double tol)
{
    int order = 0; while ((1 << order) < numSamples) ++order;
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) 2 * N, 0.0f);
    for (int i = 0; i < numSamples; ++i)
        buf[(size_t) i] = data[i] * (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (numSamples - 1)));
    fft.performFrequencyOnlyForwardTransform (buf.data());
    const int bLo = std::max (1, (int) std::ceil (fLo * N / SR));
    const int bHi = std::min (N / 2 - 1, (int) std::floor (fHi * N / SR));
    double total = 0.0, core = 0.0;
    for (int b = bLo; b <= bHi; ++b)
    {
        const double f = b * SR / N;
        const double p = (double) buf[(size_t) b] * buf[(size_t) b];
        total += p;
        if (std::abs (f - fund) <= tol) core += p;
    }
    return total > 0.0 ? core / total : 0.0;
}
// --- Editor interaction helpers (v1.2.1 regression tests) ----------
// The test target compiles PluginEditor.cpp and the editor works
// headless (no peer is ever created), so the REAL editor can be
// driven here. A pad "click" is reproduced with
// setToggleState (true, sendNotification): that is exactly what a
// mouse click ends up calling (Button::internalClickCallback),
// including the radio-group turn-off of the previous pad, and it
// fires onClick synchronously. Knob edits go through
// Slider::setValue with notifications - the path a mouse drag uses.
juce::Button* findPadButton (juce::Component& root, const juce::String& text)
{
    for (auto* child : root.getChildren())
        if (auto* b = dynamic_cast<juce::Button*> (child))
            if (b->getButtonText() == text)
                return b;
    return nullptr;
}
std::vector<juce::Slider*> findSliders (juce::Component& root)
{
    std::vector<juce::Slider*> sliders;
    for (auto* child : root.getChildren())
        if (auto* s = dynamic_cast<juce::Slider*> (child))
            sliders.push_back (s);
    return sliders;
}
void clickPad (juce::Component& editor, const juce::String& text)
{
    if (auto* b = findPadButton (editor, text))
        b->setToggleState (true, juce::sendNotification);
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
        check (std::abs (getParam (p, P::masterParameterID)) < 0.01f, "default Master == 0.0 dB (dB slider, -24..+12 dB; percent knob before the v1.3.0 follow-up)");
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
        setParam (p, P::velSensParameterID, 33.0f);
        auto snap = p.captureParameterSnapshot();
        setParam (p, P::velSensParameterID, 77.0f);
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::velSensParameterID) - 33.0f) < 0.01f, "snapshot round-trip restores values");
        // Snapshots include per-voice parameters too.
        setParam (p, P::voiceParamID (voiceKick, P::idxPitch), 60.0f);
        snap = p.captureParameterSnapshot();
        setParam (p, P::voiceParamID (voiceKick, P::idxPitch), 40.0f);
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::voiceParamID (voiceKick, P::idxPitch)) - 60.0f) < 0.05f, "snapshot round-trip covers voice parameters");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::velSensParameterID, 25.0f);
        p.copyABSlotAToB();
        check (p.getABSlot (1).initialised, "A/B copy initialises slot B");
        setParam (p, P::velSensParameterID, 60.0f);
        p.setActiveABSlot (1);
        check (std::abs (getParam (p, P::velSensParameterID) - 25.0f) < 0.01f, "switching to B restores the copied values");
        p.setActiveABSlot (0);
        check (std::abs (getParam (p, P::velSensParameterID) - 60.0f) < 0.01f, "switching back to A restores A's edits");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        const juce::String name = "Template Self Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::velSensParameterID, 42.0f);
        check (p.saveUserPreset (name), "user preset save");
        check (p.userPresetExists (name), "user preset exists after save");
        setParam (p, P::velSensParameterID, 5.0f);
        check (p.loadUserPreset (name) && std::abs (getParam (p, P::velSensParameterID) - 42.0f) < 0.01f, "user preset load restores values");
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
        // Noise/Tone extremes (snare, bend 0 so the fundamental is
        // steady). v1.2.0: rendered with SOFT hits (velocity 0.2) -
        // hard hits now deliberately carry the snare card's noise
        // FM, which spreads the tone's spectrum; on soft hits the
        // modulation depth is ~0 (see the hardware tests below).
        auto base = defaultVoiceParams (voiceSnare);
        base.bend = 0.0f; base.click = 0.0f; base.pan = 0.0f;
        auto toneParams = base; toneParams.noiseMix = 0.0f;
        auto noiseParams = base; noiseParams.noiseMix = 1.0f;
        auto dspA = makeEngine (voiceSnare, toneParams);
        dspA.trigger (voiceSnare, 0.2f, false);
        auto a = renderEngine (dspA, 0.3);
        auto dspB = makeEngine (voiceSnare, noiseParams);
        dspB.trigger (voiceSnare, 0.2f, false);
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

    // ================= v1.1.0 checks =================
    {
        // Numbered factory preset names (001: .. 012:, in order).
        P p;
        juce::StringArray names;
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.getValueTreeState().getParameter (P::presetParameterID))) names = choice->choices;
        bool prefixesOk = names.size() == 12;
        for (int i = 0; i < names.size(); ++i)
            prefixesOk = prefixesOk && names[i].startsWith (juce::String::formatted ("%03d: ", i + 1));
        check (prefixesOk, "v1.1: factory preset names carry 001: .. 012: prefixes in order");
        check (names[0] == "001: Prototype 2026" && names[11] == "012: Init Kit",
               "v1.1: first / last preset names are 001: Prototype 2026 / 012: Init Kit");
        check (std::abs (getParam (p, P::noteMapParameterID) - 0.0f) < 0.01f, "v1.1: Note Map defaults to GM");
    }
    {
        // Direct note-map table checks (both maps, every note).
        // (v1.2.0: the articulation out-parameter replaced the
        // v1.1 bool open-hat flag, and note 40 is now Snare 2.)
        int art = 0;
        check (P::voiceForNote (35, art, P::noteMapGM) == voiceKick && P::voiceForNote (36, art, P::noteMapGM) == voiceKick, "v1.1 GM: 35/36 -> Kick");
        check (P::voiceForNote (38, art, P::noteMapGM) == voiceSnare, "v1.1 GM: 38 -> Snare (40 became Snare 2 in v1.2)");
        check (P::voiceForNote (48, art, P::noteMapGM) == voiceTomHigh && P::voiceForNote (50, art, P::noteMapGM) == voiceTomHigh, "v1.1 GM: 48/50 -> Tom High");
        check (P::voiceForNote (45, art, P::noteMapGM) == voiceTomMid && P::voiceForNote (47, art, P::noteMapGM) == voiceTomMid, "v1.1 GM: 45/47 -> Tom Mid");
        check (P::voiceForNote (41, art, P::noteMapGM) == voiceTomLow && P::voiceForNote (43, art, P::noteMapGM) == voiceTomLow, "v1.1 GM: 41/43 -> Tom Low");
        check (P::voiceForNote (42, art, P::noteMapGM) == voiceHat && art == artDefault
               && P::voiceForNote (46, art, P::noteMapGM) == voiceHat && art == artAlt, "v1.1 GM: 42 -> Hat closed, 46 -> Hat open");
        check (P::voiceForNote (43, art, P::noteMapUJAM) == voiceTomMid, "v1.1 UJAM: 43 -> Tom Mid (not Low)");
        check (P::voiceForNote (45, art, P::noteMapUJAM) == voiceTomHigh, "v1.1 UJAM: 45 -> Tom High (not Mid)");
        check (P::voiceForNote (41, art, P::noteMapUJAM) == voiceTomLow, "v1.1 UJAM: 41 -> Tom Low");
        check (P::voiceForNote (47, art, P::noteMapUJAM) == -1 && P::voiceForNote (48, art, P::noteMapUJAM) == -1
               && P::voiceForNote (50, art, P::noteMapUJAM) == -1, "v1.1 UJAM: 47/48/50 are unmapped");
    }
    {
        // End-to-end GM renders: alternates reach the right voice.
        // Toms are told apart by their default pans (L/R energy).
        auto panRatioFor = [] (int note, int map)
        {
            P p; p.prepareToPlay (SR, 512);
            if (map != 0) setParam (p, P::noteMapParameterID, (float) map);
            settle (p);
            auto rr = renderProcessorLR (p, 0.6, note);
            return energyOf (rr.l) / std::max (energyOf (rr.r), 1.0e-20);
        };
        const double gm41 = panRatioFor (41, 0), gm43 = panRatioFor (43, 0), gm45 = panRatioFor (45, 0);
        const double gm47 = panRatioFor (47, 0), gm48 = panRatioFor (48, 0), gm50 = panRatioFor (50, 0);
        info ("GM pan ratios L/R: 41 %.2f, 43 %.2f, 45 %.2f", gm41, gm43, gm45);
        std::printf ("  [info] GM pan ratios continued: 47 %.2f, 48 %.2f, 50 %.2f\n", gm47, gm48, gm50);
        check (gm41 < 0.65 && gm43 < 0.65, "v1.1 GM render: 41 and 43 sound Tom Low (pan R25)");
        check (gm45 > 0.8 && gm45 < 1.25 && gm47 > 0.8 && gm47 < 1.25, "v1.1 GM render: 45 and 47 sound Tom Mid (pan C)");
        check (gm48 > 1.6 && gm50 > 1.6, "v1.1 GM render: 48 and 50 sound Tom High (pan L25)");
        {
            // Kick alternate 35: sounds, and settles near 48 Hz.
            P p; p.prepareToPlay (SR, 512);
            settle (p);
            auto rr = renderProcessorLR (p, 0.6, 35);
            const double settled = fftPeakFreq (rr.l.data() + (int) (0.250 * SR), (int) (0.200 * SR), 20, 600);
            info ("GM note 35: peak %.3f, settled FFT %.1f Hz", rr.peak, settled);
            check (rr.peak > 0.1 && settled >= 35.0 && settled <= 80.0, "v1.1 GM render: note 35 sounds the Kick");
        }
        {
            // Note 40 (Snare 2 since v1.2) and closed hat 42
            // activate their voices.
            P p; p.prepareToPlay (SR, 512);
            settle (p);
            renderProcessor (p, 0.05, { { 40, 1.0f } });
            check (p.isVoiceActive (voiceSnare2), "v1.2 GM render: note 40 activates Snare 2 (was the Snare in v1.1)");
            P p2; p2.prepareToPlay (SR, 512);
            settle (p2);
            renderProcessor (p2, 0.03, { { 42, 1.0f } });
            check (p2.isVoiceActive (voiceHat), "v1.1 GM render: note 42 activates the Hi-Hat");
        }
    }
    {
        // End-to-end UJAM renders.
        auto panRatioFor = [] (int note)
        {
            P p; p.prepareToPlay (SR, 512);
            setParam (p, P::noteMapParameterID, 1.0f);
            settle (p);
            auto rr = renderProcessorLR (p, 0.6, note);
            return energyOf (rr.l) / std::max (energyOf (rr.r), 1.0e-20);
        };
        const double uj43 = panRatioFor (43), uj45 = panRatioFor (45), uj41 = panRatioFor (41);
        info ("UJAM pan ratios L/R: 41 %.2f, 43 %.2f, 45 %.2f", uj41, uj43, uj45);
        check (uj43 > 0.8 && uj43 < 1.25, "v1.1 UJAM render: 43 sounds Tom Mid (pan C)");
        check (uj45 > 1.6, "v1.1 UJAM render: 45 sounds Tom High (pan L25)");
        check (uj41 < 0.65, "v1.1 UJAM render: 41 sounds Tom Low (pan R25)");
        for (int note : { 47, 48, 50 })
        {
            P p; p.prepareToPlay (SR, 512);
            setParam (p, P::noteMapParameterID, 1.0f);
            settle (p);
            auto r = renderProcessor (p, 0.3, { { note, 1.0f } });
            check (r.peak < 1.0e-6, note == 47 ? "v1.1 UJAM render: note 47 is silent"
                                : note == 48 ? "v1.1 UJAM render: note 48 is silent"
                                             : "v1.1 UJAM render: note 50 is silent");
        }
    }
    {
        // Program change -> factory preset (deferred application
        // performed via applyPendingProgramChange, the same
        // function the message thread runs - see sendProgramChange).
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        setParam (p, P::presetParameterID, 2.0f);   // Deep Pew via the parameter
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 20.0f) < 0.05f,
               "v1.1 PC setup: Deep Pew applied (Tom Low Bend == 20 st)");
        sendProgramChange (p, 0);
        check (std::abs (getParam (p, P::presetParameterID) - 0.0f) < 0.01f
               && std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 12.0f) < 0.05f,
               "v1.1 PC 0 -> preset 001 Prototype 2026 (index 0, Tom Low Bend == 12 st)");
        sendProgramChange (p, 5);
        check (std::abs (getParam (p, P::presetParameterID) - 5.0f) < 0.01f
               && std::abs (getParam (p, P::voiceParamID (voiceHat, P::idxLevel)) - 1.6f) < 0.05f,
               "v1.1 PC 5 -> preset 006 Electro Disco (index 5, Hat Level == +1.6 dB; +3.0 before the v1.3.0 Master rebalance)");
        sendProgramChange (p, 11);
        check (std::abs (getParam (p, P::presetParameterID) - 11.0f) < 0.01f
               && std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 6.0f) < 0.05f,
               "v1.1 PC 11 -> preset 012 Init Kit (index 11, Tom Low Bend == 6 st)");
        sendProgramChange (p, 12);
        check (std::abs (getParam (p, P::presetParameterID) - 11.0f) < 0.01f
               && std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 6.0f) < 0.05f,
               "v1.1 PC 12 is ignored (preset unchanged)");
        sendProgramChange (p, 100);
        check (std::abs (getParam (p, P::presetParameterID) - 11.0f) < 0.01f,
               "v1.1 PC 100 is ignored (preset unchanged)");
    }
    {
        // The Note Map is a global setting: factory presets and
        // snapshots (the user-preset / A-B mechanism) never move it.
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::noteMapParameterID, 1.0f);   // UJAM
        settle (p);
        setParam (p, P::presetParameterID, 4.0f);    // Big Ballad
        settle (p);
        check (std::abs (getParam (p, P::noteMapParameterID) - 1.0f) < 0.01f,
               "v1.1: applying a factory preset does not change the Note Map");
        sendProgramChange (p, 1);
        check (std::abs (getParam (p, P::noteMapParameterID) - 1.0f) < 0.01f,
               "v1.1: a program change does not change the Note Map");
        auto snap = p.captureParameterSnapshot();    // captured with UJAM active
        setParam (p, P::noteMapParameterID, 0.0f);   // back to GM by hand
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::noteMapParameterID) - 0.0f) < 0.01f,
               "v1.1: applying a snapshot does not change the Note Map");
    }

    // ================= v1.2.0 checks =================
    {
        // New voices' parameter defaults (SPEC v1.2.0 section).
        P p;
        check (std::abs (getParam (p, P::voiceParamID (voiceSnare2, P::idxPitch)) - 235.0f) < 0.05f, "v1.2: default Snare 2 Pitch == 235 Hz (210 in v1.2.0; separated from Snare in v1.2.1)");
        check (std::abs (getParam (p, P::voiceParamID (voiceSnare2, P::idxDecay)) - 0.075f) < 0.002f, "v1.2: default Snare 2 Decay == 0.075 s (0.09 in v1.2.0)");
        check (std::abs (getParam (p, P::voiceParamID (voiceRim, P::idxPitch)) - 320.0f) < 0.05f, "v1.2: default Rim Pitch == 320 Hz");
        check (std::abs (getParam (p, P::voiceParamID (voiceRim, P::idxClick)) - 100.0f) < 0.01f, "v1.2: default Rim Click == 100 %");
        check (std::abs (getParam (p, P::voiceParamID (voiceCymbal, P::idxPitch)) - 330.0f) < 0.05f, "v1.2: default Cymbal Pitch == 330 Hz");
        check (std::abs (getParam (p, P::voiceParamID (voiceCymbal, P::idxDecay)) - 2.20f) < 0.01f, "v1.2: default Cymbal Decay == 2.20 s (1.20 in v1.2.0; raised in v1.2.1)");
    }
    {
        // Map tables: the v1.2 notes are identical in both maps.
        int art = 0;
        for (int map : { P::noteMapGM, P::noteMapUJAM })
        {
            const bool gm = map == P::noteMapGM;
            check (P::voiceForNote (37, art, map) == voiceRim, gm ? "v1.2 GM: 37 -> Rim" : "v1.2 UJAM: 37 -> Rim");
            check (P::voiceForNote (40, art, map) == voiceSnare2, gm ? "v1.2 GM: 40 -> Snare 2" : "v1.2 UJAM: 40 -> Snare 2");
            check (P::voiceForNote (44, art, map) == voiceHat && art == artSemi, gm ? "v1.2 GM: 44 -> Hat semi-open" : "v1.2 UJAM: 44 -> Hat semi-open");
            check (P::voiceForNote (49, art, map) == voiceCymbal && art == artDefault, gm ? "v1.2 GM: 49 -> Cymbal crash" : "v1.2 UJAM: 49 -> Cymbal crash");
            check (P::voiceForNote (51, art, map) == voiceCymbal && art == artAlt, gm ? "v1.2 GM: 51 -> Cymbal ride" : "v1.2 UJAM: 51 -> Cymbal ride");
        }
    }
    {
        // Semi-open hat: -40 dB time strictly between Closed and Open.
        auto hatT40 = [] (int articulation)
        {
            auto dsp = makeEngine (voiceHat, defaultVoiceParams (voiceHat));
            dsp.triggerWithArticulation (voiceHat, 1.0f, articulation);
            auto x = renderEngine (dsp, 1.2);
            return measureT40 (x);
        };
        const double tClosed = hatT40 (artDefault), tSemi = hatT40 (artSemi), tOpen = hatT40 (artAlt);
        info ("Hat -40 dB times: closed %.3f s, semi %.3f s, open %.3f s", tClosed, tSemi, tOpen);
        check (tClosed > 0.0 && tSemi > tClosed * 1.5, "v1.2: semi-open hat rings clearly longer than closed");
        check (tSemi > 0.0 && tOpen > 0.0 && tSemi < tOpen * 0.75, "v1.2: semi-open hat decays clearly sooner than open");
        check (tOpen < 0.32, "v1.2.1: open hat multiplier is x8 (v1.2.0's x12 measured 0.370 s)");
        // Semi-open is choked by a following Closed hit.
        auto dsp = makeEngine (voiceHat, defaultVoiceParams (voiceHat));
        dsp.triggerWithArticulation (voiceHat, 1.0f, artSemi);
        auto semi = renderEngine (dsp, 0.1);
        const double semiPeak = peakOf (semi, 0.0, 0.1);
        dsp.triggerWithArticulation (voiceHat, 1.0f, artDefault);
        auto after = renderEngine (dsp, 0.25);
        const double afterRms = rmsOf (after, 0.060, 0.080);
        info ("Hat semi choke: semi peak %.3f, RMS 60-80 ms after closed trigger %.5f", semiPeak, afterRms);
        check (semiPeak > 0.05 && afterRms < semiPeak * 0.01, "v1.2: semi-open hat is choked by a closed hit");
    }
    {
        // Two independent snares: different pitches per note, and
        // both can sound at once (energies add).
        auto setupProc = [] (P& p)
        {
            p.prepareToPlay (SR, 512);
            for (int v : { voiceSnare, voiceSnare2 })
            {
                setParam (p, P::voiceParamID (v, P::idxBend), 0.0f);
                setParam (p, P::voiceParamID (v, P::idxNoiseMix), 0.0f);
                setParam (p, P::voiceParamID (v, P::idxClick), 0.0f);
            }
            setParam (p, P::voiceParamID (voiceSnare, P::idxPitch), 185.0f);
            setParam (p, P::voiceParamID (voiceSnare2, P::idxPitch), 320.0f);
            settle (p);
        };
        double f38 = 0.0, f40 = 0.0, e38 = 0.0, e40 = 0.0, eBoth = 0.0;
        { P p; setupProc (p); auto r = renderProcessor (p, 0.35, { { 38, 0.6f } });
          f38 = fftPeakFreq (r.l.data(), (int) (0.080 * SR), 80, 700); e38 = energyOf (r.l); }
        { P p; setupProc (p); auto r = renderProcessor (p, 0.35, { { 40, 0.6f } });
          f40 = fftPeakFreq (r.l.data(), (int) (0.080 * SR), 80, 700); e40 = energyOf (r.l); }
        { P p; setupProc (p); auto r = renderProcessor (p, 0.35, { { 38, 0.6f }, { 40, 0.6f } });
          eBoth = energyOf (r.l); }
        info ("Snare pitches: note 38 FFT %.1f Hz, note 40 FFT %.1f Hz", f38, f40);
        std::printf ("  [info] Snare energies: 38 %.4f, 40 %.4f, both %.4f (sum %.4f)\n", e38, e40, eBoth, e38 + e40);
        check (f38 >= 150.0 && f38 <= 225.0, "v1.2: note 38 sounds Snare at its own pitch (~185 Hz)");
        check (f40 >= 270.0 && f40 <= 380.0, "v1.2: note 40 sounds Snare 2 at its own pitch (~320 Hz)");
        check (eBoth > 0.65 * (e38 + e40) && eBoth < 1.45 * (e38 + e40), "v1.2: both snares sound together (energies add)");
    }
    {
        // Rimshot: note 37 triggers only the rim voice; the default
        // rim sound is short.
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        renderProcessor (p, 0.03, { { 37, 1.0f } });
        check (p.isVoiceActive (voiceRim), "v1.2: note 37 activates the Rim voice");
        check (! p.isVoiceActive (voiceKick) && ! p.isVoiceActive (voiceSnare) && ! p.isVoiceActive (voiceSnare2)
               && ! p.isVoiceActive (voiceHat) && ! p.isVoiceActive (voiceCymbal),
               "v1.2: note 37 activates no other voice");
        auto dsp = makeEngine (voiceRim, defaultVoiceParams (voiceRim));
        dsp.trigger (voiceRim, 1.0f, false);
        auto x = renderEngine (dsp, 0.4);
        const double t40 = measureT40 (x);
        info ("Rim default -40 dB time: %.3f s", t40);
        check (t40 > 0.0 && t40 < 0.15, "v1.2: rimshot default is short (-40 dB in < 0.15 s)");
    }
    {
        // Cymbal: crash (49) and ride (51) share the voice; ride is
        // HIGHER in pitch (spectral centroid) and shorter than crash.
        auto dspC = makeEngine (voiceCymbal, defaultVoiceParams (voiceCymbal));
        dspC.triggerWithArticulation (voiceCymbal, 1.0f, artDefault);
        auto crash = renderEngine (dspC, 2.6);
        auto dspR = makeEngine (voiceCymbal, defaultVoiceParams (voiceCymbal));
        dspR.triggerWithArticulation (voiceCymbal, 1.0f, artAlt);
        auto ride = renderEngine (dspR, 2.6);
        // The centroid comparison uses partials-only renders: the
        // shared highpassed noise branch is identical for both
        // articulations and would swamp the cluster's pitch
        // difference (its centroid sits at ~11 kHz for both).
        auto cymTone = defaultVoiceParams (voiceCymbal);
        cymTone.noiseMix = 0.0f;
        auto dspCT = makeEngine (voiceCymbal, cymTone);
        dspCT.triggerWithArticulation (voiceCymbal, 1.0f, artDefault);
        auto crashTone = renderEngine (dspCT, 2.6);
        auto dspRT = makeEngine (voiceCymbal, cymTone);
        dspRT.triggerWithArticulation (voiceCymbal, 1.0f, artAlt);
        auto rideTone = renderEngine (dspRT, 2.6);
        const double cenCrash = spectralCentroid (crashTone.data(), (int) (0.5 * SR), 200, 16000);
        const double cenRide = spectralCentroid (rideTone.data(), (int) (0.5 * SR), 200, 16000);
        const double tCrash = measureT40 (crash), tRide = measureT40 (ride);
        info ("Cymbal centroids (0-0.5 s): crash %.0f Hz, ride %.0f Hz", cenCrash, cenRide);
        info ("Cymbal -40 dB times: crash %.3f s, ride %.3f s", tCrash, tRide);
        check (peakOf (crash, 0.0, 0.2) > 0.05 && peakOf (ride, 0.0, 0.2) > 0.05, "v1.2: crash and ride both sound");
        check (cenRide > cenCrash * 1.12, "v1.2: ride spectral centroid is measurably higher than crash");
        check (tCrash > tRide + 0.15, "v1.2: crash rings longer than ride");
        check (tCrash > 1.60, "v1.2.1: crash tail is far longer than the v1.2.0 engine's 1.035 s (new 2.2 s default)");
        {
            // v1.2.1 engine: spectral density - count significant
            // FFT peaks in the first 100 ms of the partials-only
            // crash render (the v1.2.0 six-partial engine yields
            // ~6; the 28-partial cluster must yield far more).
            const int numSamples = (int) (0.100 * SR);
            int order = 0; while ((1 << order) < numSamples) ++order;
            const int N = 1 << order;
            juce::dsp::FFT fft (order);
            std::vector<float> buf ((size_t) 2 * N, 0.0f);
            for (int i = 0; i < numSamples; ++i)
                buf[(size_t) i] = crashTone[(size_t) i] * (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (numSamples - 1)));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            float maxMag = 0.0f;
            for (int b = 1; b < N / 2; ++b) maxMag = std::max (maxMag, buf[(size_t) b]);
            const int bLo = std::max (2, (int) std::ceil (150.0 * N / SR));
            const int bHi = std::min (N / 2 - 2, (int) std::floor (10000.0 * N / SR));
            int peaks = 0;
            for (int b = bLo; b <= bHi; ++b)
                if (buf[(size_t) b] > 0.01f * maxMag && buf[(size_t) b] >= buf[(size_t) (b - 1)] && buf[(size_t) b] > buf[(size_t) (b + 1)])
                    ++peaks;
            info ("Cymbal v1.2.1: significant FFT peaks in the first 100 ms: %.0f", (double) peaks);
            check (peaks >= 15, "v1.2.1: crash spectrum is dense (>= 15 significant partial peaks; v1.2.0 engine: ~6)");
        }
        {
            // v1.2.1 engine: shimmer - the beating pairs make the
            // tail's short-window RMS fluctuate instead of sliding
            // smoothly down. Windows of 2048 samples, 0.5-1.5 s
            // of the partials-only crash render.
            double minR = 1.0e9, maxR = 0.0;
            const int win = 2048;
            for (int start = (int) (0.5 * SR); start + win <= (int) (1.5 * SR); start += win / 2)
            {
                const double r = rmsOf (crashTone, start / SR, (start + win) / SR);
                minR = std::min (minR, r); maxR = std::max (maxR, r);
            }
            const double ratio = maxR / std::max (minR, 1.0e-12);
            info ("Cymbal v1.2.1 shimmer: tail window RMS max/min ratio %.2f", ratio);
            check (ratio > 1.3, "v1.2.1: crash tail RMS fluctuates from partial beating (shimmer)");
        }
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        renderProcessor (p, 0.05, { { 49, 1.0f } });
        check (p.isVoiceActive (voiceCymbal), "v1.2: note 49 activates the Cymbal");
        P p2; p2.prepareToPlay (SR, 512);
        settle (p2);
        renderProcessor (p2, 0.05, { { 51, 1.0f } });
        check (p2.isVoiceActive (voiceCymbal), "v1.2: note 51 activates the Cymbal");
    }
    {
        // GUI preview path: a preview request produces sound with
        // no MIDI input at all (consumed at block start).
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        p.requestPreview (voiceKick);
        auto r = renderProcessor (p, 0.4);
        check (r.peak > 0.1, "v1.2: preview request sounds the Kick without MIDI");
        P p2; p2.prepareToPlay (SR, 512);
        settle (p2);
        p2.requestPreview (voiceHat);
        renderProcessor (p2, 0.03);
        check (p2.isVoiceActive (voiceHat), "v1.2: preview request activates the Hat");
        check (std::abs (getParam (p2, P::presetParameterID) - 0.0f) < 0.01f,
               "v1.2: preview does not touch the preset state");
    }
    {
        // Activity levels (the GUI highlight source): rise on a
        // trigger, fall back to ~0 after the voice decays.
        auto dsp = makeEngine (voiceKick, defaultVoiceParams (voiceKick));
        check (dsp.getActivityLevel (voiceKick) < 0.001f, "v1.2: activity is 0 before any trigger");
        dsp.trigger (voiceKick, 1.0f, false);
        renderEngine (dsp, 0.1);
        const float during = dsp.getActivityLevel (voiceKick);
        renderEngine (dsp, 3.0);
        const float after = dsp.getActivityLevel (voiceKick);
        info ("Activity: during %.3f, after 3 s of decay %.5f", (double) during, (double) after);
        check (during > 0.05f, "v1.2: activity rises after a trigger");
        check (after < 0.01f, "v1.2: activity falls to ~0 after the voice decays");
    }

    // ================= v1.2.0 hardware-character checks =================
    {
        // Attack pulse (trigger circuit, ~19 ms): with the pulse
        // enabled via the test hook, the first 19 ms of a tone-only
        // hard hit differ audibly from the disabled render, the
        // first-20 ms spectral peak sits well above the settled
        // pitch, and the settled pitch (300 ms+) is unchanged.
        auto params = defaultVoiceParams (voiceTomLow);
        params.bend = 0.0f; params.noiseMix = 0.0f; params.click = 0.0f; params.pan = 0.0f;
        auto dspOn = makeEngine (voiceTomLow, params);
        dspOn.trigger (voiceTomLow, 1.0f, false);
        auto on = renderEngine (dspOn, 0.6);
        auto dspOff = makeEngine (voiceTomLow, params);
        dspOff.attackPulseEnabled = false;
        dspOff.trigger (voiceTomLow, 1.0f, false);
        auto off = renderEngine (dspOff, 0.6);
        double maxDiff = 0.0;
        for (int i = 0; i < (int) (0.019 * SR); ++i)
            maxDiff = std::max (maxDiff, (double) std::abs (on[(size_t) i] - off[(size_t) i]));
        const double peakOn = fftPeakFreq (on.data(), (int) (0.010 * SR), 30, 1200);
        const double peakOff = fftPeakFreq (off.data(), (int) (0.010 * SR), 30, 1200);
        const double settledOn = fftPeakFreq (on.data() + (int) (0.300 * SR), (int) (0.200 * SR), 30, 800);
        const double settledOff = fftPeakFreq (off.data() + (int) (0.300 * SR), (int) (0.200 * SR), 30, 800);
        std::printf ("  [info] Attack pulse: max |diff| in 19 ms %.3f, first-10 ms peak on %.0f Hz / off %.0f Hz, settled on %.0f Hz / off %.0f Hz\n",
                     maxDiff, peakOn, peakOff, settledOn, settledOff);
        check (maxDiff > 0.05, "v1.2 HW: attack pulse changes the first 19 ms");
        check (peakOn > 130.0 && peakOn > peakOff * 1.3, "v1.2 HW: attack pulse lifts the first-10 ms spectral peak");
        check (std::abs (settledOn - settledOff) <= 0.12 * settledOff, "v1.2 HW: attack pulse leaves the settled pitch unchanged");
    }
    {
        // Snare card: NO filter sweep - the noise brightness late
        // in the decay stays close to the early brightness, unlike
        // a tom-style swept render with the same noise decay time.
        auto snareParams = defaultVoiceParams (voiceSnare);
        snareParams.noiseMix = 1.0f; snareParams.click = 0.0f; snareParams.bend = 0.0f;
        snareParams.decay = 0.5f; snareParams.noiseTone = 6500.0f; snareParams.pan = 0.0f;
        auto dspS = makeEngine (voiceSnare, snareParams);
        dspS.trigger (voiceSnare, 0.9f, false);
        auto sn = renderEngine (dspS, 1.0);
        auto tomParams = defaultVoiceParams (voiceTomMid);
        tomParams.noiseMix = 1.0f; tomParams.click = 0.0f; tomParams.bend = 0.0f;
        tomParams.decay = 1.143f; // x 0.7 ratio = same 0.80 s noise decay as the snare's 0.5 x 1.6
        tomParams.noiseTone = 6500.0f; tomParams.pan = 0.0f;
        auto dspT = makeEngine (voiceTomMid, tomParams);
        dspT.trigger (voiceTomMid, 0.9f, false);
        auto tm = renderEngine (dspT, 1.0);
        const int e0 = (int) (0.02 * SR), el = (int) (0.10 * SR);
        const int l0 = (int) (0.55 * SR), ll = (int) (0.20 * SR);
        const double snEarly = spectralCentroid (sn.data() + e0, el, 300, 16000);
        const double snLate = spectralCentroid (sn.data() + l0, ll, 300, 16000);
        const double tmEarly = spectralCentroid (tm.data() + e0, el, 300, 16000);
        const double tmLate = spectralCentroid (tm.data() + l0, ll, 300, 16000);
        std::printf ("  [info] Snare no-sweep: centroid early %.0f Hz, late %.0f Hz (ratio %.2f); swept tom early %.0f Hz, late %.0f Hz\n",
                     snEarly, snLate, snLate / std::max (snEarly, 1.0), tmEarly, tmLate);
        check (snLate > 0.55 * snEarly, "v1.2 HW: snare noise centroid late stays within 55 % of early (no sweep)");
        check (tmLate < tmEarly * 0.90, "v1.2 HW: tom noise centroid falls over the decay (sweep active, unlike the snare)");
    }
    {
        // Snare card: velocity-scaled noise FM. Observable: the
        // FM diffuses the tone's phase, so power leaves the
        // carrier core (+/- 12 Hz around the fundamental) for a
        // broad pedestal. Isolated with the test hook (same hard
        // hit, modulation on vs off - saturation etc. identical),
        // and velocity-scaled (hard vs soft, modulation on). The
        // window starts at 25 ms so the attack pulse (gone by
        // ~19 ms) plays no part.
        auto params = defaultVoiceParams (voiceSnare);
        params.noiseMix = 0.0f; params.bend = 0.0f; params.click = 0.0f;
        params.pitch = 185.0f; params.decay = 0.5f; params.pan = 0.0f;
        auto dspOn = makeEngine (voiceSnare, params);
        dspOn.trigger (voiceSnare, 1.0f, false);
        auto hardOn = renderEngine (dspOn, 0.30);
        auto dspOff = makeEngine (voiceSnare, params);
        dspOff.snareModEnabled = false;
        dspOff.trigger (voiceSnare, 1.0f, false);
        auto hardOff = renderEngine (dspOff, 0.30);
        auto dspSoft = makeEngine (voiceSnare, params);
        dspSoft.trigger (voiceSnare, 0.15f, false);
        auto softOn = renderEngine (dspSoft, 0.30);
        const int w0 = (int) (0.025 * SR), wl = (int) (0.24 * SR);
        const double cOn = carrierCoreFraction (hardOn.data() + w0, wl, 185.0, 60, 900, 12);
        const double cOff = carrierCoreFraction (hardOff.data() + w0, wl, 185.0, 60, 900, 12);
        const double cSoft = carrierCoreFraction (softOn.data() + w0, wl, 185.0, 60, 900, 12);
        std::printf ("  [info] Snare FM: carrier-core fraction hard/on %.3f, hard/off %.3f, soft/on %.3f\n", cOn, cOff, cSoft);
        check (cOn < cOff - 0.05, "v1.2 HW: noise FM moves power out of the snare tone's carrier core");
        check (cSoft > cOn + 0.05, "v1.2 HW: snare FM depth scales with velocity (soft hit stays clean)");
    }

    // ================= v1.2.1 regression checks =================
    {
        // Voice switching must not write any parameter (user bug
        // report, 2026-12-10): edit Tom Low, switch to Kick, and
        // the Tom Low edits must survive; a round-robin through
        // every pad must leave the full parameter snapshot
        // untouched. (The editor opened on Tom Low until v1.3.0;
        // it opens on Kick now, so select Tom Low first.)
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto sliders = findSliders (*ed);
        check ((int) sliders.size() == P::numVoiceParams + 2, "v1.2.1 setup: editor exposes 8 voice knobs + Master + Vel Sens sliders");
        clickPad (*ed, "TOM L");
        auto* pitchSlider = sliders[(size_t) P::idxPitch];
        pitchSlider->setValue (60.0, juce::sendNotificationSync);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxPitch)) - 60.0f) < 0.15f,
               "v1.2.1 setup: knob edit writes the selected voice's Pitch");
        const auto before = p.captureParameterSnapshot();
        clickPad (*ed, "KICK");
        std::printf ("  [info] After switching Tom Low -> Kick: Tom Low Pitch = %.2f (was edited to 60)\n",
                     (double) getParam (p, P::voiceParamID (voiceTomLow, P::idxPitch)));
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxPitch)) - 60.0f) < 0.15f,
               "v1.2.1: switching voice keeps the previous voice's edits");
        for (auto* name : { "SNARE", "SNARE 2", "RIM", "TOM H", "TOM M", "HAT", "CYMBAL", "KICK", "TOM L" })
            clickPad (*ed, name);
        check (p.captureParameterSnapshot() == before,
               "v1.2.1: switching through all voices writes no parameter");
        clickPad (*ed, "KICK");
        pitchSlider->setValue (70.0, juce::sendNotificationSync);
        check (std::abs (getParam (p, P::voiceParamID (voiceKick, P::idxPitch)) - 70.0f) < 0.15f,
               "v1.2.1 setup: knob edit writes Kick Pitch while Kick is selected");
        clickPad (*ed, "TOM L");
        check (std::abs (getParam (p, P::voiceParamID (voiceKick, P::idxPitch)) - 70.0f) < 0.15f
               && std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxPitch)) - 60.0f) < 0.15f,
               "v1.2.1: two voices' edits both survive switching between them");
        check (std::abs (pitchSlider->getValue() - 60.0) < 0.15,
               "v1.2.1: knob shows the selected voice's own value after switching back");
    }
    {
        // Preset re-selection through the REAL editor path
        // (v1.2.1): the editor's own popup menu reports every
        // chosen item id - including the currently shown one -
        // to applyPresetMenuChoice(), which is what runs below
        // (menu id = factory index + 1). Before the fix, the
        // stock ComboBox never even fired onChange for a
        // re-selection, and merely re-setting the preset CHOICE
        // parameter changed nothing in the processor's poll.
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* editor = static_cast<ReviDrumVAudioProcessorEditor*> (ed.get());
        settle (p);
        editor->applyPresetMenuChoice (3);   // factory preset 003 Deep Pew
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 20.0f) < 0.05f,
               "v1.2.1 setup: menu choice applies Deep Pew (Tom Low Bend == 20 st)");
        setParam (p, P::voiceParamID (voiceTomLow, P::idxBend), 7.0f);   // user edit afterwards
        editor->applyPresetMenuChoice (3);   // re-select the SAME preset
        settle (p);
        std::printf ("  [info] After re-selecting preset 003: Tom Low Bend = %.2f (preset value is 20)\n",
                     (double) getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)));
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 20.0f) < 0.05f,
               "v1.2.1: re-selecting the current preset re-applies it");
        setParam (p, P::voiceParamID (voiceTomLow, P::idxBend), 7.0f);
        editor->applyPresetMenuChoice (1);   // a different preset still applies normally
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 12.0f) < 0.05f,
               "v1.2.1: choosing a different preset still applies it (001 Prototype 2026)");
    }
    {
        // v1.2.2 regression checks (user report on v1.2.1): after
        // selecting a preset once, the menu would not open again.
        // Root cause (SPEC section 13): the v1.2.1 fix overrode
        // ComboBox::showPopup(), but every route to the menu goes
        // through ComboBox::showPopupIfNotActive(), which latches
        // the private menuActive flag; only the STOCK showPopup
        // clears it (via its finished callback -> hidePopup()).
        // The override never cleared it, so the first menu worked
        // and every later click was swallowed. v1.2.2 replaces
        // the ComboBox with a plain button: openPresetMenu() is
        // the button's whole click path and holds no state, so
        // the presenter must be reached on EVERY call. A fake
        // presenter (the editor's documented test hook) captures
        // the built menu and the result callback instead of
        // showing a real PopupMenu headlessly.
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* editor = static_cast<ReviDrumVAudioProcessorEditor*> (ed.get());
        settle (p);
        juce::PopupMenu capturedMenu;
        std::function<void (int)> capturedCallback;
        int presenterCalls = 0;
        editor->setPresetMenuPresenter ([&] (juce::PopupMenu menu, std::function<void (int)> cb)
        {
            ++presenterCalls;
            capturedMenu = menu;
            capturedCallback = cb;
        });
        editor->openPresetMenu();
        editor->openPresetMenu();
        editor->openPresetMenu();
        check (presenterCalls == 3 && editor->getPresetMenuOpenCount() == 3,
               "v1.2.2: preset menu opens on every trigger, indefinitely (3 of 3 reached the presenter)");
        bool anyTicked = false, tickedIsCurrent = false;
        for (juce::PopupMenu::MenuItemIterator it (capturedMenu, true); it.next();)
            if (it.getItem().isTicked) { anyTicked = true; tickedIsCurrent = it.getItem().itemID == 1; }
        check (anyTicked && tickedIsCurrent,
               "v1.2.2: preset menu ticks the currently shown preset (001)");
        // Choosing through the captured callback is the real
        // async result path: apply 003, edit, re-select 003 -
        // the v1.2.1 re-apply behaviour must survive the rewrite.
        capturedCallback (3);
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 20.0f) < 0.05f,
               "v1.2.2 setup: menu choice applies Deep Pew (Tom Low Bend == 20 st)");
        setParam (p, P::voiceParamID (voiceTomLow, P::idxBend), 7.0f);
        editor->openPresetMenu();
        capturedCallback (3);   // re-select the SAME preset via the menu
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxBend)) - 20.0f) < 0.05f,
               "v1.2.2: re-selecting the current preset via the menu re-applies it");
        const auto snapBeforeDismiss = p.captureParameterSnapshot();
        editor->openPresetMenu();
        capturedCallback (0);   // dismissed without choosing
        settle (p);
        check (p.captureParameterSnapshot() == snapBeforeDismiss,
               "v1.2.2: dismissing the preset menu changes nothing");
        check (editor->getPresetMenuOpenCount() == 5,
               "v1.2.2: menu open count keeps rising - no latch anywhere");
    }
    {
        // v1.2.2 pad order (user request): the toms run LOW /
        // MID / HIGH left to right. Display order only - the
        // position -> voice mapping (selection, editing label,
        // knob binding, preview) must still follow the voice.
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        settle (p);
        std::vector<juce::Button*> pads;
        for (auto* child : ed->getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (child))
                if (b->getWidth() == 88 && b->getHeight() == 84)
                    pads.push_back (b);
        std::sort (pads.begin(), pads.end(),
                   [] (juce::Button* a, juce::Button* b) { return a->getX() < b->getX(); });
        const juce::StringArray expected { "KICK", "SNARE", "SNARE 2", "RIM", "TOM L", "TOM M", "TOM H", "HAT", "CYMBAL" };
        bool orderOk = (int) pads.size() == expected.size();
        juce::String actual;
        for (int i = 0; i < (int) pads.size(); ++i)
        {
            if (i > 0) actual += " / ";
            actual += pads[(size_t) i]->getButtonText();
            if (i < expected.size() && pads[(size_t) i]->getButtonText() != expected[i]) orderOk = false;
        }
        std::printf ("  [info] Pad order left-to-right: %s\n", actual.toRawUTF8());
        check (orderOk, "v1.2.2: pads run KICK / SNARE / SNARE 2 / RIM / TOM L / TOM M / TOM H / HAT / CYMBAL");
        // The 5th pad must BE Tom Low: click KICK first (so the
        // TOM L click is a real change), then the 5th pad.
        pads[0]->setToggleState (true, juce::sendNotification);
        pads[4]->setToggleState (true, juce::sendNotification);
        juce::String editingText;
        for (auto* child : ed->getChildren())
            if (auto* l = dynamic_cast<juce::Label*> (child))
                if (l->getText().startsWith ("Editing:"))
                    editingText = l->getText();
        check (editingText == "Editing: TOM LOW",
               "v1.2.2: clicking the 5th pad selects TOM LOW for editing");
        auto sliders = findSliders (*ed);
        const float tomHighBefore = getParam (p, P::voiceParamID (voiceTomHigh, P::idxPitch));
        sliders[(size_t) P::idxPitch]->setValue (75.0, juce::sendNotificationSync);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxPitch)) - 75.0f) < 0.15f
               && std::abs (getParam (p, P::voiceParamID (voiceTomHigh, P::idxPitch)) - tomHighBefore) < 0.01f,
               "v1.2.2: knobs under the 5th pad bind TOM LOW, not TOM HIGH");
        // Preview follows the voice too: click away and back to
        // the 5th pad, render a short burst, and TOM LOW's
        // activity must rise while TOM HIGH stays silent.
        pads[0]->setToggleState (true, juce::sendNotification);
        pads[4]->setToggleState (true, juce::sendNotification);
        renderProcessor (p, 0.05, {});
        std::printf ("  [info] After 5th-pad preview: activity TOM LOW = %.3f, TOM HIGH = %.3f\n",
                     (double) p.getVoiceActivity (voiceTomLow), (double) p.getVoiceActivity (voiceTomHigh));
        check (p.getVoiceActivity (voiceTomLow) > 0.05f && p.getVoiceActivity (voiceTomHigh) < 0.01f,
               "v1.2.2: the 5th pad previews TOM LOW");
    }
    {
        // v1.2.1 decay shortening (user request): tom defaults,
        // one representative preset's tom decays, and a measured
        // -40 dB time for the default Tom Low.
        P p;
        check (std::abs (getParam (p, P::voiceParamID (voiceTomHigh, P::idxDecay)) - 0.35f) < 0.005f, "v1.2.1: default Tom High Decay == 0.35 s (0.42 in v1.2.0)");
        check (std::abs (getParam (p, P::voiceParamID (voiceTomMid, P::idxDecay)) - 0.40f) < 0.005f, "v1.2.1: default Tom Mid Decay == 0.40 s (0.48 in v1.2.0)");
        check (std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxDecay)) - 0.45f) < 0.005f, "v1.2.1: default Tom Low Decay == 0.45 s (0.55 in v1.2.0)");
        p.prepareToPlay (SR, 512);
        settle (p);
        setParam (p, P::presetParameterID, 2.0f);   // Deep Pew
        settle (p);
        check (std::abs (getParam (p, P::voiceParamID (voiceTomHigh, P::idxDecay)) - 0.53f) < 0.005f
               && std::abs (getParam (p, P::voiceParamID (voiceTomMid, P::idxDecay)) - 0.60f) < 0.005f
               && std::abs (getParam (p, P::voiceParamID (voiceTomLow, P::idxDecay)) - 0.68f) < 0.005f,
               "v1.2.1: Deep Pew tom decays scaled to ~75 % (0.53 / 0.60 / 0.68 s)");
        auto params = defaultVoiceParams (voiceTomLow);
        params.bend = 0.0f; params.noiseMix = 0.0f; params.click = 0.0f; params.pan = 0.0f;
        auto dsp = makeEngine (voiceTomLow, params);
        dsp.trigger (voiceTomLow, 1.0f, false);
        auto x = renderEngine (dsp, 1.0);
        const double t40 = measureT40 (x);
        info ("Tom Low default (Decay 0.45 s): measured -40 dB time %.3f s", t40);
        check (t40 > 0.45 * 0.85 && t40 < 0.45 * 1.15, "v1.2.1: default Tom Low -40 dB time matches the shortened Decay");
    }
    {
        // v1.2.1 snare-pair audit (user report): in EVERY factory
        // preset, SNARE and SNARE 2 must differ clearly - Pitch
        // by >= 8 Hz, Decay by >= ~13 %, and at least one of
        // Noise Tone (>= 400 Hz), Noise/Tone (>= 6 pts) or Click
        // (>= 8 pts). Guards against a future preset edit
        // silently re-duplicating the pair.
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        for (int idx = 0; idx < 12; ++idx)
        {
            setParam (p, P::presetParameterID, (float) idx);
            settle (p);
            const float p1 = getParam (p, P::voiceParamID (voiceSnare, P::idxPitch));
            const float p2 = getParam (p, P::voiceParamID (voiceSnare2, P::idxPitch));
            const float d1 = getParam (p, P::voiceParamID (voiceSnare, P::idxDecay));
            const float d2 = getParam (p, P::voiceParamID (voiceSnare2, P::idxDecay));
            const float nt1 = getParam (p, P::voiceParamID (voiceSnare, P::idxNoiseTone));
            const float nt2 = getParam (p, P::voiceParamID (voiceSnare2, P::idxNoiseTone));
            const float nm1 = getParam (p, P::voiceParamID (voiceSnare, P::idxNoiseMix));
            const float nm2 = getParam (p, P::voiceParamID (voiceSnare2, P::idxNoiseMix));
            const float c1 = getParam (p, P::voiceParamID (voiceSnare, P::idxClick));
            const float c2 = getParam (p, P::voiceParamID (voiceSnare2, P::idxClick));
            const bool distinct = std::abs (p2 - p1) >= 8.0f
                && (d2 < d1 * 0.87f || d2 > d1 * 1.15f)
                && (std::abs (nt2 - nt1) >= 400.0f || std::abs (nm2 - nm1) >= 6.0f || std::abs (c2 - c1) >= 8.0f);
            const auto msg = juce::String::formatted ("v1.2.1: preset %03d SNARE / SNARE 2 are clearly distinct (%.0f Hz / %.3f s vs %.0f Hz / %.3f s)",
                                                      idx + 1, (double) p1, (double) d1, (double) p2, (double) d2);
            check (distinct, msg.toRawUTF8());
        }
    }

    // ================= v1.3.0 checks =================
    {
        // Master exclusion (user request, 2026-12-12): Master is
        // a final trim at 0 dB that no preset mechanism
        // may touch. The kit loudness differences the presets
        // used to express via Master (80 % / 85 %) now live in
        // the per-voice Levels (SPEC section 14).
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        setParam (p, P::masterParameterID, -3.7f);
        const float masterBefore = getParam (p, P::masterParameterID);
        for (int idx = 0; idx < 12; ++idx)
        {
            setParam (p, P::presetParameterID, (float) idx);
            settle (p);
            const auto msg = juce::String::formatted ("v1.3.0: factory preset %03d leaves Master bit-identical (%.1f dB)",
                                                      idx + 1, (double) getParam (p, P::masterParameterID));
            check (getParam (p, P::masterParameterID) == masterBefore, msg.toRawUTF8());
        }
        sendProgramChange (p, 5);
        check (getParam (p, P::masterParameterID) == masterBefore,
               "v1.3.0: a program change leaves Master bit-identical");
        // Snapshots (user presets / A/B) neither capture nor
        // apply Master.
        auto snap = p.captureParameterSnapshot();
        check (snap.values.find (P::masterParameterID) == snap.values.end(),
               "v1.3.0: captured snapshot contains no Master entry");
        // A pre-v1.3.0 snapshot that DOES contain Master (old
        // user preset / A/B slot) must have it ignored on load,
        // while its other values still apply.
        keisoplug::ParameterSnapshot legacy;
        legacy.initialised = true;
        legacy.values[P::masterParameterID] = 11.0f;   // in-range dB value; must still be ignored
        legacy.values[P::velSensParameterID] = 66.0f;
        p.applyParameterSnapshot (legacy);
        check (getParam (p, P::masterParameterID) == masterBefore
               && std::abs (getParam (p, P::velSensParameterID) - 66.0f) < 0.01f,
               "v1.3.0: legacy snapshot's stored Master is ignored, other values apply");
        // A/B toggle and copy never move Master.
        setParam (p, P::masterParameterID, -7.5f);
        p.copyABSlotAToB();
        setParam (p, P::masterParameterID, 6.0f);
        p.setActiveABSlot (1);
        check (getParam (p, P::masterParameterID) == 6.0f,
               "v1.3.0: switching to B leaves Master untouched");
        p.setActiveABSlot (0);
        check (getParam (p, P::masterParameterID) == 6.0f,
               "v1.3.0: switching back to A leaves Master untouched");
        // User preset save/load never moves Master.
        const juce::String name = "Master Exclusion Self Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::velSensParameterID, 44.0f);
        check (p.saveUserPreset (name), "v1.3.0 setup: user preset save");
        setParam (p, P::masterParameterID, -12.0f);
        setParam (p, P::velSensParameterID, 9.0f);
        check (p.loadUserPreset (name)
               && getParam (p, P::masterParameterID) == -12.0f
               && std::abs (getParam (p, P::velSensParameterID) - 44.0f) < 0.01f,
               "v1.3.0: user preset load restores the kit but leaves Master untouched");
        check (p.deleteUserPreset (name), "v1.3.0 setup: user preset delete");
    }
    {
        // Rebalance values + muted voices stay muted (SPEC
        // section 14): 80 % kits sit at the -1.9 dB default
        // Level, 85 % kits at -1.4 dB, explicit Levels carry
        // their offset, -60 dB mutes are un-offset.
        P p; p.prepareToPlay (SR, 512);
        settle (p);
        auto levelOf = [&p] (int v) { return getParam (p, P::voiceParamID (v, P::idxLevel)); };
        setParam (p, P::presetParameterID, 0.0f);   // 001, was Master 80 %
        settle (p);
        check (std::abs (levelOf (voiceKick) + 1.9f) < 0.01f
               && std::abs (levelOf (voiceCymbal) + 1.9f) < 0.01f,
               "v1.3.0: preset 001 voice Levels == -1.9 dB (old Master 80 % baked in)");
        setParam (p, P::presetParameterID, 3.0f);   // 004, was Master 85 %
        settle (p);
        check (std::abs (levelOf (voiceKick) + 1.4f) < 0.01f
               && std::abs (levelOf (voiceSnare) + 1.4f) < 0.01f,
               "v1.3.0: preset 004 voice Levels == -1.4 dB (old Master 85 % baked in)");
        setParam (p, P::presetParameterID, 9.0f);   // 010, was 85 %, muted voices
        settle (p);
        check (std::abs (levelOf (voiceKick) + 1.4f) < 0.01f
               && levelOf (voiceTomLow) == -60.0f
               && levelOf (voiceSnare2) == -60.0f
               && levelOf (voiceRim) == -60.0f
               && levelOf (voiceCymbal) == -60.0f,
               "v1.3.0: preset 010 sounding voices at -1.4 dB, muted voices stay at -60 dB");
        setParam (p, P::presetParameterID, 10.0f);  // 011, was 80 %, explicit -9 dB
        settle (p);
        check (std::abs (levelOf (voiceKick) + 1.9f) < 0.01f
               && std::abs (levelOf (voiceSnare) + 10.9f) < 0.01f,
               "v1.3.0: preset 011 explicit Levels carry the offset (-9.0 -> -10.9 dB)");
    }
    {
        // Loudness equivalence, rendered: the same hits through
        // (new preset Levels + Master 0 dB) vs a reconstruction
        // of the pre-v1.3.0 state (old Levels + old Master) must
        // match within 0.1 dB RMS. The only intended difference
        // is the 0.1 dB-grid rounding of the offset (+0.04 dB
        // for 80 % kits, +0.01 dB for 85 % kits). Fresh
        // processors render deterministically, so the noise is
        // identical in both renders.
        // The old percent Master is reconstructed as its dB
        // equivalent on the new 0.1 dB grid (80 % = -1.94 dB ->
        // -1.9 dB, 85 % = -1.41 dB -> -1.4 dB), matching the
        // rounded Level offsets.
        struct Case { int preset; float oldMasterDb; float usedOffsetDb; const char* name; };
        const Case cases[] = {
            { 0, -1.9f, -1.9f, "001 Prototype 2026 (was Master 80 %)" },
            { 5, -1.4f, -1.4f, "006 Electro Disco (was Master 85 %)" },
            { 9, -1.4f, -1.4f, "010 Minimal Electro (was Master 85 %, muted voices)" },
            { 10, -1.9f, -1.9f, "011 Timpani Toms (was Master 80 %, explicit Levels)" },
        };
        const std::vector<std::pair<int, float>> hits { { 36, 1.0f }, { 38, 1.0f }, { 42, 1.0f },
                                                        { 41, 1.0f }, { 49, 1.0f } };
        for (const auto& c : cases)
        {
            double energyNew = 0.0, energyOld = 0.0;
            {
                P p; p.prepareToPlay (SR, 512);
                setParam (p, P::masterParameterID, 0.0f);
                settle (p);
                setParam (p, P::presetParameterID, (float) c.preset);
                settle (p);
                energyNew = energyOf (renderProcessor (p, 1.0, hits).l);
            }
            {
                P p; p.prepareToPlay (SR, 512);
                settle (p);
                setParam (p, P::presetParameterID, (float) c.preset);
                settle (p);
                // Reconstruct the pre-v1.3.0 Levels and Master.
                for (int v = 0; v < numDrumVoices; ++v)
                {
                    const float lvl = getParam (p, P::voiceParamID (v, P::idxLevel));
                    if (lvl > -59.5f)
                        setParam (p, P::voiceParamID (v, P::idxLevel), lvl - c.usedOffsetDb);
                }
                setParam (p, P::masterParameterID, c.oldMasterDb);
                settle (p, 0.5);   // let the Master smoothing arrive
                energyOld = energyOf (renderProcessor (p, 1.0, hits).l);
            }
            const double diffDb = 10.0 * std::log10 (energyNew / std::max (energyOld, 1.0e-20));
            std::printf ("  [info] Equivalence %s: new-vs-old RMS diff = %+.3f dB\n", c.name, diffDb);
            const auto msg = juce::String::formatted ("v1.3.0: %s sounds the same at Master 0 dB (RMS diff %+.3f dB)",
                                                      c.name, diffDb);
            check (std::abs (diffDb) < 0.1, msg.toRawUTF8());
        }
    }
    {
        // Master dB slider gain (v1.3.0 follow-up): 0 dB is
        // unity (the equivalence checks above render at 0 dB),
        // +6 dB doubles the amplitude, and the -24 dB floor is
        // a finite, non-silent 0.063x. A quiet kick keeps the
        // safety soft clipper (linear to 0.8) out of the way.
        auto renderAtMaster = [] (float masterDb)
        {
            P p; p.prepareToPlay (SR, 512);
            setParam (p, P::masterParameterID, masterDb);
            settle (p, 0.5);   // let the Master smoothing arrive
            return renderProcessor (p, 0.5, { { 36, 0.25f } });
        };
        const auto at0 = renderAtMaster (0.0f);
        const auto atPlus6 = renderAtMaster (6.0f);
        const auto atMin = renderAtMaster (-24.0f);
        const double e0 = energyOf (at0.l);
        const double ratioPlus6 = std::sqrt (energyOf (atPlus6.l) / std::max (e0, 1.0e-20));
        const double ratioMin = std::sqrt (energyOf (atMin.l) / std::max (e0, 1.0e-20));
        std::printf ("  [info] Master gain: +6 dB amplitude ratio %.3f (expect ~1.995), -24 dB ratio %.4f (expect ~0.0631)\n",
                     ratioPlus6, ratioMin);
        check (at0.finite && at0.peak > 0.01 && at0.peak < 0.8,
               "v1.3.0: Master 0 dB render is finite, audible and below the soft clipper");
        check (std::abs (ratioPlus6 - 1.9953) < 0.02,
               "v1.3.0: Master +6 dB doubles the amplitude");
        check (atMin.finite && std::abs (ratioMin - 0.0631) < 0.002 && atMin.peak > 0.0,
               "v1.3.0: Master -24 dB floor is finite, non-silent and ~0.063x");
        // Editor shape: Master is a horizontal slider showing
        // dB, Vel Sens stays rotary.
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto sliders = findSliders (*ed);
        // Order: 8 voice knobs, then Master, then Vel Sens.
        auto* masterUi = sliders.size() > (size_t) P::numVoiceParams ? sliders[(size_t) P::numVoiceParams] : nullptr;
        auto* velUi = sliders.size() > (size_t) P::numVoiceParams + 1 ? sliders[(size_t) P::numVoiceParams + 1] : nullptr;
        check (masterUi != nullptr && masterUi->getSliderStyle() == juce::Slider::LinearHorizontal
               && std::abs (masterUi->getValue()) < 0.01
               && masterUi->getTextFromValue (masterUi->getValue()).contains ("dB"),
               "v1.3.0: Master is a horizontal slider at 0.0 dB with a dB readout");
        check (velUi != nullptr && velUi->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag,
               "v1.3.0: Vel Sens remains a rotary knob");
    }
    {
        // Initial selection (pending item from 2026-12-10,
        // included in v1.3.0): the editor opens with KICK
        // selected, not TOM LOW.
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        juce::String editingText;
        for (auto* child : ed->getChildren())
            if (auto* l = dynamic_cast<juce::Label*> (child))
                if (l->getText().startsWith ("Editing:"))
                    editingText = l->getText();
        auto* kickPad = findPadButton (*ed, "KICK");
        check (editingText == "Editing: KICK" && kickPad != nullptr && kickPad->getToggleState(),
               "v1.3.0: editor opens with KICK selected");
    }
    {
        // Bottom-strip layout rework (v1.3.0, user request
        // 2026-12-12): the note-map explanatory text is gone,
        // the Master slider is wide, Vel Sens is a full-size
        // knob cell, and the GM/UJAM toggle still switches the
        // map through the real button path.
        P p; p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        bool hasSummaryText = false;
        for (auto* child : ed->getChildren())
            if (auto* l = dynamic_cast<juce::Label*> (child))
                if (l->getText().contains ("Program Change") || l->getText().contains ("KICK 35"))
                    hasSummaryText = true;
        check (! hasSummaryText,
               "v1.3.0 layout: no note-map explanatory text in the GUI");
        auto sliders = findSliders (*ed);
        auto* masterUi = sliders.size() > (size_t) P::numVoiceParams ? sliders[(size_t) P::numVoiceParams] : nullptr;
        auto* velUi = sliders.size() > (size_t) P::numVoiceParams + 1 ? sliders[(size_t) P::numVoiceParams + 1] : nullptr;
        check (masterUi != nullptr && masterUi->getWidth() >= 400
               && velUi != nullptr && velUi->getWidth() == 106 && velUi->getHeight() == 100,
               "v1.3.0 layout: Master slider wide (>=400 px), Vel Sens full-size 106x100 cell");
        auto* gmButton = findPadButton (*ed, "GM");
        auto* ujamButton = findPadButton (*ed, "UJAM");
        bool toggleOk = gmButton != nullptr && ujamButton != nullptr
                        && std::abs (getParam (p, P::noteMapParameterID) - 0.0f) < 0.01f;
        if (toggleOk)
        {
            ujamButton->setToggleState (true, juce::sendNotification);
            toggleOk = std::abs (getParam (p, P::noteMapParameterID) - 1.0f) < 0.01f;
            gmButton->setToggleState (true, juce::sendNotification);
            toggleOk = toggleOk && std::abs (getParam (p, P::noteMapParameterID) - 0.0f) < 0.01f;
        }
        check (toggleOk, "v1.3.0 layout: GM/UJAM toggle still switches the note map");
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
