#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include <sst/filters.h>
#include <sst/basic-blocks/modulators/ADSREnvelope.h>

#include "plaits/dsp/voice.h"
#include "stmlib/utils/buffer_allocator.h"

#include "MasterFx.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

// Surge-style ADSR using the same envelope code as Surge XT's EGs.
class SurgeVoiceEnvelope
{
public:
    static constexpr int kBlockSize = 8;

    struct SRProvider
    {
        float samplerate = 48000.0f;

        float envelope_rate_linear_nowrap(float v) const noexcept
        {
            return std::exp2(-v) * (float)kBlockSize / samplerate;
        }
    };

    SurgeVoiceEnvelope() : env(&provider)
    {
        lastStage = (int) env.s_complete;
    }

    void setSampleRate(double sr)
    {
        provider.samplerate = (float)sr;
        env.onSampleRateChanged();
    }

    void setParameters(const juce::ADSR::Parameters& p)
    {
        params = p;
        updateNormTimes();
    }

    void setDigital(bool shouldBeDigital)
    {
        if (digital == shouldBeDigital)
            return;

        digital = shouldBeDigital;
        lastStage = (int) env.stage;
        stageStart = lastOutput;
    }

    // Surge shapes: 0 = curve up, 1 = linear, 2 = curve down.
    void setShapes(int attack, int decay, int release)
    {
        attackShape = juce::jlimit(0, 2, attack);
        decayShape = juce::jlimit(0, 2, decay);
        releaseShape = juce::jlimit(0, 2, release);
    }

    void setSlow(bool shouldBeSlow)
    {
        if (slow == shouldBeSlow)
            return;

        slow = shouldBeSlow;
        updateNormTimes();
    }

    void reset()
    {
        gate = false;
        lastOutput = 0.0f;
        stageStart = 0.0f;
        lastStage = (int) env.s_complete;
        env.immediatelySilence();
    }

    void noteOn()
    {
        gate = true;
        lastOutput = 0.0f;
        stageStart = 0.0f;
        lastStage = (int) env.s_attack;
        env.attackFrom(0.0f, attackNorm, attackShape, digital);
    }

    void noteOnFromCurrent()
    {
        const float start = juce::jlimit(0.0f, 1.0f, lastOutput);
        gate = true;
        lastOutput = start;
        stageStart = start;
        lastStage = (int) env.s_attack;
        env.attackFrom(start, attackNorm, attackShape, digital);
    }

    void noteOff() { gate = false; }

    float getNextSample()
    {
        env.process(attackNorm, decayNorm, params.sustain, releaseNorm,
                    attackShape, decayShape, releaseShape, gate);

        if (digital)
        {
            lastStage = (int) env.stage;
            lastOutput = env.output;
            stageStart = lastOutput;
            return lastOutput;
        }

        if (lastStage != (int) env.stage)
        {
            lastStage = (int) env.stage;
            stageStart = lastOutput;
        }

        // "Linear" keeps the native analog response. Curve up/down bend it
        // without changing the sustain level or the stage endpoints.
        const bool plain = attackShape == 1 && decayShape == 1 && releaseShape == 1;
        lastOutput = plain ? env.output : shapeAnalogOutput();
        return lastOutput;
    }

    bool isActive() const
    {
        return env.stage != env.s_complete && env.stage != env.s_eoc;
    }

    float currentLevel() const noexcept { return lastOutput; }

private:
    static float shapedProgress(int shape, float progress, bool rising) noexcept
    {
        const float p = juce::jlimit(0.0f, 1.0f, progress);

        if (shape == 0)
            return rising ? std::sqrt(p) : 1.0f - std::sqrt(1.0f - p);

        if (shape == 2)
        {
            if (rising)
                return p * p * p;

            const float q = 1.0f - p;
            return 1.0f - q * q * q;
        }

        return p;
    }

    float shapeAnalogOutput()
    {
        const int stage = (int) env.stage;
        const float raw = juce::jlimit(0.0f, 1.0f, env.output);

        if (stage == (int) env.s_attack)
        {
            const float span = juce::jmax(1.0e-4f, 1.0f - stageStart);
            const float progress = juce::jlimit(0.0f, 1.0f,
                                                (raw - stageStart) / span);
            return juce::jlimit(0.0f, 1.0f,
                                stageStart + span * shapedProgress(
                                                          attackShape, progress, true));
        }

        if (stage == (int) env.s_decay)
        {
            const float target = juce::jlimit(0.0f, 1.0f, params.sustain);
            const float span = juce::jmax(1.0e-4f, stageStart - target);
            const float progress = juce::jlimit(0.0f, 1.0f,
                                                (stageStart - raw) / span);
            return stageStart + (target - stageStart)
                                    * shapedProgress(decayShape, progress, false);
        }

        if (stage == (int) env.s_release
            || stage == (int) env.s_analog_residual_release)
        {
            const float span = juce::jmax(1.0e-4f, stageStart);
            const float progress = juce::jlimit(0.0f, 1.0f,
                                                (stageStart - raw) / span);
            return stageStart * (1.0f - shapedProgress(
                                             releaseShape, progress, false));
        }

        return env.output;
    }

    void updateNormTimes()
    {
        attackNorm = normForSeconds(params.attack);
        decayNorm = normForSeconds(params.decay);
        releaseNorm = normForSeconds(params.release);
    }

    float normForSeconds(float seconds) const
    {
        const float l = std::log2(juce::jmax(1.0e-5f, seconds));

        // Fast maps a 32 s setting to 32 s; Slow maps the same knob
        // position into Surge's two-minute envelope range.
        return juce::jlimit(0.0f, 1.0f,
                            (l + 8.0f) / (slow ? 13.0f : 14.90689059561f));
    }

    SRProvider provider;
    sst::basic_blocks::modulators::ADSREnvelope<
        SRProvider, kBlockSize,
        sst::basic_blocks::modulators::TwoMinuteRange>
        env;
    juce::ADSR::Parameters params{};
    float attackNorm = 0.0f, decayNorm = 0.0f, releaseNorm = 0.0f;
    int attackShape = 1, decayShape = 1, releaseShape = 1;
    bool digital = true, slow = false, gate = false;
    float lastOutput = 0.0f, stageStart = 0.0f;
    int lastStage = 0;
};

class MacroSixAudioProcessor : public juce::AudioProcessor
{
public:
    MacroSixAudioProcessor();
    ~MacroSixAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "polyPlaits"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    void loadState(const juce::ValueTree& state);

    bool shouldSelectDefaultPreset() const noexcept
    {
        return defaultPresetLoaded && !hostStateRestored;
    }

    bool hasHostStateRestored() const noexcept { return hostStateRestored; }
    void clearDefaultPresetLoaded() noexcept { defaultPresetLoaded = false; }

    void killLatchedNotes() noexcept
    {
        latchKillRequested.store(true, std::memory_order_relaxed);
    }

    void beginPresetFadeOut() noexcept
    {
        presetFadeRequested.store(true, std::memory_order_relaxed);
    }

    void endPresetFadeOut() noexcept
    {
        presetFadeRequested.store(false, std::memory_order_relaxed);
    }

    int readScopeSamples(float* dest, int maxSamples) const;

    // Lets the scope end its greeting as soon as a note arrives, even if the
    // displayed (e.g. post-filter) signal is still silent.
    juce::uint32 getNoteOnCount() const noexcept
    {
        return noteOnCount.load(std::memory_order_relaxed);
    }

    // Current step of the built-in sequencer (for the running light).
    int getSeqStep() const noexcept { return seqIndex; }
    double getScopeSampleRate() const { return currentSampleRate; }
    double getScopeLfoSampleRate() const { return scopeLfoSampleRate.load(); }
    int getScopeLfoIndex() const { return scopeLfoIndex.load(); }
    void setScopeLfoIndex(int index) { scopeLfoIndex.store(juce::jlimit(1, 2, index)); }

    // Source currently stored in the scope buffer: 0 = PRE/POST, 1 = LFO1,
    // 2 = LFO2, -1 = nothing recorded yet (or history was just cleared).
    int getScopeRecordedSource() const
    {
        return scopeRecordedSource.load(std::memory_order_relaxed);
    }
    float getScopeFrequency() const
    {
        const auto* lfo = apvts.getRawParameterValue("scopeLfo");

        if (lfo != nullptr && lfo->load() > 0.5f)
            return scopeLfoIndex.load() == 2 ? scopeLfo2Rate.load()
                                             : scopeLfo1Rate.load();

        return scopeFrequency.load();
    }
    float consumeOutputPeak() { return outputPeak.exchange(0.0f, std::memory_order_acq_rel); }
    // Non-consuming peak read for additional meters (e.g. the master FX
    // overlay); the main meter keeps using consumeOutputPeak().
    float peekOutputPeak() const { return outputPeak.load(std::memory_order_relaxed); }

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    bool defaultPresetLoaded = false;
    bool hostStateRestored = false;

private:
    static constexpr int kMaxVoices = 24;
    static constexpr int kPlaitsBlock = 24;
    static constexpr int kPlaitsRamSize = 16384;
    static constexpr int kRingSize = 32768;

    // Plaits' tuning constants are based on the module's real 47.872 kHz
    // sample rate; render at that rate and resample to the host rate.
    static constexpr double kPlaitsSampleRate = 47872.34;

    static constexpr int kFilterDelayLength =
        sst::filters::utilities::MAX_FB_COMB + sst::filters::utilities::SincTable::FIRipol_N;

    struct DividedLfoState
    {
        double phase = 0.0;
        float randomValue = 0.0f;
        float randomPrevious = 0.0f;
        float randomTarget = 0.0f;
    };

    // Advances one rate-divided copy of an LFO and returns its current value.
    static float advanceDividedLfo(DividedLfoState& state, double phaseInc,
                                   float rateScale, int numSamples, int shape,
                                   bool sampleHold, bool smoothRandom,
                                   float curve, float rounding,
                                   juce::Random& random);

    struct Voice
    {
        plaits::Voice osc;
        stmlib::BufferAllocator allocator;
        alignas(16) char plaitsRam[kPlaitsRamSize]{};
        plaits::Voice::Frame frames[kPlaitsBlock]{};

        SurgeVoiceEnvelope env;
        SurgeVoiceEnvelope filterEnv;
        SurgeVoiceEnvelope auxEnv;

        sst::filters::FilterCoefficientMaker<> coeffMaker;
        sst::filters::QuadFilterUnitState filterState{};
        float delayBufferData[4][kFilterDelayLength]{};

        bool active = false;
        int note = -1;
        float velocity = 0.0f;

        // Voice stealing: fade the old note out briefly, then restart the
        // envelope from zero so the new note always gets its full attack.
        bool stealing = false;
        float stealFadeGain = 1.0f;
        float stealFadeDelta = 0.0f;
        int pendingNote = -1;
        float pendingVelocity = 0.0f;
        // Position of this voice inside its unison stack: -1 … +1. 0 for a
        // single voice, so detune and unison pan stay neutral without unison.
        float unisonPos = 0.0f;
        float pendingUnisonPos = 0.0f;
        // 1/sqrt(unison) so a stack keeps roughly the level of one voice.
        float unisonGain = 1.0f;
        float pendingUnisonGain = 1.0f;
        bool filterNeedsCoeffs = false;
        float noteFadeGain = 1.0f;
        float noteFadeDelta = 0.0f;
        int shape = -1;

        // Current Plaits engine parameters and gate state for this voice.
        float harmonicsValue = 0.5f;
        float timbreValue = 0.5f;
        float morphValue = 0.5f;
        float plaitsNote = 60.0f;
        float plaitsPitchOffset = 0.0f;
        bool plaitsGate = false;
        int plaitsRetriggerBlocks = 0;

        double lfoPhase = 0.0;
        double lfoPhaseInc = 0.0;
        float lfoFadeGain = 0.0f;
        float lfoDelayRemaining = 0.0f;
        float lfoOutGain = 1.0f;
        bool lfoFadingOut = false;
        float lfoRandomValue = 0.0f;
        float lfoRandomPrevious = 0.0f;
        float lfoRandomTarget = 0.0f;
        float random1Value = 0.0f;
        float lfoFadeInc = 0.0f;

        double lfo2Phase = 0.0;
        double lfo2PhaseInc = 0.0;
        float lfo2FadeGain = 0.0f;
        float lfo2DelayRemaining = 0.0f;
        float lfo2OutGain = 1.0f;
        bool lfo2FadingOut = false;
        float lfo2RandomValue = 0.0f;
        float lfo2RandomPrevious = 0.0f;
        float lfo2RandomTarget = 0.0f;
        float lfo2FadeInc = 0.0f;

        // Half/quarter-rate copies of LFO1/LFO2 for the extended mod sources.
        DividedLfoState lfoDiv2;
        DividedLfoState lfoDiv4;
        DividedLfoState lfo2Div2;
        DividedLfoState lfo2Div4;

        float panMod = 0.0f;
        float ampGain = 1.0f;

        // Depth of the modulation sources themselves (0..2, 1 = normal).
        float lfoStrength = 1.0f;
        float lfo2Strength = 1.0f;
        float envAStrength = 1.0f;
        float envFStrength = 1.0f;
        float envXStrength = 1.0f;

        // Rate scaling from the LFO1Ramp / LFO2Ramp destinations.
        float lfoRateScale = 1.0f;
        float lfo2RateScale = 1.0f;
        float lfoRoundMod = 0.0f;
        float lfo2RoundMod = 0.0f;

        // Portamento: current pitch in semitones and its ramp to the target.
        float glideNote = 60.0f;
        float glideTarget = 60.0f;
        float glideStep = 0.0f;
        float glideTimeScale = 1.0f;
        bool triggerModActive = true;
        int triggerModLockout = 0;
        bool plaitsModTriggerPending = false;

        uint32_t noiseRng = 0x9e3779b9u;
        float pink0 = 0.0f;
        float pink1 = 0.0f;
        float pink2 = 0.0f;
                    int noiseSign = 0;
        float noiseModValue = 0.0f;

        double ratio = 2.0;
        std::array<float, kRingSize> ring{};
        int writeIndex = 0;
        int readIndex = 0;
        double frac = 0.0;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> velocitySmooth;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> filterNoteSmooth;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lfoAmpSmooth;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lfo2AmpSmooth;
        bool filterSmoothInitialized = false;

        Voice()
        {
            allocator.Init(plaitsRam, sizeof(plaitsRam));
            osc.Init(&allocator);
        }
    };

    std::array<Voice, kMaxVoices> voices;
    int nextVoice = 0;
    int lastVoiceCount = 12;

    sst::filters::QuadFilterUnitState paraFilterState{};
    float paraDelayBufferData[4][kFilterDelayLength]{};
    int lastFilterMode = 0;
    bool paraFilterReady = false;

    std::array<bool, 128> keyHeld{};
    std::array<bool, 128> noteSustained{};
    std::array<bool, 128> latchHeld{};
    std::array<bool, 128> latchedNotes{};
    bool latchWasEnabled = false;
    bool lastKillParameter = false;
    std::atomic<bool> latchKillRequested{ false };
    bool sustainPedal = false;
    double currentSampleRate = 48000.0;
    int lastFilterType = -1;

    float lastAmpAttack = -1.0f, lastAmpDecay = -1.0f;
    float lastAmpSustain = -1.0f, lastAmpRelease = -1.0f;
    float lastFilterAttack = -1.0f, lastFilterDecay = -1.0f;
    float lastFilterSustain = -1.0f, lastFilterRelease = -1.0f;
    float lastAuxAttack = -1.0f, lastAuxDecay = -1.0f;
    float lastAuxSustain = -1.0f, lastAuxRelease = -1.0f;

    double globalLfoPhase = 0.0;
    float globalLfoRandom = 0.0f;
    float globalLfoRandomPrevious = 0.0f;
    float globalLfoRandomTarget = 0.0f;
    float globalLfoFadeGain = 0.0f;
    float globalLfoDelayRemaining = 0.0f;
    float globalLfoOutGain = 1.0f;
    bool globalLfoFadingOut = false;
    float globalLfoRateScale = 1.0f;
    float globalLfoRoundMod = 0.0f;

    double globalLfo2Phase = 0.0;
    float globalLfo2Random = 0.0f;
    float globalLfo2RandomPrevious = 0.0f;
    float globalLfo2RandomTarget = 0.0f;
    float globalLfo2FadeGain = 0.0f;
    float globalLfo2DelayRemaining = 0.0f;
    float globalLfo2OutGain = 1.0f;
    bool globalLfo2FadingOut = false;
    float globalLfo2RateScale = 1.0f;
    float globalLfo2RoundMod = 0.0f;

    DividedLfoState globalLfoDiv2;
    DividedLfoState globalLfoDiv4;
    DividedLfoState globalLfo2Div2;
    DividedLfoState globalLfo2Div4;

    // Tape modulation. The tape stage runs on the master bus, not per voice,
    // so the per-voice mod matrix values are aggregated here once per block
    // (from the most recent voice, like the mono LFO rate) and forwarded to
    // MasterFxChain.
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

    float modWheel = 0.0f;
    float aftertouch = 0.0f;

    static constexpr int kScopeBufferSize = 32768;
    std::atomic<juce::uint32> noteOnCount{0};
    std::array<float, kScopeBufferSize> scopeBuffer{};
    std::atomic<int> scopeWritePos{0};
    // Number of samples written since the last source switch. The scope must
    // not show data from a different source (or from before the switch).
    std::atomic<int> scopeValidSamples{0};
    std::atomic<int> scopeRecordedSource{-1};
    std::atomic<int> scopeVoice{-1};
    std::atomic<float> scopeFrequency{261.63f};
    std::atomic<float> scopeLfo1Rate{1.0f};
    std::atomic<float> scopeLfo2Rate{1.0f};
    std::atomic<double> scopeLfoSampleRate{48000.0};
    std::atomic<int> scopeLfoIndex{1};
    std::atomic<float> outputPeak{0.0f};

    juce::Random random;
    // Separate stream for the rate-divided LFO copies so their extra random
    // draws never alter the existing noise/S&H sequences.
    juce::Random dividedLfoRandom;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driveGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> presetFadeSmooth;

    // Filter type/compensation switches fade the output out, apply the new
    // topology, reset the states and fade back in (prevents the ladder click).
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> filterSwitchSmooth;
    int activeFilterType = -1;
    int activeFilterSubtype = -1;
    bool filterSwitchPending = false;

    // Amp -> IR -> compressor -> tape, inserted after the voice mix. The
    // master volume ("gain") is applied separately after this chain.
    MasterFxChain masterFx;

    std::atomic<bool> presetFadeRequested{ false };
    bool presetFadeOutActive = false;
    int presetFadeOutAgeSamples = 0;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void startNote(int midiNote, float velocity);
    void stopNote(int midiNote);
    void releaseVoicesForNote(int midiNote);
    void releaseSustainedNotes();
    void startVoiceNow(Voice& v, int midiNote, float velocity, bool fadeIn = false,
                       int fillSamples = 0, float unisonPos = 0.0f,
                       int glideFromNote = -1, float unisonGain = 1.0f);
    void renderPlaitsBlock(Voice& v);
    int availableSamples(const Voice& v) const;
    float readResampled(Voice& v);
    void resetFilter(Voice& v);
    void resetParaphonicFilter();
    void startGlide(Voice& v, int midiNote, int fromNote = -1);
    int lastGlideNote = 60;
    bool legatoGlideAvailable = false;

    // Buchla-style step sequencer (lives behind AMP ENV).
    float seqPhase = 0.0f;
    int seqIndex = 0;
    float seqValue = 0.0f;
    float seqRangeOffset = 0.0f;
    float glideTimeScale = 1.0f;

    // SEQ T: the sequencer sends notes of its own. The last played key is the
    // root, so the sequence transposes while playing.
    int seqRootNote = 60;
    int seqNote = -1;
    bool seqNoteActive = false;
    bool seqNoteModeActive = false;
    bool seqPendingNoteValid = false;
    int seqPendingNote = 60;
    bool lastTransportPlaying = false;

    // Scope ring buffer (audio thread only). Each write counts towards the
    // valid history, so switching the displayed source can hide old contents.
    void pushScopeSample(float value)
    {
        const int pos = scopeWritePos.load(std::memory_order_relaxed);
        scopeBuffer[(size_t)pos] = value;
        scopeWritePos.store((pos + 1) % kScopeBufferSize,
                            std::memory_order_release);

        const int valid = scopeValidSamples.load(std::memory_order_relaxed);

        if (valid < kScopeBufferSize)
            scopeValidSamples.store(valid + 1, std::memory_order_release);
    }

    void resetScopeHistory()
    {
        scopeWritePos.store(0, std::memory_order_release);
        scopeValidSamples.store(0, std::memory_order_release);
    }
};
