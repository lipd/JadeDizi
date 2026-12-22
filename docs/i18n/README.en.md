# 竹影 · Jade Dizi

[简体中文](../../README.md) · **English** · [日本語](README.ja.md) · [한국어](README.ko.md)

Jade Dizi uses physical modeling to recreate the sound of the dizi, a Chinese bamboo flute. This monophonic instrument offers **25 flute keys, 12 sounds and 24 techniques**.

## Download 1.1.0

| System | Download | Formats and signing |
|---|---|---|
| macOS 12 or later, Apple silicon and Intel | [PKG (recommended)](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-macOS.pkg) · [DMG (manual)](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-macOS.dmg) | Standalone app, AUv2 and VST® 3. Developer ID signature and Apple notarization. |
| Windows 10 / 11 x64 | [Portable ZIP](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-Windows-x64.zip) | Standalone app and VST3. Unsigned. Tested on Windows 11. Windows 10 remains untested. |

[Mac installation and upgrades](../Mac.md) · [Windows installation guide](../Windows.md) · [Latest release](https://github.com/lipd/JadeDizi/releases/latest)

Verify the [SHA-256 checksum](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/SHA256SUMS) before running. Keep system security checks enabled.

## Start playing

Open the **standalone app**, choose an audio output and press **Space** to hear a note. Save each take as MIDI before quitting.

- **Legato** Choose **Natural**, hold `A` and press `S`.
- **Trill** Sustain a note. Hold ⌥ on macOS or Alt on Windows and click **Trill**. Hold the same key and click **Natural** to return to a straight tone.
- **Double tonguing** Click the sound name at the top, choose **05 Double Tongue** and hold a note to hear repeated attacks.

**Plug-in** Load Jade Dizi on an instrument track in your DAW. Use the DAW for audio and MIDI routing, playback, recording and export.

![Jade Dizi instrument panel in English](../images/Panel-en.png)

<details>
<summary>Standalone controls and shortcuts for macOS and Windows</summary>

| Action | macOS | Windows |
|---|---|---|
| Choose audio output | **Play → Output** in the menu bar | **Output** below the keyboard |
| Choose MIDI input | Menu to the left of **Open MIDI** at the bottom | Menu to the right of **Output** at the bottom |
| Hear Qudi C5 or Bangdi G5 | ⌘1 or ⌘2 | Select a note at the bottom left, then click **Play** |
| Open MIDI | ⌘O, then choose one channel or merge all channels | Ctrl+O merges all channels |
| Play or stop | ⌘P | Ctrl+P |
| Silence all notes | ⌘. | Esc |
| Start or stop MIDI recording | ⌘R | Ctrl+R |
| Save MIDI | ⌘E | Ctrl+E |
| Export WAV | ⌘S | Ctrl+S |

**Playback** Windows plays from the beginning. On macOS, import or record MIDI, then click the pitch timeline to play from a nearby note. Choose a built-in note to hide the timeline. With two or more valid markers, use the section menu or ⌘[ and ⌘] to jump between sections.

- Click a key or a tone hole, or play with `A W S E D F T G Y H U J K O L P ;`. Use `Z` and `X` to go down or up an octave. Hold Shift for louder notes. For softer notes, hold ⌥ on macOS or Alt on Windows.
- Click a technique or use the number row. Keys `1` through `9` select Natural, Trill, Turn, Breath vib., Mordent, Chop, Flutter, Single and Glide, in order. Use `0`, `-` and `=` for Release, Double and Triple.
- Press `/` for the flute list. Use `,` and `.` to step down or up a semitone. On macOS, press ⌥ Space at rest to take a breath or ⌘D to toggle reverb.
- Drag knobs vertically. Hold Shift for fine adjustments or double-click to reset. Open **Details** to adjust fingering, tongue, airflow and microphone angle.

**Language** Click the globe at the top left on macOS or the language button at the top on Windows. Follow the system language or choose Simplified Chinese, English, Japanese or Korean. The app remembers your choice. In a plug-in it applies only to the open editor. Automation names stay in English.

</details>

<details>
<summary>12 sounds and how to choose a flute key</summary>

Click the sound name at the top or use the arrows to change presets. To keep the current flute key, hold ⌥ on macOS or Alt on Windows as you switch. A gold dot marks edits on macOS. Windows shows **Custom** when no preset matches.

| Sound | Default flute | Character |
|---|---|---|
| 01 Natural | D Qudi | Balanced air and membrane |
| 02 Bright & Crisp | G Bangdi | Taut membrane and bright upper harmonics |
| 03 Deep & Rich | Low G Dadi | Full low register and slower vibrato |
| 04 Dry | D Qudi | No room effect, ready for DAW processing |
| 05 Double Tongue | G Bangdi | Alternating attacks while you hold a note |
| 06 Soft & Airy | D Qudi | Gentle breath with more audible air |
| 07 Round & Full | C Qudi | Soft attack and full sustained notes |
| 08 Crisp Attack | G Bangdi | Defined tongue attack |
| 09 Soft & Clear | G Bangdi | Light membrane vibration |
| 10 Strong Dimo | C Qudi | Pronounced buzz in sustained notes |
| 11 Warm & Lyrical | C Qudi | Gentle vibrato and longer decay |
| 12 Projecting | G Bangdi | Prominent upper frequencies and less reverb |

The two built-in notes in the standalone app use sounds 07 and 08 with jet noise off. On macOS, choose **Restore preview settings** at the bottom of the sound menu. On Windows, select the same note again in the track menu at the bottom left.

Select a flute below the bamboo graphic. The third-hole pitch ranges from C4 to C6 in semitones. Changing the flute changes the bore, fingering and membrane response while preserving concert pitch. Click **Range** to position the keyboard. A dot marks the note with all six holes closed.

</details>

<details>
<summary>24 MIDI techniques and controllers</summary>

Play notes **48–108** (C3–C8, with C4 = 60). Send a keyswitch with positive velocity before a note. The switch is silent and stays active after release. Send 24 to return to natural playing. For a temporary trill on a held note, send `CC28 = 28`, then `CC28 = 0`.

| MIDI | Technique | MIDI | Technique | MIDI | Technique |
|---:|---|---:|---|---:|---|
| 24 | Natural | 32 | Fall | 40 | Chop |
| 25 | Single | 33 | Overblow | 41 | Breath vib. |
| 26 | Double | 34 | Triple | 42 | Finger vib. |
| 27 | Flutter | 35 | Half trill | 43 | Short turn |
| 28 | Trill | 36 | Turn | 44 | Throat |
| 29 | Mordent | 37 | Run up | 45 | Glide |
| 30 | Grace | 38 | Run down | 46 | Wide trill |
| 31 | Slide in | 39 | Release | 47 | Dip |

Use one plug-in instance per melodic line. Choose a sound or load a [preset](../../Presets) in your DAW. Preserve the timing of keyswitches, pitch bends and controllers. The app and renderer also read sound settings embedded in MIDI. See the [MIDI controller chart (Chinese)](../MIDI.md).

</details>

## Development

Build from source for [macOS](../../CONTRIBUTING.md#macos) or [Windows x64](../../CONTRIBUTING.md#windows-x64). Both guides are in Chinese.

[Linux renderer](../Linux.md) · [C++ and acoustics (Chinese)](../Engine.md) · [Tests and compatibility (Chinese)](../../CONTRIBUTING.md) · [Changelog](../../CHANGELOG.md)

<details>
<summary>Render a note from the command line (macOS and Linux)</summary>

On macOS or Linux, use a C++17 compiler and GNU Make. Run these commands from the project root.

```sh
make -j2 tone render
Build/jade-render Build/Tones/tone-00.mid Build/tone-hall.wav --stage hall
```

The first command creates a single-note MIDI file and a dry WAV in `Build/Tones/`. The second renders the same note in a concert hall. Both WAVs are 48 kHz, 24-bit stereo.

- `make tones` creates 24 technique tests. Files 00–23 map to MIDI keyswitches 24–47.
- `make pipes` plays the third-hole note of each of the 25 flutes with sound 04. Use `--pipe D5` for the D Qudi or `Build/jade-render --list` for all keys.
- Test notes mute jet noise by default. Use `--param 5=1` for full jet noise. Preserve CC12 and CC115 in your DAW.

</details>

## License

The original code, presets, tests and documentation use the [MIT](../../LICENSE) License. Keep the copyright and permission notices when redistributing. See [third-party notices](../../THIRD_PARTY_NOTICES.md) for VST3 interfaces and runtime libraries. Rights to imported MIDI and music remain with their owners.

VST is a registered trademark of Steinberg Media Technologies GmbH.
