# ReviDrum V

Analog-modelled electronic drum kit in the style of early-80s drum synthesizer modules.

- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- Nine synthesized voices (Kick, Snare, Snare 2, Rimshot, three Toms, Hi-Hat, Cymbal) - no samples anywhere
- Per voice: Pitch, Bend (falling pitch envelope), Decay, Noise Tone, Noise/Tone balance, Click, Level, Pan
- Velocity changes the sound, not just the volume: harder hits bend deeper and sound brighter
- Switchable MIDI note map, GM / UJAM: GM - Kick 35/36, Rim 37, Snare 38, Snare 2 40, Tom High 48/50, Mid 45/47, Low 41/43; UJAM - toms on 41/43/45. Hat 42 closed / 44 semi-open / 46 open with choke, Cymbal 49 crash / 51 ride (ride is higher-pitched and shorter than crash) in both maps. The current map is shown in the GUI (bottom-right block and on the hex buttons)
- The hex pads are playable: clicking one previews its voice, and a pad lights up (amber) while its voice is sounding
- 12 factory presets with program numbers ("001: Prototype 2026" ... "012: Init Kit"), switchable by MIDI program change 0-11
- User preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project). Presets never change the note map setting

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.2.0 source implemented and verified locally on Linux (DSP tests + UI capture). The v1.2.0 Mac build has NOT run yet - it waits for a separate instruction (v1.0.0 and v1.1.0 were Mac-built on 2026-12-10). See SPEC.md and PROGRESS.md.

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動実行は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `ReviDrumV-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `ReviDrum V.vst3`
   - `ReviDrum V.component`

### 3. Mac にインストールする

| ファイル | コピー先 |
|---|---|
| `ReviDrum V.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviDrum V.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

### 4. 隔離属性を外す（未署名ビルドのため必要）

そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviDrum V.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviDrum V.component"
```

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. 楽器（インストゥルメント）一覧に **ReviDrum V**（keiso 製）が表示されれば成功です
3. Trigger each voice from MIDI (GM map: Kick 35/36, Rim 37, Snare 38, Snare 2 40, Tom High 48/50, Mid 45/47, Low 41/43, Hi-Hat 42/44/46, Cymbal 49/51; or switch the Note Map to UJAM in the bottom-right of the GUI) and confirm the falling Bend on the toms, the hat choke (open/semi-open hat stopped by a closed hat), the ride sounding higher than the crash, and that PANIC silences all voices. Clicking a hex pad should preview that voice and light the pad up while it sounds
4. Send MIDI program changes 0-11 and confirm the factory presets switch (001-012)

## Changelog

### v1.2.0

- Semi-open hi-hat on note 44 (decay between closed and open; all three hat articulations choke each other).
- Two independent snares: note 38 = Snare, note 40 = Snare 2, each with its own full parameter set.
- New Rimshot voice on note 37 (an addition - the original SDS-V had no rimshot) and a synthesized Cymbal voice (49 = Crash, 51 = Ride; ride is higher-pitched and shorter than crash, not just shorter). The original's cymbal module was sample-based; this one is a six-partial metallic synthesis.
- Hex pads now preview their voice on click and light up amber while the voice sounds (selected pad stays blue).
- PANIC button made smaller and quieter. All 12 factory presets extended with values for the three new voices.
- Hardware character from the published SDS-V card settings (internal behaviour, no new knobs): triangle tone oscillator with soft clipping and bandwidth limiting, the trigger circuit's ~19 ms velocity-dependent attack pulse, and the snare card's resonant unswept noise filter with velocity-scaled noise modulation of pitch and cutoff (the rimshot keeps the plain module character).

### v1.1.0

- Note numbers in the GUI: faint note-map summary + GM/UJAM toggle in the bottom-right block, primary note number under each hex button's name.
- Factory presets renamed with program numbers ("001: Prototype 2026" ... "012: Init Kit") and switchable by MIDI program change 0-11.
- Switchable MIDI note map (GM / UJAM) as a global setting that presets do not change; GM adds the alternate notes 35/40/43/47/50.

### v1.0.0

- First release. Six-voice analog-modelled drum kit (Kick / Snare / Tom x3 / Hi-Hat), 12 factory kits, user presets and A/B comparison.

## Licence

AGPLv3. See LICENSE.
