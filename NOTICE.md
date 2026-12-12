# Third-party components

polyPlaits contains or links against the following third-party software.
All components are vendored in `vendor/` for reproducible builds.

## JUCE

- Version: 8.0.15 (commit `91ad83ae34a81e0833b1a2b0866f54846370ae53`)
- Source: https://github.com/juce-framework/JUCE
- License: AGPL-3.0 or commercial JUCE licence
- Used for: plugin framework, audio/MIDI handling, GUI

## Mutable Instruments eurorack (Plaits)

- Source: https://github.com/pichenettes/eurorack
- Upstream commit: `f4cfa7697095a28d292bff758beb51deb49b5a86`
- License: MIT for the Braids/Plaits sources (© Émilie Gillet)
- Used for: the macro oscillator DSP (`plaits/`, `stmlib/`)
- Note: the vendored copy contains small local adaptations needed to run the
  oscillator at plugin sample rates and inside a polyphonic voice structure.

## Surge sst-filters

- Source: https://github.com/surge-synthesizer/sst-filters
- Upstream commit: `67fcbae3888aabbd0dd52d4a6794d0d7faaa4038`
- License: GPL-3.0
- Used for: the filter models (K35 ladder, OB-Xd variants)

## Surge sst-basic-blocks

- Source: https://github.com/surge-synthesizer/sst-basic-blocks
- Upstream commit: `1d8ea2294d9b7dfe13d986b2e2b439ea80fde160`
- License: GPL-3.0
- Used for: DSP helper classes required by sst-filters

## ChowTape / AnalogTapeModel

- Source: https://github.com/jatinchowdhury18/AnalogTapeModel
- Author: Jatin Chowdhury
- License: GPL-3.0
- Used for: the tape hysteresis and loss-filter model in the master FX tape
  stage. The plugin uses its own RK2 implementation, but the model and
  coefficients follow the original code.

## Trademarks

“Braids”, “Plaits” and “Mutable Instruments” are names of the original
open-source Eurorack modules by Émilie Gillet. This project is an independent
adaptation and is not affiliated with or endorsed by Mutable Instruments.
