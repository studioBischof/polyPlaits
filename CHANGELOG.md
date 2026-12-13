# Changelog

## 1.0.5 - 2026-12-13

### Sound

- The OB-Xd 12 dB bandpass now gets a +6 dB output makeup, so its level matches
  the other filter types and Drive no longer has to be maxed out.
- Paraphonic mode now uses the same equal-power centre gain as a centred poly
  voice; switching Poly/Paraphonic no longer jumps +3 dB.

### Interface

- Parameter values are formatted consistently in the editor and the host:
  cutoff in Hz, drive and amp volume in dB, compressor times in ms, IR low cut
  in Hz, wow/flutter in Hz, ADSR 0-100, and no percent signs.
- Coarse and Fine show numbers only inside the knob; the host parameter list
  keeps `st`/`ct`.
- The Glide time readout is wider, and the ER mix value appears below its knob.

### Presets

- The current user presets are the factory bank now. The bank is embedded as a
  folder zip so subfolders survive the factory install.

No preset-format changes; existing presets load unchanged.

## 1.0.4 - 2026-12-13

### Compatibility

- polyPlaits now has its own VST3 class ID (`PPla`) instead of sharing
  polyBraids' ID (`PBrD`). Hosts can distinguish the two plugins reliably and
  both can be installed and used side by side.
- Projects that used polyPlaits 1.0.3 or earlier must insert the plugin once
  again after updating. Preset files are not affected and load unchanged.

No audio, preset-format or layout changes.

## 1.0.3 - 2026-12-13

### Interface

- Added a **Reset** button under the six theme sliders. It restores the
  current theme's text/line/fill and background settings to their palette
  defaults. The button is right-aligned with the "While Dragging" button, and
  the note "Theme adjustments are saved separately from the presets." sits to
  its left.
- Dragging the theme sliders is now smooth: the full GUI restyle runs at most
  ~60 times per second, the slider being dragged is no longer written back
  mid-drag, and `gui-state.json` is written at most once per timer tick (and
  when the editor closes) instead of on every slider step.

No audio or preset-format changes.

## 1.0.2 - 2026-12-13

### Interface

- Per-theme GUI styling: **TEXT + LINES + FILLS** and **BACKGROUND** each have
  brightness, tint (hue) and saturation and are stored separately for Atari,
  inverse and dark. Switching themes loads that theme's values, nothing is
  carried over; presets never contain GUI style. Theme and GUI style are
  stored globally in `Documents\polyPlaits\ui\gui-state.json` and persist
  across projects/instances, independent of the DAW project.
- Fills (knob bodies, combo and button fields, slider greys, knob highlight)
  follow the text/line tint, saturation and brightness.
- Background brightness uses an absolute −100…100 scale (100 % = white,
  −100 % = black) and starts at the brightness of each theme's background
  colour. Saturation defaults: 45 % for text/lines/fills, 35 % for the
  background.
- Settings sliders show their value in place of the title while dragging, the
  dim overlay is removed during adjustment, double-click resets to the theme
  default, and Shift or the right mouse button enables fine adjustment.
- The mod-matrix add-slot marker, inactive slot bars, level meter, toggle
  handles and sequencer step indicators follow the tint.

### Removed / experimental

- The experimental **Video** theme and its embedded frame sequence were removed
  from the build. The implementation is kept behind the `POLY_VIDEO_THEME`
  CMake option (off by default) and documented in
  [docs/video-theme.md](docs/video-theme.md).

## 1.0.0 - 2026-12-12

First feature-complete release.

### Master FX

- Convolution reverb (IR) with Pre-Delay, Low Cut and Mix; prepared for a later
  IR selection list.
- Mid/Side compressor with separate threshold, ratio, attack, release and
  makeup for both halves.
- Tape stage with drive, saturation, bias, input/output gain, 30/15 IPS loss
  filter and wow/flutter (free or tempo-synced).
- Dedicated **MASTER FX CHAIN** overlay with stage switches and a master
  bypass; the title-bar chain mirrors its state.
- Saturation 0 bypasses the hysteresis level-matched; the IPS compensation
  shelf and the DC blocker follow the active tape settings.

### Modulation

- Modulation sources expanded to 16 and destinations to 44.
- New sources: `ENV Amp`, `ENV Filter`, `ENV AUX`, `LFO1Ramp`, `LFO2Ramp`
  and the half/quarter-rate LFO variants `LFO1/2`, `LFO1/4`, `LFO2/2`,
  `LFO2/4`.
- New tape destinations: Drive, Sat, Bias, In, Out, Wow Depth/Rate/Var/Drift
  and Flutter Depth/Rate.
- Source and destination lists use `Section/Name` labels and grouped submenus.
- Stable source/destination indices: existing presets keep their routings.

### Interface

- Master FX overlay with three section frames, compact chain box and a calmer
  chain text style.
- Settings overlay now shows the version, project link and the
  **THANKS TO THE OPEN SOURCE FROM** credits.
- The former "Reload UI" button was removed.
- `Init` is always pinned to the top of the preset list (menu, combo and
  prev/next).
- Filter type and ladder-compensation switches fade over a few milliseconds
  instead of clicking.
- Header layout: the master FX chain ends flush with the LFO column, the master
  volume starts at the VOICES column, and the level meter sits with equal
  spacing between volume and settings. Inside the chain, the bypass switch
  aligns with the mod-matrix switches and ER to TAPE are evenly distributed.

### Presets & defaults

- New defaults: IR Mix 10 %, Pre-Delay 15 ms, Low Cut 53 Hz; tape bias 0.5,
  tape output null at +15 dB (display ±20 dB); IPS Off; flutter depth/rate
  0.30; compressor mid makeup +1.1 dB.
- Tape/saturation and value displays use the corrected units and decimals.

## 0.7.3

- Inverse theme contrast, scope history, preset dialog and folder fixes.

## 0.7.2

- Refreshed screenshots and UI alignment fixes.

## 0.7.1

- `shared/` as a Git subtree so plain clones build without a sibling folder.

## 0.7

- Aux envelope, sorted section/name mod lists, 10 matrix slots, percent
  sustain levels and the smaller minimum window size.
