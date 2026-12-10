# polyPlaits

A polyphonic VST3 instrument for Windows that pairs the **Plaits** macro
oscillator from Mutable Instruments with the **Surge** filter models (K35
ladder, vintage ladder, OB-Xd 12/24 dB, HP and BP variants).

![polyPlaits](docs/screenshot-light.png)

## Features

**Oscillator**
- All 16 Plaits macro oscillator models, each with a short description in the
  model menu
- Model selection via dropdown or ◀ ▶ buttons
- Harmonics, Timbre, Morph and Noise sliders, global tuning (±2 octaves) and
  fine tuning (±100 cents)
- Scope with PRE/POST/LFO switch; the LFO view follows the selected LFO tab

**Filter**
- K35 ladder, vintage ladder, OB-Xd 12/24 dB, diode ladder, HP, BP and notch
  variants, each with its own subtypes (saturation, bass compensation, slope)
- Cutoff, resonance and drive (pre-filter gain, up to +18 dB)
- Filter modulation by envelope, LFO and velocity, plus keytracking

**Envelopes**
- Separate filter, amp and aux ADSRs (the aux envelope has its own
  FILTER ENVELOPE / AUX ENVELOPE switch)
- Each envelope has its own mode (analog/digital, fast/slow) and curve
  buttons for attack, decay and release
- Sustain levels in percent (0-100 %)

**Modulation**
- Two LFOs (LFO1/LFO2) with seven shapes (sine, saw up/down, pulse, triangle,
  S&H, random smooth), a continuous curve for saw and triangle, free rate or
  host-synced divisions from 128/1 to 1/128, delay,
  fade in/out, mono mode and a free-running mode
- 5-slot modulation matrix (alphabetically sorted lists): mod wheel, velocity,
  aftertouch, LFO1/LFO2, amp/filter/aux envelope, random, sequencer and SeqT
  step notes, routed to amp, filter, pitch, timbre, morph, detune, LFO rates
  (LFOR1/LFOR2) and more
- Step sequencer with SeqT note mode and optional host transport/BPM sync;
  step values 0-100 %

**Voices**
- 1-24 voices, pan spread, voice phase, steal mode
- Unison 1-8 with up to 100 cents detune, spread across the stereo field
- Latch and Kill for held notes

**Interface**
- Three themes: light (Atari style, default), inverse and dark
- Value display: hidden or while dragging; holding Shift or the right mouse
  button during a drag always reveals the value
- Preset browser with save/save as, undo/redo, resizable UI with "Size" button
- Scope with a random cursive welcome animation before the first note
- Rescan and Open Folder live in the settings overlay under FOLDER

## Installation

1. Download the latest `polyPlaits-*.zip` from the
   [releases](https://github.com/studioBischof/polyPlaits/releases) page.
2. Unzip it and copy the `polyPlaits.vst3` folder to
   `C:\Program Files\Common Files\VST3`.
3. Rescan your plugins in the DAW. In Bitwig a rescan is enough; the DAW does
   not need to be restarted.

Presets are stored in `Documents\polyPlaits\Presets`.

## User interface

The layout is data driven: every section of the interface is described by one
JSON file in `Documents\polyPlaits\ui` (for example `filter.json` or
`macroOsc.json`). If a file is missing it is recreated from the built-in
defaults on the next start; a section file with an older schema version is
rewritten automatically. **Reload UI** in the GUI options re-reads
`voices.json` without restarting the plugin; the other section files are
applied on the next plugin load.

Section files are plain layout data (order, heights, captions, parameter ids);
the theme and the value-label mode belong to the plugin state and are not part
of them. The schema is documented in
[docs/development-de.md](docs/development-de.md#ui-layout-json).

## Building

Requirements: Windows 10/11 x64, Visual Studio 2022 or newer (MSVC) and
CMake 3.22+. All third-party code is vendored in `vendor/`, so no package
manager or submodule checkout is required. The shared UI sources are included
as a subtree in `shared/`, so a plain clone or ZIP download is enough.

```powershell
cmake -S . -B build
cmake --build build --config Release --target MacroSix_VST3 --parallel
```

The plugin bundle is written to
`build/MacroSix_artefacts/Release/VST3/polyPlaits.vst3`.

An offline render harness (`MacroSixRender`) is included for regression checks:

```powershell
cmake --build build --config Release --target MacroSixRender
./build/MacroSixRender_artefacts/Release/MacroSixRender.exe --check-default
./build/MacroSixRender_artefacts/Release/MacroSixRender.exe --snapshot 1180 700 editor.png
```

## Project layout

| Path       | Content                                                        |
|------------|----------------------------------------------------------------|
| `src/`     | processor, editor, render harness                              |
| `shared/`  | shared theme and widgets (same code base as polyBraids)        |
| `vendor/`  | JUCE, Mutable Instruments eurorack, Surge sst-filters/blocks   |
| `docs/`    | screenshots and development log (German)                       |

## Documentation

- [Development log (German)](docs/development-de.md) – feature history and design decisions

## License

Licensed under the **GNU AGPL v3** – see [LICENSE](LICENSE).

Third-party components and their licenses are listed in [NOTICE.md](NOTICE.md).
polyPlaits is an independent project and is not affiliated with Mutable
Instruments or Surge Synth Team.

## Related

- [polyBraids](https://github.com/studioBischof/polyBraids) – the same instrument
  built around the Braids macro oscillator.
