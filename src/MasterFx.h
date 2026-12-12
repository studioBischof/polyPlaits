#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>

// Master effect chain that sits between the voice mix and the final master
// volume:
//
//   amp (clean input gain) -> IR (convolution) -> comp (mid/side) -> tape
//
// Every stage except the amp gain can be bypassed through its enable parameter.
// The class reads its values directly from the AudioProcessorValueTreeState, so
// the processor only has to feed it the mixed block.
class MasterFxChain
{
public:
    explicit MasterFxChain(juce::AudioProcessorValueTreeState& state);
    ~MasterFxChain() = default;

    void prepare(double sampleRate, int samplesPerBlock);
    void reset();

    // Optional override. The change becomes active on the next prepare().
    void setIrFile(const juce::File& file);

    // Host transport tempo, used by the synced wow/flutter rates. Values
    // outside the musical range are clamped.
    void setHostTempo(double bpm) { hostBpm = juce::jlimit(20.0, 300.0, bpm); }

    // Additive modulation from the mod matrix. The processor aggregates the
    // per-voice values once per block and forwards them here; they are applied
    // on top of the parameters read in processTape().
    void setTapeModulation(float drive, float sat, float bias, float inGain,
                           float outGain, float wowDepth, float wowRate,
                           float wowVar, float wowDrift, float flutterDepth,
                           float flutterRate)
    {
        tapeDriveMod = drive;
        tapeSatMod = sat;
        tapeBiasMod = bias;
        tapeInGainMod = inGain;
        tapeOutGainMod = outGain;
        wowDepthMod = wowDepth;
        wowRateMod = wowRate;
        wowVarMod = wowVar;
        wowDriftMod = wowDrift;
        flutterDepthMod = flutterDepth;
        flutterRateMod = flutterRate;
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples);

private:
    // Hysteresis model ported from ChowTape (Jatin Chowdhury, GPLv3); see
    // https://github.com/jatinchowdhury18/AnalogTapeModel
    //
    // RK2 midpoint solver of the tape magnetisation model. The state is kept
    // in double precision because the model is numerically sensitive at audio
    // rates; only the caller's input/output values are float.
    struct TapeHysteresis
    {
        void prepare(double sampleRate);
        void reset();

        // width is the tape bias width (1 - tapeBias).
        void cook(double drive, double sat, double width);

        // Advances the model by one sample and returns M for the field H.
        double process(double H);

        // Parameters (updated by cook()).
        double M_s = 1.0, a = 0.25, c = 0.17, k = 0.47875, nc = 0.83;
        static constexpr double alpha = 1.6e-3;

        // Cached terms.
        double M_s_oa = 0.0, M_s_oa_talpha = 0.0, M_s_oa_tc = 0.0,
               M_s_oa_tc_talpha = 0.0, M_s_oaSq_tc_talpha = 0.0,
               M_s_oaSq_tc_talphaSq = 0.0;

        // State.
        double M_n1 = 0.0, H_n1 = 0.0, H_d_n1 = 0.0;
        double T = 1.0 / 48000.0;

    private:
        double hysteresisFunc(double M, double H, double H_d) const;
    };

    struct Compressor
    {
        void prepare(double sr);
        void reset();
        // The side-chain high-pass is fixed at 20 Hz (DC / subsonic protection
        // for the detector); it is no longer exposed as a parameter.
        void setParameters(float thresholdDb, float ratio,
                           float attackMs, float releaseMs);

        // Feedback topology: the detector looks at the previously compressed
        // signal, which makes the response program dependent.
        float process(float x) noexcept;

        double sampleRate = 48000.0;
        float attackCoeff = 0.0f;
        float releaseCoeff = 0.0f;
        float hpfCoeff = 0.0f;

        float thresholdDb = -20.0f;
        float ratio = 2.0f;

        float envelope = 0.0f;
        float feedbackGain = 1.0f;

        // Two cascaded one-pole low-pass stages, used as a 2-pole high-pass
        // in front of the detector.
        float lp1 = 0.0f;
        float lp2 = 0.0f;
    };

    // One complete tape loss filter state (speed-dependent FIR + head bump),
    // kept per channel. bypass selects the "Off" mode, which passes the signal
    // through without touching the FIR / head bump. Two of these are kept so a
    // speed change can crossfade from the old to the new response instead of
    // clicking.
    struct TapeLossState
    {
        bool bypass = true;
        std::array<juce::dsp::FIR::Filter<double>, 2> fir;
        std::array<juce::dsp::IIR::Filter<double>, 2> bump;

        void reset();
        double processSample(int channel, double sample);
    };

    bool loadIr();
    void processAmp(juce::AudioBuffer<float>& buffer, int numSamples);
    void processIr(juce::AudioBuffer<float>& buffer, int numSamples, bool enabled);
    void processCompressor(juce::AudioBuffer<float>& buffer, int numSamples);
    void processTape(juce::AudioBuffer<float>& buffer, int numSamples,
                     bool enabled);

    // Builds the loss filter coefficients for the given speed mode into one of
    // the two state sets and clears its history. mode: 0 = Off, 1 = 30 ips,
    // 2 = 15 ips.
    void configureTapeLoss(int stateIndex, int speedMode);
    void processTapeLoss(juce::AudioBuffer<double>& buffer, int numSamples);

    juce::AudioProcessorValueTreeState& apvts;

    juce::dsp::Convolution convolution;
    double lastConvSampleRate = -1.0;
    int lastConvBlockSize = -1;
    juce::AudioBuffer<float> wetBuffer;

    // IR wet-path pre-delay (one line per channel) and the low cut that
    // follows the convolution. Both only ever touch wetBuffer.
    std::array<juce::dsp::DelayLine<
                   float, juce::dsp::DelayLineInterpolationTypes::Linear>,
               2> irPreDelayLine;
    std::array<juce::dsp::IIR::Filter<float>, 2> irLowCutFilter;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>
        irPreDelaySmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>
        irLowCutSmooth;

    juce::File irFile;
    bool irLoaded = false;
    bool irAvailable = false;

    double currentSampleRate = 48000.0;
    int maximumBlockSize = 0;
    double hostBpm = 120.0;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ampSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> irMixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compMakeupMidSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compMakeupSideSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compEnableSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeDriveSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeSatSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeBiasSmooth;
    // 0 = saturation/hysteresis bypassed, 1 = full model (see processTape).
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeSatWetSmooth;
    // 0 = IPS Off (no tone shelf), 1 = IPS 15/30 (shelf active).
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeToneSmooth;
    // 0 = saturation bypassed (no DC blocker needed), 1 = hysteresis active.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeDcBlockSmooth;

    // Crossfade between the dry input and the processed tape stage, so
    // toggling the stage does not click.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeEnableSmooth;
    juce::AudioBuffer<float> tapeDryBuffer;

    // Additive mod-matrix modulation for the tape block (updated per block).
    float tapeDriveMod = 0.0f;
    float tapeSatMod = 0.0f;
    float tapeBiasMod = 0.0f;
    float tapeInGainMod = 0.0f;
    float tapeOutGainMod = 0.0f;
    float wowDepthMod = 0.0f;
    float wowRateMod = 0.0f;
    float wowVarMod = 0.0f;
    float wowDriftMod = 0.0f;
    float flutterDepthMod = 0.0f;
    float flutterRateMod = 0.0f;

    // Wow/flutter: a modulated fractional delay after the tape saturation.
    // The depth slew values use multiplicative smoothing like ChowTape; they
    // are clamped to a small minimum so they never have to reach zero.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> wowDepthSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> flutterDepthSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wowGateSmooth;
    juce::AudioBuffer<float> delayBuffer;
    int delayWriteIndex = 0;
    double wowPhase = 0.0;
    double flutterPhase = 0.0;
    double flutterPhase2 = 0.0;
    double flutterPhase3 = 0.0;

    // Wow variance: Ornstein-Uhlenbeck noise added to the wow LFO.
    double ohNoiseState = 0.0;
    double ohNoiseLp = 0.0;
    double ohNoiseLpCoeff = 0.0;
    juce::Random wowRandom;

    bool delayActive = false;
    int delayWarmupSamples = 0;
    bool tapeStageRunning = false;

    std::array<TapeHysteresis, 2> tapeHyst;

    // 2x oversampling around the hysteresis to avoid aliasing.
    juce::dsp::Oversampling<double> tapeOversampling{
        2, 2, juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR};

    // High-shelf "brilliance" compensation, one per channel.
    juce::dsp::IIR::Filter<double> tapeToneFilter[2];
    juce::AudioBuffer<double> tapeDoubleBuffer;

    // One-pole DC blocker after the hysteresis stage (per channel).
    double dcBlockCoeff = 0.0;
    double dcBlockState[2] = { 0.0, 0.0 };

    // Tape speed loss filter (ChowTape port, native rate, after hysteresis).
    // tapeLossActive selects the state that currently drives the output; a
    // speed change builds the other state and crossfades over
    // tapeLossFadeLength samples.
    std::array<TapeLossState, 2> tapeLoss;
    int tapeLossActive = 0;
    int tapeLossFadeCount = 0;
    int tapeLossFadeLength = 1024;
    int tapeSpeedMode = 1; // 0 = Off, 1 = 30 ips, 2 = 15 ips
    juce::AudioBuffer<double> tapeLossFadeBuffer;

    Compressor compMid;
    Compressor compSide;
    bool wasCompEnabled = false;
};
