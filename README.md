# ReviDrum V

Analog-modelled electronic drum kit in the style of early-80s drum synthesizer modules.

- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- Six synthesized voices (Kick, Snare, three Toms, Hi-Hat) - no samples anywhere
- Per voice: Pitch, Bend (falling pitch envelope), Decay, Noise Tone, Noise/Tone balance, Click, Level, Pan
- Velocity changes the sound, not just the volume: harder hits bend deeper and sound brighter
- Switchable MIDI note map, GM / UJAM (v1.1.0): GM - Kick 35/36, Snare 38/40, Tom High 48/50, Mid 45/47, Low 41/43; UJAM - toms on 41/43/45. Hat 42 closed / 46 open with choke in both maps. The current map is shown in the GUI (bottom-right block and on the hex buttons)
- 12 factory presets with program numbers ("001: Prototype 2026" ... "012: Init Kit"), switchable by MIDI program change 0-11
- User preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project). Presets never change the note map setting

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.1.0 source implemented and verified locally on Linux (DSP tests + UI capture). The v1.1.0 Mac build has NOT run yet - it waits for a separate instruction (v1.0.0 was Mac-built on 2026-12-10). See SPEC.md and PROGRESS.md.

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
3. Trigger each voice from MIDI (GM map: Kick 35/36, Snare 38/40, Tom High 48/50, Mid 45/47, Low 41/43, Hi-Hat 42/46; or switch the Note Map to UJAM in the bottom-right of the GUI) and confirm the falling Bend on the toms, the hat choke (open hat stopped by a closed hat), and that PANIC silences all voices
4. Send MIDI program changes 0-11 and confirm the factory presets switch (001-012)

## Changelog

### v1.1.0

- Note numbers in the GUI: faint note-map summary + GM/UJAM toggle in the bottom-right block, primary note number under each hex button's name.
- Factory presets renamed with program numbers ("001: Prototype 2026" ... "012: Init Kit") and switchable by MIDI program change 0-11.
- Switchable MIDI note map (GM / UJAM) as a global setting that presets do not change; GM adds the alternate notes 35/40/43/47/50.

### v1.0.0

- First release. Six-voice analog-modelled drum kit (Kick / Snare / Tom x3 / Hi-Hat), 12 factory kits, user presets and A/B comparison.

## Licence

AGPLv3. See LICENSE.
