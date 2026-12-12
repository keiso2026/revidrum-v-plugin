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

## Pending for the next update (user request, 2026-12-10)
- PANIC button is too conspicuous: make it noticeably smaller
  (and visually quieter) in the master row. The user said this
  can wait until the next update - do NOT rebuild solely for it.
  The note-map block in the bottom-right has room to spare if
  the layout needs the space.
  -> DONE in v1.2.0 (see the entry below): PANIC is now
  64 x 26 in a muted dark red-grey.

## 2026-12-10 - Mac build v1.1.0 SUCCESS
- User instructed the build. 12 v1.1.0 files uploaded to
  keiso2026/revidrum-v-plugin via the browser route (4 commits;
  CaptureMain.cpp unchanged from v1.0.0, no diff).
- Final Actions run #5: Success. Artifact ReviDrumV-macOS
  (12.7 MB) contains "ReviDrum V.vst3" and "ReviDrum V.component".
- vtool minimum macOS: VST3 and AU both Intel 10.13 /
  Apple Silicon 11.0 (all values read).
- Note: the uploaded PROGRESS.md predates the "Pending for the
  next update" entry (PANIC button smaller) recorded locally the
  same day; that entry lives in the local PROGRESS.md and in the
  user's memory, and must be included in the next upload.
- DAW check by the user is still outstanding.

## 2026-12-10 - v1.2.0 source implementation (user requests of 2026-12-10 13:05-13:25 + hardware character approved the same day)

Implemented A-H of SPEC section 11. Linux Release build OK;
full DSP test suite 116 checks, 0 failures (test.log). UI
capture regenerated and visually verified (see below). GitHub
upload and Mac build have NOT started - separate instruction
required, as always.

### A. Semi-open hi-hat (note 44, both maps)
- Third articulation of the single hat voice: decay x 4
  (Closed x 1 = 0.05 s, Semi x 4 = 0.20 s, Open x 12 = 0.60 s
  at the default knob). All three articulations choke each
  other (same voice).
- Measured -40 dB times at defaults: closed 0.030 s, semi
  0.125 s, open 0.370 s (strictly ordered, as specified; the
  shaped envelope reaches -40 dB before the nominal decay
  time, same behaviour as the v1.0 voices). Semi choked by a
  following closed hit verified (RMS 60-80 ms after = 0).
- GUI summary "HAT 42/44/46"; hex primary note stays 42.

### B. Two independent snares
- 38 = SNARE, 40 = SNARE 2: separate voices, separate full
  parameter sets (append-only "snare2*" IDs; no existing ID
  changed). Snare 2 defaults: Pitch 210 Hz, Bend 3 st,
  Decay 0.09 s, Noise Tone 6500 Hz, Noise/Tone 72 %,
  Click 70 %, Level 0 dB, Pan C.
- Tests: with Snare at 185 Hz and Snare 2 set to 320 Hz, the
  renders measure FFT 187.5 Hz (note 38) and 316.4 Hz
  (note 40); sounding together, the energy is 395.66 vs the
  sum of the separate energies 386.85 (ratio 1.02 - they
  overlap and add).

### C. Rimshot (note 37, both maps) - ADDITION, not in the SDS-V
- Own voice/params ("rim*"), snare-type engine. Defaults:
  Pitch 320 Hz (range 100-800), Bend 0, Decay 0.05 s, Noise
  Tone 5000 Hz, Noise/Tone 45 %, Click 100 %, Level 0 dB,
  Pan C. Measured default -40 dB time 0.045 s (< 0.15 s).
  Note 37 triggers only the rim voice (others silent).

### D. Synthesized cymbal (49 = Crash, 51 = Ride, both maps)
- One voice, two articulations choking each other. The
  original SDS-V cymbal module was sample-based (EPROM);
  this one is synthesized (SPEC section 11 D).
- Engine: 6 inharmonic partials, ratios 1.00 / 1.34 / 1.65 /
  2.14 / 2.91 / 3.90, amps 1.00 / 0.72 / 0.56 / 0.42 / 0.30 /
  0.20, per-partial decay ratios 1.00 / 0.82 / 0.66 / 0.50 /
  0.36 / 0.25, plus highpassed noise (2x HP cascade).
- Knobs: Pitch = cluster base 150-800 Hz (default 330),
  Bend = downward partial drift (default 2 st), Decay
  (default 1.20 s), Noise Tone = noise HP cutoff (default
  7000 Hz), Noise/Tone (default 50 %), Click (default 60 %).
- Articulation ratios (user-specified: pitch differs, not
  only decay): Crash pitch x 0.80 / decay x 1.00; Ride
  pitch x 1.30 / decay x 0.65.
- Measured (partials-only renders for the centroid, because
  the shared HP noise is identical for both and sits at
  ~11 kHz): crash centroid 450 Hz, ride centroid 673 Hz
  (ride measurably higher). -40 dB times at defaults:
  crash 1.035 s, ride 0.680 s.

### E. Hex pads: preview + activity highlight
- Click = select + preview at velocity 0.85 (Hat -> Closed,
  Cymbal -> Crash). Path: editor sets an atomic request on
  the processor; processBlock consumes it at the START of
  the next block (block granularity, documented in SPEC).
  Not MIDI, never recorded, touches no parameter/preset
  state (tested: preview sounds with no MIDI input; preset
  state unchanged).
- Activity: per-voice atomic peak level from the audio
  thread (block peak, ~120 ms decay); editor polls at 30 Hz.
  Visual scheme: selected = solid blue fill (unchanged);
  activity = amber overlay (alpha follows level) + amber
  glow border; a selected pad keeps the blue fill and gains
  only the border. The capture tool renders the idle state,
  so the highlight is verified in code + the activity tests:
  level 0 before a trigger, 0.602 during a kick hit, 0.00000
  after 3 s of decay.

### F. Layout (880 x 480 unchanged)
- Nine pads in ONE row: 9 x 88 + 8 x 7 = 848 px. Display
  order: KICK, SNARE, SNARE 2, RIM, TOM H, TOM M, TOM L,
  HAT, CYMBAL. Labels 12 pt bold (SNARE 2 fits on one line
  at this size), note numbers 9.5 pt.
- PANIC (the pending v1.1.0 request): now 64 x 26, muted
  dark red-grey (0xff4a3436) with softened text - DONE.
- Note-map block: 3 summary lines in pad order (KICK 35/36 /
  SNARE 38 / SNARE 2 40; RIM 37 / TOM H 48/50 / TOM M 45/47;
  TOM L 41/43 / HAT 42/44/46 / CYMBAL 49/51) + the
  program-change line.
- UI capture verdict (ui-capture.png, sha256 be7bd064...):
  9 hexagons with readable labels and note numbers, no
  clipping or overlap, small quiet PANIC, updated note-map
  block, preset "001: Prototype 2026", version label
  v1.2.0. (First capture attempt rendered a stale v1.1.0
  image - the known trap from the v1.1.0 entry; the file was
  deleted, the capture re-run, and the checksum verified
  before reading.)

### G. Presets
- 12 factory presets keep names/order/program behaviour;
  each extended with Snare 2 / Rim / Cymbal values in
  character (e.g. Minimal Electro mutes all three at
  -60 dB, Sub Kick -6/-9/-9 dB, Big Ballad cymbal decay
  1.5 s). Preset 001 keeps its six original voices' values
  EXACTLY and uses the documented defaults for the new
  voices. v1.1.0 user presets load leaving the new voices
  at current values (missing-key behaviour, no migration).

### H. Hardware character (user-approved addition, 2026-12-10)
Basis: the SDS-V card settings published in the Aly James
Lab VSDSX manual (reverse-engineered from real hardware).
Internal per-card behaviour only - no new knobs, no GUI
change, no factory preset value changes.
- Tone: variable TRIANGLE (was sine + 0.18 x 2nd harmonic)
  through gentle soft clipping (tanh, drive 1.2 + 2.0 x
  velocity level, so hard hits grow harmonics) and a fixed
  one-pole 6.5 kHz lowpass (op-amp bandwidth limit). All
  drum voices; hat stays noise-only; cymbal unchanged.
  Fundamental unchanged - all pitch/FFT tests pass as before
  (Tom Low 175.8 -> 108.4 Hz fall, Kick 105.5 -> 55.7 Hz).
- Attack pulse: extra pitch envelope at trigger, offset =
  depth x shaped velocity, tau ~6 ms (gone by ~19 ms).
  Depths at velocity 1.0: Snare / Snare 2 / Rim +36 st,
  Kick / Toms +24 st. Test (via the internal hook
  attackPulseEnabled): max |difference| in the first 19 ms
  = 1.131; first-10 ms spectral peak 188 Hz (on) vs 94 Hz
  (off) for a 92 Hz tone-only tom; settled pitch identical
  (91 Hz vs 91 Hz).
- Snare card (Snare + Snare 2 only): (1) the voice's own
  filtered noise modulates VCO frequency AND filter cutoff,
  depth ~50 % on hard hits (card R26), scaling with shaped
  velocity squared (soft hits stay clean); the modulation
  path is band-limited to ~800 Hz (a control input does not
  follow the full noise bandwidth). (2) Resonant noise
  lowpass: card Q ~60 %, implemented as JUCE TPT R = 0.30
  (approx. Q 1.7) on both cascade sections. (3) NO filter
  sweep (card sweep 0 %): cutoff constant over the decay;
  noise decay ratio stays 1.6 x. SPEC 3.3 updated (bass /
  toms keep the ~75 % sweep, no resonance, no modulation).
  Tests: snare noise centroid early 3011 Hz, late 2881 Hz
  (ratio 0.96 - no sweep), vs the swept tom render falling
  3899 -> 3078 Hz (ratio 0.79); FM isolated with the test
  hook snareModEnabled - carrier-core power fraction
  (+/-12 Hz of 185 Hz) hard hit 0.764 (mod on) vs 0.972
  (mod off), soft hit 1.000 (mod on): the FM both exists
  and scales with velocity. The v1.0 Noise/Tone extremes
  test now uses soft hits (0.2) because hard hits are
  deliberately inharmonic now; margins still pass
  (fundamental separation 31.5 dB, noise band 30.5 dB).
- Rimshot exception: Rim keeps the PLAIN module character
  (swept plain lowpass, no resonance, NO modulation) so it
  stays clean and short; it does get the triangle tone and
  the +36 st attack pulse.

### Status
- v1.2.0 source implementation COMPLETE. GitHub upload and
  the Mac build have NOT started; they wait for a separate
  user instruction. DAW check by the user is still
  outstanding.

## 2026-12-10 - Mac build v1.2.0 SUCCESS
- User instructed the build. 12 v1.2.0 files uploaded to
  keiso2026/revidrum-v-plugin via the browser route (4 commits;
  CaptureMain.cpp unchanged, empty commit).
- Final Actions run #9: Success. Artifact ReviDrumV-macOS
  (12.7 MB) contains "ReviDrum V.vst3" and "ReviDrum V.component".
- vtool minimum macOS: VST3 and AU both Intel 10.13 /
  Apple Silicon 11.0 (all values read).
- DAW check by the user is still outstanding (all versions).

## 2026-12-10 - v1.2.1 source implementation (bugfix + 3 user requests; NOT built for Mac)

User's DAW check of v1.2.0 reported: (1) editing one voice and
switching to another REVERTED the first voice's edits,
(2) parameters sometimes changed "on their own" when switching
voices, (3) re-selecting a preset sometimes did not apply it.
Three further requests arrived during the fix: factory decays
too long (toms + open hat), the cymbal did not sound like a
cymbal, and SNARE / SNARE 2 seemed to be the same sound in the
presets. All are in v1.2.1. Linux build succeeds; full test
suite 147 checks, 0 failures (116 pre-existing + 31 new);
UI capture regenerated and inspected (layout unchanged,
version label v1.2.1, Tom Low Decay shows the new 450 ms
default). GitHub upload / Mac build NOT started.

### Bug 1+2 root cause (one mechanism)
Editor selectVoice() rebound the 8 shared knobs by assigning a
new APVTS SliderAttachment into the unique_ptr still holding
the old one. unique_ptr assignment constructs the NEW
attachment first: JUCE's SliderParameterAttachment constructor
pushes the new parameter's value into the slider with
sendNotificationSync, and the OLD attachment - still a
registered slider listener until its destructor runs at the
end of the assignment - receives that notification and writes
the NEW voice's value into the OLD voice's parameter
(SliderParameterAttachment::sliderValueChanged ->
setValueAsPartOfGesture; verified in the JUCE 8.0.10 sources,
juce_ParameterAttachments.cpp lines 171-193). So every voice
switch overwrote all 8 parameters of the voice being left
with the values of the voice being opened. Reproduced
headlessly against the REAL editor before fixing: Tom Low
Pitch edited to 60 Hz became 48.00 Hz (= the Kick's pitch)
after one switch to the Kick pad; 5 of the 9 new regression
checks failed on the unfixed code, all 116 old checks passed.
Fix (PluginEditor.cpp selectVoice): voiceAttachments[i]
.reset() BEFORE make_unique, so no listener exists during the
new attachment's initial update. Switching now writes nothing.
Present since v1.0.0 (original template rebind pattern);
v1.2.0 did not introduce or aggravate it (preview-on-click
touches no parameters). Side detail found while verifying:
the pads are a radio group, and JUCE's group turn-off passes
the click notification through, so a real pad click also fires
the PREVIOUS pad's onClick once (re-selecting the old voice,
then superseded by the new pad's click, whose preview request
also overwrites the old one's in the single pendingPreview
slot) - harmless before and after the fix.
Audit of parameter-write paths after the fix: APVTS writes
come only from (a) slider attachments during actual knob
interaction, (b) the editor's explicit actions (preset menu
choice, A/B buttons calling processor methods, power toggle,
note-map toggle), (c) processor paths (applyFactoryPreset via
the preset poll / program change, applyParameterSnapshot for
A/B + user presets, setStateInformation). Voice switching is
not among them; the 30 Hz timer only reads (bypass poll, A/B
display sync, note-map display, activity levels) and its one
display write to the preset box uses dontSendNotification.

### Bug 3 root cause (two layers)
(1) JUCE ComboBox::setSelectedId suppresses the change
notification when the id (and label text) are unchanged
(juce_ComboBox.cpp), so re-selecting the shown preset never
fired the editor's onChange - the handler never ran.
(2) Even if it had run, it only sets the preset CHOICE
parameter to the same value, and the processor applies
presets via the applyPresetIfChanged() poll in processBlock,
which returns early when the value equals lastPreset.
Fix: PresetComboBox (new subclass in PluginEditor.h)
overrides showPopup() - every route to the menu (mouse,
keys, accessibility) funnels through showPopupIfNotActive ->
showPopup - and the editor shows its own PopupMenu with the
same items/ids and the current item ticked; a PopupMenu
reports every chosen id and 0 on dismiss (cancel = no-op).
The handler was refactored to applyPresetMenuChoice(int)
(public, so the tests drive the exact menu path); its factory
branch now also calls the processor's new
requestPresetReapply(index), and applyPresetIfChanged()
applies the current preset once when a matching request is
pending (stale requests for another index are dropped; a
preset is still applied exactly once per change).
Regression: apply 003 via the editor method, edit Tom Low
Bend to 7, choose 003 again -> Bend back to 20.00.

### Factory decay shortening (user request)
- Tom defaults: High 0.42 -> 0.35, Mid 0.48 -> 0.40,
  Low 0.55 -> 0.45 s. Measured default Tom Low -40 dB time:
  0.450 s.
- All 12 presets' tom decays scaled to ~75 % (factor
  0.74-0.77 after rounding to 0.01 s). Before -> after
  (High / Mid / Low, seconds):
  001 (defaults) 0.42/0.48/0.55 -> 0.35/0.40/0.45
  002 Classic 81   0.40/0.46/0.52 -> 0.30/0.35/0.39
  003 Deep Pew     0.70/0.80/0.90 -> 0.53/0.60/0.68
  004 Tight Studio 0.20/0.22/0.25 -> 0.15/0.17/0.19
  005 Big Ballad   0.80/0.90/1.00 -> 0.60/0.68/0.75
  006 Electro Disco 0.35/0.40/0.45 -> 0.26/0.30/0.34
  007 Loose & Dark 0.60/0.70/0.80 -> 0.45/0.53/0.60
  008 All Noise    0.42/0.48/0.55 -> 0.32/0.36/0.41
  009 / 010        (defaults)     -> 0.35/0.40/0.45
  011 Timpani      0.90/1.00/1.10 -> 0.68/0.75/0.83
  012 Init         (defaults)     -> 0.35/0.40/0.45
  Nothing else in the presets changed for this item.
- Open hi-hat: articulation multiplier x12 -> x8 (hat knob
  values untouched, so Closed/Semi unchanged). Measured
  -40 dB at defaults: Closed 0.030 s, Semi 0.125 s,
  Open 0.245 s (x12 measured 0.370 s in v1.2.0).

### Cymbal engine replaced (user request)
The v1.2.0 engine (6 partials + highpassed noise) read as a
generic metal hit. New engine (PluginDSP.h renderCymbal +
cymbalPartialTable):
- 28 inharmonic partials, log-spread 1..~22x the base with a
  deterministic fixed-seed LCG scatter (+-3 %); per-partial
  amps ~1/(1+0.85*log2(ratio)) with scatter, normalised to
  the old cluster's ~3.2 sum; per-partial decay ratios
  ~1.12*ratio^-0.52 (clamped 0.06..1.0), fundamental = 1.0.
- Beating pairs: slots 5/10/15/20/25 are near-twins (+0.4..
  +1.3 %) of the partial below with matched decay - shimmer
  from interference, no LFO.
- Wash: highpass pair at the velocity-scaled Noise Tone
  cutoff + one-pole lowpass at 2x cutoff, ~4 ms fade-in,
  decays on the full Decay time, so partials own the attack
  and the wash carries the tail.
- Ride: the 3 lowest partials (the "ping") x1.6 amp and
  x1.25 decay (capped 1.15), wash level x0.55; Crash/Ride
  pitch x0.80 / x1.30 and decay x1.00 / x0.65 unchanged.
- Velocity: level as before; brightness via wash cutoff
  (x0.55..x1.0 by shaped velocity) and a cluster tilt.
- Per-partial values are precomputed at trigger (ratio, amp,
  inverse decay); the render loop evaluates the shared
  shaped envelope without std::pow (u^2.5 = u*u*sqrt(u)).
- Default Decay 1.20 -> 2.20 s; the cymbal Decay parameter
  range extends to 4.0 s (other voices 1.5 s) - deliberate
  user-requested exception: this one parameter's normalised
  mapping differs from v1.2.0. Preset cymbal decays:
  002 1.10->2.00, 003 1.50->2.40, 004 0.55->0.90 (tight kit),
  005 1.50->2.60, 006 0.90->1.80, 007 1.40->2.30,
  008 1.20->2.20; 001/009/010/011/012 use the 2.20 default.
- Measured: significant FFT peaks in the first 100 ms of a
  partials-only crash = 27 (test requires >= 15; v1.2.0
  design ~6). Shimmer: tail window-RMS max/min over
  0.5-1.5 s = 5.06 (test requires > 1.3). Centroids
  (partials only, 0-0.5 s): Crash 1522 Hz, Ride 1886 Hz
  (ratio 1.24; v1.2.0 was 450/673 - the absolute values
  rose and the ratio narrowed because the spectrum now
  extends to ~22x base for both and the Ride ping boosts
  low partials; Ride is still clearly higher, test
  threshold x1.12 kept). -40 dB: Crash 1.980 s (v1.2.0:
  1.035 s), Ride 1.325 s.

### Snare / Snare 2 audit and redesign (user request)
Audit of v1.2.0 (Pitch/Bend/Decay/NoiseTone/NoiseMix/Click;
Level 0 dB / Pan C unless noted). The user's suspicion was
CORRECT: Snare 2 was a slight variation of Snare everywhere,
and a near-duplicate in four presets:
  001  S 185/3/0.11/6500/72/70   S2 210/3/0.09/6500/72/70 (defaults)
  002  S 190/2/0.13/7500/65/60   S2 215/2/0.11/7800/62/65
  003  S 180/4/0.12/6000/70/65   S2 175/4/0.13/5800/72/60  <- 5 Hz LOWER, longer
  004  S 200/1/0.07/7000/60/40   S2 215/1/0.06/7300/58/45
  005  S 170/3/0.18/5500/75/50   S2 175/3/0.16/5200/75/50  <- within 5 Hz
  006  S 210/2/0.09/8000/68/75   S2 225/2/0.08/8200/66/80
  007  S 185/3/0.16/3250/72/55   S2 180/3/0.15/3100/72/50  <- within 5 Hz
  008  S 185/3/0.14/6500/95/40   S2 190/3/0.13/6500/95/40  <- within 5 Hz, rest identical
  009  defaults pair (as 001); both Level -6 dB
  010  S 195/2/0.10/7200/70/70   S2 defaults, Level -60 (muted)
  011  defaults pair (as 001); both Level -9 dB
  012  defaults pair; Init overrides Bend 6 / Click 40 % on all voices
Redesign (SNARE unchanged = the kit's main backbeat; SNARE 2
is now the contrast - higher/tighter/brighter/drier in most
kits, deep/fat in 003):
  defaults S2: 210/3/0.09/6500/72/70 -> 235/2/0.075/7800/58/85
    (covers 001 / 009 / 011 / 012)
  002 S2 -> 240/2/0.095/8200/55/75, Pan R10
  003 S2 -> 150/5/0.17/4800/78/55 (the deep, fat second snare)
  004 S2 -> 255/1/0.05/8600/48/70
  005 S2 -> 205/2/0.12/6800/62/65, Pan L10
  006 S2 -> 265/2/0.06/9200/52/90
  007 S2 -> 225/3/0.11/4600/60/70
  008 S2 -> 240/2/0.10/7800/88/60
  010 S2 -> 240/2/0.07/8000/58/85 (still muted at -60 dB)
New regression test: for every preset, the pair must differ
in Pitch (>= 8 Hz) AND Decay (ratio <= 0.87 or >= 1.15) AND
at least one of Noise Tone (>= 400 Hz) / Noise/Tone
(>= 6 pts) / Click (>= 8 pts) - 12 checks, all passing.

### Files changed for v1.2.1
CMakeLists.txt (version 1.2.1), Source/PluginEditor.h,
Source/PluginEditor.cpp, Source/PluginProcessor.h,
Source/PluginProcessor.cpp, Source/PluginDSP.h,
Test/TestMain.cpp, SPEC.md, README.md, PROGRESS.md,
test.log, ui-capture.png.

## 2026-12-10 - Mac build v1.2.1 SUCCESS
- User instructed the build. 10 v1.2.1 files uploaded to
  keiso2026/revidrum-v-plugin via the browser route (3 commits).
- Final Actions run #12: Success. Artifact ReviDrumV-macOS
  (12.7 MB) contains "ReviDrum V.vst3" and "ReviDrum V.component".
- vtool minimum macOS: VST3 and AU both Intel 10.13 /
  Apple Silicon 11.0 (all values read).
- DAW check by the user is still outstanding.

## 2026-12-10 - v1.2.2: preset menu opens only once (regression fix) + tom pad swap

User reports from the v1.2.1 DAW check: (1) after selecting a
preset once, clicking the preset box again does NOT open the
menu at all; (2) swap the TOM H and TOM L hex pads.

### 1. Menu bug - root cause (verified in the JUCE 8.0.10 sources)
juce_ComboBox.cpp: every user route to the menu (mouseDown /
mouseUp, return key, accessibility press) funnels through
ComboBox::showPopupIfNotActive(), which returns immediately
unless the private menuActive flag is false; it sets the flag
and calls the virtual showPopup() via MessageManager::callAsync.
The STOCK showPopup() shows its menu with
comboBoxPopupMenuFinishedCallback, which calls hidePopup() ->
menuActive = false. The v1.2.1 PresetComboBox::showPopup()
override instead showed the editor's own PopupMenu whose
callback never called hidePopup(), and nothing else in
ComboBox clears the flag (only enablementChanged when the box
is disabled, and the destructor). Result: the first menu
worked; after it closed, menuActive stayed true for the life
of the editor and every later click was swallowed. That is
also why the v1.2.1 regression tests missed it - they drove
applyPresetMenuChoice() directly, never the ComboBox popup
state machine.
Fix: the ComboBox is gone from the preset path. The trigger
is a plain juce::Button (PresetMenuButton, painted like the
old box: dark field, name left, chevron right) whose onClick
calls openPresetMenu() and nothing else. There is no latched
"menu showing" state anywhere in the new path, so the
failure mode cannot recur. v1.2.1 behaviour preserved: the
editor's own PopupMenu reports every chosen id (re-select
re-applies via requestPresetReapply) and 0 on dismiss.
Testability: openPresetMenu() presents through a replaceable
presenter hook (production: PopupMenu::showMenuAsync on the
button; tests: a fake capturing the built menu + callback).
New regression checks: 3 consecutive opens all reach the
presenter (count 3, later 5 - no latch); the built menu
ticks the currently shown preset; choose 003 -> edit ->
re-select 003 through the menu callback restores values;
dismiss (0) leaves the parameter snapshot identical.
The corrected pattern was ported back into
~/workspace/vst-template/ (PluginEditor.h/.cpp) and verified
by instantiating the template (placeholders -> TemplateCheck)
and building it on Linux; TEMPLATE-NOTES.md and the
mac_vst_plugin_build skill carry a dated v1.2.2 correction
note. The 14 plugins' pending PROGRESS entries still point
at the pattern / ReviDrum V, which stays true.

### 2. Pad order swap (display order only)
resized() displayOrder: TOM H and TOM L swapped; the row is
now KICK / SNARE / SNARE 2 / RIM / TOM L / TOM M / TOM H /
HAT / CYMBAL. The array is indexed by voice, so selection,
"Editing:" label, knob binding, preview, activity and note
numbers follow the voice; voices, parameters, presets and
the NOTE MAP summary are untouched. Regression checks: pads
sorted by x match the new order; clicking the 5th pad
selects TOM LOW (label "Editing: TOM LOW"), a Pitch edit
lands on voiceTomLow (voiceTomHigh untouched), and the
preview raises TOM LOW's activity only.

### Verification
- Linux Release build succeeds (all targets).
- Test suite: 157 checks, 0 failures (147 at v1.2.1 + 10 new).
  Full output in test.log.
- ui-capture.png regenerated (old file deleted first,
  checksum changed 83e9c5f1... -> 7924dd63...): new pad order
  visible with TOM L selected at position 5 (NOTE 41), the
  preset trigger renders as the familiar box with
  "001: Prototype 2026" + chevron, version label v1.2.2,
  no overflow / overlap / clipped labels.
- Version bumped to 1.2.2 (CMake project + test/capture
  targets and their JucePlugin_VersionString definitions).
- Environment note: mid-session the build needed
  CPLUS_INCLUDE_PATH/C_INCLUDE_PATH pointing at
  ~/workspace/x11-headers (Xrandr.h / Xinerama.h are not in
  /usr/include on this VM); with that, the full build passes.
- Files changed: CMakeLists.txt, Source/PluginEditor.h,
  Source/PluginEditor.cpp, Test/TestMain.cpp, SPEC.md
  (header status + new section 13), README.md (status +
  changelog), PROGRESS.md, test.log, ui-capture.png.
  PluginProcessor unchanged (requestPresetReapply already
  existed). Stopped at local verification - GitHub upload
  and Mac build NOT started.

## Pending for next update (recorded 2026-12-10, user request)
- Initial selected voice on first launch should be KICK, not TOM LOW
  (currently the editor opens with TOM LOW selected). User said this
  can wait until the next change round; v1.2.2 builds as-is.

## 2026-12-10 - Mac build v1.2.2 SUCCESS
- User instructed the build (as-is; the KICK initial-selection change
  stays pending for the next round, recorded above).
- 7 v1.2.2 files uploaded to keiso2026/revidrum-v-plugin via the
  browser route (3 commits). Final Actions run #15: Success.
- Artifact ReviDrumV-macOS (12.7 MB) contains "ReviDrum V.vst3"
  and "ReviDrum V.component".
- vtool minimum macOS: VST3 and AU both Intel 10.13 /
  Apple Silicon 11.0 (all values read).
- DAW check by the user is still outstanding.

## Pending for next update (recorded 2026-12-11, user request)
- README install section: Automator folder-action explanation added
  locally (auto-remove quarantine on copy into VST3/Components).
  Include README.md in the next GitHub upload/build; no standalone
  rebuild or upload for this alone.

## 2026-12-12 - v1.3.0 source complete (Master exclusion + KICK initial selection)

User request (2026-12-12): Master must not be part of presets;
the per-kit loudness differences presets expressed via Master
(80 % / 85 %) move into each voice's Level, so Master sits at
0 dB as a pure final trim. Plus the pending item recorded
2026-12-10 (editor opens with KICK selected) - DONE in this
round. Local verification only; GitHub upload / Mac build NOT
started (separate instruction required).

### Audit (pre-v1.3.0 state)
Master parameter: 0..100 % in 0.5 % steps, default 80 %.
Factory preset Master values and non-default voice Levels
(every voice not listed was Level 0.0 dB):
| Preset | Master | Non-default Levels (dB) |
|---|---|---|
| 001 Prototype 2026 | 80 % | - |
| 002 Classic 81 | 80 % | - |
| 003 Deep Pew | 80 % | - |
| 004 Tight Studio | 85 % | - |
| 005 Big Ballad | 80 % | - |
| 006 Electro Disco | 85 % | hat +3.0 |
| 007 Loose & Dark | 80 % | - |
| 008 All Noise | 80 % | - |
| 009 Sub Kick | 85 % | snare/hat/snare2 -6.0, toms -12.0, rim/cymbal -9.0 |
| 010 Minimal Electro | 85 % | tomH/tomM/tomL/snare2/rim/cymbal -60.0 (muted) |
| 011 Timpani Toms | 80 % | snare/hat/snare2/rim/cymbal -9.0 |
| 012 Init Kit | 80 % | - |
Voice default Levels: all 0.0 dB.

### Changes
1. Master exclusion: KitPreset lost its master field and
   applyFactoryPreset() no longer sets Master.
   captureParameterSnapshot() excludes Master (with the preset
   selector and Note Map); applyParameterSnapshot() skips it,
   so user presets / A/B slots neither capture nor restore it
   and a pre-v1.3.0 stored Master is ignored on load. DAW
   project state still stores/restores Master normally.
   Master default 80 % -> 100 % (0 dB; top of the 0..100 %
   range, so it can only attenuate). DSP master init 0.8 -> 1.0.
   Vel Sens remains part of presets.
2. Rebalance: offsets 20*log10(0.80) = -1.94 -> -1.9 dB and
   20*log10(0.85) = -1.41 -> -1.4 dB (0.1 dB Level grid).
   Default voice Levels 0.0 -> -1.9 dB (PluginDSP.h table;
   covers presets 001/012 and all default-derived voices).
   The four ex-85 % kits (004/006/009/010) call the new
   offsetKitLevels(k, +0.5f) right after defaultKit()
   (-1.9 + 0.5 = -1.4 dB; skips muted voices, clamps to
   -60..+6 dB); explicit Level assignments after the call
   are final values. Before -> after:
   - 001/002/003/005/007/008/012: all voices 0.0 -> -1.9.
   - 004: all voices 0.0 -> -1.4.
   - 006: base 0.0 -> -1.4; hat +3.0 -> +1.6.
   - 009: kick 0.0 -> -1.4; snare/hat/snare2 -6.0 -> -7.4;
     toms -12.0 -> -13.4; rim/cymbal -9.0 -> -10.4.
   - 010: kick/snare/hat 0.0 -> -1.4; muted six stay -60.0.
   - 011: kick/toms 0.0 -> -1.9; snare/hat/snare2/rim/cymbal
     -9.0 -> -10.9.
   No clamping (highest +1.6 dB, lowest non-muted -13.4 dB).
3. Initial selection: editor selectedVoice voiceTomLow ->
   voiceKick. The 2026-12-10 pending item above is done.
4. Version bumped to 1.3.0 (CMake project + test/capture
   targets and JucePlugin_VersionString definitions).

### Verification
- Linux Release build succeeds (all targets; needed
  CPLUS_INCLUDE_PATH/C_INCLUDE_PATH -> ~/workspace/x11-headers
  as before; one build attempt was interrupted by a runtime
  restart at ~38 % and resumed incrementally to success).
- Test suite: 186 checks, 0 failures (157 at v1.2.2 + 29 new).
  Full output in test.log. Existing checks adjusted where
  values legitimately changed (documented in the test names):
  default Master 80 -> 100 %; snapshot/A-B/user-preset probe
  parameter Master -> Vel Sens (Master is excluded now);
  preset 006 hat Level +3.0 -> +1.6 dB; the v1.2.1
  voice-switch test now clicks TOM L first (editor opens on
  KICK). New checks: Master bit-identical after each of the
  12 factory presets and after a program change; snapshot
  contains no Master entry; legacy snapshot's stored Master
  ignored while other values apply; A/B toggle/copy and user
  preset save/load leave Master untouched; rebalance values
  for 001/004/010/011 incl. muted voices staying at -60 dB;
  editor opens with KICK selected (label + pad toggle).
- Loudness equivalence (rendered, same hits kick/snare/hat/
  tomL/crash, new Levels + Master 100 % vs reconstructed old
  Levels + old Master, fresh processors): 001 +0.037 dB,
  006 +0.011 dB, 010 +0.011 dB, 011 +0.038 dB RMS - the
  0.1 dB-grid rounding only, all within the 0.1 dB tolerance.
- ui-capture.png regenerated (old file deleted first,
  checksum 7924dd63... -> b7463577...) and read: KICK pad
  selected (blue), "Editing: KICK", Kick Level -1.9 dB,
  Master knob 100 %, version label v1.3.0, no overflow /
  overlap / clipped labels.
- Docs: SPEC.md (header status, sections 3.6/4/5/6, new
  section 14 with audit + rebalance table), README.md
  (Master bullet, status, v1.3.0 changelog), this entry.
- Files changed: CMakeLists.txt, Source/PluginDSP.h,
  Source/PluginProcessor.cpp, Source/PluginEditor.h,
  Test/TestMain.cpp, SPEC.md, README.md, PROGRESS.md,
  test.log, ui-capture.png. Stopped at local verification -
  GitHub upload and Mac build NOT started.

## 2026-12-12 - v1.3.0 follow-up: Master dB slider (same round, no version bump)

User request (2026-12-12): Master should be a slider like
ReviChip's master, in dB, default 0 dB, adjustable up and
down. Folded into the not-yet-built v1.3.0.

- ReviChip 77 reference (read from its source): Master
  -24..+12 dB in 0.1 dB steps, default 0 dB;
  LinearHorizontal slider, 80 x 20 dB textbox on the right,
  blue track (0xff4da3ff), label to the left of a 480 px
  slider in its output strip; DSP gain 10^(dB/20) into a
  smoothed linear master.
- ReviDrum V now mirrors the range/step/style exactly:
  parameter "master" (same ID) is -24..+12 dB, 0.1 dB
  steps, default 0.0 dB, "x.x dB" readout. DSP:
  setMasterDb() converts 10^(dB/20) into the existing
  smoothed linear master gain (smoothing unchanged).
  Preset/user-preset/A/B exclusion from earlier in v1.3.0
  is untouched.
- GUI: bottom-left 212 x 118 block holds the Master label
  + horizontal slider (212 x 30, 80 px dB textbox right)
  on top and the Vel Sens rotary (label left, knob +
  textbox) below it. PANIC and the NOTE MAP block keep
  their exact positions; window stays 880 x 480; layout
  budget comment updated with the real numbers.
- Compatibility (documented in SPEC section 14 / README,
  no migration code): an old project's stored normalised
  Master maps onto the dB range - old 80 % (0.80) loads as
  +4.8 dB, old 100 % as +12.0 dB, old 0 % as -24.0 dB.
  Check the Master slider after opening an old project.
- Tests: 191 checks, 0 failures (186 + 5 new; full output
  in test.log). Adjusted where Master units legitimately
  changed: default check 100 % -> 0.0 dB; exclusion probes
  now use dB values (-3.7 / -7.5 -> +6.0 / -12.0 dB);
  equivalence reconstruction uses the rounded dB
  equivalents of the old percent Master (-1.9 / -1.4 dB)
  and now measures -0.000 dB RMS for 001/006/010/011 at
  Master 0 dB. New checks: Master 0 dB render finite /
  audible / below the soft clipper; +6 dB amplitude ratio
  1.995 (expect 1.995); -24 dB floor ratio 0.0631 (expect
  0.0631), finite and non-silent; editor Master is a
  LinearHorizontal slider at 0.0 dB with a dB readout;
  Vel Sens remains rotary.
- Linux Release build succeeds (all targets; X11 include
  path workaround as before). ui-capture.png regenerated
  (old file deleted first, checksum b7463577... ->
  9e26f230...) and read: Master horizontal slider with
  "0.0 dB" readout bottom-left, Vel Sens rotary below it,
  KICK selected, PANIC / NOTE MAP unmoved, v1.3.0 label,
  no overflow / overlap / clipped labels. (The Vel Sens
  knob is smaller than before - the price of fitting the
  slider into the existing left block without moving
  PANIC / NOTE MAP.)
- Docs: SPEC.md (header, 3.6, section 4 globals, section
  14 item D + compatibility), README.md (Master bullet,
  status check count, v1.3.0 changelog), this entry.
  Stopped at local verification - GitHub upload and Mac
  build NOT started.

## 2026-12-12 - v1.3.0 bottom-strip layout rework (follow-up)
- User request: the note-map explanatory text may be removed;
  redo the bottom row (the v1.3.0 Master slider had squeezed
  Vel Sens into a small knob in the cramped 212 px left block).
- Removed: the three note-map summary lines and the
  "MIDI Program Change 0-11 selects presets 001-012" line
  (note numbers remain on the hex pads; full map in SPEC
  section 3.5 / README). Kept: compact "NOTE MAP" label +
  GM/UJAM toggle.
- New bottom strip (848 x 118): Master slider block 444
  (label 18 + gap 6 + slider 34, vertically centred, ~350 px
  track + 80 px dB textbox) + gap 28 + Vel Sens cell 106
  (label 18 + slider 100, same cell as the voice knobs - knob
  full size again) + gap 36 + note-map block 134 (label 18 +
  gap 8 + GM 56 / UJAM 72 toggle row 30, vertically centred)
  + gap 36 + PANIC 64 x 26 at the far right, vertically
  centred. Layout-budget comment updated with these numbers.
- No parameter/DSP/preset change. Tests: 194 checks,
  0 failures (191 + 3 new: no explanatory text labels,
  Master slider >= 400 px with Vel Sens 106x100 cell,
  GM/UJAM toggle switches the map through the button path).
  Full output in test.log.
- Linux Release build succeeds (all targets).
  ui-capture.png regenerated (old file deleted first,
  md5 59f2a374... -> 58daf689...) and read: bottom row
  balanced, Master slider wide with "0.0 dB", Vel Sens knob
  full-size with 75 % readout, NOTE MAP GM/UJAM toggle,
  PANIC small at far right, no note-map text lines, KICK
  selected, v1.3.0 label, no overlap/clipping/empty gaps.
- Docs: SPEC.md (section 6 note numbers + bottom strip,
  section 14 item E), README.md (feature bullet, DAW-check
  wording, v1.3.0 changelog), this entry. Stopped at local
  verification - GitHub upload and Mac build NOT started.
