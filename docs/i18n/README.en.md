# 竹影 · Jade Dizi

[简体中文](../../README.md) · **English** · [日本語](README.ja.md) · [한국어](README.ko.md)

Jade Dizi models a Chinese transverse bamboo flute. It synthesizes the air jet, vibrating membrane (*dimo*) and bore in real time. Each instance plays one melodic line. Choose from **25 flute keys, 12 sounds and 24 techniques**.

Use the standalone app, AUv2 or VST® 3 on macOS. The C++17 engine and offline stereo renderer also build on Linux. The project includes isolated notes and technique tests. It ships without songs, scores, sample libraries or recordings.

![Jade Dizi instrument panel in English](../images/Panel-en.png)

## Play on a Mac

[Download for macOS](https://github.com/lipd/JadeDizi/releases/latest) · [Installation and quick start](../Mac.md)

Extract the ZIP, open `Jade Dizi.app` and press Space to play a note. The ZIP includes AU and VST3 plug-ins. This build uses ad hoc signing and has no Apple notarization.

### Build from source

Use macOS 12 or later. With Xcode Command Line Tools and GNU Make installed, run `make -j2 mac` in the project folder. Open `Build/Jade Dizi.app`. The same folder contains universal AU and VST3 bundles for Apple silicon and Intel. The build signs them locally and leaves installation to you.

**Language** — Click the globe near the top left of the panel. Choose a language or use the system preference. The app remembers your choice. In a plug-in it applies to the open editor. Changing language preserves the sound, MIDI settings and playback. DAW automation names stay in English.

| Standalone shortcut | Action |
|---|---|
| ⌘1, ⌘2 | Preview a single C5 on the Qudi or G5 on the Bangdi |
| Space, ⌥ Space | Preview the technique or take a breath at rest |
| A through semicolon, Z / X | Play notes and shift octaves |
| `/`, `,`, `.` | Open the flute list, step down or up one semitone |
| 1 through 9 | Natural, trill, turn, breath vibrato, mordent, chop, flutter, single tongue, glide |
| 0, −, = | Release note, double tongue, triple tongue |
| ⌘O, ⌘P | Open your MIDI file, play or stop |
| ⌘[, ⌘] | Jump between sections |
| ⌘R, ⌘E, ⌘S | Start or stop recording, save MIDI, export WAV |
| ⌘D, ⌘. | Toggle reverb or silence all notes |

Overlap keys for legato. Hold ⌥ and click a technique to ornament a sustained note. Drag a knob vertically, hold ⇧ for fine changes or double-click to reset. Open **Details** to adjust fingers, tongue, air and microphone position.

Recording or opening a MIDI file reveals the pitch timeline. Click it to start near a note onset. The section menu appears for two or more valid markers. Choose either built-in tone to hide the timeline. Save your takes with ⌘E before quitting.

## Choose a sound and flute

Click the sound name for the list or use its arrows. A gold dot marks edits. Hold ⌥ when selecting a sound to keep the current flute key.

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

The two standalone notes use sounds 07 and 08 with jet noise off. Restore the preview settings from the sound menu after making changes.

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

## Render a test note

Run these commands with a C++17 compiler and GNU Make.

```sh
make -j2 tone render
Build/jade-render Build/Tones/tone-00.mid Build/tone-hall.wav --stage hall
```

The first command makes a single-note MIDI file and a dry WAV in `Build/Tones/`. The second renders the same note in a virtual concert hall. Both WAVs are 48 kHz, 24-bit stereo. The chamber and concert hall options replace panel reverb during offline export.

- `make tones` creates 24 technique tests. Files 00–23 map to switches 24–47. Glide uses two overlapping notes. Each other test has one main note.
- `make pipes` creates 25 third-hole notes using sound 04. The filename contains the closed-hole MIDI note. For example, `pipe-69.wav` is the D Qudi. Use `--pipe D5` to choose it or `Build/jade-render --list` to see all keys.
- Test notes mute the jet noise and keep membrane friction, buzz and inhalation. Preserve CC12 and CC115 in your DAW. Raise **Air noise** or use `--param 5=1` for full jet noise. Factory sounds retain their own settings.

## More information

[Release notes](../../CHANGELOG.md) · [MIDI reference (Chinese)](../MIDI.md) · [C++ and acoustics (Chinese)](../Engine.md) · [Tests and compatibility (Chinese)](../../CONTRIBUTING.md)

## License

The original code, presets, tests and documentation use the [MIT](../../LICENSE) License. Include the copyright and permission notices in all copies or substantial portions of the software. The [third-party notices](../../THIRD_PARTY_NOTICES.md) cover the VST3 interfaces. Rights in imported MIDI files and music remain with their respective owners.

VST is a registered trademark of Steinberg Media Technologies GmbH.
