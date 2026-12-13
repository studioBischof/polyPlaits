#include "PluginProcessor.h"

#include "ParameterFormatting.h"
#include "PlaitsModelInfo.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <immintrin.h>
#include <vector>

namespace
{
constexpr const char* kModSourceIds[10] = {
    "mod1Source", "mod2Source", "mod3Source", "mod4Source", "mod5Source",
    "mod6Source", "mod7Source", "mod8Source", "mod9Source", "mod10Source" };
constexpr const char* kModDestIds[10] = {
    "mod1Dest", "mod2Dest", "mod3Dest", "mod4Dest", "mod5Dest",
    "mod6Dest", "mod7Dest", "mod8Dest", "mod9Dest", "mod10Dest" };
constexpr const char* kModAmountIds[10] = {
    "mod1Amount", "mod2Amount", "mod3Amount", "mod4Amount", "mod5Amount",
    "mod6Amount", "mod7Amount", "mod8Amount", "mod9Amount", "mod10Amount" };
constexpr const char* kModEnabledIds[10] = {
    "mod1Enabled", "mod2Enabled", "mod3Enabled", "mod4Enabled", "mod5Enabled",
    "mod6Enabled", "mod7Enabled", "mod8Enabled", "mod9Enabled", "mod10Enabled" };

// Stable destination ids for "this slot's amount" targets.
constexpr int kModAmountDestFirst = 26;
constexpr int kModAmountDestLast = kModAmountDestFirst + 9;
// Master FX tape destination ids (appended after the existing list).
constexpr int kModTapeDestFirst = 36;
constexpr int kModTapeDestLast = kModTapeDestFirst + 10;

// The OB-Xd 2-pole bandpass returns 0.5 * y1 while lowpass/highpass return
// unity. Compensate its passband level so it matches the other topologies and
// Drive does not have to be maxed out. +6 dB = 2.0.
constexpr float kBandpassMakeup = 2.0f;

// Poly voices are panned with an equal-power law, so a centred voice puts
// 0.707 into each channel. Paraphonic is mono; use the same centre gain so
// switching modes does not jump +3 dB.
constexpr float kMonoPanGain = 0.70710678f;

struct ModEntry
{
    const char* name;
    int id;
    // Optional key for the alphabetical order. Lets the UI show a renamed
    // "Section/Name" label while the existing order (and therefore every
    // stored choice index) stays unchanged.
    const char* sortName = nullptr;
};

inline juce::String modSortName(const ModEntry& entry)
{
    return entry.sortName != nullptr ? juce::String(entry.sortName)
                                     : juce::String(entry.name);
}

constexpr int kModSourceCount = 16;
// Existing destinations keep their ids/indices; the tape targets are appended
// so old presets load unchanged.
constexpr int kModDestCount = 44;

// Case-insensitive comparison that compares digit runs numerically, so
// MOD2Am sorts before MOD10Am.
int compareNamesNatural(const juce::String& a, const juce::String& b)
{
    int i = 0;
    int j = 0;

    while (i < a.length() && j < b.length())
    {
        const auto ca = a[i];
        const auto cb = b[j];

        if (juce::CharacterFunctions::isDigit(ca)
            && juce::CharacterFunctions::isDigit(cb))
        {
            int ia = i;
            int jb = j;

            while (ia < a.length()
                   && juce::CharacterFunctions::isDigit(a[ia]))
                ++ia;

            while (jb < b.length()
                   && juce::CharacterFunctions::isDigit(b[jb]))
                ++jb;

            const auto na = a.substring(i, ia).getLargeIntValue();
            const auto nb = b.substring(j, jb).getLargeIntValue();

            if (na != nb)
                return na < nb ? -1 : 1;

            i = ia;
            j = jb;
        }
        else
        {
            const auto la = juce::CharacterFunctions::toLowerCase(ca);
            const auto lb = juce::CharacterFunctions::toLowerCase(cb);

            if (la != lb)
                return la < lb ? -1 : 1;

            ++i;
            ++j;
        }
    }

    if (i < a.length())
        return 1;

    if (j < b.length())
        return -1;

    return 0;
}

// Names are sorted at startup; the ids stay stable so the DSP switches do not
// depend on the visible order. The legacy plain names are used as sort keys so
// the existing choice indices do not move when the labels gain a section
// prefix. New entries are appended at the end.
const std::vector<ModEntry>& sortedModSources()
{
    static const auto entries = []
    {
        std::vector<ModEntry> e{
            { "None", 0 }, { "Ctrl/AT", 1, "AT" },
            { "Env/ENV Amp", 2, "ENV A" }, { "Env/ENV Filter", 3, "ENV F" },
            { "LFO/LFO1", 4, "LFO1" }, { "Ctrl/MODW", 5, "MODW" },
            { "Rand/RAND", 6, "RAND" }, { "Seq/SEQ", 7, "SEQ" },
            { "Seq/SEQ T", 8, "SEQ T" }, { "Ctrl/VEL", 9, "VEL" },
            { "LFO/LFO2", 10, "LFO2" }, { "Env/ENV AUX", 11, "ENV AUX" },
            // Appended at the end of the choice list so existing source
            // indices never shift; the popup groups them under "LFO".
            { "LFO/LFO1/2", 12, "Zz/LFO1/2" },
            { "LFO/LFO1/4", 13, "Zz/LFO1/4" },
            { "LFO/LFO2/2", 14, "Zz/LFO2/2" },
            { "LFO/LFO2/4", 15, "Zz/LFO2/4" }
        };

        std::sort(e.begin(), e.end(), [](const ModEntry& a, const ModEntry& b)
        {
            const bool aNone = modSortName(a).equalsIgnoreCase("None");
            const bool bNone = modSortName(b).equalsIgnoreCase("None");

            if (aNone != bNone)
                return aNone;

            return modSortName(a).compareIgnoreCase(modSortName(b)) < 0;
        });

        return e;
    }();

    return entries;
}

const std::vector<ModEntry>& sortedModDests()
{
    static const auto entries = []
    {
        std::vector<ModEntry> e{
            { "None", 0 }, { "Level/Amp", 1, "Amp" },
            { "Filter/Cutoff", 2, "Cutoff" }, { "Env/ENV Amp", 3, "ENV A" },
            { "Env/ENV Filter", 4, "ENV F" }, { "Osc/Fine", 5, "Fine" },
            { "Osc/Harmonics", 6, "Harmonics" },
            { "Osc/Morph", 8, "Morph" }, { "Osc/Noise", 9, "Noise" },
            { "Seq/Notes", 10, "Notes" }, { "Level/Pan", 11, "Pan" },
            { "Seq/Pitch", 12, "Pitch" }, { "Seq/Range", 13, "Range" },
            { "Filter/Resonance", 15, "Resonance" }, { "Osc/Timbre", 16, "Timbre" },
            { "Seq/Time", 17, "Time" }, { "Osc/Trigger", 18, "Trigger" },
            { "Osc/Detune", 19, "Detune" }, { "Env/ENV AUX", 21, "ENV AUX" },
            { "LFO/LFO1Ramp", 22, "LFOR1" }, { "LFO/LFO2Ramp", 23, "LFOR2" },
            { "LFO/LFO1Shape", 24, "LFO1Shape" }, { "LFO/LFO2Shape", 25, "LFO2Shape" },
            { "Matrix/MOD1Am", 26, "MOD1Am" }, { "Matrix/MOD2Am", 27, "MOD2Am" },
            { "Matrix/MOD3Am", 28, "MOD3Am" }, { "Matrix/MOD4Am", 29, "MOD4Am" },
            { "Matrix/MOD5Am", 30, "MOD5Am" }, { "Matrix/MOD6Am", 31, "MOD6Am" },
            { "Matrix/MOD7Am", 32, "MOD7Am" }, { "Matrix/MOD8Am", 33, "MOD8Am" },
            { "Matrix/MOD9Am", 34, "MOD9Am" }, { "Matrix/MOD10Am", 35, "MOD10Am" },
            // Master FX tape targets. Appended at the end of the choice list so
            // every existing destination index keeps its meaning.
            { "Tape/Drive", 36, "Zz/Tape/Drive" },
            { "Tape/Sat", 37, "Zz/Tape/Sat" },
            { "Tape/Bias", 38, "Zz/Tape/Bias" },
            { "Tape/In", 39, "Zz/Tape/In" },
            { "Tape/Out", 40, "Zz/Tape/Out" },
            { "Tape/Wow Depth", 41, "Zz/Tape/Wow Depth" },
            { "Tape/Wow Rate", 42, "Zz/Tape/Wow Rate" },
            { "Tape/Wow Var", 43, "Zz/Tape/Wow Var" },
            { "Tape/Wow Drift", 44, "Zz/Tape/Wow Drift" },
            { "Tape/Flut Depth", 45, "Zz/Tape/Flut Depth" },
            { "Tape/Flut Rate", 46, "Zz/Tape/Flut Rate" }
        };

        std::sort(e.begin(), e.end(), [](const ModEntry& a, const ModEntry& b)
        {
            const bool aNone = modSortName(a).equalsIgnoreCase("None");
            const bool bNone = modSortName(b).equalsIgnoreCase("None");

            if (aNone != bNone)
                return aNone;

            return compareNamesNatural(modSortName(a), modSortName(b)) < 0;
        });

        return e;
    }();

    return entries;
}

juce::StringArray modSourceNames()
{
    juce::StringArray names;

    for (const auto& entry : sortedModSources())
        names.add(entry.name);

    return names;
}

juce::StringArray modDestNames()
{
    juce::StringArray names;

    for (const auto& entry : sortedModDests())
        names.add(entry.name);

    return names;
}

const std::array<int, kModSourceCount>& modSourceChoiceIds()
{
    static const auto ids = []
    {
        std::array<int, kModSourceCount> result{};

        for (int i = 0; i < kModSourceCount; ++i)
            result[(size_t)i] = sortedModSources()[(size_t)i].id;

        return result;
    }();

    return ids;
}

const std::array<int, kModDestCount>& modDestChoiceIds()
{
    static const auto ids = []
    {
        std::array<int, kModDestCount> result{};

        for (int i = 0; i < kModDestCount; ++i)
            result[(size_t)i] = sortedModDests()[(size_t)i].id;

        return result;
    }();

    return ids;
}

float nextNoiseSample(uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (float)(int32_t)state * (1.0f / 2147483648.0f);
}

float lfoShapeValue(int shape, double phase, float curve, float rounding)
{
    const auto p = (float)(phase - std::floor(phase));
    curve = juce::jlimit(-1.0f, 1.0f, curve);
    rounding = juce::jlimit(0.0f, 1.0f, rounding);

    // curve > 0 bends outward, curve < 0 bends inward, 0 is linear.
    const float exponent = std::pow(2.0f, -curve);

    auto shaped = [exponent](float x, bool rising)
    {
        x = juce::jlimit(0.0f, 1.0f, x);

        if (rising)
            return std::pow(x, exponent);

        return 1.0f - std::pow(1.0f - x, exponent);
    };

    switch (shape)
    {
    case 0:
        return std::sin(p * juce::MathConstants<float>::twoPi);
    case 1:
        return -1.0f + 2.0f * shaped(p, true);
    case 2:
        return 1.0f - 2.0f * shaped(p, false);
    case 3:
    {
        if (rounding <= 0.0001f)
            return p < 0.5f ? 1.0f : -1.0f;

        // Smooth the edges symmetrically; at maximum the pulse becomes a
        // rounded trapezoid instead of a hard square.
        const float edge = rounding * 0.2f;

        auto smooth = [](float t)
        {
            t = juce::jlimit(0.0f, 1.0f, t);
            return t * t * (3.0f - 2.0f * t);
        };

        if (p < edge)
            return -1.0f + 2.0f * smooth((p + edge) / (2.0f * edge));

        if (p < 0.5f - edge)
            return 1.0f;

        if (p < 0.5f + edge)
            return 1.0f - 2.0f * smooth((p - (0.5f - edge)) / (2.0f * edge));

        if (p < 1.0f - edge)
            return -1.0f;

        return -1.0f + 2.0f * smooth((p - (1.0f - edge)) / (2.0f * edge));
    }
    case 4:
        return p < 0.5f ? -1.0f + 2.0f * shaped(p * 2.0f, true)
                        : 1.0f - 2.0f * shaped((p - 0.5f) * 2.0f, false);
    default:
        return 0.0f;
    }
}

// S&H rounds the corner at each new random value over the first part of the
// cycle; zero keeps the hard step.
float sampleHoldValue(float current, float previous, double phase, float rounding)
{
    const float amount = juce::jlimit(0.0f, 1.0f, rounding);

    if (amount <= 0.0001f)
        return current;

    const float p = (float)(phase - std::floor(phase));
    const float width = amount * 0.5f;

    if (width <= 0.0f || p >= width)
        return current;

    const float t = juce::jlimit(0.0f, 1.0f, p / width);
    const float smooth = t * t * (3.0f - 2.0f * t);
    return previous + (current - previous) * smooth;
}
} // namespace

float MacroSixAudioProcessor::advanceDividedLfo(
    DividedLfoState& state, double phaseInc, float rateScale, int numSamples,
    int shape, bool sampleHold, bool smoothRandom, float curve, float rounding,
    juce::Random& random)
{
    float value = 0.0f;

    if (sampleHold)
        value = sampleHoldValue(state.randomValue, state.randomPrevious,
                                state.phase, rounding);
    else if (smoothRandom)
        value = state.randomValue
                + (state.randomTarget - state.randomValue) * (float)state.phase;
    else
        value = lfoShapeValue(shape, state.phase, curve, rounding);

    state.phase += phaseInc * (double)rateScale * (double)numSamples;

    if (state.phase >= 1.0)
    {
        state.phase -= std::floor(state.phase);

        if (sampleHold)
        {
            state.randomPrevious = state.randomValue;
            state.randomValue = random.nextFloat() * 2.0f - 1.0f;
        }
        else if (smoothRandom)
        {
            state.randomValue = state.randomTarget;
            state.randomTarget = random.nextFloat() * 2.0f - 1.0f;
        }
    }

    return value;
}

MacroSixAudioProcessor::MacroSixAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undoManager, "PARAMETERS", createParameterLayout()),
      masterFx(apvts)
{
    gainSmooth.setCurrentAndTargetValue(0.0f);

    const auto initFile =
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("polyPlaits")
            .getChildFile("Presets")
            .getChildFile("Init.xml");

    if (initFile.existsAsFile())
    {
        if (auto xml = juce::XmlDocument::parse(initFile))
        {
            auto initState = juce::ValueTree::fromXml(*xml);
            // The theme belongs to the plugin state, not to presets.
            initState.removeProperty("theme", nullptr);
            loadState(initState);
            defaultPresetLoaded = true;
        }
    }

    // Written into new states and presets so old destination indices are only
    // remapped once. The section labels were added without moving any existing
    // choice index, so the value only marks the new slot count.
    apvts.state.setProperty("modMatrixOrder", 14, nullptr);
    apvts.state.setProperty("levelPercentOrder", 2, nullptr);
    apvts.state.setProperty("lfoDivisionOrder", 2, nullptr);
}

static const juce::StringArray& plaitsModelNames()
{
    static const juce::StringArray names = []
    {
        juce::StringArray result;
        for (const auto& info : plaitsModelInfo())
            result.add(info.name);
        return result;
    }();

    return names;
}

juce::AudioProcessorValueTreeState::ParameterLayout MacroSixAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Surge's envelope times are logarithmic: 2^-8 … 2^5 seconds (≈3.9 ms … 32 s).
    auto envTimeRange = []()
    {
        using Range = juce::NormalisableRange<float>;
        Range::ValueRemapFunction from0to1 = [](float, float, float p)
        { return std::exp2(-8.0f + p * 13.0f); };
        Range::ValueRemapFunction to0to1 = [](float, float, float seconds)
        { return (std::log2(juce::jmax(1.0e-6f, seconds)) + 8.0f) / 13.0f; };
        return Range(1.0f / 256.0f, 32.0f, from0to1, to0to1);
    }();

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"shape", 1}, "Model", plaitsModelNames(), 0));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"harmonics", 1}, "Harmonics",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"timbre", 1}, "Timbre",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"morph", 1}, "Morph",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"noise", 1}, "Noise",
        juce::NormalisableRange<float>(-0.5f, 0.5f, 0.001f, 2.0f, true),
        0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"tuning", 1}, "Tuning",
        juce::NormalisableRange<float>(-2.0f, 2.0f, 1.0f / 12.0f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"fineTuning", 1}, "Fine Tuning",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));

    auto cutoffRange = juce::NormalisableRange<float>(20.0f, 20000.0f, 0.0f);
    cutoffRange.setSkewForCentre(1000.0f);
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"cutoff", 1}, "Cutoff", cutoffRange, 70.1f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"resonance", 1}, "Resonance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.425f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filterSubtype", 1}, "Saturation",
        juce::StringArray{"No", "Mild", "Moderate", "Heavy", "Extreme"}, 2));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"drive", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filterType", 1}, "Filter Type",
        juce::StringArray{"LP K35", "LP Vintage Ladder (+CPU)",
                          "LP OB-Xd 12 dB", "LP OB-Xd 24 dB",
                          "LP Diode Ladder", "HP K35",
                          "HP OB-Xd 12 dB", "BP OB-Xd 12 dB",
                          "N OB-Xd 12 dB"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filterMode", 1}, "Filter Mode",
        juce::StringArray{"Poly", "Paraphonic"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"obxd2Subtype", 1}, "OB-Xd 12 dB Type",
        juce::StringArray{"Standard", "Pushed"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"obxd4Subtype", 1}, "OB-Xd 24 dB Slope",
        juce::StringArray{"6 dB", "12 dB", "18 dB", "24 dB",
                          "24 dB Legacy"}, 3));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"ladderSubtype", 1}, "Compensation",
        juce::StringArray{"Type 1 Compensated", "Type 2 Compensated",
                          "Type 3 Compensated", "Type 1", "Type 2", "Type 3"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"diodeSubtype", 1}, "Diode Ladder Slope",
        juce::StringArray{"6 dB", "12 dB", "18 dB", "24 dB"}, 3));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"keytrack", 1}, "Keytrack",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 1.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"filterEnvAmount", 1}, "Filter EG Amount",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.5f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"velocityToCutoff", 1}, "Velocity to Cutoff",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.27f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"velocityToAmp", 1}, "Velocity to Amp",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 1.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"filterAttack", 1}, "Filter Attack",
        envTimeRange, 0.004f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"filterDecay", 1}, "Filter Decay",
        envTimeRange, 0.428f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"filterSustain", 1}, "Filter Sustain",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.7f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"filterRelease", 1}, "Filter Release",
        envTimeRange, 0.204f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"ampAttack", 1}, "Amp Attack",
        envTimeRange, 0.180f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"ampDecay", 1}, "Amp Decay",
        envTimeRange, 0.076f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"ampSustain", 1}, "Amp Sustain",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 26.8f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"ampRelease", 1}, "Amp Release",
        envTimeRange, 0.746f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"auxAttack", 1}, "Aux Attack",
        envTimeRange, 0.004f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"auxDecay", 1}, "Aux Decay",
        envTimeRange, 0.428f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"auxSustain", 1}, "Aux Sustain",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.7f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"auxRelease", 1}, "Aux Release",
        envTimeRange, 0.204f));

    // Per-stage envelope curves, like Surge's EG shape switches.
    // Index 0 = linear (default), 1 = curve up, 2 = curve down.
    const juce::StringArray envCurveChoices{ "Linear", "Curve Up", "Curve Down" };
    auto addEnvCurve = [&layout, &envCurveChoices](const juce::String& id,
                                                  const juce::String& name)
    {
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{ id, 1 }, name, envCurveChoices, 0));
    };

    addEnvCurve("filterAttackCurve", "Filter Attack Curve");
    addEnvCurve("filterDecayCurve", "Filter Decay Curve");
    addEnvCurve("filterReleaseCurve", "Filter Release Curve");
    addEnvCurve("ampAttackCurve", "Amp Attack Curve");
    addEnvCurve("ampDecayCurve", "Amp Decay Curve");
    addEnvCurve("ampReleaseCurve", "Amp Release Curve");
    addEnvCurve("auxAttackCurve", "Aux Attack Curve");
    addEnvCurve("auxDecayCurve", "Aux Decay Curve");
    addEnvCurve("auxReleaseCurve", "Aux Release Curve");

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfoShape", 1}, "LFO Shape",
        juce::StringArray{"Sine", "Saw up", "Saw down", "Pulse", "Triangle",
                          "S&H", "Random Smooth"}, 0));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoCurve", 1}, "LFO Curve",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoRound", 1}, "LFO Shape Rounding",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfoMode", 1}, "LFO Mode",
        juce::StringArray{"Poly", "Mono"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"latch", 1}, "Latch", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"latchKill", 1}, "Kill Latch", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"scopePost", 1}, "Scope Post Filter", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"scopeLfo", 1}, "Scope LFO", false));

    auto lfoRateRange = juce::NormalisableRange<float>(0.01f, 50.0f, 0.001f);
    lfoRateRange.setSkewForCentre(1.0f);
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoRate", 1}, "LFO Rate", lfoRateRange, 0.42f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfoSync", 1}, "LFO Sync",
        juce::StringArray{"Free", "Sync"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfoFree", 1}, "LFO Free Running", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfoDivision", 1}, "LFO Rate Division",
        juce::StringArray{"128/1", "64/1", "32/1", "16/1", "8/1", "4/1",
                          "2/1", "1/1", "1/2", "1/4", "1/8", "1/16",
                          "1/32", "1/64", "1/128"}, 9));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoDelay", 1}, "LFO Delay",
        juce::NormalisableRange<float>(0.0f, 7.5f, 0.01f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoFade", 1}, "LFO Fade In",
        juce::NormalisableRange<float>(0.0f, 7.5f, 0.01f), 0.5f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoFadeOut", 1}, "LFO Fade Out",
        juce::NormalisableRange<float>(0.0f, 7.5f, 0.01f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoAmount", 1}, "LFO > Cutoff",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfoToAmp", 1}, "LFO to Amp",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2Shape", 1}, "LFO2 Shape",
        juce::StringArray{"Sine", "Saw up", "Saw down", "Pulse", "Triangle",
                          "S&H", "Random Smooth"}, 0));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2Curve", 1}, "LFO2 Curve",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2Round", 1}, "LFO2 Shape Rounding",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2Mode", 1}, "LFO2 Mode",
        juce::StringArray{"Poly", "Mono"}, 0));

    auto lfo2RateRange = juce::NormalisableRange<float>(0.01f, 50.0f, 0.001f);
    lfo2RateRange.setSkewForCentre(1.0f);
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2Rate", 1}, "LFO2 Rate", lfo2RateRange, 0.42f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2Sync", 1}, "LFO2 Sync",
        juce::StringArray{"Free", "Sync"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfo2Free", 1}, "LFO2 Free Running", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2Division", 1}, "LFO2 Rate Division",
        juce::StringArray{"128/1", "64/1", "32/1", "16/1", "8/1", "4/1",
                          "2/1", "1/1", "1/2", "1/4", "1/8", "1/16",
                          "1/32", "1/64", "1/128"}, 9));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2Delay", 1}, "LFO2 Delay",
        juce::NormalisableRange<float>(0.0f, 7.5f, 0.01f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2Fade", 1}, "LFO2 Fade In",
        juce::NormalisableRange<float>(0.0f, 7.5f, 0.01f), 0.5f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2FadeOut", 1}, "LFO2 Fade Out",
        juce::NormalisableRange<float>(0.0f, 7.5f, 0.01f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2Amount", 1}, "LFO2 > Cutoff",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"lfo2ToAmp", 1}, "LFO2 to Amp",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"voiceCount", 1}, "Voices", 1, 24, 12));

    // Unison: every note claims this many voices. The effective value is
    // limited to the current voice count.
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"unison", 1}, "Unison", 1, 8, 1));

    // Total detune spread across the unison stack, in cents.
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"detune", 1}, "Detune",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"stealMode", 1}, "Voice Stealing",
        juce::StringArray{"Current", "Retrigger"}, 1));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"oscTrigger", 1}, "Oscillator Phase",
        juce::StringArray{"Free", "Retrigger"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"envMode", 1}, "Envelope Mode",
        juce::StringArray{"Analog Fast", "Digital Fast", "Analog Slow", "Digital Slow"}, 0));

    // The amp envelope has its own mode now; older states used one shared mode.
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"ampEnvMode", 1}, "Amp Envelope Mode",
        juce::StringArray{"Analog Fast", "Digital Fast", "Analog Slow", "Digital Slow"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"auxEnvMode", 1}, "Aux Envelope Mode",
        juce::StringArray{"Analog Fast", "Digital Fast", "Analog Slow", "Digital Slow"}, 0));

    // Short names, "None" first. New entries are appended so existing preset
    // indices stay valid. "ENV A" / "ENV F" match the destination list.
    const auto modSources = modSourceNames();
    const auto modDests = modDestNames();
    for (int m = 1; m <= 10; ++m)
    {
        const auto prefix = juce::String("mod") + juce::String(m);

        // Existing presets keep every slot active: the new parameter defaults
        // to on and older states simply contain no value for it.
        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{ prefix + "Enabled", 1 },
            "Mod " + juce::String(m) + " Enabled", true));

        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{ prefix + "Source", 1 },
            "Mod " + juce::String(m) + " Source", modSources, 0));

        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{ prefix + "Dest", 1 },
            "Mod " + juce::String(m) + " Dest", modDests, 0));

        layout.add(std::make_unique<polyparam::PolyFloatParameter>(
            juce::ParameterID{ prefix + "Amount", 1 },
            "Mod " + juce::String(m) + " Amount",
            juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));
    }

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"gain", 1}, "Master Volume",
        juce::NormalisableRange<float>(-60.0f, 12.0f, 0.1f), -6.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"spread", 1}, "Pan Spread",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // Amp: saturating input gain of the master effect chain. Replaces the old
    // global "pan" offset; the mod-matrix "Pan" destination still exists.
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"ampVolume", 1}, "Amp Volume",
        juce::NormalisableRange<float>(0.0f, 2.0f, 0.001f), 1.0f));

    // Master FX switches.
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"irEnabled", 1}, "IR Enabled", true));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"compEnabled", 1}, "Compressor Enabled", true));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"tapeEnabled", 1}, "Tape Enabled", true));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"masterFxEnabled", 1}, "Master FX", true));

    // IR. The mix is capped at 50 % wet so the useful range (against Bitwig's
    // un-normalised IR the plugin already reaches ~30 % wet at value 12) gets
    // the full knob travel. Defaults: 10 % mix, 15 ms pre-delay, 180 Hz low cut.
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"irMix", 1}, "IR Mix",
        juce::NormalisableRange<float>(0.0f, 50.0f, 0.5f), 10.0f));

    // IR wet-path shaping (pre-delay in ms, low cut in Hz).
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"irPreDelay", 1}, "IR Pre-Delay",
        juce::NormalisableRange<float>(0.0f, 50.0f, 0.5f), 15.0f));

    auto irLowCutRange = juce::NormalisableRange<float>(20.0f, 1000.0f, 0.0f);
    irLowCutRange.setSkewForCentre(150.0f);
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"irLowCut", 1}, "IR Low Cut", irLowCutRange, 53.0f));

    // Compressor (mid/side).
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compThrMid", 1}, "Comp Mid Threshold",
        juce::NormalisableRange<float>(-30.0f, 0.0f, 0.1f), -15.9f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compRatioMid", 1}, "Comp Mid Ratio",
        juce::NormalisableRange<float>(1.0f, 10.0f, 0.1f), 5.1f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compAttackMid", 1}, "Comp Mid Attack",
        juce::NormalisableRange<float>(1.0f, 100.0f, 0.1f), 20.8f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compReleaseMid", 1}, "Comp Mid Release",
        juce::NormalisableRange<float>(10.0f, 1000.0f, 1.0f), 601.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compThrSide", 1}, "Comp Side Threshold",
        juce::NormalisableRange<float>(-30.0f, 0.0f, 0.1f), -20.3f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compRatioSide", 1}, "Comp Side Ratio",
        juce::NormalisableRange<float>(1.0f, 10.0f, 0.1f), 3.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compAttackSide", 1}, "Comp Side Attack",
        juce::NormalisableRange<float>(1.0f, 100.0f, 0.1f), 15.8f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compReleaseSide", 1}, "Comp Side Release",
        juce::NormalisableRange<float>(10.0f, 1000.0f, 1.0f), 805.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compMakeupMid", 1}, "Comp Mid Makeup",
        juce::NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 1.1f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"compMakeupSide", 1}, "Comp Side Makeup",
        juce::NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 0.0f));

    // Tape.
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"tapeDrive", 1}, "Tape Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"tapeSaturation", 1}, "Tape Saturation",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"tapeBias", 1}, "Tape Bias",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"tapeInGain", 1}, "Tape Input Gain",
        juce::NormalisableRange<float>(-20.0f, 20.0f, 0.5f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"tapeOutGain", 1}, "Tape Output Gain",
        juce::NormalisableRange<float>(-5.0f, 35.0f, 0.5f), 15.0f));

    // Wow/flutter modulation (0 = off).
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"wowDepth", 1}, "Wow Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"wowRate", 1}, "Wow Rate",
        juce::NormalisableRange<float>(0.05f, 5.0f, 0.01f), 1.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"flutterDepth", 1}, "Flutter Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.3f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"flutterRate", 1}, "Flutter Rate",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.3f));

    // Wow/flutter tempo sync and wow character controls. The divisions use
    // the same slowest-to-fastest order as lfoDivision/seqDivision.
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"wowSync", 1}, "Wow Sync", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"wowDivision", 1}, "Wow Rate Division",
        juce::StringArray{"128/1", "64/1", "32/1", "16/1", "8/1", "4/1",
                          "2/1", "1/1", "1/2", "1/4", "1/8", "1/16",
                          "1/32", "1/64", "1/128"}, 9));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"wowVariance", 1}, "Wow Variance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"wowDrift", 1}, "Wow Drift",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"flutterSync", 1}, "Flutter Sync", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"flutterDivision", 1}, "Flutter Rate Division",
        juce::StringArray{"128/1", "64/1", "32/1", "16/1", "8/1", "4/1",
                          "2/1", "1/1", "1/2", "1/4", "1/8", "1/16",
                          "1/32", "1/64", "1/128"}, 10));

    // Tape speed of the loss filter (index 0 = bypassed).
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"tapeSpeed", 1}, "Tape Speed",
        juce::StringArray{"Off", "30 IPS", "15 IPS"}, 0));

    // Portamento.
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"glide", 1}, "Glide", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"glideAlways", 1}, "Glide Always", false));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"glideTime", 1}, "Glide Time",
        juce::NormalisableRange<float>(0.0f, 2.0f, 0.001f), 0.1f));

    // Buchla-style 5-step sequencer (shown behind AMP ENV).
    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"seqRate", 1}, "Sequencer Rate",
        juce::NormalisableRange<float>(0.1f, 50.0f, 0.01f, 0.4f), 2.0f));

    layout.add(std::make_unique<polyparam::PolyFloatParameter>(
        juce::ParameterID{"seqRange", 1}, "Sequencer Range",
        juce::NormalisableRange<float>(1.0f, 5.0f, 1.0f), 5.0f));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"seqSync", 1}, "Sequencer Sync", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"seqDivision", 1}, "Sequencer Division",
        juce::StringArray{"128/1", "64/1", "32/1", "16/1", "8/1", "4/1",
                          "2/1", "1/1", "1/2", "1/4", "1/8", "1/16",
                          "1/32", "1/64", "1/128"}, 9));

    for (int i = 1; i <= 5; ++i)
    {
        layout.add(std::make_unique<polyparam::PolyFloatParameter>(
            juce::ParameterID{"seqStep" + juce::String(i), 1},
            "Sequencer Step " + juce::String(i),
            juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f));

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{"seqStepOn" + juce::String(i), 1},
            "Sequencer Step " + juce::String(i) + " On", true));
    }


    return layout;
}

void MacroSixAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    gainSmooth.reset(sampleRate, 0.02);
    driveGainSmooth.reset(sampleRate, 0.02);
    driveGainSmooth.setCurrentAndTargetValue(1.0f);
    presetFadeSmooth.reset(sampleRate, 0.01);
    presetFadeSmooth.setCurrentAndTargetValue(1.0f);
    filterSwitchSmooth.reset(sampleRate, 0.004);
    filterSwitchSmooth.setCurrentAndTargetValue(1.0f);
    activeFilterType = -1;
    activeFilterSubtype = -1;
    filterSwitchPending = false;
    presetFadeOutActive = false;
    presetFadeOutAgeSamples = 0;
    resetScopeHistory();
    scopeRecordedSource.store(-1, std::memory_order_relaxed);

    // A free-running LFO must survive host prepare calls (transport start,
    // sample-rate change, re-activation). Only reset it when it follows notes.
    const bool freeLfo = apvts.getRawParameterValue("lfoFree")->load() > 0.5f;
    const bool freeLfo2 = apvts.getRawParameterValue("lfo2Free")->load() > 0.5f;

    if (!freeLfo)
    {
        globalLfoPhase = 0.0;
        globalLfoRandom = random.nextFloat() * 2.0f - 1.0f;
        globalLfoRandomPrevious = globalLfoRandom;
        globalLfoRandomTarget = random.nextFloat() * 2.0f - 1.0f;
        globalLfoFadeGain = 0.0f;
        globalLfoDelayRemaining = 0.0f;
        globalLfoOutGain = 1.0f;
        globalLfoFadingOut = false;
        globalLfoDiv2 = DividedLfoState{};
        globalLfoDiv4 = DividedLfoState{};
        globalLfoDiv2.randomValue = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        globalLfoDiv2.randomPrevious = globalLfoDiv2.randomValue;
        globalLfoDiv2.randomTarget = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        globalLfoDiv4.randomValue = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        globalLfoDiv4.randomPrevious = globalLfoDiv4.randomValue;
        globalLfoDiv4.randomTarget = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
    }

    if (!freeLfo2)
    {
        globalLfo2Phase = 0.0;
        globalLfo2Random = random.nextFloat() * 2.0f - 1.0f;
        globalLfo2RandomPrevious = globalLfo2Random;
        globalLfo2RandomTarget = random.nextFloat() * 2.0f - 1.0f;
        globalLfo2FadeGain = 0.0f;
        globalLfo2DelayRemaining = 0.0f;
        globalLfo2OutGain = 1.0f;
        globalLfo2FadingOut = false;
        globalLfo2Div2 = DividedLfoState{};
        globalLfo2Div4 = DividedLfoState{};
        globalLfo2Div2.randomValue = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        globalLfo2Div2.randomPrevious = globalLfo2Div2.randomValue;
        globalLfo2Div2.randomTarget = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        globalLfo2Div4.randomValue = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        globalLfo2Div4.randomPrevious = globalLfo2Div4.randomValue;
        globalLfo2Div4.randomTarget = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
    }
    modWheel = 0.0f;
    aftertouch = 0.0f;
    sustainPedal = false;
    keyHeld.fill(false);
    noteSustained.fill(false);
    latchHeld.fill(false);
    latchedNotes.fill(false);
    latchWasEnabled = false;
    lastKillParameter = false;
    latchKillRequested.store(false, std::memory_order_relaxed);
    outputPeak.store(0.0f, std::memory_order_relaxed);

    seqPhase = 0.0f;
    seqIndex = 0;
    seqValue = 0.5f;
    seqRootNote = 60;
    seqNote = -1;
    seqNoteActive = false;
    seqNoteModeActive = false;
    seqPendingNoteValid = false;
    seqPendingNote = 60;
    lastTransportPlaying = false;

    for (auto& v : voices)
    {
        v.active = false;
        v.note = -1;
        v.velocity = 0.0f;
        v.unisonPos = 0.0f;
        v.pendingUnisonPos = 0.0f;
        v.unisonGain = 1.0f;
        v.pendingUnisonGain = 1.0f;
        v.shape = -1;
        v.osc.Init(&v.allocator);
        v.harmonicsValue = 0.5f;
        v.timbreValue = 0.5f;
        v.morphValue = 0.5f;
        v.plaitsNote = 60.0f;
        v.plaitsPitchOffset = 0.0f;
        v.plaitsGate = false;
        v.plaitsRetriggerBlocks = 0;
        v.writeIndex = 0;
        v.readIndex = 0;
        v.frac = 0.0;
        v.ratio = kPlaitsSampleRate / currentSampleRate;
        v.lfoPhase = 0.0;
        v.lfoPhaseInc = 0.0;
        v.lfoFadeGain = 0.0f;
        v.lfoDelayRemaining = 0.0f;
        v.lfoOutGain = 1.0f;
        v.lfoFadingOut = false;
        v.lfoFadeInc = 0.0f;
        v.lfo2Phase = 0.0;
        v.lfo2PhaseInc = 0.0;
        v.lfo2FadeGain = 0.0f;
        v.lfo2DelayRemaining = 0.0f;
        v.lfo2OutGain = 1.0f;
        v.lfo2FadingOut = false;
        v.lfo2FadeInc = 0.0f;
        v.lfoDiv2.phase = 0.0;
        v.lfoDiv4.phase = 0.0;
        v.lfo2Div2.phase = 0.0;
        v.lfo2Div4.phase = 0.0;

        v.velocitySmooth.reset(sampleRate, 0.005);
        v.velocitySmooth.setCurrentAndTargetValue(0.0f);
        v.filterNoteSmooth.reset(sampleRate, 0.003);
        v.filterNoteSmooth.setCurrentAndTargetValue(0.0f);
        v.lfoAmpSmooth.reset(sampleRate, 0.005);
        v.lfoAmpSmooth.setCurrentAndTargetValue(0.0f);
        v.lfo2AmpSmooth.reset(sampleRate, 0.005);
        v.lfo2AmpSmooth.setCurrentAndTargetValue(0.0f);
        v.filterSmoothInitialized = false;

        v.env.setSampleRate(sampleRate);
        v.env.setParameters({ 0.180f, 0.076f, 0.268f, 0.746f });
        v.env.reset();

        v.filterEnv.setSampleRate(sampleRate);
        v.filterEnv.setParameters({ 0.004f, 0.428f, 0.307f, 0.204f });
        v.filterEnv.reset();

        v.auxEnv.setSampleRate(sampleRate);
        v.auxEnv.setParameters({ 0.004f, 0.428f, 0.307f, 0.204f });
        v.auxEnv.reset();

        v.coeffMaker.setSampleRateAndBlockSize((float)sampleRate, samplesPerBlock);
        resetFilter(v);
    }

    masterFx.prepare(sampleRate, samplesPerBlock);
    resetParaphonicFilter();
}

void MacroSixAudioProcessor::releaseResources() { masterFx.reset(); }

bool MacroSixAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;

    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MacroSixAudioProcessor::resetFilter(Voice& v)
{
    for (int i = 0; i < 4; ++i)
    {
        std::fill(v.delayBufferData[i], v.delayBufferData[i] + kFilterDelayLength, 0.0f);
        v.filterState.DB[i] = v.delayBufferData[i];
        v.filterState.active[i] = (int)0xFFFFFFFF;
        v.filterState.WP[i] = 0;
    }

    std::fill(v.filterState.R, &v.filterState.R[sst::filters::n_filter_registers],
              _mm_setzero_ps());
    std::fill(v.filterState.C, &v.filterState.C[sst::filters::n_cm_coeffs],
              _mm_setzero_ps());
    std::fill(v.filterState.dC, &v.filterState.dC[sst::filters::n_cm_coeffs],
              _mm_setzero_ps());

    v.filterState.sampleRate = (float)currentSampleRate;
    v.filterState.sampleRateInv = 1.0f / (float)currentSampleRate;

    v.coeffMaker.Reset();
}

void MacroSixAudioProcessor::resetParaphonicFilter()
{
    for (int i = 0; i < 4; ++i)
    {
        std::fill(paraDelayBufferData[i],
                  paraDelayBufferData[i] + kFilterDelayLength, 0.0f);
        paraFilterState.DB[i] = paraDelayBufferData[i];
        paraFilterState.active[i] = (int)0xFFFFFFFF;
        paraFilterState.WP[i] = 0;
    }

    std::fill(paraFilterState.R,
              &paraFilterState.R[sst::filters::n_filter_registers],
              _mm_setzero_ps());
    std::fill(paraFilterState.C,
              &paraFilterState.C[sst::filters::n_cm_coeffs],
              _mm_setzero_ps());
    std::fill(paraFilterState.dC,
              &paraFilterState.dC[sst::filters::n_cm_coeffs],
              _mm_setzero_ps());

    paraFilterState.sampleRate = (float)currentSampleRate;
    paraFilterState.sampleRateInv = 1.0f / (float)currentSampleRate;
    paraFilterReady = false;
}

void MacroSixAudioProcessor::startNote(int midiNote, float velocity)
{
    noteOnCount.fetch_add(1, std::memory_order_relaxed);

    // Remember whether a note is already sounding before this note touches a
    // voice; a stolen voice counts as legato too (mono glide).
    legatoGlideAvailable = false;

    for (auto& v : voices)
        if (v.active && v.env.isActive())
            legatoGlideAvailable = true;

    const int voiceCount =
        juce::jlimit(1, kMaxVoices, (int)apvts.getRawParameterValue("voiceCount")->load());
    const int unisonCount = juce::jlimit(
        1, voiceCount, (int)apvts.getRawParameterValue("unison")->load());
    const bool retriggerSteal =
        (int)apvts.getRawParameterValue("stealMode")->load() == 1;
    const bool freeRun =
        (int)apvts.getRawParameterValue("oscTrigger")->load() == 0;

    if (nextVoice >= voiceCount)
        nextVoice = 0;

    std::array<bool, kMaxVoices> taken{};
    std::array<int, kMaxVoices> selected{};
    int selectedCount = 0;

    auto takeVoice = [&](int voiceIndex)
    {
        taken[(size_t)voiceIndex] = true;
        selected[(size_t)selectedCount++] = voiceIndex;
    };

    // Reuse voices that already belong to this note instead of allocating a
    // second stack. Otherwise a repeated note-on leaves the old voices hanging.
    for (int i = 0; i < voiceCount && selectedCount < unisonCount; ++i)
        if (!taken[(size_t)i]
            && ((!voices[i].stealing && voices[i].active && voices[i].note == midiNote)
                || (voices[i].stealing && voices[i].pendingNote == midiNote)))
            takeVoice(i);

    // Then fill the stack from free voices in round-robin order.
    for (int i = 0; i < voiceCount && selectedCount < unisonCount; ++i)
    {
        const int candidate = (nextVoice + i) % voiceCount;

        if (!taken[(size_t)candidate]
            && (!voices[candidate].active || !voices[candidate].env.isActive()))
            takeVoice(candidate);
    }

    // No free voices: steal complete note groups, highest note first, so
    // unison stacks stay together.
    while (selectedCount < unisonCount)
    {
        int highestNote = -1;

        for (int i = 0; i < voiceCount; ++i)
            if (!taken[(size_t)i] && voices[i].active
                && voices[i].note > highestNote)
                highestNote = voices[i].note;

        if (highestNote < 0)
        {
            for (int i = 0; i < voiceCount && selectedCount < unisonCount; ++i)
            {
                const int candidate = (nextVoice + i) % voiceCount;

                if (!taken[(size_t)candidate])
                    takeVoice(candidate);
            }

            break;
        }

        for (int i = 0; i < voiceCount && selectedCount < unisonCount; ++i)
            if (!taken[(size_t)i] && voices[i].active
                && voices[i].note == highestNote)
                takeVoice(i);
    }

    if (selectedCount == 0)
        return;

    nextVoice = (selected[(size_t)(selectedCount - 1)] + 1) % voiceCount;

    const float stackGain = 1.0f / std::sqrt((float)selectedCount);

    if ((int)apvts.getRawParameterValue("lfoMode")->load() == 1
        && apvts.getRawParameterValue("lfoFree")->load() <= 0.5f)
    {
        // Mono LFO: restart delay and fade with every new note. Waiting for
        // all voices to fall silent would keep the shaper from working during
        // normal playing, because release tails overlap.
        globalLfoPhase = 0.0;
        globalLfoFadeGain = 0.0f;
        globalLfoDelayRemaining =
            apvts.getRawParameterValue("lfoDelay")->load();
        globalLfoOutGain = 1.0f;
        globalLfoFadingOut = false;
        globalLfoDiv2.phase = 0.0;
        globalLfoDiv4.phase = 0.0;
    }

    if ((int)apvts.getRawParameterValue("lfo2Mode")->load() == 1
        && apvts.getRawParameterValue("lfo2Free")->load() <= 0.5f)
    {
        globalLfo2Phase = 0.0;
        globalLfo2FadeGain = 0.0f;
        globalLfo2DelayRemaining =
            apvts.getRawParameterValue("lfo2Delay")->load();
        globalLfo2OutGain = 1.0f;
        globalLfo2FadingOut = false;
        globalLfo2Div2.phase = 0.0;
        globalLfo2Div4.phase = 0.0;
    }

    scopeVoice.store(selected[0]);
    scopeFrequency.store(440.0f * std::pow(2.0f, (midiNote - 69) / 12.0f));

    const int glideFromNote = lastGlideNote;

    for (int slot = 0; slot < selectedCount; ++slot)
    {
        auto& v = voices[(size_t)selected[(size_t)slot]];

        // Spread the stack symmetrically from -1 to +1. A single voice sits
        // exactly in the centre, so no detune or pan offset is applied.
        const float unisonPos =
            selectedCount > 1
                ? ((float)slot / (float)(selectedCount - 1)) * 2.0f - 1.0f
                : 0.0f;

        if (v.active && v.env.isActive())
        {
            // "Retrigger" fades the old note out briefly and starts the pending
            // note from zero, so the new attack is always audible.
            if (retriggerSteal)
            {
                if (!v.stealing)
                {
                    v.stealing = true;
                    v.stealFadeGain = 1.0f;
                    v.stealFadeDelta = 1.0f / (0.010f * (float)currentSampleRate);
                }

                v.pendingNote = midiNote;
                v.pendingVelocity = velocity;
                v.pendingUnisonPos = unisonPos;
                v.pendingUnisonGain = stackGain;
                continue;
            }

            // "Current" takes over the stolen voice at its current envelope level.
            v.stealing = false;
            v.stealFadeGain = 1.0f;
            v.pendingNote = -1;
            v.unisonPos = unisonPos;
            v.unisonGain = stackGain;
            v.note = midiNote;
            v.velocity = velocity;
            startGlide(v, midiNote, glideFromNote);
            v.velocitySmooth.setTargetValue(velocity);
            v.lfoOutGain = 1.0f;
            v.lfoFadingOut = false;
            v.lfoDelayRemaining =
                apvts.getRawParameterValue("lfoDelay")->load();
            v.lfo2OutGain = 1.0f;
            v.lfo2FadingOut = false;
            v.lfo2DelayRemaining =
                apvts.getRawParameterValue("lfo2Delay")->load();
            v.triggerModActive = true;
            v.triggerModLockout = 2;
            v.lfoRandomValue = random.nextFloat() * 2.0f - 1.0f;
            v.lfoRandomPrevious = v.lfoRandomValue;
            v.lfoRandomTarget = random.nextFloat() * 2.0f - 1.0f;
            v.lfo2RandomValue = random.nextFloat() * 2.0f - 1.0f;
            v.lfo2RandomPrevious = v.lfo2RandomValue;
            v.lfo2RandomTarget = random.nextFloat() * 2.0f - 1.0f;
            auto seedDivided = [this](DividedLfoState& state)
            {
                state.randomValue = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
                state.randomPrevious = state.randomValue;
                state.randomTarget = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
            };
            seedDivided(v.lfoDiv2);
            seedDivided(v.lfoDiv4);
            seedDivided(v.lfo2Div2);
            seedDivided(v.lfo2Div4);
            v.random1Value = random.nextFloat() * 2.0f - 1.0f;
            v.noiseRng = (uint32_t)random.nextInt() | 1u;
            v.pink0 = v.pink1 = v.pink2 = 0.0f;
            v.noiseSign = 0;
            v.plaitsModTriggerPending = false;

            v.harmonicsValue = juce::jlimit(
                0.0f, 1.0f,
                (apvts.getRawParameterValue("harmonics")->load() + 1.0f) * 0.5f);
            v.timbreValue = juce::jlimit(
                0.0f, 1.0f,
                (apvts.getRawParameterValue("timbre")->load() + 1.0f) * 0.5f);
            v.morphValue = juce::jlimit(
                0.0f, 1.0f,
                (apvts.getRawParameterValue("morph")->load() + 1.0f) * 0.5f);
            v.plaitsNote = (float)midiNote;
            v.plaitsPitchOffset = 0.0f;
            v.plaitsGate = true;

            if (!freeRun)
            {
                v.osc.Init(&v.allocator);
                v.plaitsRetriggerBlocks = 0;
            }
            else
            {
                // Flush the gate low for a few blocks so the Plaits voice sees a
                // fresh rising edge when the oscillator keeps running.
                v.plaitsRetriggerBlocks = 6;
            }

            v.env.noteOnFromCurrent();
            v.filterEnv.noteOnFromCurrent();
            v.auxEnv.noteOnFromCurrent();
            continue;
        }

        startVoiceNow(v, midiNote, velocity, false, 0, unisonPos, glideFromNote,
                      stackGain);
    }
}

void MacroSixAudioProcessor::startGlide(Voice& v, int midiNote, int fromNote)
{
    const bool glideOn = apvts.getRawParameterValue("glide")->load() > 0.5f;
    const bool always = apvts.getRawParameterValue("glideAlways")->load() > 0.5f;
    const float timeSec =
        apvts.getRawParameterValue("glideTime")->load() * glideTimeScale;

    const int glideStart = fromNote >= 0 ? fromNote : lastGlideNote;

    if (glideOn && timeSec > 0.0005f && (always || legatoGlideAvailable))
    {
        v.glideNote = (float)glideStart;
        v.glideTarget = (float)midiNote;
        v.glideStep = (v.glideTarget - v.glideNote)
                      / (timeSec * (float)juce::jmax(1.0, currentSampleRate));
    }
    else
    {
        v.glideNote = (float)midiNote;
        v.glideTarget = (float)midiNote;
        v.glideStep = 0.0f;
    }

    lastGlideNote = midiNote;
}

void MacroSixAudioProcessor::startVoiceNow(Voice& v, int midiNote, float velocity, bool fadeIn,
                                           int fillSamples, float unisonPos,
                                           int glideFromNote, float unisonGain)
{
    v.active = true;
    v.note = midiNote;
    v.velocity = velocity;
    v.unisonPos = unisonPos;
    v.unisonGain = unisonGain;
    startGlide(v, midiNote, glideFromNote);

    v.stealing = false;
    v.stealFadeGain = 1.0f;
    v.pendingNote = -1;
    v.noteFadeGain = fadeIn ? 0.0f : 1.0f;
    v.noteFadeDelta = 1.0f / (0.003f * (float)currentSampleRate);

    v.writeIndex = 0;
    v.readIndex = 0;
    v.frac = 0.0;
    v.lfoPhase = 0.0;
    v.lfoFadeGain = 0.0f;
    v.lfoDelayRemaining =
        apvts.getRawParameterValue("lfoDelay")->load();
    v.lfoOutGain = 1.0f;
    v.lfoFadingOut = false;
    v.lfo2Phase = 0.0;
    v.lfo2FadeGain = 0.0f;
    v.lfo2DelayRemaining =
        apvts.getRawParameterValue("lfo2Delay")->load();
    v.lfo2OutGain = 1.0f;
    v.lfo2FadingOut = false;
    v.lfoDiv2.phase = 0.0;
    v.lfoDiv4.phase = 0.0;
    v.lfo2Div2.phase = 0.0;
    v.lfo2Div4.phase = 0.0;
    v.triggerModActive = true;
    v.triggerModLockout = 2;
    v.lfoRandomValue = random.nextFloat() * 2.0f - 1.0f;
    v.lfoRandomPrevious = v.lfoRandomValue;
    v.lfoRandomTarget = random.nextFloat() * 2.0f - 1.0f;
    auto seedDivided = [this](DividedLfoState& state)
    {
        state.randomValue = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
        state.randomPrevious = state.randomValue;
        state.randomTarget = dividedLfoRandom.nextFloat() * 2.0f - 1.0f;
    };
    seedDivided(v.lfoDiv2);
    seedDivided(v.lfoDiv4);
    seedDivided(v.lfo2Div2);
    seedDivided(v.lfo2Div4);
    v.random1Value = random.nextFloat() * 2.0f - 1.0f;
    v.noiseRng = (uint32_t)random.nextInt() | 1u;
    v.pink0 = v.pink1 = v.pink2 = 0.0f;
        v.noiseSign = 0;
    v.plaitsModTriggerPending = false;
    v.velocitySmooth.setCurrentAndTargetValue(velocity);
    v.lfoAmpSmooth.setCurrentAndTargetValue(0.0f);
    v.lfo2AmpSmooth.setCurrentAndTargetValue(0.0f);
    v.lfo2RandomValue = random.nextFloat() * 2.0f - 1.0f;
    v.lfo2RandomPrevious = v.lfo2RandomValue;
    v.lfo2RandomTarget = random.nextFloat() * 2.0f - 1.0f;
    v.filterSmoothInitialized = false;
    resetFilter(v);
    v.filterNeedsCoeffs = true;

    v.harmonicsValue = juce::jlimit(
        0.0f, 1.0f,
        (apvts.getRawParameterValue("harmonics")->load() + 1.0f) * 0.5f);
    v.timbreValue = juce::jlimit(
        0.0f, 1.0f,
        (apvts.getRawParameterValue("timbre")->load() + 1.0f) * 0.5f);
    v.morphValue = juce::jlimit(
        0.0f, 1.0f,
        (apvts.getRawParameterValue("morph")->load() + 1.0f) * 0.5f);
    v.plaitsNote = (float)midiNote;
    v.plaitsPitchOffset = 0.0f;
    v.plaitsGate = true;

    const bool freeRun = (int)apvts.getRawParameterValue("oscTrigger")->load() == 0;

    if (!freeRun)
    {
        // Fresh start: clear the old engine state and trigger cleanly.
        v.osc.Init(&v.allocator);
        v.plaitsRetriggerBlocks = 0;
    }
    else
    {
        // Keep the running engine alive; flush the gate so it still sees a
        // rising edge for the new note.
        v.plaitsRetriggerBlocks = 6;
    }

    v.env.reset();
    v.filterEnv.reset();
    v.auxEnv.reset();
    v.env.noteOn();
    v.filterEnv.noteOn();
    v.auxEnv.noteOn();

    if (fillSamples > 0)
    {
        const int needed = juce::jmin(
            kRingSize - kPlaitsBlock - 2,
            (int)std::ceil((double)fillSamples * (kPlaitsSampleRate / currentSampleRate)) + 2);

        while (availableSamples(v) < needed)
            renderPlaitsBlock(v);
    }
}

void MacroSixAudioProcessor::stopNote(int midiNote)
{
    if (midiNote >= 0 && midiNote < 128)
        keyHeld[(size_t)midiNote] = false;

    if (sustainPedal)
    {
        if (midiNote >= 0 && midiNote < 128)
            noteSustained[(size_t)midiNote] = true;

        return;
    }

    bool anyKeyHeld = false;

    for (bool held : keyHeld)
        if (held)
            anyKeyHeld = true;

    if (!anyKeyHeld && (int)apvts.getRawParameterValue("lfoMode")->load() == 1
        && apvts.getRawParameterValue("lfoFree")->load() <= 0.5f)
        globalLfoFadingOut = true;

    if (!anyKeyHeld && (int)apvts.getRawParameterValue("lfo2Mode")->load() == 1
        && apvts.getRawParameterValue("lfo2Free")->load() <= 0.5f)
        globalLfo2FadingOut = true;

    releaseVoicesForNote(midiNote);
}

void MacroSixAudioProcessor::releaseVoicesForNote(int midiNote)
{
    for (auto& v : voices)
    {
        if (v.stealing && v.pendingNote == midiNote)
            v.pendingNote = -1;

        if (v.active && v.note == midiNote)
        {
            v.env.noteOff();
            v.filterEnv.noteOff();
            v.auxEnv.noteOff();
            v.lfoFadingOut = true;
        }
    }
}

void MacroSixAudioProcessor::releaseSustainedNotes()
{
    for (int note = 0; note < 128; ++note)
    {
        if (noteSustained[(size_t)note] && !keyHeld[(size_t)note])
        {
            releaseVoicesForNote(note);
            noteSustained[(size_t)note] = false;
        }
    }
}

int MacroSixAudioProcessor::availableSamples(const Voice& v) const
{
    return (v.writeIndex - v.readIndex + kRingSize) % kRingSize;
}

void MacroSixAudioProcessor::renderPlaitsBlock(Voice& v)
{
    if (v.plaitsModTriggerPending)
    {
        v.osc.Init(&v.allocator);
        v.plaitsModTriggerPending = false;
    }

    // Engine registry order in the vendored Plaits voice:
    //   8 = VirtualAnalog, 9 = Waveshaping, 10 = FM, 11 = Grain,
    //   12 = Additive, 13 = Wavetable, 14 = Chord, 15 = Speech,
    //   16 = Swarm, 17 = Noise, 18 = Particle, 19 = String,
    //   20 = Modal, 21 = BassDrum, 22 = Snare, 23 = HiHat.
    constexpr int kEngineBase = 8;
    const int mode = juce::jlimit(0, 15, v.shape);
    const bool percussive = mode >= 11; // string, modal, drum models

    plaits::Patch patch{};
    patch.note = 0.0f;
    patch.harmonics = v.harmonicsValue;
    patch.timbre = v.timbreValue;
    patch.morph = v.morphValue;
    patch.frequency_modulation_amount = 0.0f;
    patch.timbre_modulation_amount = 0.0f;
    patch.morph_modulation_amount = 0.0f;
    patch.engine = kEngineBase + mode;
    patch.decay = 0.5f;
    patch.lpg_colour = 1.0f; // transparent LPG: the plugin ADSR shapes the amp

    float trigger = v.plaitsGate ? 1.0f : 0.0f;

    if (v.plaitsRetriggerBlocks > 0)
    {
        --v.plaitsRetriggerBlocks;
        trigger = 0.0f;
    }

    plaits::Modulations modulations{};
    modulations.engine = 0.0f;
    modulations.note = v.plaitsNote;
    modulations.frequency = 0.0f;
    modulations.harmonics = 0.0f;
    modulations.timbre = 0.0f;
    modulations.morph = 0.0f;
    modulations.trigger = trigger;
    modulations.level = 1.0f;
    modulations.frequency_patched = false;
    modulations.timbre_patched = false;
    modulations.morph_patched = false;

    // Tonal models run free and are shaped by the plugin envelopes. String,
    // modal and drum models get a gate so their exciters/one-shots fire.
    modulations.trigger_patched = percussive;
    modulations.level_patched = percussive;

    v.osc.Render(patch, modulations, v.frames, kPlaitsBlock);

    for (int i = 0; i < kPlaitsBlock; ++i)
    {
        v.ring[v.writeIndex] = (float)v.frames[i].out / 32768.0f;
        v.writeIndex = (v.writeIndex + 1) % kRingSize;
    }
}

float MacroSixAudioProcessor::readResampled(Voice& v)
{
    const float a = v.ring[v.readIndex];
    const float b = v.ring[(v.readIndex + 1) % kRingSize];
    const float out = a + (b - a) * (float)v.frac;

    v.frac += v.ratio;
    while (v.frac >= 1.0)
    {
        v.frac -= 1.0;
        v.readIndex = (v.readIndex + 1) % kRingSize;
    }

    return out;
}

void MacroSixAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    for (int ch = 0; ch < numChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    if (numSamples <= 0 || numChannels == 0)
        return;

    constexpr int maxVoices = kMaxVoices;
    const float spread = apvts.getRawParameterValue("spread")->load();
    const float gainDb = apvts.getRawParameterValue("gain")->load();
    const float gain = juce::Decibels::decibelsToGain(gainDb);

    const int shape = juce::jlimit(0, 15, (int)apvts.getRawParameterValue("shape")->load());
    const float harmonics =
        (apvts.getRawParameterValue("harmonics")->load() + 1.0f) * 0.5f;
    const float timbre =
        (apvts.getRawParameterValue("timbre")->load() + 1.0f) * 0.5f;
    const float morph =
        (apvts.getRawParameterValue("morph")->load() + 1.0f) * 0.5f;

    const float cutoffHz = apvts.getRawParameterValue("cutoff")->load();
    const float resonance = apvts.getRawParameterValue("resonance")->load();
    const float drive =
        juce::jlimit(0.0f, 100.0f, apvts.getRawParameterValue("drive")->load())
        / 100.0f;
    const float driveGain = juce::Decibels::decibelsToGain(drive * 18.0f);
    const float noiseAmount =
        juce::jlimit(-1.0f, 1.0f, apvts.getRawParameterValue("noise")->load());
    const int filterType =
        juce::jlimit(0, 8, (int)apvts.getRawParameterValue("filterType")->load());

    sst::filters::FilterType currentFilterType = sst::filters::fut_k35_lp;
    int filterSubtype = 0;

    switch (filterType)
    {
    case 1:
    {
        currentFilterType = sst::filters::fut_vintageladder;
        static constexpr int ladderOrder[6] = { 1, 3, 5, 0, 2, 4 };
        const int uiIndex = juce::jlimit(
            0, 5, (int)apvts.getRawParameterValue("ladderSubtype")->load());
        filterSubtype = ladderOrder[uiIndex];
        break;
    }
    case 2:
        currentFilterType = sst::filters::fut_obxd_2pole_lp;
        filterSubtype = juce::jlimit(
            0, 1, (int)apvts.getRawParameterValue("obxd2Subtype")->load());
        break;
    case 3:
        currentFilterType = sst::filters::fut_obxd_4pole;
        filterSubtype = juce::jlimit(
            0, 4, (int)apvts.getRawParameterValue("obxd4Subtype")->load());
        break;
    case 4:
        currentFilterType = sst::filters::fut_diode;
        filterSubtype = juce::jlimit(
            0, 3, (int)apvts.getRawParameterValue("diodeSubtype")->load());
        break;
    case 5:
        currentFilterType = sst::filters::fut_k35_hp;
        filterSubtype = juce::jlimit(
            0, 4, (int)apvts.getRawParameterValue("filterSubtype")->load());
        break;
    case 6:
        currentFilterType = sst::filters::fut_obxd_2pole_hp;
        filterSubtype = juce::jlimit(
            0, 1, (int)apvts.getRawParameterValue("obxd2Subtype")->load());
        break;
    case 7:
        currentFilterType = sst::filters::fut_obxd_2pole_bp;
        filterSubtype = juce::jlimit(
            0, 1, (int)apvts.getRawParameterValue("obxd2Subtype")->load());
        break;
    case 8:
        currentFilterType = sst::filters::fut_obxd_2pole_n;
        filterSubtype = juce::jlimit(
            0, 1, (int)apvts.getRawParameterValue("obxd2Subtype")->load());
        break;
    default:
        currentFilterType = sst::filters::fut_k35_lp;
        filterSubtype = juce::jlimit(
            0, 4, (int)apvts.getRawParameterValue("filterSubtype")->load());
        break;
    }

    const auto filterSubType = (sst::filters::FilterSubType)filterSubtype;

    // HP/BP OB-Xd: map the whole knob to a lower, compressed frequency range
    // so the useful part of the control spreads across the full travel.
    float effectiveCutoffHz = cutoffHz;

    if (filterType == 6 || filterType == 7)
    {
        if (auto* cutoffParam = apvts.getParameter("cutoff"))
        {
            const float norm = cutoffParam->convertTo0to1(cutoffHz);
            // 20 Hz … 2 kHz, centre ≈ 500 Hz so negative envelope amounts
            // still have useful low-frequency headroom.
            effectiveCutoffHz = 20.0f + 1980.0f * std::pow(norm, 2.044f);
        }
    }

    const float keytrack = apvts.getRawParameterValue("keytrack")->load();
    const float filterEnvAmount = apvts.getRawParameterValue("filterEnvAmount")->load();
    const float velocityToCutoff = apvts.getRawParameterValue("velocityToCutoff")->load();
    const float velocityToAmp = apvts.getRawParameterValue("velocityToAmp")->load();
    const float detuneCents =
        juce::jlimit(0.0f, 100.0f, apvts.getRawParameterValue("detune")->load());

    const int voiceCount =
        juce::jlimit(1, kMaxVoices, (int)apvts.getRawParameterValue("voiceCount")->load());

    if (voiceCount != lastVoiceCount)
    {
        if (voiceCount < lastVoiceCount)
        {
            // Let voices above the new limit release naturally.
            for (int i = voiceCount; i < kMaxVoices; ++i)
            {
                auto& v = voices[i];
                v.pendingNote = -1;

                if (v.active)
                {
                    v.env.noteOff();
                    v.filterEnv.noteOff();
                    v.auxEnv.noteOff();
                }
            }
        }

        if (nextVoice >= voiceCount)
            nextVoice = 0;

        lastVoiceCount = voiceCount;
    }

    if (lastFilterType != filterType)
    {
        for (auto& v : voices)
        {
            resetFilter(v);
            v.filterSmoothInitialized = false;
        }

        lastFilterType = filterType;
        resetParaphonicFilter();
    }

    const bool paraphonic =
        (int)apvts.getRawParameterValue("filterMode")->load() == 1;

    if ((lastFilterMode == 1) != paraphonic)
    {
        resetParaphonicFilter();
        lastFilterMode = paraphonic ? 1 : 0;
    }

    const float fA = apvts.getRawParameterValue("filterAttack")->load();
    const float fD = apvts.getRawParameterValue("filterDecay")->load();
    const float fS = apvts.getRawParameterValue("filterSustain")->load() / 100.0f;
    const float fR = apvts.getRawParameterValue("filterRelease")->load();

    const float aA = apvts.getRawParameterValue("ampAttack")->load();
    const float aD = apvts.getRawParameterValue("ampDecay")->load();
    const float aS = apvts.getRawParameterValue("ampSustain")->load() / 100.0f;
    const float aR = apvts.getRawParameterValue("ampRelease")->load();

    const float xA = apvts.getRawParameterValue("auxAttack")->load();
    const float xD = apvts.getRawParameterValue("auxDecay")->load();
    const float xS = apvts.getRawParameterValue("auxSustain")->load() / 100.0f;
    const float xR = apvts.getRawParameterValue("auxRelease")->load();

    // Map the visible choice (Linear / Curve Up / Curve Down) to Surge's
    // internal shape values (1 / 0 / 2).
    const auto curveShape = [](int choice) noexcept
    {
        return choice == 1 ? 0 : (choice == 2 ? 2 : 1);
    };
    const int filterAttackCurve = curveShape(
        (int)apvts.getRawParameterValue("filterAttackCurve")->load());
    const int filterDecayCurve = curveShape(
        (int)apvts.getRawParameterValue("filterDecayCurve")->load());
    const int filterReleaseCurve = curveShape(
        (int)apvts.getRawParameterValue("filterReleaseCurve")->load());
    const int ampAttackCurve = curveShape(
        (int)apvts.getRawParameterValue("ampAttackCurve")->load());
    const int ampDecayCurve = curveShape(
        (int)apvts.getRawParameterValue("ampDecayCurve")->load());
    const int ampReleaseCurve = curveShape(
        (int)apvts.getRawParameterValue("ampReleaseCurve")->load());
    const int auxAttackCurve = curveShape(
        (int)apvts.getRawParameterValue("auxAttackCurve")->load());
    const int auxDecayCurve = curveShape(
        (int)apvts.getRawParameterValue("auxDecayCurve")->load());
    const int auxReleaseCurve = curveShape(
        (int)apvts.getRawParameterValue("auxReleaseCurve")->load());

    const int lfoShape =
        juce::jlimit(0, 6, (int)apvts.getRawParameterValue("lfoShape")->load());
    const float lfoCurve =
        juce::jlimit(-1.0f, 1.0f, apvts.getRawParameterValue("lfoCurve")->load());
    const float lfoRound =
        juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue("lfoRound")->load());
    const bool sampleHoldLfo = lfoShape == 5;
    const bool smoothRandomLfo = lfoShape == 6;
    const float lfoRate = apvts.getRawParameterValue("lfoRate")->load();
    const float lfoFade = apvts.getRawParameterValue("lfoFade")->load();
    const float lfoFadeOut = apvts.getRawParameterValue("lfoFadeOut")->load();
    const float lfoAmount = apvts.getRawParameterValue("lfoAmount")->load();
    const float lfoToAmp = apvts.getRawParameterValue("lfoToAmp")->load();
    const bool lfoFree = apvts.getRawParameterValue("lfoFree")->load() > 0.5f;
    const bool lfoMono =
        (int)apvts.getRawParameterValue("lfoMode")->load() == 1 || lfoFree;
    const int lfo2Shape =
        juce::jlimit(0, 6, (int)apvts.getRawParameterValue("lfo2Shape")->load());
    const float lfo2Curve =
        juce::jlimit(-1.0f, 1.0f, apvts.getRawParameterValue("lfo2Curve")->load());
    const float lfo2Round =
        juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue("lfo2Round")->load());
    const bool sampleHoldLfo2 = lfo2Shape == 5;
    const bool smoothRandomLfo2 = lfo2Shape == 6;
    const float lfo2Rate = apvts.getRawParameterValue("lfo2Rate")->load();
    const float lfo2Fade = apvts.getRawParameterValue("lfo2Fade")->load();
    const float lfo2FadeOut = apvts.getRawParameterValue("lfo2FadeOut")->load();
    const float lfo2Amount = apvts.getRawParameterValue("lfo2Amount")->load();
    const float lfo2ToAmp = apvts.getRawParameterValue("lfo2ToAmp")->load();

    // Amount 100 % moves a destination by its full normalised range, so the
    // LFO rate needs the parameter range to map the modulation correctly.
    const auto lfoRateRange = apvts.getParameterRange("lfoRate");
    const auto lfo2RateRange = apvts.getParameterRange("lfo2Rate");
    const float lfoRateNorm = lfoRateRange.convertTo0to1(lfoRate);
    const float lfo2RateNorm = lfo2RateRange.convertTo0to1(lfo2Rate);
    const bool lfo2Free = apvts.getRawParameterValue("lfo2Free")->load() > 0.5f;
    const bool lfo2Mono =
        (int)apvts.getRawParameterValue("lfo2Mode")->load() == 1 || lfo2Free;

    // Free-running means "always audible": cancel a fade-out or delay that was
    // started while the LFO still followed notes (e.g. the user releases a
    // note and then enables Free). Without this the LFO would stay muted at
    // output gain 0 and look frozen.
    if (lfoFree)
    {
        globalLfoFadingOut = false;
        globalLfoOutGain = 1.0f;
        globalLfoDelayRemaining = 0.0f;
    }

    if (lfo2Free)
    {
        globalLfo2FadingOut = false;
        globalLfo2OutGain = 1.0f;
        globalLfo2DelayRemaining = 0.0f;
    }
    const int envMode =
        (int)apvts.getRawParameterValue("envMode")->load();
    const int ampEnvMode =
        (int)apvts.getRawParameterValue("ampEnvMode")->load();
    const int auxEnvMode =
        (int)apvts.getRawParameterValue("auxEnvMode")->load();
    const bool digitalEnv = (envMode & 1) != 0;
    const bool slowEnv = envMode >= 2;
    const bool ampDigitalEnv = (ampEnvMode & 1) != 0;
    const bool ampSlowEnv = ampEnvMode >= 2;
    const bool auxDigitalEnv = (auxEnvMode & 1) != 0;
    const bool auxSlowEnv = auxEnvMode >= 2;
    const bool scopePost = (bool)apvts.getRawParameterValue("scopePost")->load();
    const bool scopeLfoOn =
        apvts.getRawParameterValue("scopeLfo")->load() > 0.5f;
    const int scopeLfoMode = scopeLfoOn ? scopeLfoIndex.load() : 0;

    // A different scope source starts with an empty history, so the display
    // never shows samples that were recorded for the previous mode/LFO.
    if (scopeLfoMode != scopeRecordedSource.load(std::memory_order_relaxed))
    {
        scopeRecordedSource.store(scopeLfoMode, std::memory_order_relaxed);
        resetScopeHistory();
    }
    const float tuningOctaves =
        apvts.getRawParameterValue("tuning")->load();
    const float fineTuningCents =
        apvts.getRawParameterValue("fineTuning")->load();

    std::array<int, 10> modSource{};
    std::array<int, 10> modDest{};
    std::array<float, 10> modAmount{};
    std::array<bool, 10> modEnabled{};

    for (int m = 0; m < 10; ++m)
    {
        modSource[(size_t)m] =
            (int)apvts.getRawParameterValue(kModSourceIds[m])->load();
        modDest[(size_t)m] =
            (int)apvts.getRawParameterValue(kModDestIds[m])->load();
        modAmount[(size_t)m] =
            apvts.getRawParameterValue(kModAmountIds[m])->load() / 100.0f;
        modEnabled[(size_t)m] =
            apvts.getRawParameterValue(kModEnabledIds[m])->load() > 0.5f;
    }

    // Map the alphabetical choice index to the stable internal id.
    for (int m = 0; m < 10; ++m)
    {
        const int sourceChoice = juce::jlimit(
            0, kModSourceCount - 1, modSource[(size_t)m]);
        const int destChoice = juce::jlimit(
            0, kModDestCount - 1, modDest[(size_t)m]);

        modSource[(size_t)m] = modSourceChoiceIds()[(size_t)sourceChoice];
        modDest[(size_t)m] = modDestChoiceIds()[(size_t)destChoice];
    }

    // SEQ T plays notes only when it is routed to Notes or Pitch. Its amount
    // sets the pitch range (100 % = ±24 semitones). On all other destinations
    // it is a normal modulation source; with None it does nothing.
    constexpr int kNotesDest = 10;
    constexpr int kPitchDest = 12;
    bool seqNoteMode = false;
    float seqNoteDepth = 0.0f;

    for (int m = 0; m < 10; ++m)
        if (modEnabled[(size_t)m] && modSource[(size_t)m] == 8
            && (modDest[(size_t)m] == kNotesDest
                || modDest[(size_t)m] == kPitchDest))
        {
            seqNoteMode = true;
            seqNoteDepth = juce::jmax(seqNoteDepth, std::abs(modAmount[(size_t)m]));
        }

    seqNoteMode = seqNoteMode && seqNoteDepth > 0.0001f;

    const bool seqSync = apvts.getRawParameterValue("seqSync")->load() > 0.5f;
    bool hostPlaying = true;
    double hostBpm = 120.0;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();

            if (auto bpm = pos->getBpm())
                hostBpm = juce::jlimit(20.0, 300.0, *bpm);
        }

    float sequencerRate = apvts.getRawParameterValue("seqRate")->load();

    if (seqSync)
    {
        static constexpr double divisionBeats[15] = {
            512.0, 256.0, 128.0, 64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0,
            0.5, 0.25, 0.125, 0.0625, 0.03125
        };
        const int division = juce::jlimit(
            0, 14, (int)apvts.getRawParameterValue("seqDivision")->load());
        sequencerRate =
            (float)((hostBpm / 60.0) / divisionBeats[division]);
    }

    const bool transportStarted = seqSync && hostPlaying && !lastTransportPlaying;
    lastTransportPlaying = hostPlaying;
    const bool sequencerRunning = !seqSync || hostPlaying;

    if (transportStarted)
    {
        seqPhase = 0.0f;
        seqIndex = 0;
        seqNoteModeActive = false;
        seqPendingNoteValid = false;
        seqValue = apvts.getRawParameterValue("seqStep1")->load() / 100.0f;

        if (seqNoteActive && seqNote >= 0)
            releaseVoicesForNote(seqNote);

        seqNoteActive = false;
        seqNote = -1;
    }

    if (!sequencerRunning)
    {
        seqPendingNoteValid = false;
        seqNoteModeActive = false;

        if (seqNoteActive && seqNote >= 0)
            releaseVoicesForNote(seqNote);

        seqNoteActive = false;
        seqNote = -1;
    }

    const bool lfoSynced =
        (int)apvts.getRawParameterValue("lfoSync")->load() == 1 && !lfoFree;
    double effectiveLfoRate = (double)lfoRate;

    if (lfoSynced)
    {
        static constexpr double divisionBeats[15] = {
            512.0, 256.0, 128.0, 64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0,
            0.5, 0.25, 0.125, 0.0625, 0.03125
        };
        const int division =
            juce::jlimit(0, 14,
                         (int)apvts.getRawParameterValue("lfoDivision")->load());
        double bpm = 120.0;

        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    bpm = juce::jlimit(20.0, 300.0, *b);

        effectiveLfoRate = (bpm / 60.0) / divisionBeats[division];
    }

    const double lfoPhaseInc = effectiveLfoRate / currentSampleRate;
    const float lfoFadeInc = lfoFade > 0.0001f
                                 ? 1.0f / (lfoFade * (float)currentSampleRate)
                                 : 1.0f;
    const float lfoOutInc = lfoFadeOut > 0.0001f
                                ? 1.0f / (lfoFadeOut * (float)currentSampleRate)
                                : 1.0f;

    const bool lfo2Synced =
        (int)apvts.getRawParameterValue("lfo2Sync")->load() == 1 && !lfo2Free;
    double effectiveLfo2Rate = (double)lfo2Rate;

    if (lfo2Synced)
    {
        static constexpr double divisionBeats[15] = {
            512.0, 256.0, 128.0, 64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0,
            0.5, 0.25, 0.125, 0.0625, 0.03125
        };
        const int division =
            juce::jlimit(0, 14,
                         (int)apvts.getRawParameterValue("lfo2Division")->load());
        effectiveLfo2Rate =
            (hostBpm / 60.0) / divisionBeats[division];
    }

    scopeLfo1Rate.store((float)effectiveLfoRate);
    scopeLfo2Rate.store((float)effectiveLfo2Rate);

    const double lfo2PhaseInc = effectiveLfo2Rate / currentSampleRate;
    const float lfo2FadeInc = lfo2Fade > 0.0001f
                                  ? 1.0f / (lfo2Fade * (float)currentSampleRate)
                                  : 1.0f;
    const float lfo2OutInc = lfo2FadeOut > 0.0001f
                                 ? 1.0f / (lfo2FadeOut * (float)currentSampleRate)
                                 : 1.0f;

    gainSmooth.setTargetValue(gain);
    driveGainSmooth.setTargetValue(driveGain);

    const bool ampParamsChanged = aA != lastAmpAttack || aD != lastAmpDecay
                                  || aS != lastAmpSustain || aR != lastAmpRelease;
    const bool filterParamsChanged = fA != lastFilterAttack || fD != lastFilterDecay
                                     || fS != lastFilterSustain || fR != lastFilterRelease;
    const bool auxParamsChanged = xA != lastAuxAttack || xD != lastAuxDecay
                                  || xS != lastAuxSustain || xR != lastAuxRelease;

    for (auto& v : voices)
    {
        v.ratio = kPlaitsSampleRate / currentSampleRate;
        v.env.setDigital(ampDigitalEnv);
        v.env.setSlow(ampSlowEnv);
        v.env.setShapes(ampAttackCurve, ampDecayCurve, ampReleaseCurve);
        v.filterEnv.setDigital(digitalEnv);
        v.filterEnv.setSlow(slowEnv);
        v.filterEnv.setShapes(filterAttackCurve, filterDecayCurve, filterReleaseCurve);
        v.auxEnv.setDigital(auxDigitalEnv);
        v.auxEnv.setSlow(auxSlowEnv);
        v.auxEnv.setShapes(auxAttackCurve, auxDecayCurve, auxReleaseCurve);

        // juce::ADSR::setParameters() recalculates the release rate from the
        // sustain level. Calling it every block would therefore stretch a
        // release that started during the attack, so only apply it on change.
        if (ampParamsChanged)
            v.env.setParameters({ aA, aD, aS, aR });

        if (filterParamsChanged)
            v.filterEnv.setParameters({ fA, fD, fS, fR });

        if (auxParamsChanged)
            v.auxEnv.setParameters({ xA, xD, xS, xR });

        v.lfoPhaseInc = lfoPhaseInc;
        v.lfoFadeInc = lfoFadeInc;
        v.lfo2PhaseInc = lfo2PhaseInc;
        v.lfo2FadeInc = lfo2FadeInc;

        v.shape = shape;

    }

    if (ampParamsChanged)
    {
        lastAmpAttack = aA;
        lastAmpDecay = aD;
        lastAmpSustain = aS;
        lastAmpRelease = aR;
    }

    if (filterParamsChanged)
    {
        lastFilterAttack = fA;
        lastFilterDecay = fD;
        lastFilterSustain = fS;
        lastFilterRelease = fR;
    }

    if (auxParamsChanged)
    {
        lastAuxAttack = xA;
        lastAuxDecay = xD;
        lastAuxSustain = xS;
        lastAuxRelease = xR;
    }

    const bool latchEnabled =
        apvts.getRawParameterValue("latch")->load() > 0.5f;
    const bool killParameter =
        apvts.getRawParameterValue("latchKill")->load() > 0.5f;

    if (killParameter && !lastKillParameter)
        latchKillRequested.store(true, std::memory_order_relaxed);

    lastKillParameter = killParameter;

    if (latchKillRequested.exchange(false, std::memory_order_relaxed))
    {
        for (int n = 0; n < 128; ++n)
        {
            if (latchedNotes[(size_t)n])
            {
                releaseVoicesForNote(n);
                keyHeld[(size_t)n] = false;
                latchedNotes[(size_t)n] = false;
            }
        }

        latchHeld.fill(false);
    }

    if (latchEnabled && !latchWasEnabled)
    {
        for (int n = 0; n < 128; ++n)
        {
            if (keyHeld[(size_t)n])
            {
                latchHeld[(size_t)n] = true;
                latchedNotes[(size_t)n] = true;
            }
        }
    }
    else if (!latchEnabled && latchWasEnabled)
    {
        for (int n = 0; n < 128; ++n)
        {
            if (latchedNotes[(size_t)n])
            {
                releaseVoicesForNote(n);
                keyHeld[(size_t)n] = false;
                latchedNotes[(size_t)n] = false;
            }
        }

        latchHeld.fill(false);
    }

    latchWasEnabled = latchEnabled;

    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();

        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();

            if (latchEnabled && note >= 0 && note < 128)
            {
                bool anyHeld = false;

                for (bool held : latchHeld)
                    if (held)
                    {
                        anyHeld = true;
                        break;
                    }

                // A new chord only replaces the stored one after every
                // previous key has been released.
                if (!anyHeld)
                {
                    for (int n = 0; n < 128; ++n)
                    {
                        if (latchedNotes[(size_t)n])
                        {
                            releaseVoicesForNote(n);
                            keyHeld[(size_t)n] = false;
                            latchedNotes[(size_t)n] = false;
                        }
                    }
                }

                latchHeld[(size_t)note] = true;
                latchedNotes[(size_t)note] = true;
            }

            if (note >= 0 && note < 128)
            {
                keyHeld[(size_t)note] = true;
                noteSustained[(size_t)note] = false;
                seqRootNote = note;
            }

            startNote(note, msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();

            if (latchEnabled && note >= 0 && note < 128)
                latchHeld[(size_t)note] = false;
            else
                stopNote(note);
        }
        else if (msg.isController())
        {
            if (msg.getControllerNumber() == 1)
                modWheel = msg.getControllerValue() / 127.0f;
            else if (msg.getControllerNumber() == 64)
            {
                const bool down = msg.getControllerValue() >= 64;

                if (sustainPedal && !down)
                    releaseSustainedNotes();

                sustainPedal = down;
            }
        }
        else if (msg.isChannelPressure())
            aftertouch = msg.getChannelPressureValue() / 127.0f;
        else if (msg.isAftertouch())
            aftertouch = msg.getAfterTouchValue() / 127.0f;
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            keyHeld.fill(false);
            noteSustained.fill(false);
            latchHeld.fill(false);
            latchedNotes.fill(false);

            for (auto& v : voices)
            {
                v.pendingNote = -1;
                v.env.noteOff();
                v.filterEnv.noteOff();
                v.auxEnv.noteOff();
                }
        }
    }

    // Filter type / compensation switches change the topology and can click.
    // Fade the output out, apply the new type, reset the states and fade back
    // in; the actual coefficient update then happens with the new type below.
    const int targetFilterType = (int)currentFilterType;
    const int targetFilterSubtype = filterSubType;

    if (activeFilterType < 0)
    {
        activeFilterType = targetFilterType;
        activeFilterSubtype = targetFilterSubtype;
    }
    else if (targetFilterType != activeFilterType
             || targetFilterSubtype != activeFilterSubtype)
    {
        if (!filterSwitchPending)
        {
            bool anyVoiceActive = false;

            for (auto& v : voices)
                if (v.active)
                {
                    anyVoiceActive = true;
                    break;
                }

            if (!anyVoiceActive)
            {
                activeFilterType = targetFilterType;
                activeFilterSubtype = targetFilterSubtype;
                filterSwitchSmooth.setCurrentAndTargetValue(1.0f);
            }
            else
            {
                filterSwitchPending = true;
                filterSwitchSmooth.setTargetValue(0.0f);
            }
        }
    }

    if (filterSwitchPending && filterSwitchSmooth.getCurrentValue() <= 1.0e-4f)
    {
        activeFilterType = targetFilterType;
        activeFilterSubtype = targetFilterSubtype;

        for (auto& v : voices)
            if (v.active)
                resetFilter(v);

        resetParaphonicFilter();
        filterSwitchPending = false;
        filterSwitchSmooth.setTargetValue(1.0f);
    }

    const auto activeType = (sst::filters::FilterType)activeFilterType;
    const auto activeSubType = (sst::filters::FilterSubType)activeFilterSubtype;
    auto* filterPtr = sst::filters::GetQFPtrFilterUnit(activeType, activeSubType);

    const int needed = juce::jmin(kRingSize - kPlaitsBlock - 2,
                                  (int)std::ceil(numSamples * (kPlaitsSampleRate / currentSampleRate)) + 2);

    const auto seqNoteForValue = [&](float value)
    {
        const float offset = (value - 0.5f) * 48.0f * seqNoteDepth;
        return juce::jlimit(0, 127, seqRootNote + (int)std::lround(offset));
    };

    if (seqNoteMode && sequencerRunning && !seqNoteModeActive)
    {
        seqPendingNote = seqNoteForValue(seqValue);
        seqPendingNoteValid = true;
    }

    if (!seqNoteMode && seqNoteModeActive)
    {
        seqPendingNoteValid = false;

        if (seqNoteActive)
        {
            if (seqNote >= 0)
                releaseVoicesForNote(seqNote);

            seqNoteActive = false;
            seqNote = -1;
        }
    }

    seqNoteModeActive = seqNoteMode && sequencerRunning;

    // Start the pending step before the voices are filled for this block, so
    // the new note has samples available from its first block on.
    if (seqPendingNoteValid && seqNoteMode && sequencerRunning)
    {
        seqPendingNoteValid = false;

        if (seqNoteActive && seqNote >= 0)
            releaseVoicesForNote(seqNote);

        startNote(seqPendingNote, 0.8f);
        seqNote = seqPendingNote;
        seqNoteActive = true;
    }

    for (int vi = 0; vi < maxVoices; ++vi)
    {
        auto& v = voices[vi];
        if (!v.active)
            continue;

        while (availableSamples(v) < needed)
            renderPlaitsBlock(v);
    }

    float* left = buffer.getWritePointer(0);
    float* right = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;
    float blockPeak = 0.0f;

    // Filter coefficients are updated in small chunks, not once per host block.
    // This keeps fast filter envelopes (4 ms attack) from stepping.
    constexpr int filterChunk = 16;

    // Tape modulation is block-level. Start from zero so a block without an
    // active voice does not inherit the previous block's offsets.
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

    for (int offset = 0; offset < numSamples; offset += filterChunk)
    {
        const int n = juce::jmin(filterChunk, numSamples - offset);
        scopeLfoSampleRate.store(currentSampleRate / (double)juce::jmax(1, n));

        // Buchla-style step sequencer (shown behind AMP ENV).
        {
            const float rate = juce::jlimit(
                0.05f, 40.0f, sequencerRate);
            int steps = juce::jlimit(
                1, 5,
                (int)std::lround(apvts.getRawParameterValue("seqRange")->load()
                                 + seqRangeOffset * 4.0f));

            // The range follows the switched-on lights: the loop ends after the
            // last enabled step.
            int highestOn = 0;

            for (int i = 0; i < steps; ++i)
                if (apvts.getRawParameterValue(
                        "seqStepOn" + juce::String(i + 1))->load() > 0.5f)
                    highestOn = i + 1;

            if (highestOn > 0)
                steps = highestOn;

            if (sequencerRunning)
                seqPhase += rate * (float)n / (float)juce::jmax(1.0, currentSampleRate);

            bool stepAdvanced = false;

            if (sequencerRunning && seqPhase >= 1.0f)
            {
                seqPhase -= std::floor(seqPhase);
                stepAdvanced = true;

                // Advance to the next step that is switched on.
                for (int tries = 1; tries <= 5; ++tries)
                {
                    const int candidate = (seqIndex + tries) % steps;
                    const bool enabled =
                        apvts.getRawParameterValue(
                            "seqStepOn" + juce::String(candidate + 1))
                            ->load() > 0.5f;

                    if (enabled)
                    {
                        seqIndex = candidate;
                        break;
                    }
                }
            }

            if (seqIndex >= steps)
                seqIndex = 0;

            seqValue = apvts.getRawParameterValue(
                           "seqStep" + juce::String(seqIndex + 1))
                           ->load() / 100.0f;

            if (seqNoteMode && stepAdvanced)
            {
                seqPendingNote = seqNoteForValue(seqValue);
                seqPendingNoteValid = true;
            }
        }

        int paraMaster = -1;

        if (paraphonic)
        {
            const int lastVoice = scopeVoice.load(std::memory_order_relaxed);

            if (lastVoice >= 0 && lastVoice < maxVoices && voices[lastVoice].active)
            {
                paraMaster = lastVoice;
            }
            else
            {
                for (int i = 0; i < maxVoices; ++i)
                    if (voices[i].active
                        && (paraMaster < 0 || voices[i].note > voices[paraMaster].note))
                        paraMaster = i;
            }
        }

        float monoLfoNorm = 0.0f;
        float monoLfoOctaves = 0.0f;
        float monoLfoDiv2Norm = 0.0f;
        float monoLfoDiv4Norm = 0.0f;

        if (lfoMono)
        {
            float lfo = 0.0f;

            if (globalLfoDelayRemaining > 0.0f)
            {
                globalLfoDelayRemaining -=
                    (float)n / (float)currentSampleRate;

                if (globalLfoDelayRemaining < 0.0f)
                    globalLfoDelayRemaining = 0.0f;

                globalLfoPhase = 0.0;
                globalLfoFadeGain = 0.0f;
                globalLfoDiv2.phase = 0.0;
                globalLfoDiv4.phase = 0.0;
            }
            else
            {
                if (sampleHoldLfo)
                    lfo = sampleHoldValue(globalLfoRandom,
                                          globalLfoRandomPrevious,
                                          globalLfoPhase,
                                          juce::jlimit(0.0f, 1.0f,
                                                       lfoRound + globalLfoRoundMod));
                else if (smoothRandomLfo)
                    lfo = globalLfoRandom
                          + (globalLfoRandomTarget - globalLfoRandom)
                                * (float)globalLfoPhase;
                else
                    lfo = lfoShapeValue(
                        lfoShape, globalLfoPhase,
                        juce::jlimit(-1.0f, 1.0f, lfoCurve + globalLfoRoundMod),
                        juce::jlimit(0.0f, 1.0f, lfoRound + globalLfoRoundMod));

                globalLfoPhase += lfoPhaseInc * (double)globalLfoRateScale * (double)n;

                if (globalLfoPhase >= 1.0)
                {
                    globalLfoPhase -= std::floor(globalLfoPhase);

                    if (sampleHoldLfo)
                    {
                        globalLfoRandomPrevious = globalLfoRandom;
                        globalLfoRandom = random.nextFloat() * 2.0f - 1.0f;
                    }
                    else if (smoothRandomLfo)
                    {
                        globalLfoRandom = globalLfoRandomTarget;
                        globalLfoRandomTarget = random.nextFloat() * 2.0f - 1.0f;
                    }
                }
                globalLfoFadeGain =
                    std::min(1.0f, globalLfoFadeGain + lfoFadeInc * (float)n);

                if (globalLfoFadingOut)
                {
                    globalLfoOutGain =
                        std::max(0.0f, globalLfoOutGain - lfoOutInc * (float)n);

                    if (globalLfoOutGain <= 0.0f)
                        globalLfoFadingOut = false;
                }
            }

            monoLfoDiv2Norm =
                advanceDividedLfo(globalLfoDiv2, lfoPhaseInc * 0.5,
                                  globalLfoRateScale, n, lfoShape,
                                  sampleHoldLfo, smoothRandomLfo,
                                  juce::jlimit(-1.0f, 1.0f,
                                               lfoCurve + globalLfoRoundMod),
                                  juce::jlimit(0.0f, 1.0f,
                                               lfoRound + globalLfoRoundMod),
                                  dividedLfoRandom)
                * globalLfoFadeGain * globalLfoOutGain;
            monoLfoDiv4Norm =
                advanceDividedLfo(globalLfoDiv4, lfoPhaseInc * 0.25,
                                  globalLfoRateScale, n, lfoShape,
                                  sampleHoldLfo, smoothRandomLfo,
                                  juce::jlimit(-1.0f, 1.0f,
                                               lfoCurve + globalLfoRoundMod),
                                  juce::jlimit(0.0f, 1.0f,
                                               lfoRound + globalLfoRoundMod),
                                  dividedLfoRandom)
                * globalLfoFadeGain * globalLfoOutGain;

            monoLfoNorm = lfo * globalLfoFadeGain * globalLfoOutGain;
            monoLfoOctaves = monoLfoNorm * (lfoAmount / 100.0f) * 10.0f;
        }

        float monoLfo2Norm = 0.0f;
        float monoLfo2Octaves = 0.0f;
        float monoLfo2Div2Norm = 0.0f;
        float monoLfo2Div4Norm = 0.0f;

        if (lfo2Mono)
        {
            float lfo2 = 0.0f;

            if (globalLfo2DelayRemaining > 0.0f)
            {
                globalLfo2DelayRemaining -=
                    (float)n / (float)currentSampleRate;

                if (globalLfo2DelayRemaining < 0.0f)
                    globalLfo2DelayRemaining = 0.0f;

                globalLfo2Phase = 0.0;
                globalLfo2FadeGain = 0.0f;
                globalLfo2Div2.phase = 0.0;
                globalLfo2Div4.phase = 0.0;
            }
            else
            {
                if (sampleHoldLfo2)
                    lfo2 = sampleHoldValue(globalLfo2Random,
                                           globalLfo2RandomPrevious,
                                           globalLfo2Phase,
                                           juce::jlimit(0.0f, 1.0f,
                                                        lfo2Round + globalLfo2RoundMod));
                else if (smoothRandomLfo2)
                    lfo2 = globalLfo2Random
                           + (globalLfo2RandomTarget - globalLfo2Random)
                                 * (float)globalLfo2Phase;
                else
                    lfo2 = lfoShapeValue(
                        lfo2Shape, globalLfo2Phase,
                        juce::jlimit(-1.0f, 1.0f, lfo2Curve + globalLfo2RoundMod),
                        juce::jlimit(0.0f, 1.0f, lfo2Round + globalLfo2RoundMod));

                globalLfo2Phase += lfo2PhaseInc * (double)globalLfo2RateScale * (double)n;

                if (globalLfo2Phase >= 1.0)
                {
                    globalLfo2Phase -= std::floor(globalLfo2Phase);

                    if (sampleHoldLfo2)
                    {
                        globalLfo2RandomPrevious = globalLfo2Random;
                        globalLfo2Random = random.nextFloat() * 2.0f - 1.0f;
                    }
                    else if (smoothRandomLfo2)
                    {
                        globalLfo2Random = globalLfo2RandomTarget;
                        globalLfo2RandomTarget = random.nextFloat() * 2.0f - 1.0f;
                    }
                }
                globalLfo2FadeGain =
                    std::min(1.0f, globalLfo2FadeGain + lfo2FadeInc * (float)n);

                if (globalLfo2FadingOut)
                {
                    globalLfo2OutGain =
                        std::max(0.0f, globalLfo2OutGain - lfo2OutInc * (float)n);

                    if (globalLfo2OutGain <= 0.0f)
                        globalLfo2FadingOut = false;
                }
            }

            monoLfo2Div2Norm =
                advanceDividedLfo(globalLfo2Div2, lfo2PhaseInc * 0.5,
                                  globalLfo2RateScale, n, lfo2Shape,
                                  sampleHoldLfo2, smoothRandomLfo2,
                                  juce::jlimit(-1.0f, 1.0f,
                                               lfo2Curve + globalLfo2RoundMod),
                                  juce::jlimit(0.0f, 1.0f,
                                               lfo2Round + globalLfo2RoundMod),
                                  dividedLfoRandom)
                * globalLfo2FadeGain * globalLfo2OutGain;
            monoLfo2Div4Norm =
                advanceDividedLfo(globalLfo2Div4, lfo2PhaseInc * 0.25,
                                  globalLfo2RateScale, n, lfo2Shape,
                                  sampleHoldLfo2, smoothRandomLfo2,
                                  juce::jlimit(-1.0f, 1.0f,
                                               lfo2Curve + globalLfo2RoundMod),
                                  juce::jlimit(0.0f, 1.0f,
                                               lfo2Round + globalLfo2RoundMod),
                                  dividedLfoRandom)
                * globalLfo2FadeGain * globalLfo2OutGain;

            monoLfo2Norm = lfo2 * globalLfo2FadeGain * globalLfo2OutGain;
            monoLfo2Octaves = monoLfo2Norm * (lfo2Amount / 100.0f) * 10.0f;
        }

        // A global (mono or free-running) LFO keeps going without notes, so
        // its scope trace must be recorded without an active voice as well.
        // Otherwise Free looks frozen and only moves while a key is held.
        const bool scopeLfoIsGlobal =
            scopeLfoMode == 1 ? lfoMono : (scopeLfoMode == 2 && lfo2Mono);

        if (scopeLfoMode > 0 && scopeLfoIsGlobal)
            pushScopeSample(scopeLfoMode == 1 ? monoLfoNorm : monoLfo2Norm);

        for (int vi = 0; vi < maxVoices; ++vi)
        {
            auto& v = voices[vi];
            if (!v.active)
                continue;

            const float filterEnvValue = v.filterEnv.getNextSample();
            for (int s = 1; s < n; ++s)
                v.filterEnv.getNextSample();

            v.auxEnv.getNextSample();
            for (int s = 1; s < n; ++s)
                v.auxEnv.getNextSample();

            float lfoNorm = monoLfoNorm;
            float lfoOctaves = monoLfoOctaves;
            float lfo2Norm = monoLfo2Norm;
            float lfo2Octaves = monoLfo2Octaves;
            float lfoDiv2Norm = monoLfoDiv2Norm;
            float lfoDiv4Norm = monoLfoDiv4Norm;
            float lfo2Div2Norm = monoLfo2Div2Norm;
            float lfo2Div4Norm = monoLfo2Div4Norm;

            if (!lfoMono)
            {
                float lfo = 0.0f;

                if (v.lfoDelayRemaining > 0.0f)
                {
                    v.lfoDelayRemaining -=
                        (float)n / (float)currentSampleRate;

                    if (v.lfoDelayRemaining < 0.0f)
                        v.lfoDelayRemaining = 0.0f;

                    v.lfoPhase = 0.0;
                    v.lfoFadeGain = 0.0f;
                    v.lfoDiv2.phase = 0.0;
                    v.lfoDiv4.phase = 0.0;
                }
                else
                {
                    if (sampleHoldLfo)
                        lfo = sampleHoldValue(v.lfoRandomValue,
                                              v.lfoRandomPrevious,
                                              v.lfoPhase,
                                              juce::jlimit(0.0f, 1.0f,
                                                           lfoRound + v.lfoRoundMod));
                    else if (smoothRandomLfo)
                        lfo = v.lfoRandomValue
                              + (v.lfoRandomTarget - v.lfoRandomValue)
                                    * (float)v.lfoPhase;
                    else
                        lfo = lfoShapeValue(
                            lfoShape, v.lfoPhase,
                            juce::jlimit(-1.0f, 1.0f, lfoCurve + v.lfoRoundMod),
                            juce::jlimit(0.0f, 1.0f, lfoRound + v.lfoRoundMod));

                    v.lfoPhase += v.lfoPhaseInc * (double)v.lfoRateScale * (double)n;

                    if (v.lfoPhase >= 1.0)
                    {
                        v.lfoPhase -= std::floor(v.lfoPhase);

                        if (sampleHoldLfo)
                        {
                            v.lfoRandomPrevious = v.lfoRandomValue;
                            v.lfoRandomValue = random.nextFloat() * 2.0f - 1.0f;
                        }
                        else if (smoothRandomLfo)
                        {
                            v.lfoRandomValue = v.lfoRandomTarget;
                            v.lfoRandomTarget = random.nextFloat() * 2.0f - 1.0f;
                        }
                    }
                    v.lfoFadeGain =
                        std::min(1.0f, v.lfoFadeGain + v.lfoFadeInc * (float)n);

                    if (v.lfoFadingOut)
                    {
                        v.lfoOutGain =
                            std::max(0.0f, v.lfoOutGain - lfoOutInc * (float)n);

                        if (v.lfoOutGain <= 0.0f)
                            v.lfoFadingOut = false;
                    }
                }

                lfoDiv2Norm =
                    advanceDividedLfo(v.lfoDiv2, v.lfoPhaseInc * 0.5,
                                      v.lfoRateScale, n, lfoShape,
                                      sampleHoldLfo, smoothRandomLfo,
                                      juce::jlimit(-1.0f, 1.0f,
                                                   lfoCurve + v.lfoRoundMod),
                                      juce::jlimit(0.0f, 1.0f,
                                                   lfoRound + v.lfoRoundMod),
                                      dividedLfoRandom)
                    * v.lfoFadeGain * v.lfoOutGain;
                lfoDiv4Norm =
                    advanceDividedLfo(v.lfoDiv4, v.lfoPhaseInc * 0.25,
                                      v.lfoRateScale, n, lfoShape,
                                      sampleHoldLfo, smoothRandomLfo,
                                      juce::jlimit(-1.0f, 1.0f,
                                                   lfoCurve + v.lfoRoundMod),
                                      juce::jlimit(0.0f, 1.0f,
                                                   lfoRound + v.lfoRoundMod),
                                      dividedLfoRandom)
                    * v.lfoFadeGain * v.lfoOutGain;

                lfoNorm = lfo * v.lfoFadeGain * v.lfoOutGain;
                lfoOctaves = lfoNorm * (lfoAmount / 100.0f) * 10.0f;
            }

            if (!lfo2Mono)
            {
                float lfo2 = 0.0f;

                if (v.lfo2DelayRemaining > 0.0f)
                {
                    v.lfo2DelayRemaining -=
                        (float)n / (float)currentSampleRate;

                    if (v.lfo2DelayRemaining < 0.0f)
                        v.lfo2DelayRemaining = 0.0f;

                    v.lfo2Phase = 0.0;
                    v.lfo2FadeGain = 0.0f;
                    v.lfo2Div2.phase = 0.0;
                    v.lfo2Div4.phase = 0.0;
                }
                else
                {
                    if (sampleHoldLfo2)
                        lfo2 = sampleHoldValue(v.lfo2RandomValue,
                                               v.lfo2RandomPrevious,
                                               v.lfo2Phase,
                                               juce::jlimit(0.0f, 1.0f,
                                                            lfo2Round + v.lfo2RoundMod));
                    else if (smoothRandomLfo2)
                        lfo2 = v.lfo2RandomValue
                               + (v.lfo2RandomTarget - v.lfo2RandomValue)
                                     * (float)v.lfo2Phase;
                    else
                        lfo2 = lfoShapeValue(
                            lfo2Shape, v.lfo2Phase,
                            juce::jlimit(-1.0f, 1.0f, lfo2Curve + v.lfo2RoundMod),
                            juce::jlimit(0.0f, 1.0f, lfo2Round + v.lfo2RoundMod));

                    v.lfo2Phase += v.lfo2PhaseInc * (double)v.lfo2RateScale * (double)n;

                    if (v.lfo2Phase >= 1.0)
                    {
                        v.lfo2Phase -= std::floor(v.lfo2Phase);

                        if (sampleHoldLfo2)
                        {
                            v.lfo2RandomPrevious = v.lfo2RandomValue;
                            v.lfo2RandomValue = random.nextFloat() * 2.0f - 1.0f;
                        }
                        else if (smoothRandomLfo2)
                        {
                            v.lfo2RandomValue = v.lfo2RandomTarget;
                            v.lfo2RandomTarget = random.nextFloat() * 2.0f - 1.0f;
                        }
                    }
                    v.lfo2FadeGain =
                        std::min(1.0f, v.lfo2FadeGain + v.lfo2FadeInc * (float)n);

                    if (v.lfo2FadingOut)
                    {
                        v.lfo2OutGain =
                            std::max(0.0f, v.lfo2OutGain - lfo2OutInc * (float)n);

                        if (v.lfo2OutGain <= 0.0f)
                            v.lfo2FadingOut = false;
                    }
                }

                lfo2Div2Norm =
                    advanceDividedLfo(v.lfo2Div2, v.lfo2PhaseInc * 0.5,
                                      v.lfo2RateScale, n, lfo2Shape,
                                      sampleHoldLfo2, smoothRandomLfo2,
                                      juce::jlimit(-1.0f, 1.0f,
                                                   lfo2Curve + v.lfo2RoundMod),
                                      juce::jlimit(0.0f, 1.0f,
                                                   lfo2Round + v.lfo2RoundMod),
                                      dividedLfoRandom)
                    * v.lfo2FadeGain * v.lfo2OutGain;
                lfo2Div4Norm =
                    advanceDividedLfo(v.lfo2Div4, v.lfo2PhaseInc * 0.25,
                                      v.lfo2RateScale, n, lfo2Shape,
                                      sampleHoldLfo2, smoothRandomLfo2,
                                      juce::jlimit(-1.0f, 1.0f,
                                                   lfo2Curve + v.lfo2RoundMod),
                                      juce::jlimit(0.0f, 1.0f,
                                                   lfo2Round + v.lfo2RoundMod),
                                      dividedLfoRandom)
                    * v.lfo2FadeGain * v.lfo2OutGain;

                lfo2Norm = lfo2 * v.lfo2FadeGain * v.lfo2OutGain;
                lfo2Octaves = lfo2Norm * (lfo2Amount / 100.0f) * 10.0f;
            }

            if (scopeLfoMode > 0 && !scopeLfoIsGlobal
                && vi == scopeVoice.load(std::memory_order_relaxed))
            {
                pushScopeSample(scopeLfoMode == 1 ? lfoNorm : lfo2Norm);
            }

            v.lfoAmpSmooth.setTargetValue(lfoNorm * (lfoToAmp / 100.0f));
            v.lfo2AmpSmooth.setTargetValue(lfo2Norm * (lfo2ToAmp / 100.0f));

            float harmonicsMod = 0.0f;
            float timbreMod = 0.0f;
            float morphMod = 0.0f;
            float cutoffMod = 0.0f;
            float resonanceMod = 0.0f;
            float panMod = 0.0f;
            float pitchMod = 0.0f;
            float ampMod = 0.0f;
            float triggerMod = 0.0f;
            float noiseMod = 0.0f;
            float fineMod = 0.0f;
            float lfoRateMod = 0.0f;
            float lfo2RateMod = 0.0f;
            float lfoRoundMod = 0.0f;
            float lfo2RoundMod = 0.0f;
            float envAStrengthMod = 0.0f;
            float envFStrengthMod = 0.0f;
            float envXStrengthMod = 0.0f;
            float glideTimeMod = 0.0f;
            float seqRangeMod = 0.0f;
            float notesMod = 0.0f;
            float detuneMod = 0.0f;

            // Tape destinations are block-level; accumulate per voice and
            // hand the value of the most recent voice to the master chain.
            float tapeDriveModValue = 0.0f;
            float tapeSatModValue = 0.0f;
            float tapeBiasModValue = 0.0f;
            float tapeInGainModValue = 0.0f;
            float tapeOutGainModValue = 0.0f;
            float wowDepthModValue = 0.0f;
            float wowRateModValue = 0.0f;
            float wowVarModValue = 0.0f;
            float wowDriftModValue = 0.0f;
            float flutterDepthModValue = 0.0f;
            float flutterRateModValue = 0.0f;

            std::array<float, 10> sourceValues{};
            std::array<bool, 10> seqNoteDests{};

            for (int m = 0; m < 10; ++m)
            {
                if (! modEnabled[(size_t)m])
                    continue;

                float sourceValue = 0.0f;

                switch (modSource[(size_t)m])
                {
                case 1:     // AT
                    sourceValue = aftertouch;
                    break;
                case 2:     // ENV Amp
                    sourceValue = v.env.currentLevel() * v.envAStrength;
                    break;
                case 3:     // ENV Filter
                    sourceValue = filterEnvValue * v.envFStrength;
                    break;
                case 4:     // LFO
                    sourceValue = lfoNorm * v.lfoStrength;
                    break;
                case 5:     // MODW
                    sourceValue = modWheel;
                    break;
                case 6:     // RAND
                    sourceValue = v.random1Value;
                    break;
                case 7:     // SEQ
                    sourceValue = seqValue;
                    break;
                case 8:     // SEQ T
                    sourceValue = seqValue;
                    break;
                case 9:     // VEL
                    sourceValue = v.velocity;
                    break;
                case 10:    // LFO2
                    sourceValue = lfo2Norm * v.lfo2Strength;
                    break;
                case 11:    // ENV AUX
                    sourceValue = v.auxEnv.currentLevel() * v.envXStrength;
                    break;
                case 12:    // LFO1/2
                    sourceValue = lfoDiv2Norm * v.lfoStrength;
                    break;
                case 13:    // LFO1/4
                    sourceValue = lfoDiv4Norm * v.lfoStrength;
                    break;
                case 14:    // LFO2/2
                    sourceValue = lfo2Div2Norm * v.lfo2Strength;
                    break;
                case 15:    // LFO2/4
                    sourceValue = lfo2Div4Norm * v.lfo2Strength;
                    break;
                default:
                    break;
                }

                sourceValues[(size_t)m] = sourceValue;
                seqNoteDests[(size_t)m] =
                    modSource[(size_t)m] == 8
                    && (modDest[(size_t)m] == kNotesDest
                        || modDest[(size_t)m] == kPitchDest);
            }

            std::array<float, 10> amountMod{};

            for (int k = 0; k < 10; ++k)
            {
                if (! modEnabled[(size_t)k])
                    continue;

                const int dest = modDest[(size_t)k];

                if (dest >= kModAmountDestFirst && dest <= kModAmountDestLast)
                    amountMod[(size_t)(dest - kModAmountDestFirst)] +=
                        sourceValues[(size_t)k] * modAmount[(size_t)k];
            }

            for (int m = 0; m < 10; ++m)
            {
                if (! modEnabled[(size_t)m] || seqNoteDests[(size_t)m])
                    continue;

                const float effectiveAmount = juce::jlimit(
                    -1.0f, 1.0f, modAmount[(size_t)m] + amountMod[(size_t)m]);
                const float value = sourceValues[(size_t)m] * effectiveAmount;

                switch (modDest[(size_t)m])
                {
                case 1:    // Amp
                    ampMod += value;
                    break;
                case 2:    // Cutoff
                    cutoffMod += value;
                    break;
                case 3:    // ENV Amp
                    envAStrengthMod += value;
                    break;
                case 4:    // ENV Filter
                    envFStrengthMod += value;
                    break;
                case 5:    // Fine
                    fineMod += value;
                    break;
                case 6:    // Harmonics
                    harmonicsMod += value;
                    break;
                case 8:    // Morph
                    morphMod += value;
                    break;
                case 9:    // Noise
                    noiseMod += value;
                    break;
                case 10:    // Notes
                    notesMod += value;
                    break;
                case 11:    // Pan
                    panMod += value;
                    break;
                case 12:    // Pitch
                    pitchMod += value;
                    break;
                case 13:    // Range
                    seqRangeMod += value;
                    break;
                case 15:    // Resonance
                    resonanceMod += value;
                    break;
                case 16:    // Timbre
                    timbreMod += value;
                    break;
                case 17:    // Time
                    glideTimeMod += value;
                    break;
                case 18:    // Trigger
                    triggerMod += value;
                    break;
                case 19:    // Detune
                    detuneMod += value * 100.0f;
                    break;
                case 21:    // ENV AUX
                    envXStrengthMod += value;
                    break;
                case 22:    // LFO1Ramp
                    lfoRateMod += value;
                    break;
                case 23:    // LFO2Ramp
                    lfo2RateMod += value;
                    break;
                case 24:    // LFO1Shape
                    lfoRoundMod += value;
                    break;
                case 25:    // LFO2Shape
                    lfo2RoundMod += value;
                    break;
                case 36:    // Tape Drive
                    tapeDriveModValue += value;
                    break;
                case 37:    // Tape Sat
                    tapeSatModValue += value;
                    break;
                case 38:    // Tape Bias
                    tapeBiasModValue += value;
                    break;
                case 39:    // Tape In
                    tapeInGainModValue += value;
                    break;
                case 40:    // Tape Out
                    tapeOutGainModValue += value;
                    break;
                case 41:    // Wow Depth
                    wowDepthModValue += value;
                    break;
                case 42:    // Wow Rate
                    wowRateModValue += value;
                    break;
                case 43:    // Wow Var
                    wowVarModValue += value;
                    break;
                case 44:    // Wow Drift
                    wowDriftModValue += value;
                    break;
                case 45:    // Flut Depth
                    flutterDepthModValue += value;
                    break;
                case 46:    // Flut Rate
                    flutterRateModValue += value;
                    break;
                default:
                    break;
                }
            }

            v.lfoRoundMod = lfoRoundMod;
            v.lfo2RoundMod = lfo2RoundMod;

            if (lfoMono && vi == scopeVoice.load(std::memory_order_relaxed))
                globalLfoRoundMod = lfoRoundMod;

            if (lfo2Mono && vi == scopeVoice.load(std::memory_order_relaxed))
                globalLfo2RoundMod = lfo2RoundMod;

            // Depth of the sources for the next sample.
            v.envAStrength = juce::jlimit(0.0f, 2.0f, 1.0f + envAStrengthMod);
            v.envFStrength = juce::jlimit(0.0f, 2.0f, 1.0f + envFStrengthMod);
            v.envXStrength = juce::jlimit(0.0f, 2.0f, 1.0f + envXStrengthMod);

            // Rate follows the parameter range: +100 % reaches the maximum,
            // -100 % the minimum, 0 % stays at the knob value.
            const float lfoTargetNorm = juce::jlimit(
                0.0f, 1.0f, lfoRateNorm + lfoRateMod);
            const float lfo2TargetNorm = juce::jlimit(
                0.0f, 1.0f, lfo2RateNorm + lfo2RateMod);
            const float maxLfoScale =
                50.0f / juce::jmax(0.01f, (float)effectiveLfoRate);
            const float minLfoScale =
                0.01f / juce::jmax(0.01f, (float)effectiveLfoRate);
            const float maxLfo2Scale =
                50.0f / juce::jmax(0.01f, (float)effectiveLfo2Rate);
            const float minLfo2Scale =
                0.01f / juce::jmax(0.01f, (float)effectiveLfo2Rate);

            v.lfoRateScale = juce::jlimit(
                minLfoScale, maxLfoScale,
                lfoRateRange.convertFrom0to1(lfoTargetNorm)
                    / juce::jmax(0.01f, lfoRate));
            v.lfo2RateScale = juce::jlimit(
                minLfo2Scale, maxLfo2Scale,
                lfo2RateRange.convertFrom0to1(lfo2TargetNorm)
                    / juce::jmax(0.01f, lfo2Rate));

            // For the mono/global LFO only the most recently triggered voice
            // controls the rate. Otherwise a still-releasing older voice would
            // keep overwriting the new note's modulation.
            if (lfoMono
                && vi == scopeVoice.load(std::memory_order_relaxed))
                globalLfoRateScale = v.lfoRateScale;

            if (lfo2Mono
                && vi == scopeVoice.load(std::memory_order_relaxed))
                globalLfo2RateScale = v.lfo2RateScale;

            // The tape stage runs on the master bus, so only the most recent
            // voice contributes its tape modulation (same rule as the mono LFO
            // rates above).
            if (vi == scopeVoice.load(std::memory_order_relaxed))
            {
                tapeDriveMod = tapeDriveModValue;
                tapeSatMod = tapeSatModValue;
                tapeBiasMod = tapeBiasModValue;
                tapeInGainMod = tapeInGainModValue;
                tapeOutGainMod = tapeOutGainModValue;
                wowDepthMod = wowDepthModValue;
                wowRateMod = wowRateModValue;
                wowVarMod = wowVarModValue;
                wowDriftMod = wowDriftModValue;
                flutterDepthMod = flutterDepthModValue;
                flutterRateMod = flutterRateModValue;
            }

            v.glideTimeScale = juce::jlimit(0.0f, 2.0f, 1.0f + glideTimeMod);
            glideTimeScale = v.glideTimeScale;

            seqRangeOffset = seqRangeMod;

            const bool triggerGate = triggerMod > 0.5f;
            if (v.triggerModLockout > 0)
                --v.triggerModLockout;

            if (triggerGate && !v.triggerModActive && v.triggerModLockout == 0)
            {
                v.plaitsModTriggerPending = true;
                v.triggerModLockout = 2;
            }

            v.triggerModActive = triggerGate;

            v.noiseModValue = noiseMod;

            v.harmonicsValue = juce::jlimit(0.0f, 1.0f, harmonics + harmonicsMod);
            v.timbreValue = juce::jlimit(0.0f, 1.0f, timbre + timbreMod);
            v.morphValue = juce::jlimit(0.0f, 1.0f, morph + morphMod);

            if (v.glideNote != v.glideTarget)
            {
                v.glideNote += v.glideStep * (float)n;

                if ((v.glideStep > 0.0f && v.glideNote >= v.glideTarget)
                    || (v.glideStep < 0.0f && v.glideNote <= v.glideTarget))
                    v.glideNote = v.glideTarget;
            }

            v.plaitsPitchOffset = pitchMod * 24.0f;
            v.plaitsNote = juce::jlimit(
                -24.0f, 151.99f,
                v.glideNote + v.plaitsPitchOffset + tuningOctaves * 12.0f
                + v.unisonPos
                      * juce::jlimit(0.0f, 100.0f, detuneCents + detuneMod)
                      * 0.005f
                + fineTuningCents * 0.01f + fineMod * 2.0f
                + std::round(notesMod * 24.0f));

            v.panMod = panMod;
            v.ampGain = juce::jlimit(0.0f, 2.0f, 1.0f + ampMod);

            if (filterPtr == nullptr)
                continue;

            v.coeffMaker.setSampleRateAndBlockSize((float)currentSampleRate, n);

            const float resonanceValue =
                juce::jlimit(0.0f, 1.0f, resonance + resonanceMod);

            float targetNoteNum = 12.0f * std::log2(effectiveCutoffHz / 440.0f)
                                  + keytrack * (v.glideNote - 60.0f)
                                  + velocityToCutoff * v.velocity * 120.0f
                                  + filterEnvAmount * filterEnvValue * 120.0f
                                  + lfoOctaves * 12.0f
                                  + lfo2Octaves * 12.0f
                                  + cutoffMod * 120.0f;

            targetNoteNum = juce::jlimit(-60.0f, 70.0f, targetNoteNum);

            if (!v.filterSmoothInitialized)
            {
                v.filterNoteSmooth.setCurrentAndTargetValue(targetNoteNum);
                v.filterSmoothInitialized = true;
            }
            else
            {
                v.filterNoteSmooth.setTargetValue(targetNoteNum);
            }

            const float noteNum = v.filterNoteSmooth.getNextValue();
            v.filterNoteSmooth.skip(n - 1);

            v.coeffMaker.MakeCoeffs(noteNum, resonanceValue, activeType,
                                    activeSubType, nullptr, false);
            v.coeffMaker.updateState(v.filterState);
            v.filterNeedsCoeffs = false;
        }

        if (paraphonic)
        {
            if (filterPtr != nullptr && paraMaster >= 0
                && !voices[paraMaster].filterNeedsCoeffs)
            {
                for (int c = 0; c < sst::filters::n_cm_coeffs; ++c)
                    paraFilterState.C[c] = voices[paraMaster].filterState.C[c];

                paraFilterReady = true;
            }
            else
            {
                paraFilterReady = false;
            }
        }

        bool presetFadeOut =
            presetFadeRequested.load(std::memory_order_relaxed);

        if (presetFadeOut)
        {
            presetFadeOutAgeSamples += n;

            // Safety net: if the editor disappears mid-change, never stay muted.
            if (presetFadeOutAgeSamples > (int)(currentSampleRate * 0.25))
                presetFadeOut = false;
        }
        else
        {
            presetFadeOutAgeSamples = 0;
        }

        if (presetFadeOut != presetFadeOutActive)
        {
            presetFadeOutActive = presetFadeOut;
            presetFadeSmooth.setTargetValue(presetFadeOut ? 0.0f : 1.0f);
        }

        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f;
            float r = 0.0f;
            float paraInput = 0.0f;

            const float driveG = driveGainSmooth.getNextValue();
            const float filterMakeup =
                activeFilterType == (int) sst::filters::fut_obxd_2pole_bp
                    ? kBandpassMakeup : 1.0f;

            for (int vi = 0; vi < maxVoices; ++vi)
            {
                auto& v = voices[vi];
                if (!v.active)
                    continue;

                const float env = v.env.getNextSample();

                if (!v.stealing && !v.env.isActive())
                {
                    v.active = false;
                    v.note = -1;
                    continue;
                }

                float sample = readResampled(v);

                const float effectiveNoise =
                    juce::jlimit(-0.5f, 0.5f, noiseAmount + v.noiseModValue);

                if (effectiveNoise != 0.0f)
                {
                    const float volume = std::abs(effectiveNoise);
                    const int noiseSign = effectiveNoise > 0.0f ? 1 : -1;

                    if (noiseSign != v.noiseSign)
                    {
                        v.noiseSign = noiseSign;
                        v.pink0 = v.pink1 = v.pink2 = 0.0f;
                    }

                    float noiseValue = 0.0f;

                    if (noiseSign > 0)
                    {
                        noiseValue = nextNoiseSample(v.noiseRng);
                    }
                    else
                    {
                        const float white = nextNoiseSample(v.noiseRng);

                        // Paul Kellet's pink-noise filter.
                        v.pink0 = 0.99765f * v.pink0 + white * 0.0990460f;
                        v.pink1 = 0.96300f * v.pink1 + white * 0.2965164f;
                        v.pink2 = 0.57000f * v.pink2 + white * 1.0526913f;
                        noiseValue =
                            (v.pink0 + v.pink1 + v.pink2 + white * 0.1848f)
                            * 0.33f;
                    }

                    // The noise is part of the voice signal, so it passes
                    // through the filter and amp ADSRs like the oscillator.
                    sample += noiseValue * volume * 0.5f;
                }

                float scopeSample = sample;

                if (filterPtr != nullptr)
                {
                    if (!v.filterNeedsCoeffs)
                    {
                        const __m128 y =
                            filterPtr(&v.filterState, _mm_set1_ps(sample * driveG));
                        alignas(16) float filtered[4];
                        _mm_store_ps(filtered, y);
                        sample = filtered[0] * filterMakeup;
                    }
                    else
                    {
                        sample = 0.0f;
                    }
                }

                // NaN/Inf guard: a runaway recursive filter can poison its own
                // state, so reset the voice filter and mute this sample.
                if (!std::isfinite(sample))
                {
                    if (filterPtr != nullptr)
                    {
                        resetFilter(v);
                        v.filterNeedsCoeffs = true;
                    }

                    sample = 0.0f;
                }

                if (v.stealing)
                {
                    sample *= v.stealFadeGain;

                    if (v.stealFadeGain <= v.stealFadeDelta)
                    {
                        sample = 0.0f;

                        if (v.pendingNote >= 0)
                        {
                            startVoiceNow(v, v.pendingNote, v.pendingVelocity, true,
                                          numSamples - (offset + i),
                                          v.pendingUnisonPos, -1,
                                          v.pendingUnisonGain);
                        }
                        else
                        {
                            v.stealing = false;
                            v.active = false;
                            v.note = -1;
                            v.env.reset();
                            v.filterEnv.reset();
                            v.auxEnv.reset();
                        }
                    }
                    else
                    {
                        v.stealFadeGain -= v.stealFadeDelta;
                    }
                }

                if (v.noteFadeGain < 1.0f && !v.filterNeedsCoeffs)
                {
                    sample *= v.noteFadeGain;
                    v.noteFadeGain =
                        juce::jmin(1.0f, v.noteFadeGain + v.noteFadeDelta);
                }

                sample *= v.unisonGain;

                if (paraphonic)
                {
                    const float velocity = v.velocitySmooth.getNextValue();
                    const float velocityGain =
                        1.0f - velocityToAmp * (1.0f - velocity);
                    const float lfoAmp = v.lfoAmpSmooth.getNextValue()
                                         + v.lfo2AmpSmooth.getNextValue();
                    const float amp = juce::jlimit(0.0f, 2.0f, v.ampGain + lfoAmp);
                    sample *= env * velocityGain * amp;
                    paraInput += sample;
                    continue;
                }

                if (scopeLfoMode == 0)
                {
                    if (scopePost)
                        scopeSample = sample;

                    if (vi == scopeVoice.load(std::memory_order_relaxed))
                        pushScopeSample(scopeSample);
                }

                const float velocity = v.velocitySmooth.getNextValue();
                const float velocityGain =
                    1.0f - velocityToAmp * (1.0f - velocity);
                const float lfoAmp = v.lfoAmpSmooth.getNextValue()
                                     + v.lfo2AmpSmooth.getNextValue();
                const float amp = juce::jlimit(0.0f, 2.0f, v.ampGain + lfoAmp);
                sample *= env * velocityGain * amp;

                float pan = v.unisonPos * 0.5f;
                if (voiceCount > 1)
                {
                    const int panIndex = juce::jlimit(0, voiceCount - 1, vi);
                    pan += spread * ((float)panIndex / (float)(voiceCount - 1) * 2.0f
                                     - 1.0f);
                }

                pan = juce::jlimit(-1.0f, 1.0f, pan + v.panMod);

                const float gl = std::sqrt(0.5f * (1.0f - pan));
                const float gr = std::sqrt(0.5f * (1.0f + pan));

                l += sample * gl;
                r += sample * gr;
            }

            if (paraphonic)
            {
                float filtered = paraInput;

                if (filterPtr != nullptr)
                {
                    if (paraFilterReady)
                    {
                        const __m128 y =
                            filterPtr(&paraFilterState, _mm_set1_ps(paraInput * driveG));
                        alignas(16) float filteredValues[4];
                        _mm_store_ps(filteredValues, y);
                        filtered = filteredValues[0] * filterMakeup;
                    }
                    else
                    {
                        filtered = 0.0f;
                    }
                }

                // NaN/Inf guard: reset the shared filter if it runs away.
                if (!std::isfinite(filtered))
                {
                    resetParaphonicFilter();
                    filtered = 0.0f;
                }

                if (scopeLfoMode == 0
                    && scopeVoice.load(std::memory_order_relaxed) >= 0)
                {
                    pushScopeSample(scopePost ? filtered : paraInput);
                }

                // Paraphonic is mono, but uses the same equal-power centre
                // gain as a centred poly voice.
                l = filtered * kMonoPanGain;
                r = filtered * kMonoPanGain;
            }

            const float fade = presetFadeSmooth.getNextValue();
            const float switchFade = filterSwitchSmooth.getNextValue();
            float outL = l * fade * switchFade;
            float outR = r * fade * switchFade;

            // Last line of defence: never hand NaN/Inf to the host.
            if (!std::isfinite(outL))
                outL = 0.0f;

            if (!std::isfinite(outR))
                outR = 0.0f;

            left[offset + i] = outL;

            if (right != nullptr)
                right[offset + i] = outR;
        }

        // Keep the coefficient maker in sync with the filter's smoothed
        // coefficients. Without this, the next MakeCoeffs call starts from a
        // stale value and the cutoff jumps.
        if (filterPtr != nullptr)
        {
            for (int vi = 0; vi < maxVoices; ++vi)
            {
                auto& v = voices[vi];
                if (v.active)
                    v.coeffMaker.updateCoefficients(v.filterState);
            }
        }
    }

    // The complete voice mix is now in the buffer. Run the master FX chain and
    // apply the master volume afterwards, so the meter sees the final output.
    masterFx.setHostTempo(hostBpm);
    masterFx.setTapeModulation(tapeDriveMod, tapeSatMod, tapeBiasMod,
                               tapeInGainMod, tapeOutGainMod,
                               wowDepthMod, wowRateMod, wowVarMod, wowDriftMod,
                               flutterDepthMod, flutterRateMod);
    masterFx.process(buffer, numSamples);
    gainSmooth.applyGain(buffer, numSamples);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* samples = buffer.getWritePointer(ch);

        for (int i = 0; i < numSamples; ++i)
        {
            if (!std::isfinite(samples[i]))
                samples[i] = 0.0f;

            // Hard safety clamp: no code error may pass an ear-damaging level.
            samples[i] = juce::jlimit(-4.0f, 4.0f, samples[i]);

            blockPeak = juce::jmax(blockPeak, std::abs(samples[i]));
        }
    }

    const float previousPeak = outputPeak.load(std::memory_order_relaxed);

    if (blockPeak > previousPeak)
        outputPeak.store(blockPeak, std::memory_order_relaxed);
}

int MacroSixAudioProcessor::readScopeSamples(float* dest, int maxSamples) const
{
    if (dest == nullptr || maxSamples <= 0)
        return 0;

    const int write = scopeWritePos.load(std::memory_order_acquire);
    const int valid = juce::jlimit(0, kScopeBufferSize,
                                   scopeValidSamples.load(std::memory_order_acquire));
    const int count = juce::jmin(maxSamples, valid);

    if (count <= 0)
        return 0;

    for (int i = 0; i < count; ++i)
    {
        const int index = (write - count + i + kScopeBufferSize) % kScopeBufferSize;
        const float value = scopeBuffer[(size_t)index];
        dest[i] = std::isfinite(value) ? value : 0.0f;
    }

    return count;
}

juce::AudioProcessorEditor* MacroSixAudioProcessor::createEditor()
{
    return new MacroSixEditor(*this);
}

void MacroSixAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    apvts.state.setProperty("modMatrixOrder", 14, nullptr);
    apvts.state.setProperty("levelPercentOrder", 2, nullptr);
    apvts.state.setProperty("ladderOrder", 2, nullptr);
    apvts.state.setProperty("lfoShapeOrder", 2, nullptr);
    apvts.state.setProperty("lfoDivisionOrder", 2, nullptr);
    apvts.state.setProperty("envModeOrder", 3, nullptr);
    apvts.state.setProperty("oscTriggerOrder", 2, nullptr);
    apvts.state.setProperty("filterTypeOrder", 2, nullptr);
    apvts.state.setProperty("harmonicsOrder", 2, nullptr);
    apvts.state.setProperty("timbreOrder", 2, nullptr);
    apvts.state.setProperty("bipolarDefaultsFixed", 2, nullptr);
    apvts.state.setProperty("irMixOrder", 2, nullptr);

    if (auto xml = apvts.state.createXml())
        copyXmlToBinary(*xml, destData);
}

void MacroSixAudioProcessor::loadState(const juce::ValueTree& state)
{
    if (!state.isValid() || !state.hasType(apvts.state.getType()))
        return;

    // Presets and host states from older versions may not contain parameters
    // that were added later. Fill those in with their defaults so loading an old
    // preset resets the new controls instead of keeping the previous values.
    auto merged = state.createCopy();

    for (auto* param : getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param);
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param);

        if (withId != nullptr && ranged != nullptr)
        {
            if (!merged.getChildWithProperty("id", withId->paramID).isValid())
            {
                juce::ValueTree child("PARAM");
                child.setProperty("id", withId->paramID, nullptr);
                child.setProperty("value",
                                  ranged->convertFrom0to1(ranged->getDefaultValue()), nullptr);
                merged.appendChild(child, nullptr);
            }
        }
    }

    // Older states used the alternating order Type1, Type1 Comp, Type2, ...
    const bool legacyLadderOrder =
        (int)state.getProperty("ladderOrder", 0) != 2;
    // Older LFO shape lists were Sine, Saw, Pulse, Triangle.
    const bool legacyLfoShape =
        (int)state.getProperty("lfoShapeOrder", 0) != 2;
    // Harmonics and Morph used to be 0..1 with 0.5 as centre.
    const bool legacyHarmonics =
        (int)state.getProperty("harmonicsOrder", 0) != 2;
    // Timbre used to be 0..1 with 0.5 as centre.
    const bool legacyTimbre =
        (int)state.getProperty("timbreOrder", 0) != 2;

    // Older states knew only Digital/Analog, or the previous
    // Fast/Slow ordering. Map both to the current order.
    const int envModeOrder =
        (int)state.getProperty("envModeOrder", 0);
    const bool legacyEnvMode = envModeOrder != 3;

    apvts.replaceState(merged);

    // irMix changed from 0..100 to 0..50 (maximum 50 % wet). The APVTS stores
    // unnormalised values, so an old raw value such as 30 already arrives as
    // the same raw value in the new range; values above 50 are clamped by the
    // new parameter range. Clamp explicitly so the intent stays visible.
    if ((int)state.getProperty("irMixOrder", 0) < 2)
    {
        auto* param = apvts.getParameter("irMix");
        auto* raw = apvts.getRawParameterValue("irMix");

        if (param != nullptr && raw != nullptr)
        {
            const float oldRaw = raw->load();
            const float capped = juce::jlimit(0.0f, 50.0f, oldRaw);
            param->setValueNotifyingHost(param->convertTo0to1(capped));
        }
    }

    // Sequencer steps and sustain levels were stored as 0..1 and now use
    // 0..100. Scale only values that were present in the imported state.
    if ((int)state.getProperty("levelPercentOrder", 0) < 2)
    {
        const char* percentIds[] =
        {
            "seqStep1", "seqStep2", "seqStep3", "seqStep4", "seqStep5",
            "filterSustain", "ampSustain", "auxSustain"
        };

        for (auto* id : percentIds)
        {
            if (!state.getChildWithProperty("id", id).isValid())
                continue;

            if (auto* param = apvts.getParameter(id))
            {
                const float oldValue =
                    apvts.getRawParameterValue(id)->load();

                param->setValueNotifyingHost(param->convertTo0to1(
                    juce::jlimit(0.0f, 100.0f, oldValue * 100.0f)));
            }
        }
    }

    // The filter list was regrouped (LP, HP, BP, N): old presets used
    // HP OB-Xd = 4 and BP OB-Xd = 5, which now live at 6 and 7.
    if ((int)state.getProperty("filterTypeOrder", 0) != 2)
    {
        static constexpr int oldToNew[6] = { 0, 1, 2, 3, 6, 7 };
        const int oldIndex = juce::jlimit(
            0, 5, (int)apvts.getRawParameterValue("filterType")->load());

        if (auto* param = apvts.getParameter("filterType"))
            param->setValueNotifyingHost(
                param->convertTo0to1((float)oldToNew[oldIndex]));
    }

    if (legacyEnvMode)
    {
        const int oldMode =
            juce::jlimit(0, 3, (int)apvts.getRawParameterValue("envMode")->load());
        int newMode = oldMode;

        if (envModeOrder == 2)
        {
            // Previous order: Digital Fast, Digital Slow, Analog Fast,
            // Analog Slow.
            static constexpr int previousToCurrent[4] = { 1, 3, 0, 2 };
            newMode = previousToCurrent[oldMode];
        }
        else
        {
            // Old two-entry list: Digital, Analog -> both Fast.
            newMode = oldMode == 1 ? 0 : 1;
        }

        if (auto* param = apvts.getParameter("envMode"))
            param->setValueNotifyingHost(
                param->convertTo0to1((float)newMode));
    }

    // Presets from the Braids version may carry a model index beyond the
    // Plaits model list.
    if (auto* shapeParam = dynamic_cast<juce::AudioParameterChoice*>(
            apvts.getParameter("shape")))
    {
        if (shapeParam->getIndex() < 0 || shapeParam->getIndex() >= shapeParam->choices.size())
            shapeParam->setValueNotifyingHost(0.0f);
    }

    // States from before the split only stored one envelope mode.
    if (!merged.hasProperty("ampEnvMode"))
    {
        const int sharedMode =
            juce::jlimit(0, 3, (int)apvts.getRawParameterValue("envMode")->load());

        if (auto* param = apvts.getParameter("ampEnvMode"))
            param->setValueNotifyingHost(
                param->convertTo0to1((float)sharedMode));
    }

    // Older states listed the oscillator phase as Retrigger, Free.
    if ((int)state.getProperty("oscTriggerOrder", 0) != 2)
    {
        const int oldIndex =
            juce::jlimit(0, 1, (int)apvts.getRawParameterValue("oscTrigger")->load());

        if (auto* param = apvts.getParameter("oscTrigger"))
            param->setValueNotifyingHost(
                param->convertTo0to1((float)(oldIndex == 0 ? 1 : 0)));
    }

    if (legacyLadderOrder)
    {
        static constexpr int legacyToNew[6] = { 3, 0, 4, 1, 5, 2 };
        const int oldIndex = juce::jlimit(
            0, 5, (int)apvts.getRawParameterValue("ladderSubtype")->load());

        if (auto* param = apvts.getParameter("ladderSubtype"))
            param->setValueNotifyingHost(
                param->convertTo0to1((float)legacyToNew[oldIndex]));
    }

    if (legacyLfoShape)
    {
        static constexpr int legacyToNew[4] = { 0, 1, 3, 4 };
        const int oldIndex = (int)apvts.getRawParameterValue("lfoShape")->load();

        if (oldIndex >= 0 && oldIndex <= 3)
            if (auto* param = apvts.getParameter("lfoShape"))
                param->setValueNotifyingHost(
                    param->convertTo0to1((float)legacyToNew[oldIndex]));
    }

    if (legacyHarmonics)
    {
        for (const char* id : { "harmonics", "morph" })
        {
            const float oldValue = apvts.getRawParameterValue(id)->load();

            if (auto* param = apvts.getParameter(id))
                param->setValueNotifyingHost(param->convertTo0to1(
                    juce::jlimit(-1.0f, 1.0f, oldValue * 2.0f - 1.0f)));
        }
    }

    if (legacyTimbre)
    {
        const float oldValue = apvts.getRawParameterValue("timbre")->load();

        if (auto* param = apvts.getParameter("timbre"))
            param->setValueNotifyingHost(param->convertTo0to1(
                juce::jlimit(-1.0f, 1.0f, oldValue * 2.0f - 1.0f)));
    }

    // Repair the signature left by an earlier migration pass: a state that
    // already stored 0/0/0.005 was interpreted as 0..1 and became the
    // -1/-1/-0.99 pattern. Reset it once to the bipolar centre.
    if ((int)state.getProperty("bipolarDefaultsFixed", 0) != 2)
    {
        const float h = apvts.getRawParameterValue("harmonics")->load();
        const float t = apvts.getRawParameterValue("timbre")->load();
        const float m = apvts.getRawParameterValue("morph")->load();

        if (std::abs(h + 1.0f) < 0.002f
            && std::abs(m + 1.0f) < 0.002f
            && t < -0.9f)
        {
            for (const char* id : { "harmonics", "timbre", "morph" })
                if (auto* param = apvts.getParameter(id))
                    param->setValueNotifyingHost(param->convertTo0to1(0.0f));
        }
    }

    // The modulation destinations were sorted alphabetically and "Mod" was
    // replaced by LFO / ENV A / ENV F; older states keep the previous indices.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 2)
    {
        static constexpr int legacyDest[] = { 0, 6, 13, 8, 2, 12, 10, 11, 1, 14, 9, 5 };

        for (int m = 1; m <= 4; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Dest";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, 11, (int)apvts.getRawParameterValue(id)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)legacyDest[oldIndex]));
            }
        }
    }

    // The sources were renamed and sorted as well.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 3)
    {
        static constexpr int legacySource[] = { 0, 5, 7, 1, 4, 2, 3, 6 };

        for (int m = 1; m <= 4; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Source";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, 7, (int)apvts.getRawParameterValue(id)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)legacySource[oldIndex]));
            }
        }
    }

    // "None" now sits in its alphabetical place in both lists.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 4)
    {
        static constexpr int noneDest[] = { 9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14 };
        static constexpr int noneSource[] = { 5, 0, 1, 2, 3, 4, 6, 7 };

        for (int m = 1; m <= 4; ++m)
        {
            const auto suffix = juce::String(m);
            const auto destId = "mod" + suffix + "Dest";
            const auto sourceId = "mod" + suffix + "Source";

            if (auto* param = apvts.getParameter(destId))
            {
                const int oldIndex = juce::jlimit(
                    0, 14, (int)apvts.getRawParameterValue(destId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)noneDest[oldIndex]));
            }

            if (auto* param = apvts.getParameter(sourceId))
            {
                const int oldIndex = juce::jlimit(
                    0, 7, (int)apvts.getRawParameterValue(sourceId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)noneSource[oldIndex]));
            }
        }
    }

    // "None" goes back to the top of both lists.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 5)
    {
        static constexpr int noneFirstDest[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 10, 11, 12, 13, 14 };
        static constexpr int noneFirstSource[] = { 1, 2, 3, 4, 5, 0, 6, 7 };

        for (int m = 1; m <= 4; ++m)
        {
            const auto suffix = juce::String(m);
            const auto destId = "mod" + suffix + "Dest";
            const auto sourceId = "mod" + suffix + "Source";

            if (auto* param = apvts.getParameter(destId))
            {
                const int oldIndex = juce::jlimit(
                    0, 14, (int)apvts.getRawParameterValue(destId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)noneFirstDest[oldIndex]));
            }

            if (auto* param = apvts.getParameter(sourceId))
            {
                const int oldIndex = juce::jlimit(
                    0, 7, (int)apvts.getRawParameterValue(sourceId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)noneFirstSource[oldIndex]));
            }
        }
    }

    // "Time" was inserted before "Trigger", which shifts its index by one.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 6)
    {
        static constexpr int timeDest[] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,15,14 };

        for (int m = 1; m <= 4; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Dest";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, 15, (int)apvts.getRawParameterValue(id)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)timeDest[oldIndex]));
            }
        }
    }

    // SEQ joined the source list, Range/Rate joined the destinations.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 7)
    {
        static constexpr int seqDest[] = { 0,1,2,3,4,5,6,7,8,9,10,11,14,15,16,17,12,13 };
        static constexpr int seqSource[] = { 0, 1, 2, 3, 4, 5, 6, 8 };

        for (int m = 1; m <= 4; ++m)
        {
            const auto suffix = juce::String(m);
            const auto destId = "mod" + suffix + "Dest";
            const auto sourceId = "mod" + suffix + "Source";

            if (auto* param = apvts.getParameter(destId))
            {
                const int oldIndex = juce::jlimit(
                    0, 17, (int)apvts.getRawParameterValue(destId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)seqDest[oldIndex]));
            }

            if (auto* param = apvts.getParameter(sourceId))
            {
                const int oldIndex = juce::jlimit(
                    0, 7, (int)apvts.getRawParameterValue(sourceId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)seqSource[oldIndex]));
            }
        }
    }

    // "Notes" joined the destinations.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 8)
    {
        static constexpr int notesDest[] = { 0,1,2,3,4,5,6,7,8,9,11,12,13,14,15,16,17,18,10 };

        for (int m = 1; m <= 5; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Dest";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, 17, (int)apvts.getRawParameterValue(id)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)notesDest[oldIndex]));
            }
        }
    }

    // SEQ T moved before VEL to keep the source list alphabetical.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 9)
    {
        for (int m = 1; m <= 5; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Source";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, 9, (int)apvts.getRawParameterValue(id)->load());
                const int newIndex =
                    oldIndex == 8 ? 9 : (oldIndex == 9 ? 8 : oldIndex);

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)newIndex));
            }
        }
    }

    // Source and destination lists are sorted alphabetically. Existing
    // indices are stable DSP ids, so map them to the new choice positions.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) < 10)
    {
        for (int m = 1; m <= 5; ++m)
        {
            const auto suffix = juce::String(m);
            const auto sourceId = "mod" + suffix + "Source";
            const auto destId = "mod" + suffix + "Dest";

            if (auto* param = apvts.getParameter(sourceId))
            {
                const int oldId = juce::jlimit(
                    0, kModSourceCount - 1,
                    (int)apvts.getRawParameterValue(sourceId)->load());
                int newIndex = 0;

                for (int i = 0; i < kModSourceCount; ++i)
                    if (sortedModSources()[(size_t)i].id == oldId)
                    {
                        newIndex = i;
                        break;
                    }

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)newIndex));
            }

            if (auto* param = apvts.getParameter(destId))
            {
                const int oldId = juce::jlimit(
                    0, kModDestCount - 1,
                    (int)apvts.getRawParameterValue(destId)->load());
                int newIndex = 0;

                for (int i = 0; i < kModDestCount; ++i)
                    if (sortedModDests()[(size_t)i].id == oldId)
                    {
                        newIndex = i;
                        break;
                    }

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)newIndex));
            }
        }
    }

    // ENV AUX is sorted into the source list. The old LFO / LFO2 / Rate
    // destinations were replaced by the LFO rate destinations.
    if ((int)apvts.state.getProperty("modMatrixOrder", 0) == 10)
    {
        static constexpr int oldToNewSource[12] =
            { 0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 3 };
        static constexpr int oldToNewDest[22] =
            { 0, 1, 2, 3, 4, 6, 7, 8, 0, 11, 12, 13, 14, 15, 16, 0,
              17, 18, 19, 20, 0, 5 };

        for (int m = 1; m <= 5; ++m)
        {
            const auto suffix = juce::String(m);
            const auto sourceId = "mod" + suffix + "Source";
            const auto destId = "mod" + suffix + "Dest";

            if (auto* param = apvts.getParameter(sourceId))
            {
                const int oldIndex = juce::jlimit(
                    0, 11, (int)apvts.getRawParameterValue(sourceId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)oldToNewSource[oldIndex]));
            }

            if (auto* param = apvts.getParameter(destId))
            {
                const int oldIndex = juce::jlimit(
                    0, 21, (int)apvts.getRawParameterValue(destId)->load());

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)oldToNewDest[oldIndex]));
            }
        }
    }

    // LFO shape destinations joined the end of the sorted list. States that
    // still use the previous 21-entry order keep their old choice indices.
    const int previousModOrder =
        (int)apvts.state.getProperty("modMatrixOrder", 0);

    if (previousModOrder == 10 || previousModOrder == 11)
    {
        auto previousDests = sortedModDests();
        previousDests.erase(
            std::remove_if(previousDests.begin(), previousDests.end(),
                           [](const ModEntry& entry)
                           {
                               return entry.id == 24 || entry.id == 25
                                      || (entry.id >= kModAmountDestFirst
                                          && entry.id <= kModAmountDestLast)
                                      || (entry.id >= kModTapeDestFirst
                                          && entry.id <= kModTapeDestLast);
                           }),
            previousDests.end());

        for (int m = 1; m <= 10; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Dest";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, (int) previousDests.size() - 1,
                    (int)apvts.getRawParameterValue(id)->load());
                const int oldId = previousDests[(size_t)oldIndex].id;
                int newIndex = 0;

                for (int i = 0; i < kModDestCount; ++i)
                    if (sortedModDests()[(size_t)i].id == oldId)
                    {
                        newIndex = i;
                        break;
                    }

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)newIndex));
            }
        }
    }

    // The Matrix/MODxAm destinations were appended to the sorted list and
    // shift its choice indices. Order 12 states still use the 23-entry list.
    if (previousModOrder == 12)
    {
        auto previousDests = sortedModDests();
        previousDests.erase(
            std::remove_if(previousDests.begin(), previousDests.end(),
                           [](const ModEntry& entry)
                           {
                               return (entry.id >= kModAmountDestFirst
                                       && entry.id <= kModAmountDestLast)
                                      || (entry.id >= kModTapeDestFirst
                                          && entry.id <= kModTapeDestLast);
                           }),
            previousDests.end());

        for (int m = 1; m <= 10; ++m)
        {
            const auto id = "mod" + juce::String(m) + "Dest";

            if (auto* param = apvts.getParameter(id))
            {
                const int oldIndex = juce::jlimit(
                    0, (int) previousDests.size() - 1,
                    (int)apvts.getRawParameterValue(id)->load());
                const int oldId = previousDests[(size_t)oldIndex].id;
                int newIndex = 0;

                for (int i = 0; i < kModDestCount; ++i)
                    if (sortedModDests()[(size_t)i].id == oldId)
                    {
                        newIndex = i;
                        break;
                    }

                param->setValueNotifyingHost(
                    param->convertTo0to1((float)newIndex));
            }
        }
    }

    // LFO divisions are now ordered from slowest to fastest.
    if ((int)apvts.state.getProperty("lfoDivisionOrder", 0) != 2)
    {
        if (state.getChildWithProperty("id", "lfoDivision").isValid())
        {
            const int oldIndex = juce::jlimit(
                0, 14, (int)apvts.getRawParameterValue("lfoDivision")->load());

            if (auto* param = apvts.getParameter("lfoDivision"))
                param->setValueNotifyingHost(
                    param->convertTo0to1((float)(14 - oldIndex)));
        }

        if (state.getChildWithProperty("id", "seqDivision").isValid())
        {
            const int oldIndex = juce::jlimit(
                0, 14, (int)apvts.getRawParameterValue("seqDivision")->load());

            if (auto* param = apvts.getParameter("seqDivision"))
                param->setValueNotifyingHost(
                    param->convertTo0to1((float)(14 - oldIndex)));
        }
    }

    apvts.state.setProperty("modMatrixOrder", 14, nullptr);
    apvts.state.setProperty("levelPercentOrder", 2, nullptr);
    apvts.state.setProperty("ladderOrder", 2, nullptr);
    apvts.state.setProperty("lfoShapeOrder", 2, nullptr);
    apvts.state.setProperty("lfoDivisionOrder", 2, nullptr);
    apvts.state.setProperty("harmonicsOrder", 2, nullptr);
    apvts.state.setProperty("timbreOrder", 2, nullptr);
    apvts.state.setProperty("bipolarDefaultsFixed", 2, nullptr);
    apvts.state.setProperty("filterTypeOrder", 2, nullptr);
    apvts.state.setProperty("irMixOrder", 2, nullptr);
}

void MacroSixAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        hostStateRestored = true;
        defaultPresetLoaded = false;
        loadState(juce::ValueTree::fromXml(*xml));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MacroSixAudioProcessor();
}
