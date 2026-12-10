# ReviDrum V - Specification v0.1 (draft)

Status: APPROVED by the user on 2026-12-10 ("このまま進めて"),
with all 7 decision points in section 7 approved as recommended.
v1.0.0 source implementation is COMPLETE (2026-12-10): Linux
local build (VST3 + Standalone) succeeds, all 39 DSP checks in
section 9 pass, and the UI capture has been checked (see
PROGRESS.md for measured values and the interpretation notes).
v1.0.0 was Mac-built on 2026-12-10 (GitHub Actions run #1,
Success; vtool Intel 10.13 / Apple Silicon 11.0).
v1.1.0 (section 10): three changes requested by the user on
2026-12-10 - note numbers visible in the GUI, preset switching
by MIDI program change with numbered preset names, and a
switchable GM / UJAM note map. Source implementation COMPLETE
(2026-12-10, see PROGRESS.md) and Mac-built the same day
(Actions run #5, Success; vtool Intel 10.13 / Apple
Silicon 11.0).
v1.2.0 (section 11): six further user requests from 2026-12-10
- semi-open hi-hat, two independent snares, a rimshot voice, a
synthesized cymbal voice, hex pads that preview on click and
light up while their voice sounds, and the smaller/quieter
PANIC button carried over from the v1.1.0 pending list. Source
implementation COMPLETE (2026-12-10, see PROGRESS.md) and
Mac-built the same day (Actions run #9, Success; vtool Intel
10.13 / Apple Silicon 11.0).
v1.2.1 (section 12): a bugfix and three user-requested
sound changes from the v1.2.0 DAW check (2026-12-10) - the
voice-switch parameter corruption and preset re-selection
bugs fixed; factory decay times shortened (toms and open
hi-hat); the cymbal engine replaced; the Snare / Snare 2
preset pairs redesigned. Source implementation COMPLETE
(2026-12-10, see PROGRESS.md) and Mac-built the same day.
v1.2.2 (section 13): the preset menu opened only once - a
regression from the v1.2.1 fix, root-caused to JUCE
ComboBox's latched menuActive flag - fixed by replacing
the ComboBox trigger with a plain button; and the TOM H /
TOM L pads swapped (toms now run L/M/H left to right).
Source implementation COMPLETE (2026-12-10, see
PROGRESS.md). The v1.2.2 Mac build (including any GitHub
upload) has NOT started and must NOT start until the user
gives a separate instruction.
Date: 2026-12-10
Basis: Simmons SDS-V (SDS5, 1981) owner's / service documentation
and published technical descriptions of the modules. Behavioural
model written from those documents and from the offline sound
prototype in ~/workspace/simmons-prototype/ (rendered and checked
2026-12-10); no third-party emulation code or samples are used.
"Simmons" / "SDS-V" appear only in this internal specification;
the product name and GUI do NOT use them.

## 1. Basic information
- Name (proposed): ReviDrum V
- Series: drum-synth instrument, standalone (no existing series)
- Type: analog-modelled electronic drum kit instrument (VSTi),
  5 drum voices + 1 synthesized hi-hat voice (see decision 2)
- Vendor: keiso (internal metadata only. GUI shows the plugin
  name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RDV5
  (proposed; does not clash with RCH7 / RCH9 / RC76 / RC2A /
  RCDS / RV24 / RVRM / RVQR / RV48 / RVMT / SPlt / Smex / Haas /
  SFMS / SADS / Trgn / Trsy / RTAP / RTLT)
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not
  re-queue the same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or
  later, fixed in both CMakeLists.txt (before project()) and
  the workflow; verified with vtool after the build. An
  empty/unparseable vtool result counts as unverified, not
  passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID (proposed): com.keiso.revidrumv
- Repository (proposed): keiso2026/revidrum-v-plugin (Public,
  needed for free GitHub Actions builds)
- Version display: small version label in the bottom-right
  corner of the GUI, taken from the project version definition
  (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README
  licence section, same as all other keiso plugins)

## 2. Concept / what is modelled

- The SDS-V drum brain (1981): one analog synthesizer voice per
  drum, played from hexagonal pads. The standard brain carried
  Bass Drum, Snare and three Tom modules; each module is the
  same basic circuit with ranges/parts optimised per drum.
- A module makes its sound from three parts, and ONLY these:
  - Tone: a VCO whose pitch starts high and falls to the tuned
    pitch as the head "relaxes" (the Bend control). Exaggerated
    Bend is the famous falling "pew" tom sound.
  - Noise: white noise through a swept lowpass filter
    (SSM2044 4-pole in the hardware); the noise gets duller as
    the sound decays.
  - Click: a very short burst at the attack, the stick hitting
    the head, level set against the drum body.
- On the hardware the trigger voltage did more than set the
  volume: on Bass/Toms it also altered the noise pitch, and on
  Toms the Bend depth. A hard hit is a DIFFERENT sound, not
  just a louder one. This behaviour is part of the model
  (section 3.4) and was confirmed in the prototype renders
  (soft vs hard low tom in lineup.wav).
- What this plugin is NOT: no samples anywhere, no GM drum
  library ambitions, no sequencer, no effects section. It is
  the six synthesizer voices and their mixer, played by MIDI.

## 3. Signal flow / DSP

Per voice (all six voices share this engine; per-type internal
constants in section 3.3 give each drum its character):

```
MIDI note (fixed map, sec. 3.5) + velocity
        |
        v
  trigger ----> Bend envelope (exp fall, tau = Decay x 0.55)
        |              |  modulates VCO pitch (start = Pitch x
        |              |  2^(Bend/12)) and noise brightness
        v              v
  Tone VCO (variable triangle, phase-continuous; v1.2.0:
        gentle velocity-dependent soft clipping + fixed
        6.5 kHz bandwidth-limit lowpass - section 11 H)
        |
  Noise gen (deterministic per-voice seed) -> 2x 2-pole
        lowpass in series (SSM2044-style 4-pole approx.),
        cutoff = Noise Tone, per-card sweep behaviour
        (section 3.3)
        |
  Click: 3 ms highpassed noise burst, own level
        |
  mix by Noise/Tone balance + Click level
        |
  Amp envelope: exp decay, (level)^1.6 curve
        |
  Voice Level / Pan -> stereo master (Master knob, limiter-free,
  soft clip only as a safety at 0 dBFS - see 3.6)
```

- Sample rates: 44.1 kHz to 192 kHz (coefficients recomputed
  per rate; envelopes are time-based, not sample-count based)
- Oversampling: none in v1.0. The tone is a sine (no aliasing
  of consequence) and the noise is band-limited by its own
  lowpass. Latency: zero, nothing to report to the host.
- Denormal protection included.
- ON/OFF (whole plugin): about 40 ms crossfade, DSP keeps
  running while bypassed (common rule).
- Parameter smoothing: a few ms on every knob that affects a
  sounding voice. Retriggering a voice that is still decaying
  resumes from the current envelope level and does NOT reset
  the oscillator phase (standing rule - no head click).
- Voices are monophonic per drum (a drum cannot overlap
  itself) and polyphonic across drums: max 9 voices sounding
  (v1.2.0; six in v1.0).

### 3.1 Tone / Bend
- Pitch is the SETTLED pitch (after the bend has fallen), in
  Hz, per-voice range in section 4. Display also shows the
  nearest note name for tuning by ear.
- Bend range 0 to +24 semitones (downward only, as hardware).
  Bend time is fixed at tau = 0.55 x Decay (decision 4).
- v1.2.0 hardware character (section 11 H): the oscillator is
  a variable triangle (not a sine) with circuit soft clipping
  and bandwidth limiting, and every drum trigger adds the
  trigger circuit's attack pulse - a pitch blip of about
  19 ms (tau ~6 ms), up to +3 octaves at maximum, scaled by
  velocity (internal depths: kick/toms +24 st, snare family
  and rim +36 st at velocity 1.0). It thickens the attack;
  the settled pitch is unaffected.

### 3.2 Noise / filter
- One noise source per voice, re-seeded deterministically per
  trigger from a per-voice counter, so a rendered project is
  reproducible (same hit = same noise, unlike the hardware;
  this is deliberate for DAW use and matches how the offline
  prototype was rendered).
- Cutoff starts at Noise Tone x (0.5 + 0.5 x velocity) and
  sweeps down following the amp envelope.

### 3.3 Per-type internal character (not knobs, fixed per voice)
| Voice | Noise decay vs Tone decay | Notes |
|---|---|---|
| Kick | 0.7 x | click-heavy, bend also deepens with velocity |
| Snare | 1.6 x | noise tail outlives the tone, as a real snare |
| Tom H/M/L | 0.7 x | identical circuit, only Pitch range differs |
| Hi-Hat | - (no tone) | noise only, highpassed; see decision 2 |

Filter / modulation character per card (v1.2.0, from the
published SDS-V card settings in the Aly James Lab VSDSX
manual, reverse-engineered from real hardware - see section
11 H):

| Card | Filter sweep | Resonance | Noise modulation |
|---|---|---|---|
| Bass / Toms | 75 % (cutoff sweeps down with the envelope; implemented as the 0.15 + 0.85 x env^0.35 curve) | none (R = 0.707) | none |
| Snare (and Snare 2) | 0 % (cutoff constant over the decay, modulation aside) | Q approx. 60 % (implemented as TPT R = 0.30, approx. Q 1.7) | the voice's own filtered noise modulates the VCO frequency AND the filter cutoff, depth ~50 % on hard hits (R26), near zero on soft hits |
| Rimshot | plain module character (swept, no resonance) | none | none - deliberately kept clean/short |
| Hi-Hat | - | - | - |

### 3.4 Velocity behaviour (hardware style, decision 5)
- Level: velocity^1.2.
- Bend depth (Kick/Toms): scaled 0.35..1.0 by velocity.
- Noise brightness (Kick/Toms): scaled 0.5..1.0 by velocity.
- Global Vel Sens knob (master section) compresses/expands
  the incoming velocity before all of the above.

### 3.5 MIDI note maps (switchable GM / UJAM - v1.1.0)

v1.0 shipped a fixed single-note map (36/38/48/45/41, hat
42/46). v1.1.0 (user request, 2026-12-10) replaces it with a
global "Note Map" choice parameter (GM / UJAM, default GM).
The parameter is append-only (no v1.0 parameter ID changed),
is persisted in the plugin state, and is NOT changed by
factory presets, user presets, A/B switching or program
changes (it is excluded from the snapshot system).

GM map (v1.2.0 additions marked *):
| Notes | Voice |
|---|---|
| 35, 36 | Kick |
| 37 | Rimshot * |
| 38 | Snare |
| 40 | Snare 2 * (an independent voice since v1.2.0; in v1.1 it was a Snare alternate) |
| 48, 50 | Tom High |
| 45, 47 | Tom Mid |
| 41, 43 | Tom Low |
| 42 | Hi-Hat Closed |
| 44 | Hi-Hat Semi-open * |
| 46 | Hi-Hat Open (42/44/46 choke each other) |
| 49 | Cymbal Crash * |
| 51 | Cymbal Ride * |

UJAM map (like GM except the toms: consecutive 41/43/45;
all v1.2.0 additions are the same as GM):
| Notes | Voice |
|---|---|
| 35, 36 | Kick |
| 37 | Rimshot * |
| 38 | Snare |
| 40 | Snare 2 * |
| 45 | Tom High |
| 43 | Tom Mid |
| 41 | Tom Low |
| 42 | Hi-Hat Closed |
| 44 | Hi-Hat Semi-open * |
| 46 | Hi-Hat Open (42/44/46 choke each other) |
| 49 | Cymbal Crash * |
| 51 | Cymbal Ride * |
In UJAM mode notes 47, 48 and 50 trigger nothing.
Notes outside the active map are ignored. Note-off is ignored
(one-shot voices, as on the hardware). A PANIC button stops
all voices. CC 120 / 123 also act as PANIC.

### 3.6 Master section
Master volume, Vel Sens, PANIC, ON/OFF. A safety soft clipper
at 0 dBFS on the stereo bus only (all six voices at full level
can sum over 0 dBFS); it is not a sound-design feature and does
not engage at normal levels.

## 4. Parameters (per voice, selected voice is edited)

| Parameter | Range | Default | Notes |
|---|---|---|---|
| Pitch | per voice (below) | per voice | settled pitch, Hz + note name |
| Bend | 0..24 st | per voice | downward pitch envelope depth |
| Decay | 0.03..1.50 s | per voice | amp + filter sweep time |
| Noise Tone | 400..12000 Hz | per voice | noise lowpass cutoff (log) |
| Noise/Tone | 0..100 % | per voice | 0 = tone only, 100 = noise only |
| Click | 0..100 % | per voice | attack burst level |
| Level | -inf..+6 dB | 0 dB | voice mixer level |
| Pan | L100..R100 | per voice | constant-power |

Pitch ranges / defaults and per-voice defaults = the offline
prototype values (~/workspace/simmons-prototype/), so v1.0
starts from the exact sounds the user has already heard:

| Voice | Pitch range | Pitch | Bend | Decay | Noise Tone | N/T | Click | Pan |
|---|---|---|---|---|---|---|---|---|
| Kick | 25..120 Hz | 48 | 16 | 0.30 | 2500 | 15% | 90% | C |
| Snare | 80..400 Hz | 185 | 3 | 0.11 | 6500 | 72% | 70% | C |
| Tom High | 60..330 Hz | 165 | 12 | 0.35 | 3000 | 22% | 50% | L25 |
| Tom Mid | 45..250 Hz | 124 | 12 | 0.40 | 2600 | 22% | 50% | C |
| Tom Low | 35..200 Hz | 92 | 12 | 0.45 | 2200 | 22% | 50% | R25 |
| Hi-Hat | (no Pitch/Bend) | - | - | 0.05 C / 0.40 O | 9000 | 100% | 30% | C |

(Tom decays shortened in v1.2.1 from 0.42 / 0.48 / 0.55 -
see section 12.)

Hi-Hat Decay is one knob: Closed uses it as-is, Open uses
it x 8 (both notes share the voice's other settings).
(v1.2.0 shipped x 12, following this table's then "0.60 O"
value; v1.2.1 returns to x 8 at the user's request - see
section 12.)

Global parameters: Master (0..100 %, default 80 %), Vel Sens
(0..100 %, default 75 %), ON/OFF (ON).

Not in v1.0: per-voice outputs (multi-out, decision 3), cymbal
voice, bend-time knob, upward bend, per-voice velocity curves,
MIDI learn / remapping, any effects (EQ/comp/reverb), sequencer.

## 5. Presets (12 factory presets)

A preset sets ALL voices' parameters + Master/Vel Sens (it is
a whole kit, unlike the per-module presets of the hardware).
A preset never touches the Note Map (section 3.5).

v1.1.0 (user request, 2026-12-10): display names carry the
MIDI program number as an "NNN: " prefix, and incoming MIDI
program changes (any channel) select factory presets:
program 0 -> 001, ..., program 11 -> 012; programs 12..127
are ignored. User presets are NOT assigned program numbers.
Threading: processBlock only records the program in an atomic
and triggers an AsyncUpdater; the message thread then sets
the preset parameter through the same path as the GUI menu,
so a program change behaves exactly like a menu selection.

1. 001: Prototype 2026 - the section-4 defaults; identical
   settings to the WAV prototype the user auditioned on
   2026-12-10.
2. 002: Classic 81 - balanced factory-style kit, moderate bend
   (8 st on toms), brighter snare.
3. 003: Deep Pew - toms Bend 20-24 st, long decays: the
   exaggerated synth-tom sound.
4. 004: Tight Studio - short decays everywhere, low click,
   bend 5 st: sits under acoustic-style arrangements.
5. 005: Big Ballad - low tunings, long tom decays, soft click,
   wide pans: 80s ballad kit.
6. 006: Electro Disco - high kick tuning, short snare,
   closed-hat forward (Level +3 dB).
7. 007: Loose & Dark - Noise Tone halved on all voices, long
   kick, bend 10 st.
8. 008: All Noise - Noise/Tone 90 %+ on toms/snare:
   noise-drum experiment kit.
9. 009: Sub Kick - kick Pitch 36 Hz / Bend 20 st, toms
   muted-low levels: kick showcase.
10. 010: Minimal Electro - only kick/snare/hat at full level,
    toms Level -inf: three-piece electronic kit.
11. 011: Timpani Toms - tom bend 2 st, long decays, low noise:
    pitched-percussion use.
12. 012: Init Kit - every voice at its section-4 default with
    Bend 6 st and Click 40 %: neutral starting point.

Plus the series-standard features (standing user rule,
2026-12-03), already in the template code - do not re-implement:
- User presets: save the whole kit under a user-given name,
  shown in the same preset menu as "User: <name>", with save /
  delete. One JSON per preset in the user application data
  folder under keiso/ReviDrum V/User Presets. No file IO on
  the audio thread.
- A/B comparison: two snapshots of the WHOLE kit, edits
  auto-kept in the selected side, one-button toggle, A->B copy
  button (label ">", ASCII, 28 px), stored in the plugin state.

## 6. GUI (draft)

```
+--------------------------------------------------------------+
| ReviDrum V        [Preset menu v] [Save]   A [>] B   [ON]    |
|                                                              |
|  (Kick) (Snare) (Tom H) (Tom M) (Tom L) (Hat)   <- hex pads  |
|                                                              |
|  Editing: TOM LOW                                            |
|  Pitch   Bend   Decay   Noise    N/T     Click  Level  Pan   |
|  (knob)  (knob) (knob)  Tone     (knob)  (knob) (knob) (knob)|
|   92 Hz   12 st  0.45 s (knob)    22 %    50 %   0 dB   R25  |
|                                                              |
|  Master (knob)  Vel Sens (knob)  [PANIC]           v1.0.0    |
+--------------------------------------------------------------+
```

- Voice selection: six hexagonal buttons (a nod to the pads;
  no logo, no trademark text). The selected voice's knobs are
  shown; switching voices does not change any sound.
- Hi-Hat selected: Pitch and Bend knobs are shown disabled
  (greyed, labelled "-") so the layout never moves.
- Title: "ReviDrum V" only (no developer name, no trademark).
- Window size: 880 x 480 (draft). Layout budget: header 56 +
  hex row 96 + knob block 8 x 104 wide = 832 + margins 48 =
  880; verify arithmetically again before the build.
- Note numbers in the GUI (v1.1.0, user request 2026-12-10):
  the master row's previously empty right area (494 x 118)
  holds a note-map block: a "NOTE MAP" title, GM / UJAM toggle
  buttons, and a faint two-line summary of the active map
  (e.g. "KICK 35/36   SNARE 38/40   TOM H 48/50" /
  "TOM M 45/47   TOM L 41/43   HAT 42/46"), plus a faint line
  noting that program changes 0-11 select presets 001-012.
  Each hexagonal button also shows its voice's primary note
  number ("NOTE 48") in small faint text under the voice name.
  Both update immediately when the map switches.

## 7. Decision points

1. Name / plugin code: ReviDrum V / RDV5 ★ as proposed
   (alternatives: "ReviHex Drums" - leans on the pad shape;
   "ReviDrum 81" - leans on the year).
2. Voices: ★ 5 drums + synthesized Hi-Hat (6 voices; hat is
   noise-only, open/closed with choke). The hardware hat was
   a later sample-based module, so a synthesized hat is an
   addition, labelled as such.
   Alternatives: (a) 5 drums only, strictly the standard
   brain; (b) 7 voices with a synthesized Cymbal too (weakest
   analog model of the set; crash needs a different, metallic
   multi-oscillator engine).
3. Outputs: ★ stereo only in v1.0. Alternative: per-voice
   multi-out from v1.0 (DAW mixer per drum; more host-
   compatibility surface to test).
4. Bend time: ★ fixed at tau = 0.55 x Decay (one less knob,
   matches the prototype the user heard). Alternative: a
   per-voice Bend Time knob (9 knobs per voice).
5. Velocity: ★ hardware style fixed (level + bend depth +
   noise brightness, section 3.4) with one global Vel Sens
   knob. Alternative: per-voice Vel Sens knob replacing Pan
   (pan then fixed per voice as in section 4).
6. Snare noise tail: ★ kept as a fixed per-type internal
   (section 3.3), not a knob. Alternative: expose a per-voice
   "Noise Decay" knob (10 knobs per voice - GUI grows).
7. GUI motif: ★ hexagonal voice-select buttons. Alternative:
   plain labelled buttons (safest, least character).

## 8. Standard features checklist

All of these come from ~/workspace/vst-template/ - tick when
verified in this plugin's source, do not rewrite them:
- [x] Started from the template copy (placeholders all replaced)
- [x] User presets (save / delete, "User: <name>") - template code
- [x] A/B comparison + A->B copy (">" 28 px) - template code
- [x] ON/OFF ~40 ms crossfade, DSP runs while bypassed - template code
- [x] GUI title is the plugin name only; version label bottom-right
      from the project version - template code
- [x] 10 or more factory presets (12 planned, section 5)
- [x] AGPLv3 LICENSE + README licence section
- [x] README with copy-paste xattr commands (real paths)
- [x] Deployment target 10.13 in CMakeLists (before project()) and
      in the workflow; vtool check fails on empty values

## 9. Verification before delivery

- Linux local build first (VST3 / Standalone) as a code check only.
- DSP tests (measurable, prototype values as reference):
  - Tom Low pitch fall: FFT peak of the first 60 ms within
    160..210 Hz, and of 350..600 ms within 80..110 Hz
    (prototype measured approx. 167 Hz -> 108 Hz).
  - Kick pitch fall: early peak clearly above the settled
    peak (prototype approx. 111 Hz -> 55 Hz).
  - Decay accuracy: time to -40 dB within +/-15 % of the
    Decay knob for a tone-only voice (Noise/Tone = 0).
  - Noise/Tone extremes: at 0 % the noise-band energy
    (3..6 kHz, snare) is at least 30 dB below the at-100 %
    render, and vice versa for the tone fundamental at 100 %.
  - Click: energy in the first 5 ms at Click 100 % is at
    least 6 dB above the Click 0 % render.
  - Velocity: hard-hit Tom Low bend depth (early/late FFT
    peak ratio) measurably larger than the soft-hit render.
  - Hat choke: Open hat followed 100 ms later by Closed hat
    falls to -40 dB within 80 ms of the closed trigger.
  - Retrigger: retriggering a decaying tom produces no sample
    jump larger than the voice's own peak slope (no head click).
  - Silence: every voice is below -80 dBFS 2 s after trigger
    at maximum Decay.
  - Determinism: two renders of the same hit are bit-identical.
- UI capture at the Linux check: render the editor without a
  window frame to ui-capture.png in the project folder, present
  it in this chat, and check the capture itself for overflow /
  overlap / clipped labels (standing rule, 2026-12-07).
- GUI layout budget verified arithmetically before the Mac build.
- Mac build on GitHub Actions (only on the user's separate
  instruction); vtool minos reported separately for Intel and
  Apple Silicon.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do
  not call the plugin finished before that confirmation.

## 10. v1.1.0 changes (user-requested, 2026-12-10)

Requested after the v1.0.0 DAW delivery; implemented the same
day. Sections 3.5, 5 and 6 above already include them.

1. Note numbers visible in the GUI: faint note-map summary in
   the master row's empty right area (required), reflecting the
   active map and updating on switch; primary note number in
   small faint text under each hex button's voice name.
2. Preset switching by MIDI program change: program 0..11 ->
   factory presets 001..012 (any channel), 12..127 ignored,
   user presets unnumbered. All factory preset display names
   gained the "NNN: " prefix. Application is deferred to the
   message thread (atomic + AsyncUpdater) and goes through the
   same preset-parameter path as the GUI menu.
3. Switchable MIDI note map (GM / UJAM), a new global choice
   parameter "noteMap" (append-only; default GM), persisted in
   state, excluded from factory presets, user presets, A/B
   snapshots and program changes. GM adds the alternate notes
   (35/40/43/47/50) to the v1.0 map; UJAM moves the toms to
   41/43/45 and leaves 47/48/50 silent.

State compatibility: no existing parameter ID, plugin code or
bundle ID changed; v1.0 projects load with the Note Map at its
GM default, which covers every note the v1.0 map used.

## 11. v1.2.0 changes (user-requested, 2026-12-10)

Requested after the v1.1.0 delivery; implemented the same day.
Sections 3.5 above already includes the new maps.

A. Semi-open hi-hat (note 44, both maps): the hat voice gains
   a third articulation between Closed (42) and Open (46).
   Decay = the Decay knob x 4 (Closed x 1, Open x 12; defaults
   0.05 s -> 0.20 s semi-open -> 0.60 s open). (v1.2.1: the
   Open multiplier is x 8, so the default open decay is
   0.40 s - see section 12.) All three
   articulations share the single hat voice, so each chokes
   the others. The GUI summary shows "HAT 42/44/46"; the hex
   pad's primary note stays 42.
B. Two independent snares: note 38 = Snare, note 40 = Snare 2,
   now SEPARATE voices with separate full parameter sets
   (append-only parameters "snare2*"; no existing parameter ID
   changed). They can sound simultaneously. Snare 2 defaults
   to a tighter, slightly higher variant of the Snare: Pitch
   210 Hz, Bend 3 st, Decay 0.09 s, Noise Tone 6500 Hz,
   Noise/Tone 72 %, Click 70 %, Level 0 dB, Pan C (the Snare
   with Pitch 185 Hz / Decay 0.11 s). (v1.2.1: the pair was
   still too similar - Snare 2's defaults are now Pitch
   235 Hz, Bend 2 st, Decay 0.075 s, Noise Tone 7800 Hz,
   Noise/Tone 58 %, Click 85 %, and every factory preset's
   pair was redesigned to differ clearly - see section 12.)
C. Rimshot voice (note 37, both maps; the GM side-stick
   position): a separate voice with its own parameter set
   ("rim*"), using the snare-type engine character. FACTUAL
   NOTE: the original SDS-V had NO rimshot - its pads were
   single-zone and no module offered one (a rim-triggered
   snare arrived only on the later SDS9, with samples). This
   voice is an addition, not a model of an SDS-V module.
   Defaults: Pitch 320 Hz (range 100..800), Bend 0 st,
   Decay 0.05 s, Noise Tone 5000 Hz, Noise/Tone 45 %,
   Click 100 %, Level 0 dB, Pan C.
D. Synthesized cymbal voice (notes 49 = Crash, 51 = Ride,
   both maps): ONE voice, two articulations sharing it (each
   chokes the other, like the hat). FACTUAL NOTE: the SDS-V's
   optional cymbal module was SAMPLE-based (EPROM); this
   cymbal is fully synthesized - an addition in the same
   spirit, not a model of that module. Engine (REPLACED in
   v1.2.1 - the v1.2.0 six-partial cluster read as a generic
   metal hit, per the user's report): 28 inharmonic partials
   log-spread from the base frequency to ~22x with a
   deterministic fixed-seed scatter (no runtime randomness in
   the ratios), each with its own decay (higher partials
   quieter and faster, the low cluster sustains). Five
   partials carry a near-twin a fraction of a percent away
   with matched decay, so natural beating / shimmer emerges
   from interference - there is no LFO. The noise branch is
   a band-shaped wash (highpass pair + one-pole lowpass
   above it) that fades in over ~4 ms and decays on the full
   Decay time, so the partials dominate the attack and the
   wash carries the tail. Crash = the full cluster erupts at
   once; Ride = a defined "ping" (the three lowest partials
   emphasised x1.6 and ringing slightly longer) plus a
   quieter wash (x 0.55). Velocity scales the level and the
   brightness (wash cutoff and a cluster tilt). Knob
   mapping: Pitch = cluster base frequency (150..800 Hz,
   default 330 Hz), Bend = slight downward drift of the
   partials (default 2 st), Decay = envelope time (default
   2.20 s since v1.2.1 - was 1.20 s; the cymbal's Decay
   parameter range extends to 4.0 s, unlike the other
   voices' 1.5 s), Noise Tone = wash highpass cutoff
   (default 7000 Hz), Noise/Tone = partials/wash balance
   (default 50 %), Click = attack burst (default 60 %).
   Per the user's explicit request the articulations differ
   in PITCH, not only decay: Crash = pitch x 0.80 and decay
   x 1.00, Ride = pitch x 1.30 and decay x 0.65, relative
   to the knob values.
E. Hex pads: preview + activity highlight. Clicking a pad
   still selects the voice for editing AND triggers a preview
   at velocity 0.85 (default articulation: hat = Closed,
   cymbal = Crash). The editor stores the request in an
   atomic; processBlock consumes it at the START of the next
   block (block granularity, not sample-accurate - it answers
   a mouse click). A preview is not MIDI, is never recorded,
   and changes no parameter or preset state; it works in the
   standalone and in a DAW alike. While a voice sounds (DAW
   MIDI or preview), its pad lights up: the DSP writes a
   per-voice activity level (peak output, ~120 ms decay) to
   atomics and the editor polls them on its 30 Hz timer.
   Visual scheme: selected = solid blue fill (unchanged);
   activity = warm amber overlay following the level plus an
   amber glow border - a selected pad keeps its blue fill and
   gains only the border, so the two states stay distinct.
   The capture tool renders the idle state; the highlight is
   verified in code and by the activity DSP tests.
F. Layout: nine pads in ONE row in the same 880 x 480 window
   (9 x 88 + 8 x 7 = 848). Labels are 12 pt bold, up to two
   lines ("SNARE 2" wraps). The note-map summary is three
   lines in pad order ("KICK 35/36   SNARE 38   SNARE 2 40" /
   "RIM 37   TOM H ...   TOM M ..." / "TOM L ...   HAT
   42/44/46   CYMBAL 49/51") above the program-change note.
   The PANIC button is now 64 x 26 in a muted dark red-grey
   (the pending request from the v1.1.0 list, done here).
G. Presets: the 12 factory presets keep names, order and
   program-change behaviour; each now also sets Snare 2, Rim
   and Cymbal in its character (values in the source's preset
   table; e.g. Minimal Electro mutes all three, Sub Kick puts
   them at -6/-9/-9 dB, Big Ballad gives the cymbal a 2.6 s
   (1.5 s in v1.2.0; lengthened in v1.2.1 - see section 12)
   decay). Preset 001 keeps its six original voices' values
   EXACTLY and uses the documented defaults for the three new
   voices. User presets saved under v1.1.0 lack the new
   parameters; loading one leaves the new voices at their
   current values (the snapshot system only applies the keys
   a file contains) - append-only, no migration code.
H. Hardware character (user-approved addition, 2026-12-10;
   internal per-card behaviour - NO new knobs, no GUI
   change). Basis: the SDS-V card settings published in the
   Aly James Lab VSDSX manual (reverse-engineered from real
   hardware):
   - Tone waveform: the hardware tone oscillator is a
     variable TRIANGLE, not a sine. The tone branch is now a
     triangle through gentle soft clipping (the circuit's
     harmonics; harder hits clip more, drive 1.2 + 2.0 x
     velocity level, tanh-normalised) and a fixed one-pole
     lowpass at 6.5 kHz (op-amp bandwidth limit). Applies to
     Kick / Snare / Snare 2 / Rim / Toms; the hat stays
     noise-only and the cymbal keeps its partial-cluster
     engine. The fundamental (and therefore all pitch tests)
     is unchanged.
   - Attack pulse: the trigger circuit sends a short pitch
     pulse at the hit - about 19 ms long, up to +3 octaves
     at maximum, amount velocity-dependent. Implemented as
     an extra pitch envelope: offset = depth x shaped
     velocity, decaying with tau ~6 ms (gone by ~19 ms).
     Internal depths at velocity 1.0: Snare / Snare 2 / Rim
     +36 st, Kick / Toms +24 st. It thickens the attack; it
     is not audible as a pitch change and does not move the
     settled pitch (verified by test).
   - Snare card (Snare and Snare 2 only): (1) Modulation -
     the voice's own lowpassed noise modulates the VCO
     frequency and the noise-filter cutoff, depth ~50 % on
     hard hits (card R26), scaling with velocity squared so
     soft hits stay clean; the tone turns raspy / doubled
     rather than a clean pitch fall. (2) Resonance - the
     noise lowpass carries a resonant peak (card Q ~60 %;
     implemented as JUCE TPT R = 0.30, approx. Q 1.7) on
     both cascade sections. (3) No sweep - the card's
     filter sweep is 0 %, so (modulation aside) the noise
     cutoff stays constant over the decay; the noise decay
     ratio stays 1.6 x. Section 3.3's table was updated
     accordingly (bass/toms keep the ~75 % sweep, no
     resonance, no modulation).
   - Rimshot exception: the Rim keeps the PLAIN module
     character - swept plain lowpass, no resonance and NO
     noise modulation - so it stays clean and short. It
     does get the triangle tone and the attack pulse.
   Factory preset VALUES are unchanged by H (it is engine
   character, not settings); preset 001's six original
   voices keep their knob values exactly.

State compatibility: no existing parameter ID, plugin code or
bundle ID changed; the new voices' parameters are appended
("snare2*", "rim*", "cymbal*").

## 12. v1.2.1 changes (user-reported, 2026-12-10)

Reported from the user's DAW check of v1.2.0, plus three
sound requests made the same day. Local verification: Linux
build, 147 checks, 0 failures (116 pre-existing + 31 new);
UI capture re-checked (layout unchanged, version label
v1.2.1). No Mac build yet - separate instruction required.

A. BUGFIX - voice switching corrupted the previous voice's
   parameters (user report: "edit one voice, switch to
   another, and the first voice's edits are reverted;
   sometimes parameters change on their own when switching").
   Root cause: the editor rebinds the 8 shared knobs in
   selectVoice() by assigning a new APVTS SliderAttachment
   into the unique_ptr that still holds the old one.
   unique_ptr assignment constructs the NEW attachment first
   and destroys the old one afterwards. A JUCE
   SliderParameterAttachment's constructor pushes the new
   parameter's value into the slider with
   sendNotificationSync; the OLD attachment is still a
   registered slider listener at that moment, receives the
   notification, and writes the NEW voice's value into the
   OLD voice's parameter (through the new parameter's range,
   so Pitch could additionally be clamped into the old
   voice's range). Every switch therefore overwrote all 8
   parameters of the voice being left with the values of the
   voice being opened. Measured on the unfixed code: Tom Low
   Pitch edited to 60 Hz became 48.00 Hz (the Kick's value)
   after one switch to the Kick pad. The bug existed since
   v1.0.0 (the rebind pattern is original template code);
   v1.2.0 neither introduced nor aggravated it (the new
   preview-on-click touches no parameters). Fix: destroy the
   old attachment (reset()) BEFORE creating the new one, so
   no listener is attached during the new attachment's
   initial update. Voice switching now writes nothing at
   all - verified by an editor-level regression test (real
   editor, pad clicks and knob drags simulated through the
   same JUCE paths a mouse uses): a full parameter snapshot
   is bit-identical after a round-robin through all 9 pads.
   (Side detail: because the pads are a radio group, a real
   click also fires the previous pad's onClick once via
   JUCE's group turn-off notification; that re-selects the
   old voice and re-requests its preview, both immediately
   superseded by the new pad's own click - harmless before
   and after the fix.)
B. BUGFIX - re-selecting a preset did not re-apply it
   (user report). Two layers blocked it: (1) JUCE's
   ComboBox::setSelectedId suppresses the change
   notification when the id is unchanged, so choosing the
   already-shown item never fired the editor's onChange;
   (2) even if it had, the handler only sets the preset
   CHOICE parameter to the same value, and the processor
   applies presets from a change poll in processBlock
   (applyPresetIfChanged), which skips unchanged values.
   Fix: the preset box is now a ComboBox subclass whose
   showPopup() is overridden (every user route to the menu
   funnels through it) to show the editor's own PopupMenu
   with the same items/ids and the current item ticked; a
   PopupMenu reports EVERY chosen id and 0 on dismiss, so
   re-selecting applies and cancelling changes nothing.
   The choice handler (applyPresetMenuChoice) additionally
   calls the processor's new requestPresetReapply(), and
   applyPresetIfChanged() honours that request for the
   current index - applying the preset exactly once whether
   or not the selector value changed. Regression test
   drives the real editor method: apply 003, edit, choose
   003 again -> values restored (Tom Low Bend 7 -> 20).
C. Factory decay times shortened (user request: the
   presets felt too long overall). TOM decays in all 12
   factory presets scaled to ~75 % of their v1.2.0 values
   (e.g. Deep Pew 0.70/0.80/0.90 -> 0.53/0.60/0.68;
   Timpani Toms 0.90/1.00/1.10 -> 0.68/0.75/0.83); the tom
   DEFAULTS (and therefore presets 001/009/010/012) went
   High 0.42 -> 0.35, Mid 0.48 -> 0.40, Low 0.55 -> 0.45
   (section 4 table updated). No Pitch/Bend/other values
   changed. Measured: default Tom Low reaches -40 dB at
   0.450 s. OPEN HI-HAT: the open articulation's decay
   multiplier returns from x 12 to x 8 (the hat Decay knob
   values are unchanged, so Closed/Semi are unaffected);
   measured -40 dB times at the default knob: Closed
   0.030 s, Semi-open 0.125 s, Open 0.245 s (was 0.370 s).
D. Cymbal engine replaced (user report: the v1.2.0 cymbal
   did not read as a cymbal). Section 11 D now describes
   the new engine: 28 inharmonic partials with beating
   pairs, a band-shaped wash that carries the tail, a Ride
   "ping", velocity brightness, default Decay 2.20 s and
   preset cymbal decays lengthened (crash-oriented kits
   1.8-2.6 s; Tight Studio 0.9 s). NOTE: the cymbal Decay
   parameter's range extends to 4.0 s (other voices stay
   at 1.5 s) - a deliberate, user-requested exception to
   the append-only habit: the normalised mapping of this
   one parameter differs from v1.2.0, so an old project's
   cymbal Decay reads back differently. Measured on the
   new engine: 27 significant FFT peaks in the first
   100 ms of a partials-only crash (v1.2.0 engine: ~6);
   tail RMS max/min ratio 5.06 across 0.5-1.5 s windows
   (beating shimmer; a smooth tail would sit near 1);
   spectral centroids (partials only) Crash 1522 Hz /
   Ride 1886 Hz - the ratio narrowed from v1.2.0's
   450/673 because the spectrum now extends to ~22x the
   base for both articulations and the Ride ping boosts
   low partials, but Ride remains clearly higher; -40 dB
   times Crash 1.980 s / Ride 1.325 s at the new default.
E. Snare / Snare 2 preset pairs redesigned (user report:
   the two snares sounded the same). Audit of v1.2.0
   (full table in PROGRESS.md): the user's suspicion was
   correct - Snare 2 was a slight variation of Snare in
   every preset, and in 003 / 005 / 007 / 008 the pitches
   were within 5 Hz (003's Snare 2 was even 5 Hz LOWER
   with a longer decay). Redesign: SNARE stays the kit's
   main backbeat sound; SNARE 2 is now a deliberate
   contrast - in most kits higher (+35..+55 Hz), tighter
   (Decay ~0.67-0.73x), brighter (Noise Tone +700..+1600),
   drier (Noise/Tone down) and clickier; 003 Deep Pew
   instead gets a deeper, fatter second snare (150 Hz,
   Decay 0.17 s). Snare 2's DEFAULTS were separated the
   same way (210/3/0.09/6500/72/70 -> 235/2/0.075/7800/
   58/85), which covers 001 / 009 / 011 / 012 (012 Init
   uses the defaults, as required). 002's Snare 2 sits at
   Pan R10 and 005's at L10; the rest stay centred. A
   regression test now asserts for EVERY preset that the
   pair differs in Pitch (>= 8 Hz) AND Decay (>= ~13 %)
   AND at least one of Noise Tone / Noise/Tone / Click,
   so a future preset edit cannot silently re-duplicate
   them.

State compatibility: no parameter ID, plugin code or bundle
ID changed. The single deliberate exception is the cymbal
Decay range extension in D (normalised mapping of that one
parameter changed; its plain values in presets/defaults are
as documented above).

## 13. v1.2.2 changes (user-reported, 2026-12-10)

Reported from the user's DAW check of v1.2.1, plus one layout
request made the same day. Local verification: Linux build,
157 checks, 0 failures (147 pre-existing + 10 new); UI
capture re-checked (new pad order, version label v1.2.2).
No Mac build yet - separate instruction required.

A. BUGFIX - the preset menu opened only once (regression
   introduced by the v1.2.1 fix in section 12 B; user report:
   "after selecting a preset, clicking the preset box again
   does not open the menu"). Root cause, verified against
   the JUCE 8.0.10 sources (juce_ComboBox.cpp): every user
   route to a ComboBox menu (mouse, return key,
   accessibility) funnels through
   ComboBox::showPopupIfNotActive(), which does nothing
   unless the private menuActive flag is false; it sets the
   flag and calls the virtual showPopup() asynchronously.
   The STOCK showPopup() clears the flag again when its menu
   finishes (comboBoxPopupMenuFinishedCallback ->
   hidePopup()). The v1.2.1 PresetComboBox override showed
   the editor's own PopupMenu with its own callback, which
   never called hidePopup() - and nothing else in ComboBox
   clears the flag (only enablementChanged-when-disabled
   and the destructor touch it). So after the first menu
   closed, menuActive stayed true for the life of the
   editor and every later click was swallowed by
   showPopupIfNotActive(). The first selection worked -
   which is why the v1.2.1 headless tests (which drove
   applyPresetMenuChoice directly) could not see it.
   Fix: the ComboBox is gone from the preset path. The
   trigger is now a plain juce::Button (PresetMenuButton,
   painted to match the old ComboBox box: dark field, name
   on the left, chevron on the right) whose onClick calls
   the editor's openPresetMenu() and nothing else. There is
   no latched "menu is showing" state anywhere in the new
   path, so the failure mode cannot recur: the menu opens
   on every click, indefinitely. The v1.2.1 behaviour is
   preserved - the editor's own PopupMenu still reports
   every chosen id (re-selecting the current preset
   re-applies it via requestPresetReapply) and 0 on dismiss
   (changes nothing). Because a real PopupMenu cannot be
   driven headlessly, openPresetMenu() presents through a
   replaceable presenter hook (production: PopupMenu::
   showMenuAsync; tests: a fake that captures the built
   menu and feeds results back through the real result
   handler). Regression tests: three consecutive opens all
   reach the presenter (open count 3, later 5 - no latch);
   the built menu ticks the currently shown preset;
   choosing 003, editing, and re-selecting 003 through the
   menu path restores the preset values; dismissing (0)
   leaves the full parameter snapshot identical.
   The same correction has been ported back into
   ~/workspace/vst-template/ (see TEMPLATE-NOTES.md); the
   14 plugins carrying the v1.2.1 pattern as a pending
   PROGRESS entry inherit the corrected pattern when their
   turn comes.
B. Pad order (user request): the tom pads swap ends - the
   row now runs KICK / SNARE / SNARE 2 / RIM / TOM L /
   TOM M / TOM H / HAT / CYMBAL. Display order ONLY: the
   layout array is indexed by voice, so selection, the
   "Editing:" label, knob binding, preview, activity
   highlight and the note numbers (TOM L 41, TOM M 45,
   TOM H 48 in GM) all follow the voice, and the NOTE MAP
   summary text is unchanged. Regression tests sort the
   pads by x position and assert the new order, then click
   the 5th pad and assert it selects TOM LOW (label), binds
   the knobs to TOM LOW (Pitch edit lands on voiceTomLow,
   voiceTomHigh untouched) and previews TOM LOW (activity
   rises on TOM LOW only).

State compatibility: no parameter ID, preset, plugin code
or bundle ID changed. The preset trigger widget changed
class (ComboBox -> Button); it holds no state of its own.
