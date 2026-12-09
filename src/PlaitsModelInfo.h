#pragma once

#include <array>

// Per-model texts for the Plaits engines. The knob descriptions follow the
// official Plaits manual / synthmodes diagrams:
//   HARMONICS = first big knob, TIMBRE = second big knob, MORPH = third.
struct PlaitsModelInfo
{
    const char* name;
    const char* description;
    const char* harmonics;
    const char* timbre;
    const char* morph;
};

inline const std::array<PlaitsModelInfo, 16>& plaitsModelInfo()
{
    static const std::array<PlaitsModelInfo, 16> info { {
        { "Classic VA",  "Virtual-analog square and saw pair with hard sync.",
          "Detuning", "Variable square", "Variable saw" },
        { "Waveshaping", "Asymmetric triangle through a waveshaper and wavefolder.",
          "Waveshaper waveform", "Wavefolder amount", "Waveform asymmetry" },
        { "2-Op FM",     "Two sine oscillators phase-modulating each other.",
          "Ratio", "Mod index", "Feedback" },
        { "Formant",     "Granular formant oscillator from windowed sine segments.",
          "Ratio", "Formant frequency", "Width / shape" },
        { "Harmonic",    "Additive mix of harmonically related sine waves.",
          "Number of bumps", "Index", "Bump shape" },
        { "Wavetable",   "Four banks of 8x8 waveforms, with or without interpolation.",
          "Bank selection", "Row", "Column" },
        { "Chords",      "Four-note chords from VA or wavetable oscillators.",
          "Chord shape", "Inversion", "Waveform" },
        { "Speech",      "Formant, SAM and LPC speech synthesis.",
          "Formants / SAM / LPC", "Species", "Phoneme / word" },
        { "Swarm",       "A swarm of eight enveloped sawtooth waves.",
          "Pitch randomization", "Density", "Duration / overlap" },
        { "Noise",       "Variable-clock white noise through a resonant filter.",
          "LP / BP / HP", "Clock frequency", "Resonance" },
        { "Particle",    "Dust noise through all-pass or band-pass filter networks.",
          "Frequency randomization", "Particle density", "Filter type" },
        { "String",      "Inharmonic string model with a filtered noise exciter.",
          "Inharmonicity", "Brightness", "Decay" },
        { "Modal",       "Modal resonator bank with material selection.",
          "Material", "Density", "Decay" },
        { "Bass Drum",   "Analog bass drum model from classic drum machines.",
          "Attack / drive", "Brightness", "Decay" },
        { "Snare",       "Analog snare drum with shell modes and filtered noise.",
          "Tone / noise", "Modes", "Decay" },
        { "Hi-Hat",      "Metallic square cluster and clocked noise through an HPF.",
          "Metal / noise", "High pass", "Decay" },
    } };
    return info;
}
