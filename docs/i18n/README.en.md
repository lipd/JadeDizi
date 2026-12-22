# 竹影 · Jade Dizi

[简体中文](../../README.md) · **English** · [日本語](README.ja.md) · [한국어](README.ko.md)

Jade Dizi models a Chinese transverse bamboo flute. It synthesizes the air jet, vibrating membrane (*dimo*) and bore in real time. Each instance plays one melodic line. Choose from **25 flute keys, 12 sounds and 24 techniques**. Built-in previews use isolated notes and techniques. No songs, scores, samples or recordings are included.

## Download 1.1.0

| System | Download | Included |
|---|---|---|
| macOS 12 or later, Apple silicon and Intel | [PKG installer](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-macOS.pkg) · [Manual DMG](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-macOS.dmg) | Standalone, AUv2 and VST® 3. Developer ID signed and Apple notarized. |
| Windows 10 / 11 x64 | [Portable ZIP](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/JadeDizi-1.1.0-Windows-x64.zip) | Standalone and VST3. Unsigned. |

[Latest release](https://github.com/lipd/JadeDizi/releases/latest) · [SHA-256 checksums](https://github.com/lipd/JadeDizi/releases/download/v1.1.0/SHA256SUMS) · [Mac guide](../Mac.md) · [Windows guide](../Windows.md)

**Upgrading from 1.0.0** Save your project and quit the host. Both versions use the same plug-in IDs. Back up old bundles outside all scan paths. Keep one copy per format across system and user folders. Renaming a bundle leaves its ID unchanged. Rescan and check sounds and automation in a copy of your project.

- **Mac** Use the PKG for a system-wide installation with administrator access. It upgrades older copies in standard system locations. If it detects a plug-in in your user folder, it disables that option. Move the user copy outside scan paths and reopen the PKG. For manual installation, use the DMG instead. Move old copies out first, then copy the complete bundles. You can place plug-ins in your user folder.
- **Windows** Tested on Windows 11 x64. Windows 10 x64 is a compatibility target and remains untested. Verify the ZIP checksum and keep system security checks enabled. Extract all files into a new folder and open `Jade Dizi.exe`. For VST3, copy the entire `Jade Dizi.vst3` folder to `C:\Program Files\Common Files\VST3` and rescan. Virtual audio tests cannot verify latency or continuous playback on physical hardware.

**Back up presets** The PKG manages the system folder `/Library/Application Support/Jade Dizi/Factory Presets/`. If you edited factory presets there, save your versions in `~/Library/Audio/Presets/Jade/Jade Dizi/` before upgrading or reinstalling. The installer can replace files with the same names.

![Jade Dizi instrument panel in English](../images/Panel-en.png)

## Start playing

Open the **standalone app**, choose an audio output and press **Space** to hear the current technique. For legato, click **Natural**. Hold `A`, press `S` and release `A` once you hear the second note.

**Add a trill** While a note is sounding, hold ⌥ on macOS or Alt on Windows and click **Trill**. Hold the same key and click **Natural** to return to a straight tone.

**Standalone controls**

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

Save each take you want to keep as MIDI before quitting. A WAV alone does not let you edit the notes.

**Playback** Windows always plays from the beginning. On macOS only, a pitch timeline appears when you import or record MIDI. Click it to start near a note onset. Select a built-in note to hide it. With at least two valid markers, use the section menu or ⌘[ and ⌘] to move between sections.

**Plug-in** Load Jade Dizi on an instrument track in your DAW. Use the DAW for audio and MIDI routing, playback, recording and export.

**Playing tips**

- Click a key or a tone hole, or play with `A W S E D F T G Y H U J K O L P ;`. Use `Z` and `X` to go down or up an octave. Hold Shift for louder notes. For softer notes, hold ⌥ on macOS or Alt on Windows.
- Click a technique or use the number row. Keys `1` through `9` select Natural, Trill, Turn, Breath vib., Mordent, Chop, Flutter, Single and Glide, in order. Use `0`, `-` and `=` for Release, Double and Triple.
- Press `/` for the flute list. Use `,` and `.` to step down or up a semitone. On macOS, press ⌥ Space at rest to take a breath or ⌘D to toggle reverb.
- Drag knobs vertically. Hold Shift for fine adjustments or double-click to reset. Open **Details** to adjust fingering, tongue, airflow and microphone angle.

**Language** Click the globe at the top left on macOS or the language button at the top on Windows. Follow the system language or choose Simplified Chinese, English, Japanese or Korean. The app remembers your choice. In a plug-in it applies only to the open editor. Switching languages preserves your sound, MIDI settings and playback. Automation names stay in English.

## Choose a sound and flute

Click the sound name at the top to open the list, or use the arrows to switch presets. Each preset loads its own flute key. To compare sounds on the same flute, hold ⌥ on macOS or Alt on Windows as you switch. A gold dot marks edits on macOS. Windows shows **Custom** when the settings no longer match a preset.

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

## MIDI techniques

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

Use one plug-in instance per melodic line. Select a sound or load a [host preset](../../Presets). Keep the original timing of keyswitches, pitch bends and CCs. The app and renderer can also read Jade Dizi settings embedded in MIDI files.

## Development

### Build from source

Run the commands from the project root.

- **[macOS build guide (Chinese)](../../CONTRIBUTING.md#macos)** Install GNU Make and Xcode Command Line Tools that support both Apple silicon and Intel. Run `make -j2 mac`. The `Build/` folder contains universal builds of `Jade Dizi.app`, AUv2 and VST3. The build signs them locally with an ad hoc signature and does not install them.
- **[Windows x64 build guide (Chinese)](../../CONTRIBUTING.md#windows-x64)** Use 64-bit Python 3.9 or later and Zig 0.14.1. Set up PowerShell as shown in the guide. Run `py -3 -B Tools/windows.py --package` to create a ZIP with the standalone app and VST3 in `Build/Packages/`.

### Render a test note from the command line

On macOS or Linux, use a C++17 compiler and GNU Make. Run these commands from the project root.

```sh
make -j2 tone render
Build/jade-render Build/Tones/tone-00.mid Build/tone-hall.wav --stage hall
```

The first command makes a single-note MIDI file and a dry WAV in `Build/Tones/`. The second renders the same note in a virtual concert hall. Both WAVs are 48 kHz, 24-bit stereo. The chamber and concert hall options replace panel reverb during offline export.

- `make tones` creates 24 technique tests. Files 00–23 map to switches 24–47. Glide uses two overlapping notes. Each other test has one main note.
- `make pipes` creates 25 third-hole notes using sound 04. The filename contains the closed-hole MIDI note. For example, `pipe-69.wav` is the D Qudi. Use `--pipe D5` to choose it or `Build/jade-render --list` to see all keys.
- Test notes mute the jet noise and keep membrane friction, buzz and inhalation. Preserve CC12 and CC115 in your DAW. Raise **Air noise** or use `--param 5=1` for full jet noise. Factory sounds retain their own settings.

### Further reading

[Release notes](../../CHANGELOG.md) · [MIDI reference (Chinese)](../MIDI.md) · [C++ and acoustics (Chinese)](../Engine.md) · [Tests and compatibility (Chinese)](../../CONTRIBUTING.md) · [Linux command-line renderer](../Linux.md)

## License

The original code, presets, tests and documentation use the [MIT](../../LICENSE) License. Include the copyright and permission notices in all copies or substantial portions of the software. The [third-party notices](../../THIRD_PARTY_NOTICES.md) cover the VST3 interfaces and runtime libraries. Rights in imported MIDI files and music remain with their respective owners.

VST is a registered trademark of Steinberg Media Technologies GmbH.
