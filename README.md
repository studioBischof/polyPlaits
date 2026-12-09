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
- Scope with pre/post filter switch

**Filter**
- K35 ladder, vintage ladder, OB-Xd 12/24 dB, HP and BP variants, each with its
  own subtypes (saturation, bass compensation, slope)
- Cutoff, resonance and drive (pre-filter gain, up to +18 dB)
- Filter modulation by envelope, LFO and velocity, plus keytracking

**Envelopes**
- Separate filter and amp ADSRs
- Each envelope has its own mode (analog/digital, fast/slow)

**Modulation**
- LFO with six shapes (sine, saw up/down, pulse, triangle, random), free rate or
  host-synced divisions from 1/128 to 128/1, delay, fade in/out and mono mode
- 4-slot modulation matrix: mod wheel, velocity, aftertouch, LFO, amp envelope,
  filter envelope, random → harmonics, timbre, morph, cutoff, resonance, pan,
  pitch, amp, FM, mod, coarse, fine, trigger, noise

**Voices**
- 1–12 voices, pan spread, voice phase, steal mode
- Latch and Kill for held notes

**Interface**
- Three themes: light (Atari style, default), inverse and dark
- Value display: hidden, while dragging or always — holding Shift or the right
  mouse button always reveals the value
- Preset browser with save/save as, undo/redo, resizable UI with “Size” button

## Installation

1. Download the latest `polyPlaits-*.zip` from the
   [releases](https://github.com/studioBischof/polyPlaits/releases) page.
2. Unzip it and copy the `polyPlaits.vst3` folder to
   `C:\Program Files\Common Files\VST3`.
3. Rescan your plugins in the DAW.

Presets are stored in `Documents\polyPlaits\Presets`.

## User interface

The layout is data driven: every section of the interface is described by one
JSON file in `Documents\polyPlaits\ui` (for example `filter.json` or
`macroOsc.json`). If a file is missing it is recreated from the built-in
defaults on the next start; a section file with an older schema version is
rewritten automatically. **Reload UI** in the GUI options re-reads the files
without restarting the plugin.

Section files are plain layout data (order, heights, captions, parameter ids);
the theme and the value-label mode belong to the plugin state and are not part
of them. The schema is documented in
[docs/development-de.md](docs/development-de.md#ui-layout-json).

## Building

Requirements: Windows 10/11 x64, Visual Studio 2022 or newer (MSVC) and
CMake 3.22+. All third-party code is vendored in `vendor/`, so no package
manager or submodule checkout is required.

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
