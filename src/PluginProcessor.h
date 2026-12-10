#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include <sst/filters.h>
#include <sst/basic-blocks/modulators/ADSREnvelope.h>

#include "plaits/dsp/voice.h"
#include "stmlib/utils/buffer_allocator.h"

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

    SurgeVoiceEnvelope() : env(&provider) {}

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

    void setDigital(bool shouldBeDigital) { digital = shouldBeDigital; }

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
        env.immediatelySilence();
    }

    void noteOn()
    {
        gate = true;
        env.attackFrom(0.0f, attackNorm, attackShape, digital);
    }

    void noteOnFromCurrent()
    {
        gate = true;
        env.attackFrom(env.output, attackNorm, attackShape, digital);
    }

    void noteOff() { gate = false; }

    float getNextSample()
    {
        env.process(attackNorm, decayNorm, params.sustain, releaseNorm,
                    attackShape, decayShape, releaseShape, gate);
        return env.output;
    }

    bool isActive() const
    {
        return env.stage != env.s_complete && env.stage != env.s_eoc;
    }

    float currentLevel() const noexcept { return env.output; }

private:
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
    float getScopeFrequency() const { return scopeFrequency.load(); }
    float consumeOutputPeak() { return outputPeak.exchange(0.0f, std::memory_order_acq_rel); }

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

    struct Voice
    {
        plaits::Voice osc;
        stmlib::BufferAllocator allocator;
        alignas(16) char plaitsRam[kPlaitsRamSize]{};
        plaits::Voice::Frame frames[kPlaitsBlock]{};

        SurgeVoiceEnvelope env;
        SurgeVoiceEnvelope filterEnv;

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
        float random1Value = 0.0f;
        float lfoFadeInc = 0.0f;

        double lfo2Phase = 0.0;
        double lfo2PhaseInc = 0.0;
        float lfo2FadeGain = 0.0f;
        float lfo2DelayRemaining = 0.0f;
        float lfo2OutGain = 1.0f;
        bool lfo2FadingOut = false;
        float lfo2RandomValue = 0.0f;
        float lfo2FadeInc = 0.0f;

        float panMod = 0.0f;
        float ampGain = 1.0f;

        // Depth of the modulation sources themselves (0..2, 1 = normal).
        float lfoStrength = 1.0f;
        float lfo2Strength = 1.0f;
        float envAStrength = 1.0f;
        float envFStrength = 1.0f;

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

    double globalLfoPhase = 0.0;
    float globalLfoRandom = 0.0f;
    float globalLfoFadeGain = 0.0f;
    float globalLfoDelayRemaining = 0.0f;
    float globalLfoOutGain = 1.0f;
    bool globalLfoFadingOut = false;

    double globalLfo2Phase = 0.0;
    float globalLfo2Random = 0.0f;
    float globalLfo2FadeGain = 0.0f;
    float globalLfo2DelayRemaining = 0.0f;
    float globalLfo2OutGain = 1.0f;
    bool globalLfo2FadingOut = false;

    float modWheel = 0.0f;
    float aftertouch = 0.0f;

    static constexpr int kScopeBufferSize = 32768;
    std::atomic<juce::uint32> noteOnCount{0};
    std::array<float, kScopeBufferSize> scopeBuffer{};
    std::atomic<int> scopeWritePos{0};
    std::atomic<int> scopeVoice{-1};
    std::atomic<float> scopeFrequency{261.63f};
    std::atomic<float> outputPeak{0.0f};

    juce::Random random;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driveGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> presetFadeSmooth;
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
    float seqRateScale = 1.0f;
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
};
