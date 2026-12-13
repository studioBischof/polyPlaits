# polyPlaits

> **Superseded — no longer developed.** polyPlaits has been succeeded by
> **KLANG**: <https://github.com/studioBischof/KLANG>, the merged successor
> of polyBraids and polyPlaits. All current development happens there; this
> repository stays at the 1.0.5 state for reference.

A polyphonic VST3 instrument for Windows that pairs the **Plaits** macro
oscillator from Mutable Instruments with the **Surge** filter models (K35
ladder, vintage ladder, OB-Xd 12/24 dB, HP, BP and notch variants) and a
complete master FX chain: convolution IR, mid/side compressor and tape
saturation with wow/flutter.

Version 1.0 adds the master FX section with its own overlay, a 10-slot
modulation matrix, additional envelope/LFO modulation sources and the final UI
polish. Version 1.0.3 adds a reset button for the theme styling and makes the
theme sliders update smoothly. Version 1.0.4 gives polyPlaits its own VST3
class ID, so it can be installed and used alongside polyBraids. Version 1.0.5
aligns the filter levels (BP makeup and paraphonic gain), formats parameter
values consistently and ships the current user preset bank.

![polyPlaits](docs/screenshot-dark.png)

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
- Filter type and compensation changes fade out and back in, so switching the
  topology does not click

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
- **10-slot modulation matrix** (sectioned, alphabetically sorted lists): mod
  wheel, velocity, aftertouch, LFO1/LFO2 plus their half/quarter-rate variants
  (`LFO1/2`, `LFO1/4`, `LFO2/2`, `LFO2/4`), amp/filter/aux envelope, random,
  sequencer and SeqT step notes, routed to amp, filter, pitch, timbre, morph,
  pan, detune, LFO rates, tape controls and more
- Step sequencer with SeqT note mode and optional host transport/BPM sync;
  step values 0-100 %

**Master FX**
- **IR** convolution with 565 ms stereo IR, Pre-Delay, Low Cut and Mix
  (IR selection is prepared for a later IR list)
- **Compressor** in mid/side mode with separate threshold, ratio, attack,
  release and makeup for both halves
- **Tape** with drive, saturation, bias, input/output gain, 30/15 IPS loss
  filter and wow/flutter (free or tempo-synced)
- Independent IR/compressor/tape switches plus a master bypass; the complete
  chain is edited in its own **MASTER FX CHAIN** overlay
- Saturation 0 bypasses the hysteresis cleanly; the IPS tone shelf and DC
  blocker follow the active tape settings

**Voices**
- 1-24 voices, pan spread, voice phase, steal mode
- Unison 1-8 with up to 100 cents detune, spread across the stereo field
- Latch and Kill for held notes

**Interface**
- Three themes: light (Atari style, default), inverse and dark
- Value display: hidden or while dragging; holding Shift or the right mouse
  button during a drag always reveals the value
- Preset browser with save/save as and undo/redo; **Init** is always pinned to
  the top of the list
- Resizable UI with keyboard shortcut, scope with a random cursive welcome
  animation before the first note
- Settings overlay with theme, value-label mode, per-theme text/line/fill and
  background tint, saturation & brightness, preset folder, rescan/open folder,
  version, project link and the open-source credits
- Dedicated **MASTER FX CHAIN** overlay with all master FX controls

### GUI themes

All three themes (Atari light, inverse, dark) share the layout, but their
colours can be styled independently in the settings overlay:

- **TEXT + LINES + FILLS** – hue (tint), saturation and brightness for labels,
  section frames, slider greys and fills such as knob bodies, combo fields and
  buttons.
- **BACKGROUND** – per-theme brightness on a −100…100 % scale (100 % = white,
  −100 % = black), hue and saturation for the page background.
- Every style value is stored per theme: switching themes loads that theme's
  values and never carries sliders over. Presets contain only sound
  parameters, never GUI style. Theme and GUI style persist globally in
  `Documents\polyPlaits\ui\gui-state.json`, independent of the DAW project.
- Double-click a slider to reset it to the theme default, hold Shift or the
  right mouse button for fine adjustment, and the current value replaces the
  slider title while dragging.
- **Reset** below the sliders restores the current theme's text and background
  styling to its palette defaults in one click. Theme adjustments are saved
  separately from presets and never travel with a preset file.

## Installation

1. Download `polyPlaits-1.0.5-win64.zip` from the
   [releases](https://github.com/studioBischof/polyPlaits/releases) page.
2. Unzip it and copy the `polyPlaits.vst3` folder to
   `C:\Program Files\Common Files\VST3`.
3. Rescan your plugins in the DAW. In Bitwig a rescan is enough; the DAW does
   not need to be restarted.

Presets are stored in `Documents\polyPlaits\Presets`.

## Presets

The factory Init preset in [`presets/`](presets) is embedded in the plugin. On
first start — or whenever `Documents\polyPlaits\Presets` is empty — polyPlaits
installs it automatically. An existing preset folder is never overwritten, so
your own presets and edits are safe.

If you ever need to restore the factory Init preset, delete or rename
`Documents\polyPlaits\Presets` and reopen the plugin; it will be recreated from
the built-in preset.

Presets only contain sound parameters — theme, value-label and GUI style
settings stay untouched when you load one. The factory Init preset ships with a master FX
setting and the master FX chain switched off, so you can audition it clean and
enable the chain when it fits. **Init** is always kept at the top of the preset
list.

## User interface

The layout is data driven: every section of the interface is described by one
JSON file in `Documents\polyPlaits\ui` (for example `filter.json` or
`macroOsc.json`). If a file is missing it is recreated from the built-in
defaults on the next start; a section file with an older schema version is
rewritten automatically. Section files are read when the plugin is loaded;
after editing them, reload the plugin (or restart the DAW) to apply the new
layout.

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
| `presets/` | factory preset bank (XML)                                      |
| `vendor/`  | JUCE, Mutable Instruments eurorack, Surge sst-filters/blocks   |
| `docs/`    | screenshots, design notes, development log (German)            |

## Documentation

- [Changelog](CHANGELOG.md) – release history and 1.0 highlights
- [Development log (German)](docs/development-de.md) – feature history and design decisions
- [Video theme (experimental, off by default)](docs/video-theme.md) – how the loop works and how to re-enable it

## Credits

polyPlaits is built on open-source work. The in-app settings overlay lists
these projects under **THANKS TO THE OPEN SOURCE FROM**:

- **JUCE 8** — AGPLv3 / commercial JUCE licence
- **Mutable Instruments Plaits & stmlib** — MIT
- **Surge Synth Team sst-filters & sst-basic-blocks** — GPLv3
- **Jatin Chowdhury — ChowTape / AnalogTapeModel** — GPLv3

See [NOTICE.md](NOTICE.md) for versions, source links and license details.

## License

Licensed under the **GNU AGPL v3** – see [LICENSE](LICENSE).

Third-party components and their licenses are listed in [NOTICE.md](NOTICE.md).
polyPlaits is an independent project and is not affiliated with Mutable
Instruments or Surge Synth Team.

## Related

- [polyBraids](https://github.com/studioBischof/polyBraids) – the same instrument
  built around the Braids macro oscillator.
