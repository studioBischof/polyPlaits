#include "MasterFx.h"

#include <algorithm>
#include <limits>
#include <vector>

namespace
{
constexpr const char* kDefaultIrPath =
    "C:\\Users\\bjoern\\Documents\\OpenCode\\polyMutable\\IRs\\"
    "7H Studio B Close 100% 96kHz.wav";

// The loaded impulse response is normalised to unit energy (sum of squares =
// 1). For broadband material the convolved wet signal then has roughly the
// same RMS as the dry input, which is what makes the equal-power dry/wet
// crossfade level-neutral.
constexpr float kIrReferenceEnergy = 1.0f;

// Only the first 565 ms of the IR are used (matches the user's Bitwig setup).
constexpr double kIrMaxLengthSeconds = 0.565;

// Wow/flutter delay line. The modulation is a modulated fractional delay
// after the hysteresis stage; the line also has to hold the largest delay the
// wow (offset + swing + variance noise) and flutter (offset + three partials)
// terms can request. The * 1000 / sampleRate factors in the LFO amplitudes
// cancel against the conversion in processTape(), so this is a plain sample
// count: 2 * 1000 (wow), 350 (flutter offset), 230 + 80 + 99 (flutter
// partials) and some headroom for the variance noise.
constexpr int kWowFlutterDelayCapacity = 4096;

constexpr double kWowDepthSlewMin = 0.001; // keeps multiplicative slew valid
constexpr double kWowNoiseCutoffHz = 10.0;

// Fixed physical tape dimensions of the speed-dependent loss filter, ported
// from ChowTape (Jatin Chowdhury, AnalogTapeModel, GPLv3). Only the tape speed
// is variable; everything else uses the original geometry.
constexpr double kTapeSpacing   = 2.0e-6;   // m
constexpr double kTapeThickness = 10.0e-6;  // m
constexpr double kTapeGap       = 5.0e-6;   // m
constexpr double kInchToMetre   = 0.0254;   // 1 ips = 0.0254 m/s

// Impulse response of the CHOWTape loss model at the given tape speed. The
// magnitude response (spacing, thickness and gap loss) is evaluated on the
// positive half of the spectrum, mirrored to a symmetric spectrum and turned
// into a symmetric linear-phase FIR with an inverse DFT.
std::vector<double> makeTapeLossTaps(double sampleRate, double speedIps)
{
    const int order = juce::jmax(
        2, (int)std::lround(64.0 * sampleRate / 44100.0));

    const double fs = juce::jmax(1.0, sampleRate);
    const double speed = juce::jmax(1.0, speedIps) * kInchToMetre;
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double binWidth = fs / (double)order;

    std::vector<double> spectrum((size_t)order, 0.0);
    std::vector<double> taps((size_t)order, 0.0);

    for (int k = 0; k < order / 2; ++k)
    {
        const double freq = (double)k * binWidth;
        const double waveNumber =
            twoPi * juce::jmax(freq, 20.0) / speed;
        const double thickTimesK = waveNumber * kTapeThickness;
        const double kGapOverTwo = waveNumber * kTapeGap * 0.5;

        // Both denominators are positive (freq is clamped to >= 20 Hz).
        double h = std::exp(-waveNumber * kTapeSpacing);
        h *= (1.0 - std::exp(-thickTimesK)) / thickTimesK;
        h *= std::sin(kGapOverTwo) / kGapOverTwo;

        spectrum[(size_t)k] = h;
        spectrum[(size_t)(order - k - 1)] = h;
    }

    for (int n = 0; n < order / 2; ++n)
    {
        double acc = 0.0;

        for (int k = 0; k < order; ++k)
            acc += spectrum[(size_t)k]
                   * std::cos(twoPi * (double)k * (double)n / (double)order);

        acc /= (double)order;

        taps[(size_t)(order / 2 + n)] = acc;
        taps[(size_t)(order / 2 - n)] = acc;
    }

    return taps;
}

// Langevin function L(Q) = coth(Q) - 1/Q, with the series expansion near 0.
double langevin(double Q)
{
    if (std::fabs(Q) < 0.001)
        return Q / 3.0;

    return 1.0 / std::tanh(Q) - 1.0 / Q;
}

// Derivative of the Langevin function, L'(Q) = 1/Q^2 - coth^2(Q) + 1.
double langevinD(double Q)
{
    if (std::fabs(Q) < 0.001)
        return 1.0 / 3.0;

    const double coth = 1.0 / std::tanh(Q);
    return 1.0 / (Q * Q) - coth * coth + 1.0;
}

// Alpha-transform derivative used by the hysteresis solver.
double hysteresisDeriv(double xN, double xN1, double xdN1, double T)
{
    constexpr double dAlpha = 0.75;
    return ((1.0 + dAlpha) / T) * (xN - xN1) - dAlpha * xdN1;
}

float readParam(const juce::AudioProcessorValueTreeState& state, const char* id,
                float fallback)
{
    if (const auto* value = state.getRawParameterValue(id))
        return value->load();

    return fallback;
}

bool readBool(const juce::AudioProcessorValueTreeState& state, const char* id,
              bool fallback)
{
    return readParam(state, id, fallback ? 1.0f : 0.0f) > 0.5f;
}
} // namespace

MasterFxChain::MasterFxChain(juce::AudioProcessorValueTreeState& state)
    : apvts(state)
{
    irFile = juce::File(kDefaultIrPath);
}

void MasterFxChain::setIrFile(const juce::File& file)
{
    irFile = file;
    irLoaded = false;
    irAvailable = false;
}

void MasterFxChain::prepare(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    maximumBlockSize = juce::jmax(1, samplesPerBlock);

    ampSmooth.reset(sampleRate, 0.02);
    ampSmooth.setCurrentAndTargetValue(
        juce::jlimit(0.0f, 2.0f, readParam(apvts, "ampVolume", 1.0f)));

    irMixSmooth.reset(sampleRate, 0.05);
    irMixSmooth.setCurrentAndTargetValue(0.0f);

    tapeDriveSmooth.reset(sampleRate, 0.02);
    tapeDriveSmooth.setCurrentAndTargetValue(
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "tapeDrive", 0.2f)));
    tapeSatSmooth.reset(sampleRate, 0.02);
    tapeSatSmooth.setCurrentAndTargetValue(
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "tapeSaturation", 0.25f)));
    tapeBiasSmooth.reset(sampleRate, 0.02);
    tapeBiasSmooth.setCurrentAndTargetValue(
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "tapeBias", 0.5f)));

    wowDepthSmooth.reset(sampleRate, 0.05);
    flutterDepthSmooth.reset(sampleRate, 0.05);
    wowGateSmooth.reset(sampleRate, 0.01);

    const float wowDepth =
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "wowDepth", 0.0f));
    const float flutterDepth =
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "flutterDepth", 0.3f));

    // The slew values follow the same non-linear depth curves as the LFOs.
    wowDepthSmooth.setCurrentAndTargetValue((float)juce::jmax(
        kWowDepthSlewMin, std::pow((double)wowDepth, 3.0)));
    flutterDepthSmooth.setCurrentAndTargetValue((float)juce::jmax(
        kWowDepthSlewMin,
        std::sqrt(std::pow((double)flutterDepth, 3.0) * 81.0 / 625.0)));
    wowGateSmooth.setCurrentAndTargetValue(
        wowDepth > 1.0e-6f || flutterDepth > 1.0e-6f ? 1.0f : 0.0f);

    delayBuffer.setSize(2, kWowFlutterDelayCapacity, false, true, false);
    delayBuffer.clear();
    delayWriteIndex = 0;
    wowPhase = 0.0;
    flutterPhase = 0.0;
    flutterPhase2 = 0.0;
    flutterPhase3 = 0.0;
    delayActive = false;

    ohNoiseState = 0.0;
    ohNoiseLp = 0.0;
    ohNoiseLpCoeff = 1.0 - std::exp(
                                -juce::MathConstants<double>::twoPi
                                    * kWowNoiseCutoffHz
                                    / juce::jmax(1.0, sampleRate));

    tapeStageRunning = false;

    for (auto& hyst : tapeHyst)
        hyst.prepare(sampleRate * 2.0);

    // The hysteresis runs at twice the native rate, so its oversampling stage
    // has to be prepared for the largest block the host can send.
    tapeOversampling.initProcessing((size_t)maximumBlockSize);
    tapeDoubleBuffer.setSize(2, maximumBlockSize * 2, false, true, false);
    tapeDoubleBuffer.clear();

    dcBlockCoeff = 1.0 - std::exp(-juce::MathConstants<double>::twoPi * 35.0
                                  / juce::jmax(1.0, sampleRate));
    dcBlockState[0] = 0.0;
    dcBlockState[1] = 0.0;

    tapeLossFadeLength = juce::jmax(1024, maximumBlockSize);
    tapeLossFadeBuffer.setSize(2, tapeLossFadeLength, false, true, false);
    tapeLossFadeBuffer.clear();
    tapeLossFadeCount = 0;
    tapeLossActive = 0;
    tapeSpeedMode = juce::jlimit(
        0, 2, juce::roundToInt(readParam(apvts, "tapeSpeed", 0.0f)));
    configureTapeLoss(0, tapeSpeedMode);
    tapeLoss[1].reset();

    wetBuffer.setSize(2, maximumBlockSize, false, true, false);
    wetBuffer.clear();

    // The wet path needs 50 ms of pre-delay plus the largest block the host
    // can send. Each channel uses its own (mono) delay line.
    const int maxPreDelaySamples =
        juce::roundToInt(0.050 * sampleRate) + maximumBlockSize;

    for (auto& line : irPreDelayLine)
    {
        line.setMaximumDelayInSamples(juce::jmax(4, maxPreDelaySamples));
        line.prepare(
            {sampleRate, (juce::uint32)maximumBlockSize, 1});
    }

    irPreDelaySmooth.reset(sampleRate, 0.02);
    irPreDelaySmooth.setCurrentAndTargetValue(
        juce::jlimit(0.0f, 50.0f, readParam(apvts, "irPreDelay", 15.0f))
        * (float)sampleRate / 1000.0f);

    irLowCutSmooth.reset(sampleRate, 0.02);
    irLowCutSmooth.setCurrentAndTargetValue(
        juce::jlimit(20.0f, 1000.0f, readParam(apvts, "irLowCut", 53.0f)));

    // Fresh instances clear any stale filter state.
    irLowCutFilter[0] = juce::dsp::IIR::Filter<float>();
    irLowCutFilter[1] = juce::dsp::IIR::Filter<float>();

    compMid.prepare(sampleRate);
    compSide.prepare(sampleRate);
    wasCompEnabled = false;

    compMakeupMidSmooth.reset(sampleRate, 0.02);
    compMakeupMidSmooth.setCurrentAndTargetValue(juce::jlimit(
        -12.0f, 24.0f, readParam(apvts, "compMakeupMid", 1.1f)));
    compMakeupSideSmooth.reset(sampleRate, 0.02);
    compMakeupSideSmooth.setCurrentAndTargetValue(juce::jlimit(
        -12.0f, 24.0f, readParam(apvts, "compMakeupSide", 0.0f)));

    compEnableSmooth.reset(sampleRate, 0.02);
    const bool compActive = readBool(apvts, "compEnabled", true)
                            && readBool(apvts, "masterFxEnabled", true);
    compEnableSmooth.setCurrentAndTargetValue(compActive ? 1.0f : 0.0f);

    tapeEnableSmooth.reset(sampleRate, 0.03);
    tapeEnableSmooth.setCurrentAndTargetValue(
        readBool(apvts, "tapeEnabled", true)
                && readBool(apvts, "masterFxEnabled", true)
            ? 1.0f
            : 0.0f);

    tapeSatWetSmooth.reset(sampleRate, 0.01);
    const float initialSat =
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "tapeSaturation", 0.25f));
    tapeSatWetSmooth.setCurrentAndTargetValue(initialSat <= 1.0e-6f ? 0.0f
                                                                   : 1.0f);

    tapeToneSmooth.reset(sampleRate, 0.02);
    tapeToneSmooth.setCurrentAndTargetValue(
        juce::jlimit(0, 2, juce::roundToInt(readParam(apvts, "tapeSpeed", 0.0f)))
                == 0
            ? 0.0f
            : 1.0f);

    tapeDcBlockSmooth.reset(sampleRate, 0.01);
    tapeDcBlockSmooth.setCurrentAndTargetValue(initialSat <= 1.0e-6f ? 0.0f
                                                                    : 1.0f);

    const bool reloadedIr = !irLoaded ? loadIr() : false;

    if (reloadedIr || lastConvSampleRate != sampleRate
        || lastConvBlockSize != maximumBlockSize)
    {
        juce::dsp::ProcessSpec spec;
        spec.sampleRate = sampleRate;
        spec.maximumBlockSize = (juce::uint32)maximumBlockSize;
        spec.numChannels = 2;
        convolution.prepare(spec);
        lastConvSampleRate = sampleRate;
        lastConvBlockSize = maximumBlockSize;
    }

    // Convolution::prepare() does not clear its FFT state, so a host re-entry
    // can otherwise produce a start-up noise burst.
    convolution.reset();
}

void MasterFxChain::reset()
{
    convolution.reset();
    compMid.reset();
    compSide.reset();
    wetBuffer.clear();
    delayBuffer.clear();
    delayWriteIndex = 0;
    wowPhase = 0.0;
    flutterPhase = 0.0;
    flutterPhase2 = 0.0;
    flutterPhase3 = 0.0;
    delayActive = false;
    ohNoiseState = 0.0;
    ohNoiseLp = 0.0;
    tapeStageRunning = false;

    // The processor sets these again on the next block; clearing them avoids
    // stale modulation after a reset while the tape stage is not running.
    tapeDriveMod = 0.0f;
    tapeSatMod = 0.0f;
    tapeBiasMod = 0.0f;
    tapeInGainMod = 0.0f;
    tapeOutGainMod = 0.0f;
    wowDepthMod = 0.0f;
    wowRateMod = 0.0f;
    wowVarMod = 0.0f;
    wowDriftMod = 0.0f;
    flutterDepthMod = 0.0f;
    flutterRateMod = 0.0f;

    for (auto& hyst : tapeHyst)
        hyst.reset();

    tapeOversampling.reset();

    // IIR::Filter has no reset(); constructing a fresh one clears its state.
    tapeToneFilter[0] = juce::dsp::IIR::Filter<double>();
    tapeToneFilter[1] = juce::dsp::IIR::Filter<double>();

    for (auto& line : irPreDelayLine)
        line.reset();

    irLowCutFilter[0] = juce::dsp::IIR::Filter<float>();
    irLowCutFilter[1] = juce::dsp::IIR::Filter<float>();

    tapeLossFadeCount = 0;
    tapeLossActive = 0;
    tapeSpeedMode = juce::jlimit(
        0, 2, juce::roundToInt(readParam(apvts, "tapeSpeed", 0.0f)));
    configureTapeLoss(0, tapeSpeedMode);
    tapeLoss[1].reset();
    tapeLossFadeBuffer.clear();
    tapeToneSmooth.setCurrentAndTargetValue(tapeSpeedMode == 0 ? 0.0f : 1.0f);
    tapeDcBlockSmooth.setCurrentAndTargetValue(
        juce::jlimit(0.0f, 1.0f, readParam(apvts, "tapeSaturation", 0.25f))
                <= 1.0e-6f
            ? 0.0f
            : 1.0f);

    dcBlockState[0] = 0.0;
    dcBlockState[1] = 0.0;
    compMakeupMidSmooth.setCurrentAndTargetValue(juce::jlimit(
        -12.0f, 24.0f, readParam(apvts, "compMakeupMid", 1.1f)));
    compMakeupSideSmooth.setCurrentAndTargetValue(juce::jlimit(
        -12.0f, 24.0f, readParam(apvts, "compMakeupSide", 0.0f)));
    compEnableSmooth.reset(currentSampleRate, 0.02);
    compEnableSmooth.setCurrentAndTargetValue(
        readBool(apvts, "compEnabled", true)
                && readBool(apvts, "masterFxEnabled", true)
            ? 1.0f
            : 0.0f);
    tapeEnableSmooth.reset(currentSampleRate, 0.03);
    tapeEnableSmooth.setCurrentAndTargetValue(
        readBool(apvts, "tapeEnabled", true)
                && readBool(apvts, "masterFxEnabled", true)
            ? 1.0f
            : 0.0f);
    wasCompEnabled = false;
}

bool MasterFxChain::loadIr()
{
    irLoaded = true;
    irAvailable = false;

    if (!irFile.existsAsFile())
    {
        juce::Logger::writeToLog("MasterFx: IR file not found: "
                                 + irFile.getFullPathName()
                                 + " - IR stage disabled.");
        return false;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(irFile));

    if (reader == nullptr)
    {
        juce::Logger::writeToLog("MasterFx: could not read IR file: "
                                 + irFile.getFullPathName()
                                 + " - IR stage disabled.");
        return false;
    }

    const int numChannels = juce::jlimit(1, 2, (int)reader->numChannels);
    const double irSampleRate = reader->sampleRate;

    int numSamples = juce::jlimit(
        1, (int)std::numeric_limits<int>::max() / 4, (int)reader->lengthInSamples);

    // Use only the first 565 ms of the IR, like the user's Bitwig setup.
    const int irMaxSamples = juce::jmax(
        1, juce::roundToInt(kIrMaxLengthSeconds * irSampleRate));
    numSamples = juce::jmin(numSamples, irMaxSamples);

    juce::AudioBuffer<float> irBuffer(numChannels, numSamples);
    irBuffer.clear();

    if (!reader->read(&irBuffer, 0, numSamples, 0, true, true))
    {
        juce::Logger::writeToLog("MasterFx: failed to decode IR file: "
                                 + irFile.getFullPathName()
                                 + " - IR stage disabled.");
        return false;
    }

    // Normalise each IR channel to unit energy (sum of squares = 1). For
    // broadband material each convolved side then has roughly the dry level,
    // and the equal-power crossfade stays level-neutral. True stereo (one IR
    // per channel) keeps the stereo image of the file.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* data = irBuffer.getReadPointer(ch);
        double energy = 0.0;

        for (int i = 0; i < numSamples; ++i)
        {
            const double sample = (double)data[i];
            energy += sample * sample;
        }

        if (energy > 1.0e-20)
        {
            const float scale = std::sqrt(kIrReferenceEnergy / (float)energy);
            irBuffer.applyGain(ch, 0, numSamples, scale);
        }
    }

    convolution.loadImpulseResponse(std::move(irBuffer), irSampleRate,
                                    juce::dsp::Convolution::Stereo::yes,
                                    juce::dsp::Convolution::Trim::yes,
                                    juce::dsp::Convolution::Normalise::no);

    irAvailable = true;
    return true;
}

void MasterFxChain::process(juce::AudioBuffer<float>& buffer, int numSamples)
{
    if (numSamples <= 0 || buffer.getNumChannels() == 0)
        return;

    numSamples = juce::jmin(numSamples, buffer.getNumSamples());

    if (numSamples <= 0)
        return;

    processAmp(buffer, numSamples);

    const bool masterOn = readBool(apvts, "masterFxEnabled", true);
    processIr(buffer, numSamples,
              readBool(apvts, "irEnabled", true) && masterOn);

    // Always call: the compressor needs to see bypass transitions so it can
    // reset its detector before being enabled again.
    processCompressor(buffer, numSamples);

    const bool tapeOn = readBool(apvts, "tapeEnabled", true) && masterOn;
    processTape(buffer, numSamples, tapeOn);

    // Last line of defence for every stage.
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* samples = buffer.getWritePointer(ch);

        for (int i = 0; i < numSamples; ++i)
        {
            if (!std::isfinite(samples[i]))
                samples[i] = 0.0f;

            samples[i] = juce::jlimit(-4.0f, 4.0f, samples[i]);
        }
    }
}

void MasterFxChain::processAmp(juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float target =
        juce::jlimit(0.0f, 2.0f, readParam(apvts, "ampVolume", 1.0f));
    ampSmooth.setTargetValue(target);

    const int numChannels = buffer.getNumChannels();

    for (int i = 0; i < numSamples; ++i)
    {
        const float linearGain = juce::jmax(0.0f, ampSmooth.getNextValue());

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = buffer.getSample(ch, i);
            const float y = x * linearGain;

            buffer.setSample(ch, i, std::isfinite(y) ? y : 0.0f);
        }
    }
}

void MasterFxChain::processIr(juce::AudioBuffer<float>& buffer, int numSamples,
                              bool enabled)
{
    const float target = enabled
                             ? juce::jlimit(
                                   0.0f, 1.0f,
                                   readParam(apvts, "irMix", 10.0f) * 0.01f)
                             : 0.0f;

    irMixSmooth.setTargetValue(target);

    // Wet-path pre-delay (in samples) and low cut. Both are smoothed so
    // turning the knobs does not zipper.
    irPreDelaySmooth.setTargetValue(
        juce::jlimit(0.0f, 50.0f, readParam(apvts, "irPreDelay", 15.0f))
        * (float)currentSampleRate / 1000.0f);
    irLowCutSmooth.setTargetValue(
        juce::jlimit(20.0f, 1000.0f, readParam(apvts, "irLowCut", 53.0f)));

    if (!irAvailable)
    {
        irMixSmooth.skip(numSamples);
        irPreDelaySmooth.skip(numSamples);
        irLowCutSmooth.skip(numSamples);
        return;
    }

    const int numChannels = buffer.getNumChannels();
    const int wetChannels = juce::jmin(2, numChannels);

    if (wetBuffer.getNumSamples() < numSamples)
        wetBuffer.setSize(2, numSamples, false, true, false);

    wetBuffer.clear();

    for (int ch = 0; ch < wetChannels; ++ch)
        wetBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);

    // Mono input: feed the same signal to both wet channels.
    if (wetChannels == 1)
        wetBuffer.copyFrom(1, 0, wetBuffer, 0, 0, numSamples);

    juce::dsp::AudioBlock<float> wetBlock(wetBuffer);
    auto subBlock = wetBlock.getSubBlock(0, (size_t)numSamples);
    juce::dsp::ProcessContextReplacing<float> context(subBlock);

    convolution.process(context);

    // Wet path only: pre-delay, then a 2-pole low cut. The dry side of the
    // equal-power crossfade below stays untouched.
    const float lowCut = juce::jlimit(
        20.0f, (float)currentSampleRate * 0.45f,
        irLowCutSmooth.skip(numSamples));
    const auto lowCutCoeffs =
        juce::dsp::IIR::Coefficients<float>::makeHighPass(
            currentSampleRate, lowCut, 0.7071f);
    irLowCutFilter[0].coefficients = lowCutCoeffs;
    irLowCutFilter[1].coefficients = lowCutCoeffs;

    const float maxPreDelay =
        (float)juce::jmax(1, irPreDelayLine[0].getMaximumDelayInSamples());

    for (int i = 0; i < numSamples; ++i)
    {
        const float delaySamples = juce::jlimit(
            0.0f, maxPreDelay, irPreDelaySmooth.getNextValue());

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& line = irPreDelayLine[(size_t)ch];
            line.pushSample(0, wetBuffer.getSample(ch, i));

            const float delayed = line.popSample(0, delaySamples);
            wetBuffer.setSample(
                ch, i,
                irLowCutFilter[(size_t)ch].processSample(delayed));
        }
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const float mix = juce::jlimit(0.0f, 1.0f, irMixSmooth.getNextValue());

        // Equal-power crossfade: cos^2 + sin^2 = 1, so the total energy stays
        // roughly constant while sweeping the mix.
        const float theta = mix * juce::MathConstants<float>::halfPi;
        const float dryGain = std::cos(theta);
        const float wetGain = std::sin(theta);

        for (int ch = 0; ch < wetChannels; ++ch)
        {
            const float drySample = buffer.getSample(ch, i);
            const float wetSample = wetBuffer.getSample(ch, i);
            const float y = drySample * dryGain + wetSample * wetGain;
            buffer.setSample(ch, i, std::isfinite(y) ? y : 0.0f);
        }
    }
}

void MasterFxChain::processCompressor(juce::AudioBuffer<float>& buffer,
                                      int numSamples)
{
    const bool enabled = readBool(apvts, "compEnabled", true)
                         && readBool(apvts, "masterFxEnabled", true);

    compEnableSmooth.setTargetValue(enabled ? 1.0f : 0.0f);

    // Parameters are updated even while bypassed so the detector stays warm
    // and the next enable does not jump.
    compMid.setParameters(
        juce::jlimit(-30.0f, 0.0f, readParam(apvts, "compThrMid", -15.9f)),
        juce::jlimit(1.0f, 10.0f, readParam(apvts, "compRatioMid", 5.1f)),
        juce::jlimit(1.0f, 100.0f, readParam(apvts, "compAttackMid", 20.8f)),
        juce::jlimit(10.0f, 1000.0f,
                     readParam(apvts, "compReleaseMid", 601.0f)));

    compSide.setParameters(
        juce::jlimit(-30.0f, 0.0f, readParam(apvts, "compThrSide", -20.3f)),
        juce::jlimit(1.0f, 10.0f, readParam(apvts, "compRatioSide", 3.0f)),
        juce::jlimit(1.0f, 100.0f, readParam(apvts, "compAttackSide", 15.8f)),
        juce::jlimit(10.0f, 1000.0f,
                     readParam(apvts, "compReleaseSide", 805.0f)));

    if (enabled && !wasCompEnabled)
    {
        compMid.reset();
        compSide.reset();
    }

    wasCompEnabled = enabled;

    const float makeupMidDb =
        juce::jlimit(-12.0f, 24.0f, readParam(apvts, "compMakeupMid", 1.1f));
    const float makeupSideDb =
        juce::jlimit(-12.0f, 24.0f, readParam(apvts, "compMakeupSide", 0.0f));

    compMakeupMidSmooth.setTargetValue(makeupMidDb);
    compMakeupSideSmooth.setTargetValue(makeupSideDb);

    if (!enabled && compEnableSmooth.getCurrentValue() < 1.0e-4f)
    {
        compEnableSmooth.skip(numSamples);
        compMakeupMidSmooth.skip(numSamples);
        compMakeupSideSmooth.skip(numSamples);
        return;
    }

    const int numChannels = buffer.getNumChannels();
    auto* left = buffer.getWritePointer(0);
    auto* right = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;

        const float e = compEnableSmooth.getNextValue();

        const float mid = l + r;
        const float side = l - r;

        const float makeupMid = juce::Decibels::decibelsToGain(
            compMakeupMidSmooth.getNextValue());
        const float makeupSide = juce::Decibels::decibelsToGain(
            compMakeupSideSmooth.getNextValue());

        const float midP = compMid.process(mid) * makeupMid;
        const float sideP = compSide.process(side) * makeupSide;

        // Crossfade between dry and compressed mid/side. At e = 0 the output
        // is exactly the dry signal, which removes the hard-bypass click.
        const float midOut = mid + (midP - mid) * e;
        const float sideOut = side + (sideP - side) * e;

        // BYOD's merger halved here; the splitter itself used no /2.
        const float outL = (midOut + sideOut) * 0.5f;
        const float outR = (midOut - sideOut) * 0.5f;

        left[i] = std::isfinite(outL) ? outL : 0.0f;

        if (right != nullptr)
            right[i] = std::isfinite(outR) ? outR : 0.0f;
    }
}

void MasterFxChain::processTape(juce::AudioBuffer<float>& buffer, int numSamples,
                                bool enabled)
{
    tapeEnableSmooth.setTargetValue(enabled ? 1.0f : 0.0f);
    const bool wantProcess = enabled || tapeEnableSmooth.getCurrentValue() > 1.0e-4f;

    if (!wantProcess)
    {
        // Fully faded out: keep the smoother in step and drop the stale state.
        tapeEnableSmooth.skip(numSamples);
        tapeStageRunning = false;
        return;
    }

    // The delay line and the hysteresis state only advance while the stage is
    // running. Re-engaging after a bypass must not reuse stale audio or a
    // stale field history, which would otherwise jump the solver.
    if (!tapeStageRunning)
    {
        delayBuffer.clear();
        delayWriteIndex = 0;
        delayWarmupSamples = kWowFlutterDelayCapacity;
        delayActive = false;
        dcBlockState[0] = 0.0;
        dcBlockState[1] = 0.0;

        tapeLossFadeCount = 0;
        tapeLoss[0].reset();
        tapeLoss[1].reset();

        for (auto& hyst : tapeHyst)
            hyst.reset();

        tapeStageRunning = true;
    }

    // Capture the dry signal before oversampling and hysteresis, so the
    // enable crossfade blends against the untouched input of this stage.
    const int numChannels = buffer.getNumChannels();
    tapeDryBuffer.setSize(numChannels, numSamples, false, true, false);
    tapeDryBuffer.makeCopyOf(buffer);

    const float driveTarget =
        juce::jlimit(0.0f, 1.0f,
                     readParam(apvts, "tapeDrive", 0.2f) + tapeDriveMod);
    const float satTarget =
        juce::jlimit(0.0f, 1.0f,
                     readParam(apvts, "tapeSaturation", 0.25f) + tapeSatMod);
    const float biasTarget =
        juce::jlimit(0.0f, 1.0f,
                     readParam(apvts, "tapeBias", 0.5f) + tapeBiasMod);

    tapeDriveSmooth.setTargetValue(driveTarget);
    tapeSatSmooth.setTargetValue(satTarget);
    tapeBiasSmooth.setTargetValue(biasTarget);
    tapeSatWetSmooth.setTargetValue(satTarget <= 1.0e-6f ? 0.0f : 1.0f);
    tapeDcBlockSmooth.setTargetValue(satTarget <= 1.0e-6f ? 0.0f : 1.0f);

    const float wowDepthTarget =
        juce::jlimit(0.0f, 1.0f,
                     readParam(apvts, "wowDepth", 0.0f) + wowDepthMod);
    const float flutterDepthTarget =
        juce::jlimit(0.0f, 1.0f,
                     readParam(apvts, "flutterDepth", 0.3f) + flutterDepthMod);

    // The depth slew follows the same non-linear curves as the LFOs (see the
    // ChowTape wow/flutter process). A small floor keeps the multiplicative
    // smoothing valid, which cannot ramp to or from exactly zero.
    const double curDepthWow = std::pow((double)wowDepthTarget, 3.0);
    const double curDepthFlutter =
        std::sqrt(std::pow((double)flutterDepthTarget, 3.0) * 81.0 / 625.0);

    wowDepthSmooth.setTargetValue(
        (float)juce::jmax(kWowDepthSlewMin, curDepthWow));
    flutterDepthSmooth.setTargetValue(
        (float)juce::jmax(kWowDepthSlewMin, curDepthFlutter));

    const bool wantDelay = wowDepthTarget > 1.0e-6f
                           || flutterDepthTarget > 1.0e-6f;

    // Hold the wet path back until the fresh delay line has been filled once.
    if (delayWarmupSamples > 0)
        wowGateSmooth.setCurrentAndTargetValue(0.0f);
    else
        wowGateSmooth.setTargetValue(wantDelay ? 1.0f : 0.0f);

    // Keep the delay path alive until the gate has faded out. The line itself
    // is written every block, so it is always fresh when it is read again.
    const bool hasDelayMemory =
        wantDelay || wowGateSmooth.getCurrentValue() > 1.0e-6f;

    if (hasDelayMemory && !delayActive)
        delayActive = true;
    else if (!hasDelayMemory)
        delayActive = false;

    // Hysteresis parameters are cooked once per block: the smoothers glide
    // between blocks and the model itself is sample accurate.
    const double drive = (double)tapeDriveSmooth.getCurrentValue();
    const double sat = (double)tapeSatSmooth.getCurrentValue();
    const double bias = (double)tapeBiasSmooth.getCurrentValue();

    tapeDriveSmooth.skip(numSamples);
    tapeSatSmooth.skip(numSamples);
    tapeBiasSmooth.skip(numSamples);

    const double width = 1.0 - bias;

    for (auto& hyst : tapeHyst)
        hyst.cook(drive, sat, width);

    // Makeup gain offsets the model's level loss, which depends on drive,
    // saturation and bias.
    const double makeup =
        (1.0 + 0.6 * width) / juce::jmax(1.0e-6, tapeHyst[0].M_s);

    const double sampleRate = juce::jmax(1.0, currentSampleRate);
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double pi = juce::MathConstants<double>::pi;

    static constexpr double divisionBeats[15] = {
        512.0, 256.0, 128.0, 64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0,
        0.5, 0.25, 0.125, 0.0625, 0.03125
    };

    double wowRate =
        (double)juce::jlimit(0.05f, 5.0f,
                             readParam(apvts, "wowRate", 1.0f) + wowRateMod);

    if (readBool(apvts, "wowSync", false))
    {
        const int division = juce::jlimit(
            0, 14, (int)readParam(apvts, "wowDivision", 9.0f));
        wowRate = (hostBpm / 60.0) / divisionBeats[division];

        // Keep the synced LFO inside the range the free control offers, so
        // extreme divisions cannot alias.
        wowRate = juce::jlimit(0.05, 5.0, wowRate);
    }

    // Wow drift: a fresh random speed offset per block.
    const double wowDrift =
        (double)juce::jlimit(0.0f, 1.0f,
                             readParam(apvts, "wowDrift", 0.0f) + wowDriftMod);

    if (wowDrift > 0.0)
        wowRate *= 1.0
                   + std::pow((double)wowRandom.nextFloat(), 1.25) * wowDrift;

    // Flutter rate is normalised 0..1 and mapped logarithmically to
    // 0.1..100 Hz, exactly like ChowTape (0.1 * pow(1000, rate)).
    double flutterFreq = 0.0;

    if (readBool(apvts, "flutterSync", false))
    {
        const int division = juce::jlimit(
            0, 14, (int)readParam(apvts, "flutterDivision", 10.0f));
        flutterFreq = (hostBpm / 60.0) / divisionBeats[division];
        flutterFreq = juce::jlimit(0.1, 100.0, flutterFreq);
    }
    else
    {
        const double flutterRate =
            (double)juce::jlimit(0.0f, 1.0f,
                                 readParam(apvts, "flutterRate", 0.3f)
                                     + flutterRateMod);
        flutterFreq = 0.1 * std::pow(1000.0, flutterRate);
    }

    // Wow variance: Ornstein-Uhlenbeck noise added to the wow LFO.
    const double wowVariance =
        (double)juce::jlimit(0.0f, 1.0f,
                             readParam(apvts, "wowVariance", 0.0f) + wowVarMod);
    const double ohAmt = std::pow(wowVariance, 1.25);
    const double ohDamping = ohAmt * 20.0 + 1.0;
    const double ohMean = ohAmt;

    const double ampWow = 1000.0 * 1000.0 / sampleRate;
    const double angleDeltaWow = twoPi * wowRate / sampleRate;

    const double amp1 = -230.0 * 1000.0 / sampleRate;
    const double amp2 = -80.0 * 1000.0 / sampleRate;
    const double amp3 = -99.0 * 1000.0 / sampleRate;
    const double dcOffsetFlutter = 350.0 * 1000.0 / sampleRate;

    const double angleDeltaFlutter1 = twoPi * flutterFreq / sampleRate;
    const double angleDeltaFlutter2 = 2.0 * angleDeltaFlutter1;
    const double angleDeltaFlutter3 = 3.0 * angleDeltaFlutter1;

    const int delayChannels = juce::jmin(2, numChannels);

    // --- Hysteresis (2x oversampled, double precision) ---
    // prepare() already sized this buffer to the maximum block, so the call
    // below only adjusts the visible length without reallocating.
    tapeDoubleBuffer.setSize(numChannels, numSamples, false, true, true);
    tapeDoubleBuffer.makeCopyOf(buffer, true); // float -> double

    juce::dsp::AudioBlock<double> block(tapeDoubleBuffer);
    juce::dsp::AudioBlock<double> osBlock =
        tapeOversampling.processSamplesUp(block);
    const int osNumSamples = (int)osBlock.getNumSamples();

    // Input gain before the hysteresis (ChowTape's "Input Gain"), so the
    // amount of drive can be set independently of the drive parameter.
    const double inGainDb =
        (double)juce::jlimit(-20.0f, 20.0f,
                             readParam(apvts, "tapeInGain", 0.0f)
                                 + tapeInGainMod);
    const double inGain = juce::Decibels::decibelsToGain(inGainDb);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const int procCh = juce::jmin(ch, 1);
        auto* x = osBlock.getChannelPointer((size_t)ch);

        for (int i = 0; i < osNumSamples; ++i)
        {
            // RK2 is only stable with a bounded field.
            const double h = juce::jlimit(-8.0, 8.0, x[i] * inGain);
            x[i] = tapeHyst[(size_t)procCh].process(h) * makeup;
        }
    }

    tapeOversampling.processSamplesDown(block);

    // --- Saturation bypass ---
    // At saturation 0 the hysteresis is bypassed: blend the model output back
    // to the untouched stage input. The dry path is scaled by the model's
    // small-signal gain plus makeup, so the bypass does not jump in level.
    // Tape EQ, wow/flutter and output gain still apply, and the model keeps
    // running so it is warm when saturation returns.
    {
        const double dryGain =
            makeup * tapeHyst[0].M_s
            / (3.0 * juce::jmax(1.0e-6, tapeHyst[0].a));
        const int mixChannels = juce::jmin(2, numChannels);
        double* wetPtr[2] { nullptr, nullptr };
        const float* dryPtr[2] { nullptr, nullptr };

        for (int ch = 0; ch < mixChannels; ++ch)
        {
            wetPtr[ch] = tapeDoubleBuffer.getWritePointer(ch);
            dryPtr[ch] = tapeDryBuffer.getReadPointer(ch);
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const double wet = (double)tapeSatWetSmooth.getNextValue();

            for (int ch = 0; ch < mixChannels; ++ch)
            {
                const double dry = (double)dryPtr[ch][i] * dryGain;
                wetPtr[ch][i] = dry + (wetPtr[ch][i] - dry) * wet;
            }
        }
    }

    // --- Speed-dependent loss filter (native rate, linear) ---
    processTapeLoss(tapeDoubleBuffer, numSamples);

    // --- DC blocker + speed-compensation high-shelf (native rate) ---
    // The fixed 7 kHz +6 dB shelf compensates the IPS loss; IPS Off crossfades
    // it out so the tape stays neutral without speed colouration.
    const int toneSpeedMode = juce::jlimit(
        0, 2, juce::roundToInt(readParam(apvts, "tapeSpeed", 0.0f)));
    tapeToneSmooth.setTargetValue(toneSpeedMode == 0 ? 0.0f : 1.0f);

    const double toneGain = juce::Decibels::decibelsToGain(6.0);
    auto toneCoeffs = juce::dsp::IIR::Coefficients<double>::makeHighShelf(
        sampleRate, 7000.0, 0.707, toneGain);
    tapeToneFilter[0].coefficients = toneCoeffs;
    tapeToneFilter[1].coefficients = toneCoeffs;

    // Output gain after the tone shelf (ChowTape's "Output Gain").
    const double outGainDb =
        (double)juce::jlimit(-5.0f, 35.0f,
                             readParam(apvts, "tapeOutGain", 15.0f)
                                 + tapeOutGainMod);
    const double outGain = juce::Decibels::decibelsToGain(outGainDb);

    {
        const int toneChannels = juce::jmin(2, numChannels);
        double* tonePtr[2] { nullptr, nullptr };

        for (int ch = 0; ch < toneChannels; ++ch)
            tonePtr[ch] = tapeDoubleBuffer.getWritePointer(ch);

        for (int i = 0; i < numSamples; ++i)
        {
            const double toneAmount = (double)tapeToneSmooth.getNextValue();
            const double dcAmount = (double)tapeDcBlockSmooth.getNextValue();

            for (int ch = 0; ch < toneChannels; ++ch)
            {
                const int procCh = juce::jmin(ch, 1);
                double y = tonePtr[ch][i];

                // 35 Hz one-pole high-pass after the hysteresis stage. It is
                // only needed for the model's DC, so bypass it with the
                // saturation.
                const double dc = dcBlockState[procCh]
                                  + dcBlockCoeff * (y - dcBlockState[procCh]);
                dcBlockState[procCh] = dc;
                y -= dc * dcAmount;

                const double toned = tapeToneFilter[procCh].processSample(y);
                y += (toned - y) * toneAmount;
                tonePtr[ch][i] = y * outGain;
            }
        }
    }

    buffer.makeCopyOf(tapeDoubleBuffer, true); // double -> float

    // --- Wow/flutter delay (native rate, float) ---
    const int delayCapacity = delayBuffer.getNumSamples();
    const float maxDelaySamples = (float)juce::jmax(1, delayCapacity - 2);

    for (int i = 0; i < numSamples; ++i)
    {
        float gate = wowGateSmooth.getNextValue();

        if (delayWarmupSamples > 0)
        {
            --delayWarmupSamples;
            gate = 0.0f;
        }

        // The depth slew runs every sample, even while the delay is bypassed,
        // so the gate logic follows the fade-out correctly.
        const double dSlewWow = (double)wowDepthSmooth.getNextValue();
        const double dSlewFlutter = (double)flutterDepthSmooth.getNextValue();

        double wowNoise = 0.0;

        if (ohAmt > 0.0)
        {
            // Gaussian noise via Box-Muller, scaled like ChowTape's OHProcess.
            const double u1 = juce::jmax(1.0e-7, (double)wowRandom.nextFloat());
            const double u2 = (double)wowRandom.nextFloat();
            const double gauss =
                std::sqrt(-2.0 * std::log(u1)) * std::cos(twoPi * u2);

            ohNoiseState += std::sqrt(1.0 / sampleRate) * gauss / 2.33 * ohAmt;
            ohNoiseState += ohDamping * (ohMean - ohNoiseState) / sampleRate;

            // 10 Hz low-pass on the OU state, as in ChowTape.
            ohNoiseLp += ohNoiseLpCoeff * (ohNoiseState - ohNoiseLp);
            wowNoise = ohNoiseLp;
        }

        const double wowLFO =
            dSlewWow * ampWow * (std::cos(wowPhase) + wowNoise);
        const double wowOff = dSlewWow * ampWow;

        const double flutterLFO =
            dSlewFlutter
            * (amp1 * std::cos(flutterPhase)
               + amp2 * std::cos(flutterPhase2 + 13.0 * pi / 4.0)
               + amp3 * std::cos(flutterPhase3 - pi / 10.0));

        const double newLength =
            (wowLFO + flutterLFO + dcOffsetFlutter + wowOff) * sampleRate
            / 1000.0;

        const float delaySamples = (float)juce::jlimit(
            1.0, (double)maxDelaySamples, newLength);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float out = buffer.getSample(ch, i);

            if (ch < delayChannels && delayCapacity > 0)
            {
                auto* delayLine = delayBuffer.getWritePointer(ch);
                delayLine[delayWriteIndex] = out;

                if (delayActive)
                {
                    float readPos = (float)delayWriteIndex - delaySamples;

                    while (readPos < 0.0f)
                        readPos += (float)delayCapacity;

                    while (readPos >= (float)delayCapacity)
                        readPos -= (float)delayCapacity;

                    const int read0 = (int)readPos;
                    const float frac = readPos - (float)read0;
                    const int read1 = (read0 + 1) % delayCapacity;

                    const float* readLine = delayBuffer.getReadPointer(ch);
                    const float wet = readLine[read0]
                                      + frac * (readLine[read1] - readLine[read0]);

                    out += gate * (wet - out);
                }
            }

            buffer.setSample(ch, i, std::isfinite(out) ? out : 0.0f);
        }

        if (delayChannels > 0 && delayCapacity > 0)
            delayWriteIndex = (delayWriteIndex + 1) % delayCapacity;

        wowPhase += angleDeltaWow;
        flutterPhase += angleDeltaFlutter1;
        flutterPhase2 += angleDeltaFlutter2;
        flutterPhase3 += angleDeltaFlutter3;

        while (wowPhase >= twoPi)
            wowPhase -= twoPi;

        while (flutterPhase >= twoPi)
            flutterPhase -= twoPi;

        while (flutterPhase2 >= twoPi)
            flutterPhase2 -= twoPi;

        while (flutterPhase3 >= twoPi)
            flutterPhase3 -= twoPi;
    }

    // Crossfade the tape stage in/out so toggling does not click.
    for (int i = 0; i < numSamples; ++i)
    {
        const float e = tapeEnableSmooth.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float dry = tapeDryBuffer.getSample(ch, i);
            const float wet = buffer.getSample(ch, i);
            buffer.setSample(ch, i, dry + (wet - dry) * e);
        }
    }
}

//==============================================================================
// Tape speed loss filter, ported from ChowTape (Jatin Chowdhury, GPLv3).
// Only the loss filter (FIR + head bump) is used here, without azimuth.

void MasterFxChain::TapeLossState::reset()
{
    for (auto& filter : fir)
        filter.reset();

    for (auto& filter : bump)
        filter.reset();
}

double MasterFxChain::TapeLossState::processSample(int channel, double sample)
{
    if (bypass)
        return sample;

    const auto ch = (size_t)juce::jlimit(0, 1, channel);
    return bump[ch].processSample(fir[ch].processSample(sample));
}

void MasterFxChain::configureTapeLoss(int stateIndex, int speedMode)
{
    const int index = juce::jlimit(0, 1, stateIndex);
    auto& state = tapeLoss[(size_t)index];

    state.bypass = speedMode == 0;

    if (!state.bypass)
    {
        const double speedIps = speedMode == 1 ? 30.0 : 15.0;
        const double speed = speedIps * kInchToMetre;
        const double sr = juce::jmax(1.0, currentSampleRate);

        const auto taps = makeTapeLossTaps(sr, speedIps);

        const juce::dsp::FIR::Coefficients<double>::Ptr firCoeffs =
            new juce::dsp::FIR::Coefficients<double>(taps.data(), taps.size());

        for (auto& filter : state.fir)
        {
            filter.coefficients = firCoeffs;
            filter.reset();
        }

        // Head bump: a fixed peak filter whose centre follows the tape speed,
        // exactly like ChowTape's calcHeadBumpFilter().
        const double bumpFreq = speed / (kTapeGap * 500.0);
        const double bumpGain =
            juce::jmax(1.5 * (1000.0 - std::abs(bumpFreq - 100.0)) / 1000.0,
                       1.0);

        const auto bumpCoeffs =
            juce::dsp::IIR::Coefficients<double>::makePeakFilter(
                sr, bumpFreq, 2.0, bumpGain);

        for (auto& filter : state.bump)
        {
            filter.coefficients = bumpCoeffs;
            filter.reset();
        }
    }

    state.reset();
}

void MasterFxChain::processTapeLoss(juce::AudioBuffer<double>& buffer,
                                    int numSamples)
{
    const int numChannels = juce::jmin(2, buffer.getNumChannels());
    numSamples = juce::jmin(numSamples, buffer.getNumSamples());

    if (numChannels <= 0 || numSamples <= 0)
        return;

    const int speedMode = juce::jlimit(
        0, 2, juce::roundToInt(readParam(apvts, "tapeSpeed", 0.0f)));

    // Every mode change (including Off <-> ips) is crossfaded.
    if (speedMode != tapeSpeedMode && tapeLossFadeCount == 0)
    {
        configureTapeLoss(1 - tapeLossActive, speedMode);
        tapeLossFadeCount = tapeLossFadeLength;
        tapeSpeedMode = speedMode;
    }

    if (tapeLossFadeCount <= 0)
    {
        auto& state = tapeLoss[(size_t)tapeLossActive];

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* x = buffer.getWritePointer(ch);

            for (int i = 0; i < numSamples; ++i)
                x[i] = state.processSample(ch, x[i]);
        }

        return;
    }

    // Crossfade: the old state keeps running on a copy of the input while the
    // new state already filters the buffer; the two blend per sample.
    tapeLossFadeBuffer.makeCopyOf(buffer, true);

    const int oldIndex = tapeLossActive;
    const int newIndex = 1 - tapeLossActive;
    const int fadeSamples = juce::jmin(tapeLossFadeCount, numSamples);
    const float pStart =
        1.0f - (float)tapeLossFadeCount / (float)tapeLossFadeLength;
    const float pEnd =
        1.0f - (float)(tapeLossFadeCount - fadeSamples)
                   / (float)tapeLossFadeLength;

    auto& oldState = tapeLoss[(size_t)oldIndex];
    auto& newState = tapeLoss[(size_t)newIndex];

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* x = buffer.getWritePointer(ch);
        auto* faded = tapeLossFadeBuffer.getWritePointer(ch);

        for (int i = 0; i < numSamples; ++i)
        {
            const double yOld = oldState.processSample(ch, faded[i]);
            const double yNew = newState.processSample(ch, x[i]);

            const float p =
                i < fadeSamples
                    ? pStart + (pEnd - pStart) * (float)i / (float)fadeSamples
                    : pEnd;

            x[i] = yOld + (yNew - yOld) * (double)p;
        }
    }

    tapeLossFadeCount -= fadeSamples;

    if (tapeLossFadeCount <= 0)
    {
        tapeLossFadeCount = 0;
        tapeLossActive = newIndex;
    }
}

//==============================================================================
void MasterFxChain::Compressor::prepare(double sr)
{
    sampleRate = juce::jmax(1.0, sr);
    reset();
}

void MasterFxChain::Compressor::reset()
{
    envelope = 0.0f;
    feedbackGain = 1.0f;
    lp1 = 0.0f;
    lp2 = 0.0f;
}

void MasterFxChain::Compressor::setParameters(float newThresholdDb,
                                              float newRatio,
                                              float attackMs,
                                              float releaseMs)
{
    thresholdDb = newThresholdDb;
    ratio = juce::jmax(1.0f, newRatio);

    const float attackSeconds =
        juce::jmax(0.0001f, attackMs * 0.001f);
    const float releaseSeconds =
        juce::jmax(0.001f, releaseMs * 0.001f);

    attackCoeff = std::exp(-1.0f / (attackSeconds * (float)sampleRate));
    releaseCoeff = std::exp(-1.0f / (releaseSeconds * (float)sampleRate));

    // Fixed side-chain high-pass: the filter stays as DC / subsonic
    // protection for the detector, at a hard-wired 20 Hz.
    constexpr float kCompSideHpfHz = 20.0f;
    const float hpfHz = juce::jlimit(
        kCompSideHpfHz, (float)sampleRate * 0.45f, kCompSideHpfHz);
    hpfCoeff = 1.0f - std::exp(
                          (float)(-juce::MathConstants<double>::twoPi * hpfHz
                                  / sampleRate));
}

float MasterFxChain::Compressor::process(float x) noexcept
{
    // Feedback detector: always look at the signal as it will be after this
    // gain, i.e. at the previously compressed output.
    const float detectorInput = x * feedbackGain;

    // 2-pole high-pass in front of the detector.
    lp1 += hpfCoeff * (detectorInput - lp1);
    const float hp1 = detectorInput - lp1;
    lp2 += hpfCoeff * (hp1 - lp2);
    const float hp2 = hp1 - lp2;

    const float level = std::abs(hp2);

    // BYOD-style ballistics: both attack and release smooth the envelope,
    // which keeps the gain ripple low and avoids the "tinny" intermodulation
    // of the instant-attack variant.
    const float coeff = level > envelope ? attackCoeff : releaseCoeff;
    envelope = coeff * envelope + (1.0f - coeff) * level;

    if (!std::isfinite(envelope) || envelope < 0.0f)
        envelope = 0.0f;

    const float levelDb =
        juce::Decibels::gainToDecibels(envelope, -100.0f);
    const float over = levelDb - thresholdDb;

    constexpr float knee = 6.0f;
    const float slope = 1.0f - 1.0f / ratio;

    float gainReductionDb = 0.0f;

    if (over > knee * 0.5f)
    {
        gainReductionDb = -slope * over;
    }
    else if (over > -knee * 0.5f)
    {
        const float t = over + knee * 0.5f;
        gainReductionDb = -slope * t * t / (2.0f * knee);
    }

    gainReductionDb = juce::jmax(-60.0f, gainReductionDb);

    float gain = juce::Decibels::decibelsToGain(gainReductionDb);

    if (!std::isfinite(gain) || gain < 0.0f)
        gain = 1.0f;

    // Gain directly from the ballistic envelope; the same value is fed back
    // into the detector of the next sample.
    feedbackGain = gain;
    return x * gain;
}

//==============================================================================
// Hysteresis model ported from ChowTape (Jatin Chowdhury, GPLv3); see
// https://github.com/jatinchowdhury18/AnalogTapeModel
//
// The formulas follow Jatin Chowdhury's "Digitizing Hysteresis" derivation:
// the state is the magnetisation M, its derivative is integrated with an
// explicit midpoint (RK2) step and the input is the applied field H.

void MasterFxChain::TapeHysteresis::prepare(double sampleRate)
{
    T = 1.0 / juce::jmax(1.0, sampleRate);
    reset();
}

void MasterFxChain::TapeHysteresis::reset()
{
    M_n1 = 0.0;
    H_n1 = 0.0;
    H_d_n1 = 0.0;
}

void MasterFxChain::TapeHysteresis::cook(double drive, double sat, double width)
{
    M_s = 0.5 + 1.5 * (1.0 - sat);
    a = M_s / (0.01 + 6.0 * drive);
    c = std::sqrt(1.0 - width) - 0.01;
    k = 0.47875;
    nc = 1.0 - c;

    M_s_oa = M_s / a;
    M_s_oa_talpha = alpha * M_s_oa;
    M_s_oa_tc = c * M_s_oa;
    M_s_oa_tc_talpha = alpha * M_s_oa_tc;
    M_s_oaSq_tc_talpha = M_s_oa_tc_talpha / a;
    M_s_oaSq_tc_talphaSq = alpha * M_s_oaSq_tc_talpha;
}

double MasterFxChain::TapeHysteresis::hysteresisFunc(double M, double H,
                                                      double H_d) const
{
    const double Q = (H + alpha * M) / a;
    const double M_diff = M_s * langevin(Q) - M;

    const double delta = (H_d >= 0.0) ? 1.0 : -1.0;
    const double delta_M = ((delta > 0.0) == (M_diff > 0.0)) ? 1.0 : 0.0;
    const double kap1 = nc * delta_M;

    const double L_prime = langevinD(Q);
    const double f1Denom = nc * delta * k - alpha * M_diff;
    const double f1 = kap1 * M_diff / f1Denom;
    const double f2 = L_prime * M_s_oa_tc;
    const double f3 = 1.0 - L_prime * M_s_oa_tc_talpha;

    return H_d * (f1 + f2) / f3;
}

double MasterFxChain::TapeHysteresis::process(double H)
{
    const double H_d = hysteresisDeriv(H, H_n1, H_d_n1, T);

    // RK2 midpoint step.
    const double k1 = hysteresisFunc(M_n1, H_n1, H_d_n1) * T;
    const double k2 = hysteresisFunc(M_n1 + k1 * 0.5,
                                     (H + H_n1) * 0.5,
                                     (H_d + H_d_n1) * 0.5)
                      * T;

    double M = M_n1 + k2;

    // Check for instability; the explicit solver can run away on extreme
    // inputs even though the field is clipped by the caller.
    if (!std::isfinite(M) || M > 20.0)
        M = 0.0;

    M_n1 = M;
    H_n1 = H;
    H_d_n1 = H_d;

    return M;
}
