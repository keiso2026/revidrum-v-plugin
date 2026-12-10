# ReviDrum V - Progress

## 2026-12-10 - Spec approval
- SPEC.md v0.1 approved by the user ("このまま進めて"), all 7
  decision points as recommended: name ReviDrum V / code RDV5,
  5 drums + synthesized Hi-Hat, stereo only, Bend time fixed at
  0.55 x Decay, hardware-style velocity with one global Vel Sens,
  snare noise tail as a fixed internal, hexagonal voice buttons.
- The offline sound prototype (~/workspace/simmons-prototype/)
  was auditioned before the spec; its parameter values are the
  SPEC section 4 defaults.

## 2026-12-10 - v1.0.0 source implementation
- Started from ~/workspace/vst-template/ copied into this folder
  (SPEC.md preserved, SPEC-template.md removed). All placeholders
  replaced (`grep -rn '__'` = 0): ReviDrum V / ReviDrumV /
  REVIDRUMV / RDV5 / code hex 52445635 / com.keiso.revidrumv /
  1.0.0 / VST3 category Instrument / AU kAudioUnitType_MusicDevice.
- Instrument adaptation (as in ReviChip 77 / 89): IS_SYNTH TRUE,
  NEEDS_MIDI_INPUT TRUE, output-only bus, acceptsMidi() true,
  sample-accurate MIDI handling in the processor, no JUCE ADSR.
  The template's Mix / Output parameters do not exist on an
  instrument; the globals are Master (default 80 %) and Vel Sens
  (default 75 %). The Bypass parameter and its ~40 ms crossfade
  are kept (DSP keeps running while bypassed).
- DSP (Source/PluginDSP.h): one shared module engine x 6 voices.
  Sine + 0.18 x 2nd-harmonic tone, bend fall tau = 0.55 x Decay,
  deterministic per-voice-seeded noise (seeds 11/22/33/44/55/66 +
  trigger counter) through two cascaded 2-pole TPT lowpass
  sections with the cutoff sweeping down with the envelope, 3 ms
  highpassed click burst, per-type noise decay ratios (snare
  1.6 x, others 0.7 x), hat = noise through two highpass sections
  with open/closed choke on one voice, retrigger = ~1 ms
  crossfade from the previous sample with no phase reset, PANIC
  = ~1 ms fade-out of all voices, safety soft clipper (linear to
  0.8, tanh knee above) on the stereo bus. Parameters glide
  (~5 ms) toward their targets; a trigger captures the current
  values, Level / Pan act live.
- Parameters: 6 voices x 8 (Pitch per-voice ranges, Bend 0..24 st,
  Decay 0.03..1.5 s, Noise Tone 400..12000 Hz, Noise/Tone, Click,
  Level -60..+6 dB with -60 shown as "-inf", Pan) + Master +
  Vel Sens + Bypass + Preset. Fixed MIDI map 36/38/48/45/41/42/46,
  note-offs ignored, CC 120/123 act as PANIC.
- 12 factory presets per SPEC section 5, built from the defaults
  with per-kit overrides; preset 1 "Prototype 2026" is exactly
  the section 4 defaults (verified by the default-value checks).
- GUI (880 x 480): title, preset menu, A / ">" (28 px) / B, ON
  toggle (template parts); six hexagonal voice-select buttons
  (custom HexButton component, flat-top hexagon path), "Editing:"
  label, the selected voice's 8 knobs (attachments rebind on
  voice switch; default selection Tom Low, as in the SPEC
  sketch), Master / Vel Sens knobs, red PANIC button, version
  label from the project version. Hat selection disables the
  Pitch / Bend knobs and shows "-" as their value. Layout budget
  recomputed with real numbers in PluginEditor.cpp: vertical
  456 of 464 px, hex row 6 x 133 + 5 x 10 = 848, knob row
  8 x 106 = 848.

### Interpretation notes (spec points that needed a decision)
1. Amp envelope shape: SPEC section 9 requires BOTH "time to
   -40 dB == Decay (+/-15 %)" AND "below -80 dBFS at 2 s with
   Decay = 1.5 s". The prototype's pure exponential
   exp(-t/Decay)^1.6 reaches -40 dB only at 2.88 x Decay and
   only -53 dB at 2 s for Decay 1.5 s, so it cannot pass both.
   The amp envelope is exp(-ln(100) x (t/Decay)^2.5): exactly
   -40 dB at t = Decay (measured 0.500 s for the 0.50 s knob)
   and -82 dB at 2 s for Decay 1.5 s (measured tails below).
   The noise branch envelope uses the same family with the
   SPEC 3.3 ratio, and the amp envelope multiplies the whole
   voice so the silence bound holds for the snare too.
2. Hat open decay multiplier: SPEC section 4 text says "x 8"
   but its own table lists the defaults as "0.05 C / 0.60 O".
   The table wins: multiplier 12 (0.05 x 12 = 0.60 s).
3. Click test measurement: the click is a highpassed burst by
   definition (SPEC section 2), and the raw first-5 ms energy
   of a 48 Hz tone is dominated by the tone's first quarter
   cycle, so the section 9 click check measures the first-5 ms
   energy through a 1.5 kHz highpass. Result: +19.9 dB.
4. Silence check scope: the five drum voices + CLOSED hat at
   maximum Decay. The open hat at maximum Decay is an
   18 s wash by design (12 x 1.5 s) and cannot be below
   -80 dB at 2 s; it is excluded from that check.
5. Determinism: compared across two fresh engine instances
   rendering the same hit sequence after prepare/reset (the
   per-voice seed counters start from the reset state, SPEC 3.2).
6. Velocity bend/brightness scaling applies to Kick and the
   three Toms only, per SPEC 3.4's wording; the snare keeps a
   fixed bend/brightness (its bend is only 3 st).
7. Vel Sens curve (SPEC says only "compresses/expands"):
   shaped = velocity^(2 - 2 x sens), so 50 % is linear,
   75 % (default) is a square-root-ish lift of soft hits,
   0 % squares the velocity, 100 % makes every hit full.
8. Level floor: -60 dB stands in for "-inf" (a float parameter
   cannot hold -inf); it is displayed as "-inf" and the
   Minimal Electro preset uses it to mute the toms.

### Linux local verification (2026-12-10)
- Build: CMake Release, VST3 + Standalone + test harness +
  capture tool all built successfully (JUCE 8.0.10).
- DSP tests: **39 checks, 0 failures** (test.log). Measured key
  values (48 kHz):
  - Tom Low FFT peak: 175.8 Hz (0-60 ms) -> 108.4 Hz
    (350-600 ms); spec ranges 160..210 / 80..110 Hz.
  - Kick FFT peak: 105.5 Hz (5-50 ms) -> 55.7 Hz settled
    (prototype reference approx. 111 -> 55 Hz).
  - Decay: knob 0.50 s, measured time to -40 dB = 0.500 s.
  - Noise/Tone extremes (snare): noise band 3-6 kHz 45.1 dB
    apart (6.6 vs 51.7 dB), 185 Hz fundamental 33.0 dB apart
    (57.1 vs 24.1 dB); both beyond the required 30 dB.
  - Click: +19.9 dB (highpassed first-5 ms energy, note 3).
  - Velocity bend ratio early/late: hard hit 1.62 vs soft hit
    1.29 (required difference > 0.15).
  - Hat choke: RMS 60-80 ms after the closed trigger = 0.00000
    (open peak 0.691); closed hit itself peaks 0.656.
  - Retrigger slope 0.210 vs first-hit attack slope 0.544
    (no head click).
  - Silence at max Decay, peak 2.0-2.6 s per voice:
    Kick 0.000019, Snare 0.000008, Tom H 0.000030, Tom M
    0.000025, Tom L 0.000020, Hat (closed) 0.000000 - all
    below 1e-4 (-80 dBFS).
  - Determinism: two renders bit-identical.
  - Generic checks also pass: 12 presets, defaults == SPEC
    section 4, snapshot / A/B / user-preset round-trips,
    Deep Pew preset values applied, unmapped note ignored,
    PANIC, bypass silence.
- UI capture: ui-capture.png (1760 x 960, 2x) rendered and
  inspected: title, preset menu ("Prototype 2026"), A / ">" / B,
  ON toggle, six hexagons with TOM L selected, "Editing:
  TOM LOW", all 8 knobs with correct default values
  (92 Hz (F#2), 12.0 st, 550 ms, 2.20 kHz, 22 %, 50 %,
  0.0 dB, R25), Master 80 % / Vel Sens 75 %, PANIC, v1.0.0
  label. No overflow, overlap or clipped labels. The hat
  selected state (Pitch/Bend disabled, "-") uses the same
  bounds and was verified in code, not by a second capture
  (the capture tool renders the default state only).

### Status
- v1.0.0 source implementation COMPLETE. Mac build and GitHub
  upload have NOT started; they wait for a separate user
  instruction (browser route is the default for this user).
- DAW check by the user is still required after a Mac build;
  the plugin is not "finished" until that confirmation.

## 2026-12-10 - Mac build v1.0.0 SUCCESS
- User instructed "ビルドして". GitHub repo keiso2026/revidrum-v-plugin
  created (Public) via the signed-in browser route; 15 files uploaded
  unchanged in 5 commits (final a147104).
- Actions run #1: Success (5m41s). Artifact ReviDrumV-macOS (12.6 MB)
  confirmed locally to contain "ReviDrum V.vst3" and
  "ReviDrum V.component" (plus Standalone inside the nested zip).
- vtool minimum macOS (all values read, none empty): VST3 and AU both
  Intel x86_64 = 10.13 / Apple Silicon arm64 = 11.0.
- DAW check by the user is still outstanding.

## 2026-12-10 - v1.1.0 source implementation (user-requested changes)
Three changes requested by the user after the v1.0.0 delivery.
SPEC.md amended (sections 3.5 / 5 / 6 + new section 10).

1. Note numbers in the GUI:
   - The master row's empty right area (494 x 118) now holds a
     note-map block: "NOTE MAP" title, GM / UJAM toggle buttons,
     and a faint two-line summary of the ACTIVE map ("KICK 35/36
     SNARE 38/40 TOM H 48/50" / "TOM M 45/47 TOM L 41/43 HAT
     42/46" in GM), plus a faint line "MIDI Program Change 0-11
     selects presets 001-012". The summary is built from the
     same notesForVoice() table the audio path uses, and the
     editor's timer refreshes it when the map changes.
   - Each hex button also shows its voice's primary note
     ("NOTE 35" etc.) in small faint text under the name. The
     133 x 84 hexagons take the two lines without crowding
     (verified on the capture), so this part was kept.
   - Window stays 880 x 480; layout budget updated in
     PluginEditor.cpp (master row now sums to exactly 848).
2. Program change + numbered preset names:
   - All 12 factory names gained the "NNN: " prefix in the
     preset choice parameter (single source of truth; the menu
     and header selector follow automatically).
   - Threading route: processBlock (audio thread) ONLY stores
     the program number in an atomic and calls
     triggerAsyncUpdate(). handleAsyncUpdate() on the message
     thread calls applyPendingProgramChange(), which sets the
     preset CHOICE parameter via setValueNotifyingHost - the
     exact call the GUI menu makes. The next processBlock then
     applies the values through the existing applyPresetIfChanged
     / applyFactoryPreset path. A program change is therefore
     indistinguishable from a menu selection (GUI, state and
     parameters stay in sync), and no parameter or file work
     happens on the audio thread. Programs 0..11 -> presets
     001..012 (any channel); 12..127 ignored; user presets are
     not numbered.
3. Switchable note map (GM / UJAM):
   - New choice parameter "noteMap" (append-only, added after
     all v1.0 parameters; no existing ID changed). Default GM.
     Persisted in state via the APVTS as usual, but EXCLUDED
     from the snapshot system at capture time and skipped again
     at apply time, so factory presets, user presets, A/B
     switching and program changes never move it.
   - GM: Kick 35/36, Snare 38/40, Tom H 48/50, Tom M 45/47,
     Tom L 41/43, Hat 42/46. UJAM: same except toms on
     41 (Low) / 43 (Mid) / 45 (High); 47/48/50 are silent.
   - voiceForNote() now takes the map; notesForVoice() feeds
     the GUI display from the same definitions.

### Linux local verification (2026-12-10)
- Build: CMake Release, VST3 + Standalone + test harness +
  capture tool all built successfully. Version bumped to
  1.1.0 (project version; GUI label follows).
- Tests: **73 checks, 0 failures** (39 from v1.0, all still
  passing unchanged, + 34 new). New measured values:
  - Pan-ratio voice identification (constant-power pans
    L25 / C / R25 -> expected L/R energy 2.24 / 1.00 / 0.45):
    GM renders measured exactly 0.45 (41, 43), 1.00 (45, 47),
    2.24 (48, 50); UJAM renders 0.45 (41), 1.00 (43),
    2.24 (45) - every note lands on the specified voice.
  - GM note 35 (kick alternate): peak 0.643, settled FFT
    55.7 Hz. Note 40 activates the snare, 42 the hat.
  - UJAM notes 47 / 48 / 50 render at peak < 1e-6 (silence).
  - Program changes: PC 0 -> preset index 0 with Tom Low
    Bend 12 st (from Deep Pew's 20), PC 5 -> index 5 with
    Hat Level +3.0 dB, PC 11 -> index 11 with Tom Low
    Bend 6 st; PC 12 and PC 100 change nothing. The test
    drives processBlock with the MIDI message, then calls
    applyPendingProgramChange() directly - the same function
    handleAsyncUpdate() runs on the message thread.
  - Note Map invariance: factory preset application, a
    program change, and snapshot application all leave the
    Note Map untouched (checked in both directions).
  - Preset names: all 12 match the "NNN: " pattern in order;
    first "001: Prototype 2026", last "012: Init Kit".
- UI capture: ui-capture.png (1760 x 960, 2x) rendered and
  inspected: preset selector shows "001: Prototype 2026",
  hexagons show NOTE 35/38/48/45/41/42 under the names
  (faint, uncrowded), NOTE MAP block with GM selected and
  both summary lines fully readable, nothing clipped,
  version label v1.1.0. (The UJAM-selected state uses the
  same bounds and is covered by the display-refresh code and
  the parameter tests; the capture tool renders the default
  GM state.)
- Build note: the local build took several attempts because
  two make processes briefly ran concurrently in the same
  build directory (a backgrounded build overlapped a retry);
  the directory was settled, a clean full build then passed,
  and the final test/capture binaries are from that build.
  An early ui-capture.png also turned out to be a stale file
  that predated the rebuild; it was deleted and re-rendered,
  and the final capture's checksum matches the verified
  render.

### Status
- v1.1.0 source implementation COMPLETE. GitHub upload and
  the Mac build have NOT started; they wait for a separate
  user instruction. DAW check of v1.0.0 was also still
  outstanding when these changes were requested.
