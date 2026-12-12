# ReviDrum V

Analog-modelled electronic drum kit in the style of early-80s drum synthesizer modules.

- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- Nine synthesized voices (Kick, Snare, Snare 2, Rimshot, three Toms, Hi-Hat, Cymbal) - no samples anywhere
- Per voice: Pitch, Bend (falling pitch envelope), Decay, Noise Tone, Noise/Tone balance, Click, Level, Pan
- Velocity changes the sound, not just the volume: harder hits bend deeper and sound brighter
- Switchable MIDI note map, GM / UJAM: GM - Kick 35/36, Rim 37, Snare 38, Snare 2 40, Tom High 48/50, Mid 45/47, Low 41/43; UJAM - toms on 41/43/45. Hat 42 closed / 44 semi-open / 46 open with choke, Cymbal 49 crash / 51 ride (ride is higher-pitched and shorter than crash) in both maps. The GUI's bottom strip has a NOTE MAP GM/UJAM toggle, and each hex pad shows its primary note number
- The hex pads are playable: clicking one previews its voice, and a pad lights up (amber) while its voice is sounding
- 12 factory presets with program numbers ("001: Prototype 2026" ... "012: Init Kit"), switchable by MIDI program change 0-11
- User preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project). Presets never change the note map setting
- Master is a final trim only: a horizontal slider in dB (-24..+12 dB, default 0 dB, like ReviChip) that is not part of any preset - factory presets, user presets and A/B switching never move it (kit loudness lives in the per-voice Levels)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.3.0 source implemented and verified locally on Linux (191 DSP/editor checks + UI capture). The v1.3.0 Mac build has NOT run yet - it waits for a separate instruction (v1.0.0 through v1.2.2 were Mac-built on 2026-12-10). See SPEC.md and PROGRESS.md.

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


#### 毎回コマンドを入力しなくて済む方法（Automator のフォルダアクション）

一度設定しておくと、プラグインをコピー先フォルダへ入れた時点で隔離属性が自動で外れるので、上のコマンドを毎回入力しなくて済みます。

1. Automator を起動し、新規書類で「フォルダアクション」を選びます
2. 画面上部で、対象フォルダに `~/Library/Audio/Plug-Ins/VST3` を指定します
3. 左側のライブラリから「シェルスクリプトを実行」を右側へドラッグします
4. シェルは `/bin/bash`、**入力の引き渡し方法は「引数として」に変更**します（「stdinへ」のままだとファイル名が渡らず、動きません）
5. スクリプト欄に次を貼り付けます

```sh
for f in "$@"
do
    case "$f" in
        *.vst3|*.component)
            xattr -dr com.apple.quarantine "$f"
            ;;
    esac
done
```

6. 名前を付けて保存します（例：`VST3検疫解除`）
7. AU（`.component`）も使う場合は、対象フォルダを `~/Library/Audio/Plug-Ins/Components` にした同じフォルダアクションをもう1つ作ります

注意：このフォルダへ入れた `.vst3` / `.component` は、出所を問わず自動で隔離属性が外れます。自分でビルドしたものや、信頼できる入手先のものだけを入れてください。DAW で認識されないときは、上のコマンドを手動で実行してください。

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. 楽器（インストゥルメント）一覧に **ReviDrum V**（keiso 製）が表示されれば成功です
3. Trigger each voice from MIDI (GM map: Kick 35/36, Rim 37, Snare 38, Snare 2 40, Tom High 48/50, Mid 45/47, Low 41/43, Hi-Hat 42/44/46, Cymbal 49/51; or switch the Note Map to UJAM with the toggle in the GUI's bottom strip) and confirm the falling Bend on the toms, the hat choke (open/semi-open hat stopped by a closed hat), the ride sounding higher than the crash, and that PANIC silences all voices. Clicking a hex pad should preview that voice and light the pad up while it sounds
4. Send MIDI program changes 0-11 and confirm the factory presets switch (001-012)

## Changelog

### v1.3.0

- **Master is no longer part of any preset, and is now a dB slider.** Like ReviChip's master, it is a horizontal slider from -24 to +12 dB (0.1 dB steps, default 0 dB) that works purely as a final trim: factory presets, user presets and A/B switching never move it. The kit loudness differences presets used to express via Master (80 % / 85 %) were absorbed into the per-voice Levels (default Level is now -1.9 dB; the four ex-85 % kits sit at -1.4 dB), so every kit sounds as before with Master at 0 dB. Old user presets that still contain a stored Master value have it ignored on load. DAW project state still recalls Master, but note the unit change: a project saved with the old percent Master maps its stored value onto the dB range (old 80 % loads as +4.8 dB, old 100 % as +12.0 dB) - check the Master slider after opening an old project.
- The editor now opens with KICK selected (was TOM LOW).
- Bottom strip rearranged: the note-map summary text was removed (note numbers are on the hex pads; the full map is listed above), the Master slider is now wide, Vel Sens is back to a full-size knob, and the NOTE MAP GM/UJAM toggle and PANIC sit at the right end.

### v1.2.2

- **Bugfix (regression from v1.2.1): the preset menu now opens on every click.** The v1.2.1 fix overrode the preset ComboBox's popup, but JUCE's ComboBox latches an internal "menu active" flag that only the stock popup clears - after the first menu closed, the flag stayed set and no menu ever opened again. The preset selector is now a plain button (same look) with no popup state at all; it shows the editor's own menu each click, and re-selecting the current preset still re-applies it.
- Tom pads reordered: the hex row now runs TOM L / TOM M / TOM H left to right (display order only - notes, parameters and presets are unchanged).

### v1.2.1

- **Bugfix (data loss): switching the edited voice no longer reverts the previous voice's edits.** The knob attachments are now destroyed before being recreated for the new voice; before, the new attachment's initial slider update was written into the OLD voice's parameters by the still-attached old attachment, so every voice switch overwrote the previous voice with the new voice's values. (Present since v1.0.0.)
- **Bugfix: re-selecting the currently shown preset now re-applies it.** The preset box now uses its own popup menu (a stock ComboBox never reports re-selecting the same item), and the processor re-applies the preset on request even when its selector value did not change.
- Factory decay times shortened (user request): all tom decays in the presets scaled to ~75 %, tom defaults now 0.35 / 0.40 / 0.45 s, and the open hi-hat multiplier is back to x8 (0.40 s at the default knob; was x12 / 0.60 s).
- **Cymbal engine replaced**: 28 inharmonic partials with beating pairs (natural shimmer, no LFO) plus a band-shaped noise wash that carries the tail; Ride gets a defined low "ping" cluster and a quieter wash. Default Decay raised to 2.2 s (the cymbal's Decay range now extends to 4.0 s) and preset cymbal decays lengthened accordingly. Measured: crash -40 dB in 1.98 s (was 1.04 s), 27 significant spectral peaks (was ~6).
- Snare / Snare 2 preset pairs redesigned: Snare 2 was a near-copy of Snare in every kit; it is now a clearly contrasting second snare in all 12 presets (higher/tighter/brighter in most kits, deeper and fatter in Deep Pew), with a regression test keeping the pairs distinct.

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
