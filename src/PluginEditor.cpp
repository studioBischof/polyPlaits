#include "PluginEditor.h"

#include "BinaryData.h"

#include "ui/ScopeComponent.h"

#include "PlaitsModelInfo.h"

#include <algorithm>
#include <cmath>

using namespace polytheme;
using ScopeComponent = polyui::ScopeComponentT<MacroSixAudioProcessor>;


class LevelMeter : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeter(MacroSixAudioProcessor& p)
        : processor(p)
    {
        setInterceptsMouseClicks(false, false);
        startTimerHz(30);
    }

    ~LevelMeter() override { stopTimer(); }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();

        const auto outer = getLocalBounds();
        g.setColour(control);
        g.fillRect(outer);
        g.setColour(outline);
        g.drawRect(outer.reduced(1), 1);

        auto bar = r.reduced(3.0f);
        const float db = juce::Decibels::gainToDecibels(displayLevel, -60.0f);
        const float norm = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 66.0f);
        const float height = bar.getHeight() * norm;

        // Atari theme: use the same grey as the slider fill instead of black.
        g.setColour(polytheme::activeTheme == 1 ? juce::Colour(0xffb3b3b3) : accent);
        g.fillRect(bar.withTop(bar.getBottom() - height));

        if (clipHold > 0)
        {
            g.setColour(accent);
            g.fillRect(r.getX() + 1.0f, r.getY() + 1.0f,
                       r.getWidth() - 2.0f, 3.0f);
        }
    }

private:
    void timerCallback() override
    {
        const float peak = processor.consumeOutputPeak();
        displayLevel = juce::jmax(peak, displayLevel * 0.92f);

        if (peak >= 1.0f)
            clipHold = 30;
        else if (clipHold > 0)
            --clipHold;

        repaint();
    }

    MacroSixAudioProcessor& processor;
    float displayLevel = 0.0f;
    int clipHold = 0;
};

MacroSixEditor::MacroSixEditor(MacroSixAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p), fullscreenButton(*this)
{
    setOpaque(true);
    // All buttons (header, LFO, voice hold) use the square look.
    setLookAndFeel(&squareLookAndFeel());
    setResizable(true, true);
    setResizeLimits(1040, 620, 3840, 2400);
    setSize(1220, 696);

    numbersMode = juce::jlimit(
        0, 1, (int)processor.apvts.state.getProperty("numbersMode", 1));

    addAndMakeVisible(content);
    content.setBounds(0, 0, 1220, 696);

    // Section frames sit behind the controls and define the TOS-style grid.


    titleLabel.setText("polyPlaits", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions(26.0f, juce::Font::bold)));
    titleLabel.setColour(juce::Label::textColourId, text);
    titleLabel.setJustificationType(juce::Justification::centredLeft);
    titleLabel.setInterceptsMouseClicks(true, false);
    titleLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    titleLabel.setTooltip("Click to change theme");
    titleLabel.onClick = [this] { toggleTheme(); };
    content.addAndMakeVisible(titleLabel);

    subtitleLabel.setText("Plaits Macro Oscillator + Surge Filter",
                          juce::dontSendNotification);
    subtitleLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    subtitleLabel.setColour(juce::Label::textColourId, dimText);
    subtitleLabel.setJustificationType(juce::Justification::centredLeft);
    subtitleLabel.setInterceptsMouseClicks(true, false);
    subtitleLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    subtitleLabel.setTooltip("Click to change theme");
    subtitleLabel.onClick = [this] { toggleTheme(); };
    content.addAndMakeVisible(subtitleLabel);

    auto addKnob = [&](int column, const juce::String& id, const juce::String& name,
                       MacroSixKnobStyle style = MacroSixKnobStyle::Horizontal,
                       int textBoxWidth = 0)
    {
        auto c = std::make_unique<MacroSixKnob>(processor.apvts, id, name, style);
        if (textBoxWidth > 0)
            c->setTextBoxWidth(textBoxWidth);
        content.addAndMakeVisible(*c);
        columns[(size_t)column].push_back(c.get());
        controls.push_back(std::move(c));
    };

    auto addChoice = [&](int column, const juce::String& id, const juce::String& name)
    {
        auto c = std::make_unique<MacroSixChoice>(processor.apvts, id, name);
        content.addAndMakeVisible(*c);
        columns[(size_t)column].push_back(c.get());
        controls.push_back(std::move(c));
    };

    auto addToggle = [&](int column, const juce::String& id, const juce::String& name)
    {
        auto c = std::make_unique<MacroSixToggle>(processor.apvts, id, name);
        content.addAndMakeVisible(*c);
        columns[(size_t)column].push_back(c.get());
        controls.push_back(std::move(c));
    };

    addChoice(0, "shape", "Model");
    modelChoice = dynamic_cast<MacroSixChoice*>(columns[0][0]);

    if (modelChoice != nullptr)
    {
        modelChoice->setModelDescriptions(true);
        modelChoice->setModelPopupWidth(0.0f);
        modelChoice->setLabelVisible(false);
        modelChoice->setModelItemFactory(
            [](int index, float scale)
            {
                const auto& models = plaitsModelInfo();

                if (index < 0 || index >= (int)models.size())
                    return std::unique_ptr<juce::PopupMenu::CustomComponent>();

                return std::unique_ptr<juce::PopupMenu::CustomComponent>(
                    std::make_unique<ModelMenuItem<PlaitsModelInfo>>(
                        models[(size_t)index], scale, 90.0f));
            });
    }

    auto setupModelNav = [this](juce::TextButton& button, const juce::String& tip)
    {
        button.setTooltip(tip);
        button.setColour(juce::TextButton::buttonColourId, control);
        button.setColour(juce::TextButton::buttonOnColourId, accent.withAlpha(0.3f));
        button.setColour(juce::TextButton::textColourOffId, accent);
        button.setColour(juce::TextButton::textColourOnId, text);
        button.setColour(juce::ComboBox::outlineColourId, outline);
        button.setLookAndFeel(&squareLookAndFeel());
        content.addAndMakeVisible(button);
    };

    setupModelNav(prevModelButton, "Previous model");
    setupModelNav(nextModelButton, "Next model");

    auto stepModel = [this](int delta)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(
                processor.apvts.getParameter("shape")))
        {
            const int count = choice->choices.size();

            if (count > 0)
            {
                int index = (choice->getIndex() + delta) % count;

                if (index < 0)
                    index += count;

                choice->setValueNotifyingHost(choice->convertTo0to1((float)index));
            }
        }
    };

    prevModelButton.onClick = [stepModel] { stepModel(-1); };
    nextModelButton.onClick = [stepModel] { stepModel(1); };


    // Harmonics/timbre/morph show their title and description above the
    // slider. The knob's own caption is hidden; instead the title above it
    // shows the value while dragging (when values are enabled).
    for (int i = 1; i < (int)columns[0].size(); ++i)
        if (auto* knob = dynamic_cast<MacroSixKnob*>(columns[0][(size_t)i]))
        {
            if (i == 3)
            {
                knob->setLabelVisible(false);
                knob->onDragText = [this](const juce::String& valueText)
                {
                    harmonicsTitle.setText(
                        valueText.isEmpty() ? juce::String("HARMONICS") : valueText,
                        juce::dontSendNotification);
                };
            }
            else if (i == 4)
            {
                knob->setLabelVisible(false);
                knob->onDragText = [this](const juce::String& valueText)
                {
                    timbreTitle.setText(
                        valueText.isEmpty() ? juce::String("TIMBRE") : valueText,
                        juce::dontSendNotification);
                };
            }
            else if (i == 5)
            {
                knob->setLabelVisible(false);
                knob->onDragText = [this](const juce::String& valueText)
                {
                    morphTitle.setText(
                        valueText.isEmpty() ? juce::String("MORPH") : valueText,
                        juce::dontSendNotification);
                };
            }
        }


    auto subtypeChoice = std::make_unique<FilterSubtypeChoice>(processor.apvts);
    filterSubtypeControl = subtypeChoice.get();
    content.addAndMakeVisible(*subtypeChoice);
    controls.push_back(std::move(subtypeChoice));

    // Filter and envelopes are described by JSON (defaults when missing).
    filterSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    filterSection->registerComponent("filterSubtype", filterSubtypeControl);
    filterSection->build(uiSectionFile("filter.json"), "filter", defaultFilterSection());

    filterEnvSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    filterEnvSection->build(uiSectionFile("filterEnv.json"), "filterEnv",
                            defaultFilterEnvSection());

    auxEnvSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    auxEnvSection->build(uiSectionFile("auxEnv.json"), "auxEnv",
                         defaultAuxEnvSection());

    ampEnvSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    ampEnvSection->build(uiSectionFile("ampEnv.json"), "ampEnv", defaultAmpEnvSection(310));

    glideSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    glideSection->registerComponent("glideButton", &glideButton);
    glideSection->registerComponent("glideAlwaysButton", &glideAlwaysButton);
    glideSection->registerComponent("glideTimeKnob", glideTimeKnob.get());
    glideSection->registerCustomLayout(
        "glideRow", [this](juce::Rectangle<int> r, const UiNodeSpec&)
        { layoutGlideRow(r); });
    glideSection->build(uiSectionFile("glide.json"), "glide", defaultGlideSection());

    // AMP ENV / SEQ: the title switches the panel, the sequencer hides behind it.
    ampEnvTitleSwitch.setTitles("AMP ENVELOPE", "SEQUENCER");
    ampEnvTitleSwitch.onSelect = [this](int index) { setSeqPanelMode(index, true); };
    content.addAndMakeVisible(ampEnvTitleSwitch);

    for (int i = 0; i < 5; ++i)
    {
        seqFaders[(size_t)i] = std::make_unique<MacroSixKnob>(
            processor.apvts, "seqStep" + juce::String(i + 1), "",
            MacroSixKnobStyle::Vertical);
        seqFaders[(size_t)i]->setLabelVisible(false);
        seqFaders[(size_t)i]->onDragText = [this](const juce::String& valueText)
        {
            // Hide the running light while a step shows its value.
            if (seqLight != nullptr)
                seqLight->setAlpha(valueText.isEmpty() ? 1.0f : 0.0f);
        };
        content.addAndMakeVisible(*seqFaders[(size_t)i]);
    }

    seqStrip = std::make_unique<SeqFaderStrip>();
    seqStrip->onPaintValue = [this](int step, float value)
    {
        if (auto* param = processor.apvts.getParameter(
                "seqStep" + juce::String(step + 1)))
            param->setValueNotifyingHost(value);
    };
    content.addAndMakeVisible(*seqStrip);

    seqLight = std::make_unique<SeqStepLight>(
        [this] { return processor.getSeqStep(); });
    seqLight->isStepEnabled = [this](int step)
    {
        if (auto* param = processor.apvts.getRawParameterValue(
                "seqStepOn" + juce::String(step + 1)))
            return param->load() > 0.5f;

        return true;
    };
    seqLight->onStepClicked = [this](int step)
    {
        if (auto* param = processor.apvts.getParameter(
                "seqStepOn" + juce::String(step + 1)))
            param->setValueNotifyingHost(param->getValue() > 0.5f ? 0.0f : 1.0f);

        if (seqLight != nullptr)
            seqLight->repaint();
    };
    content.addAndMakeVisible(*seqLight);

    seqRangeKnob = std::make_unique<MacroSixKnob>(
        processor.apvts, "seqRange", "Range", MacroSixKnobStyle::Rotary);
    seqRateKnob = std::make_unique<MacroSixKnob>(
        processor.apvts, "seqRate", "Rate", MacroSixKnobStyle::Rotary);
    seqDivisionKnob = std::make_unique<MacroSixKnob>(
        processor.apvts, "seqDivision", "Rate", MacroSixKnobStyle::Rotary);
    seqDivisionKnob->setValueLabels(juce::StringArray{
        "128/1", "64/1", "32/1", "16/1", "8/1", "4/1", "2/1", "1/1",
        "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"});
    seqDivisionKnob->setVisible(false);
    content.addAndMakeVisible(*seqRangeKnob);
    content.addAndMakeVisible(*seqRateKnob);
    content.addAndMakeVisible(*seqDivisionKnob);

    seqSyncButton.setTooltip("Start and stop the sequencer with the host transport");
    seqSyncButton.setClickingTogglesState(true);
    content.addAndMakeVisible(seqSyncButton);
    seqSyncAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "seqSync", seqSyncButton);

    setSeqPanelMode(
        (int)processor.apvts.state.getProperty("seqPanel", 0), false);


    voiceHoldSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    voiceHoldSection->registerComponent("latchButton", &latchButton);
    voiceHoldSection->registerComponent("killButton", &killButton);
    voiceHoldSection->build(uiSectionFile("voiceHold.json"), "voiceHold",
                            defaultVoiceHoldSection());

    ampSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    ampSection->build(uiSectionFile("amp.json"), "amp", defaultAmpSection(130));

    lfoSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    lfoSection->registerComponent("lfoFreeButton", &lfoFreeButton);
    lfoSection->registerComponent("lfoModeButton", &lfoModeButton);
    lfoSection->registerComponent("lfoSyncButton", &lfoSyncButton);
    lfoSection->build(uiSectionFile("lfo.json"), "lfo", defaultLfoSection(332, 26));

    lfo2Section = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    lfo2Section->registerComponent("lfo2FreeButton", &lfo2FreeButton);
    lfo2Section->registerComponent("lfo2ModeButton", &lfo2ModeButton);
    lfo2Section->registerComponent("lfo2SyncButton", &lfo2SyncButton);
    lfo2Section->build(uiSectionFile("lfo2.json"), "lfo2", defaultLfo2Section(332, 26));

    macroOscSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    // The model texts come from the JSON (textFrom) and are resolved here.
    macroOscSection->resolveText = [this](const juce::String& source)
    {
        return modelTextFor(source);
    };
    macroOscSection->registerComponent("harmonicsTitle", &harmonicsTitle);
    macroOscSection->registerComponent("timbreTitle", &timbreTitle);
    macroOscSection->registerComponent("morphTitle", &morphTitle);
    macroOscSection->registerCustomLayout("modelRow",
                                          [this](juce::Rectangle<int> r, const UiNodeSpec&)
                                          { layoutModelRow(r); });
    macroOscSection->build(uiSectionFile("macroOsc.json"), "macroOsc",
                           defaultMacroOscSection(436, true));

    // Keep the value-in-title behaviour for the parameter captions.
    if (auto* knob = dynamic_cast<MacroSixKnob*>(
            macroOscSection->getControlForParameter("harmonics")))
        if (auto* title = dynamic_cast<juce::Label*>(
                macroOscSection->getComponent("harmonicsTitle")))
            knob->onDragText = [title](const juce::String& valueText)
            {
                title->setText(valueText.isEmpty() ? juce::String("HARMONICS") : valueText,
                               juce::dontSendNotification);
            };
    if (auto* knob = dynamic_cast<MacroSixKnob*>(
            macroOscSection->getControlForParameter("timbre")))
        if (auto* title = dynamic_cast<juce::Label*>(
                macroOscSection->getComponent("timbreTitle")))
            knob->onDragText = [title](const juce::String& valueText)
            {
                title->setText(valueText.isEmpty() ? juce::String("TIMBRE") : valueText,
                               juce::dontSendNotification);
            };
    if (auto* knob = dynamic_cast<MacroSixKnob*>(
            macroOscSection->getControlForParameter("morph")))
        if (auto* title = dynamic_cast<juce::Label*>(
                macroOscSection->getComponent("morphTitle")))
            knob->onDragText = [title](const juce::String& valueText)
            {
                title->setText(valueText.isEmpty() ? juce::String("MORPH") : valueText,
                               juce::dontSendNotification);
            };


    modMatrixSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    modMatrixSection->registerCustomLayout("modMatrix",
                                           [this](juce::Rectangle<int> r,
                                                  const UiNodeSpec& node)
                                           { layoutModMatrixSection(r, node); });
    modMatrixSection->build(uiSectionFile("modMatrix.json"), "modMatrix",
                            defaultModMatrixSection());

    scopeSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    scopeSection->registerCustomLayout("scope",
                                       [this](juce::Rectangle<int> r,
                                              const UiNodeSpec&)
                                       {
                                           if (scope != nullptr)
                                               scope->setBounds(r.getX(), r.getY(), r.getWidth(), r.getHeight());
                                       });
    scopeSection->build(uiSectionFile("scope.json"), "scope", defaultScopeSection(162));
    scopeSection->setTitleLineRightInset(100);

    filterModsSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    filterModsSection->build(uiSectionFile("filterMods.json"), "filterMods",
                             defaultFilterModsSection(322));

    const int initialFilterType =
        juce::jlimit(0, 8, (int)processor.apvts.getRawParameterValue("filterType")->load());
    filterSubtypeControl->setFilterType(initialFilterType);
    lastFilterType = initialFilterType;

    // Envelopes are built from ui/filterEnv.json and ui/ampEnv.json.


    // The voices section is built from ui/voices.json (falling back to the
    // built-in default), so text and spacing can change without recompiling.
    // Glide: two buttons and a time knob live inside the VOICES section.
    glideTimeKnob = std::make_unique<MacroSixKnob>(
        processor.apvts, "glideTime", "Time", MacroSixKnobStyle::Rotary);
    glideButton.setTooltip("Enable glide");
    glideButton.setClickingTogglesState(true);
    glideAlwaysButton.setTooltip("Glide on every note, not only when notes overlap");
    glideAlwaysButton.setClickingTogglesState(true);
    content.addAndMakeVisible(glideButton);
    content.addAndMakeVisible(glideAlwaysButton);
    content.addAndMakeVisible(*glideTimeKnob);
    glideAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "glide", glideButton);
    glideAlwaysAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "glideAlways", glideAlwaysButton);

    voicesSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    voicesSection->build(voicesSectionFile(), "voices", defaultVoicesSection());

    // LFO controls come from ui/lfo.json.
    {
        auto stylePushButton = [this](juce::Button& button)
        {
            content.addAndMakeVisible(button);
        };

        stylePushButton(lfoFreeButton);
        stylePushButton(lfoModeButton);
        stylePushButton(lfoSyncButton);
        lfoFreeButton.setClickingTogglesState(true);
        lfoModeButton.setClickingTogglesState(true);
        lfoSyncButton.setClickingTogglesState(true);
        lfoFreeAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfoFree", lfoFreeButton);
        lfoModeAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfoMode", lfoModeButton);
        lfoSyncAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfoSync", lfoSyncButton);

        stylePushButton(lfo2FreeButton);
        stylePushButton(lfo2ModeButton);
        stylePushButton(lfo2SyncButton);
        lfo2FreeButton.setClickingTogglesState(true);
        lfo2ModeButton.setClickingTogglesState(true);
        lfo2SyncButton.setClickingTogglesState(true);
        lfo2FreeAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfo2Free", lfo2FreeButton);
        lfo2ModeAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfo2Mode", lfo2ModeButton);
        lfo2SyncAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfo2Sync", lfo2SyncButton);

        columns[4].push_back(&lfoModeButton);
    }
    // (rate, delay, fade in/out are created by the LFO section builder)

    {
        auto divisionKnob = std::make_unique<MacroSixKnob>(
            processor.apvts, "lfoDivision", "LFO Rate",
            MacroSixKnobStyle::Rotary);
        divisionKnob->setValueLabels(juce::StringArray{
            "128/1", "64/1", "32/1", "16/1", "8/1", "4/1", "2/1", "1/1",
            "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"});
        divisionKnob->setVisible(false);
        content.addAndMakeVisible(*divisionKnob);
        lfoDivisionKnob = std::move(divisionKnob);
    }

    {
        auto divisionKnob = std::make_unique<MacroSixKnob>(
            processor.apvts, "lfo2Division", "LFO2 Rate",
            MacroSixKnobStyle::Rotary);
        divisionKnob->setValueLabels(juce::StringArray{
            "128/1", "64/1", "32/1", "16/1", "8/1", "4/1", "2/1", "1/1",
            "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"});
        divisionKnob->setVisible(false);
        content.addAndMakeVisible(*divisionKnob);
        lfo2DivisionKnob = std::move(divisionKnob);
    }

    lfoTitleSwitch.setTitles("LFO1", "LFO2");
    lfoTitleSwitch.onSelect = [this](int index) { setLfoPanelMode(index, true); };
    content.addAndMakeVisible(lfoTitleSwitch);

    filterEnvTitleSwitch.setTitles("FILTER ENVELOPE", "AUX ENVELOPE");
    filterEnvTitleSwitch.onSelect = [this](int index) { setEnvPanelMode(index, true); };
    content.addAndMakeVisible(filterEnvTitleSwitch);

    auto masterControl =
        std::make_unique<MacroSixKnob>(processor.apvts, "gain", "Master");
    masterControl->setLabelVisible(false);
    // The dB value appears centred underneath, like the other controls.
    masterControl->setValueBelow(true);
    masterControl->onDragText = [this](const juce::String& valueText)
    {
        masterTitle.setText(valueText.isEmpty() ? juce::String("MASTER")
                                                : valueText,
                            juce::dontSendNotification);
    };
    content.addAndMakeVisible(*masterControl);
    masterVolume = masterControl.get();
    controls.push_back(std::move(masterControl));

    presetBox.setColour(juce::ComboBox::backgroundColourId, control);
    presetBox.setColour(juce::ComboBox::textColourId, text);
    presetBox.setColour(juce::ComboBox::outlineColourId, outline);
    presetBox.setColour(juce::ComboBox::arrowColourId, accent);
    presetBox.setLookAndFeel(&squareLookAndFeel());
    presetBox.setTextWhenNothingSelected("Presets");
    presetBox.setTooltip("Load preset");
    presetBox.onChange = [this]
    {
        const auto file = selectedPresetFile();

        if (file.existsAsFile())
            loadPreset(file);
    };
    content.addAndMakeVisible(presetBox);

    auto setupPresetButton = [this](juce::TextButton& button, const juce::String& tip)
    {
        button.setTooltip(tip);
        button.setColour(juce::TextButton::buttonColourId, control);
        button.setColour(juce::TextButton::buttonOnColourId, accent.withAlpha(0.3f));
        button.setColour(juce::TextButton::textColourOffId, accent);
        button.setColour(juce::TextButton::textColourOnId, text);
        content.addAndMakeVisible(button);
    };

    setupPresetButton(presetSaveButton, "Save preset");
    setupPresetButton(presetSaveAsButton, "Save preset under a new name");
    setupPresetButton(undoButton, "Undo");
    setupPresetButton(redoButton, "Redo");
    setupPresetButton(prevPresetButton, "Previous preset");
    setupPresetButton(nextPresetButton, "Next preset");
    setupPresetButton(fullscreenButton, "Fullscreen");

    latchButton.setTooltip("Latch held notes");
    content.addAndMakeVisible(latchButton);
    latchButton.setClickingTogglesState(true);

    killButton.setTooltip("Clear latched notes");
    content.addAndMakeVisible(killButton);
    latchAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "latch", latchButton);
    killButton.onClick = [this]
    {
        processor.killLatchedNotes();
        killButton.flashFor(300);
    };

    setupPresetButton(settingsButton, "GUI options");
    settingsButton.onClick = [this]
    {
        if (settingsOverlay != nullptr)
        {
            settingsOverlay->setState(currentTheme, numbersMode);
            settingsOverlay->setBounds(getLocalBounds());
            settingsOverlay->setVisible(true);
            settingsOverlay->toFront(true);
        }
    };

    auto setupHistoryCaption = [this](juce::Label& label, const juce::String& caption)
    {
        label.setText(caption, juce::dontSendNotification);
        label.setFont(juce::Font(juce::FontOptions(9.0f)));
        label.setColour(juce::Label::textColourId, dimText);
        label.setJustificationType(juce::Justification::centred);
        label.setInterceptsMouseClicks(false, false);
        content.addAndMakeVisible(label);
    };

    setupHistoryCaption(undoLabel, "UNDO");
    setupHistoryCaption(redoLabel, "REDO");


    auto stepPreset = [this](int delta)
    {
        const int count = (int)presetFiles.size();

        if (count == 0)
            return;

        int index = presetBox.getSelectedId() - 1;

        if (index < 0)
            index = delta > 0 ? -1 : 0;

        index = (index + delta + count) % count;
        loadPreset(presetFiles[(size_t)index]);
    };

    prevPresetButton.onClick = [stepPreset] { stepPreset(-1); };
    nextPresetButton.onClick = [stepPreset] { stepPreset(1); };

    undoButton.onClick = [this]
    {
        if (auto* um = processor.apvts.undoManager)
        {
            um->undo();
            updateHistoryButtons();
        }
    };

    redoButton.onClick = [this]
    {
        if (auto* um = processor.apvts.undoManager)
        {
            um->redo();
            updateHistoryButtons();
        }
    };

    updateHistoryButtons();

    presetSaveButton.onClick = [this]
    {
        const auto file = selectedPresetFile();

        if (file.existsAsFile())
            confirmOverwrite(file);
        else
            showSavePresetDialog();
    };

    presetSaveAsButton.onClick = [this] { showSavePresetDialog(); };

    installFactoryPresets();
    refreshPresetList();

    for (int i = 0; i < 5; ++i)
    {
        const auto prefix = juce::String("mod") + juce::String(i + 1);

        auto& src = modSourceBox[(size_t)i];
        src.setColour(juce::ComboBox::backgroundColourId, control);
        src.setColour(juce::ComboBox::textColourId, text);
        src.setColour(juce::ComboBox::outlineColourId, outline);
        src.setColour(juce::ComboBox::arrowColourId, accent);
        src.setLookAndFeel(&squareLookAndFeel());
        // The item list comes from the parameter, so UI and DSP can never differ.
        if (auto* sourceParam = dynamic_cast<juce::AudioParameterChoice*>(
                processor.apvts.getParameter(prefix + "Source")))
            src.addItemList(sourceParam->getAllValueStrings(), 1);
        src.setTooltip("Mod source");
        setComboTextFont(src, 10.0f);
        content.addAndMakeVisible(src);
        modSourceAttachment[(size_t)i] =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                processor.apvts, prefix + "Source", src);

        auto& dst = modDestBox[(size_t)i];
        dst.setColour(juce::ComboBox::backgroundColourId, control);
        dst.setColour(juce::ComboBox::textColourId, text);
        dst.setColour(juce::ComboBox::outlineColourId, outline);
        dst.setColour(juce::ComboBox::arrowColourId, accent);
        dst.setLookAndFeel(&squareLookAndFeel());
        if (auto* destParam = dynamic_cast<juce::AudioParameterChoice*>(
                processor.apvts.getParameter(prefix + "Dest")))
            dst.addItemList(destParam->getAllValueStrings(), 1);
        dst.setTooltip("Mod destination");
        setComboTextFont(dst, 10.0f);
        content.addAndMakeVisible(dst);
        modDestAttachment[(size_t)i] =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                processor.apvts, prefix + "Dest", dst);

        auto& amt = modAmountSlider[(size_t)i];
        amt.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        amt.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        amt.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f,
                                juce::MathConstants<float>::pi * 2.8f,
                                true);
        amt.setLookAndFeel(&squareLookAndFeel());
        amt.setColour(juce::Slider::backgroundColourId, outline);
        amt.setColour(juce::Slider::trackColourId, accent.withAlpha(0.35f));
        amt.setColour(juce::Slider::thumbColourId, accent);
        amt.setColour(juce::Slider::textBoxTextColourId, text);
        amt.setColour(juce::Slider::textBoxOutlineColourId,
                      juce::Colours::transparentBlack);
        amt.setColour(juce::Slider::textBoxBackgroundColourId,
                      juce::Colours::transparentBlack);
        amt.setRange(-100.0, 100.0, 1.0);
        amt.setDisplayDecimals(0);
        amt.setShowZeroCentre(true);
        amt.setDoubleClickReturnValue(true, 0.0);
        amt.setTooltip("Mod amount");
        content.addAndMakeVisible(amt);

        auto& valueLabel = modAmountValue[(size_t)i];
        valueLabel.setJustificationType(juce::Justification::centred);
        valueLabel.setColour(juce::Label::textColourId, text);
        valueLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
        content.addAndMakeVisible(valueLabel);

        modAmountAttachment[(size_t)i] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                processor.apvts, prefix + "Amount", amt);

        auto* sliderPtr = &amt;
        auto* labelPtr = &valueLabel;
        amt.onValueChange = [this, sliderPtr, labelPtr]
        {
            labelPtr->setText(sliderPtr->getTextFromValue(sliderPtr->getValue()),
                              juce::dontSendNotification);

            if (sliderPtr->isMouseButtonDown()
                && (numbersMode == 1
                    || juce::ModifierKeys::getCurrentModifiers().isShiftDown()))
                labelPtr->setVisible(true);
        };
        amt.onDragStart = [this, sliderPtr, labelPtr]
        {
            if (numbersMode != 1
                && !juce::ModifierKeys::getCurrentModifiers().isShiftDown())
                return;

            labelPtr->setText(sliderPtr->getTextFromValue(sliderPtr->getValue()),
                              juce::dontSendNotification);
            labelPtr->setVisible(true);
        };
        amt.onDragEnd = [labelPtr] { labelPtr->setVisible(false); };
        amt.onRightMouse = [sliderPtr, labelPtr](bool down)
        {
            if (down)
            {
                labelPtr->setText(
                    sliderPtr->getTextFromValue(sliderPtr->getValue()),
                    juce::dontSendNotification);
                labelPtr->setVisible(true);
            }
            else
            {
                labelPtr->setVisible(false);
            }
        };
        valueLabel.setText(amt.getTextFromValue(amt.getValue()),
                           juce::dontSendNotification);
        valueLabel.setVisible(false);
    }

    auto setupMiniHeader = [this](juce::Label& label, const juce::String& labelText)
    {
        label.setText(labelText, juce::dontSendNotification);
        label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        label.setColour(juce::Label::textColourId, accent);
        label.setJustificationType(juce::Justification::centredLeft);
        content.addAndMakeVisible(label);
    };

    setupMiniHeader(modSourceHeader, "SOURCE");
    setupMiniHeader(modDestHeader, "DEST");
    setupMiniHeader(modAmountHeader, "AMOUNT");
    modAmountHeader.setJustificationType(juce::Justification::centredRight);
    content.addAndMakeVisible(modSeparator);

    auto setupEgLabel = [this](juce::Label& label, const juce::String& labelText)
    {
        label.setText(labelText, juce::dontSendNotification);
        label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        label.setColour(juce::Label::textColourId, accent);
        label.setJustificationType(juce::Justification::centredLeft);
        content.addAndMakeVisible(label);
    };

    setupEgLabel(tuningLabel, "TUNING");
    setupEgLabel(masterTitle, "MASTER");
    setupEgLabel(harmonicsTitle, "HARMONICS");
    setupEgLabel(timbreTitle, "TIMBRE");
    setupEgLabel(morphTitle, "MORPH");

    // Steal mode / voice phase captions are part of the JSON-driven section.

    // The large column headers are gone; the first column uses a compact
    // heading in the same style as TUNING.
    for (auto& label : sectionLabels)
        label.setVisible(false);

    auto scopeComponent = std::make_unique<ScopeComponent>(processor);
    scopeComponent->setFramed(true);
    scope = std::move(scopeComponent);
    content.addAndMakeVisible(*scope);

    auto meter = std::make_unique<LevelMeter>(processor);
    levelMeter = std::move(meter);
    content.addAndMakeVisible(*levelMeter);

    updateModelText();

    const bool lfoFree =
        processor.apvts.getRawParameterValue("lfoFree")->load() > 0.5f;
    lastLfoSync =
        (int)processor.apvts.getRawParameterValue("lfoSync")->load() == 1
        && !lfoFree;

    if (auto* rate = lfoSection != nullptr
                         ? lfoSection->getControlForParameter("lfoRate")
                         : nullptr)
        rate->setVisible(!lastLfoSync);

    if (lfoDivisionKnob != nullptr)
        lfoDivisionKnob->setVisible(lastLfoSync);

    lfoSyncButton.setEnabled(!lfoFree);
    lfoSyncButton.setAlpha(lfoFree ? 0.4f : 1.0f);

    const bool lfo2Free =
        processor.apvts.getRawParameterValue("lfo2Free")->load() > 0.5f;
    lastLfo2Sync =
        (int)processor.apvts.getRawParameterValue("lfo2Sync")->load() == 1
        && !lfo2Free;
    lfo2SyncButton.setEnabled(!lfo2Free);
    lfo2SyncButton.setAlpha(lfo2Free ? 0.4f : 1.0f);

    if (auto* rate = lfo2Section != nullptr
                         ? lfo2Section->getControlForParameter("lfo2Rate")
                         : nullptr)
        rate->setVisible(!lastLfo2Sync);

    if (lfo2DivisionKnob != nullptr)
        lfo2DivisionKnob->setVisible(lastLfo2Sync);

    setLfoPanelMode(
        (int)processor.apvts.state.getProperty("lfoPanel", 0), false);
    setEnvPanelMode(
        (int)processor.apvts.state.getProperty("envPanel", 0), false);

    applyNumbersMode();

    settingsOverlay = std::make_unique<GuiSettingsOverlay>(
        loadGuiSettingsTexts(uiSectionFile("settings.json")));
    settingsOverlay->onThemeSelected = [this](int index) { setTheme(index, true); };
    settingsOverlay->onNumbersModeSelected =
        [this](int mode) { setNumbersMode(mode, true); };
    settingsOverlay->onClose = [this] { settingsOverlay->setVisible(false); };
    settingsOverlay->onRescan = [this] { refreshPresetList(); };
    settingsOverlay->onOpenFolder = [this]
    {
        // Open the presets folder itself. revealToUser() would show its parent
        // with the folder selected, which looks like "one level too high".
        auto dir = presetDirectory();
        dir.createDirectory();
        dir.startAsProcess();
    };
    addChildComponent(*settingsOverlay);
    settingsOverlay->setVisible(false);
    settingsOverlay->setState(currentTheme, numbersMode);

    auto versionText = juce::String(POLY_VERSION_STRING);

    if (versionText.endsWith(".0"))
        versionText = versionText.dropLastCharacters(2);

    settingsOverlay->setAboutInfo(juce::String("Version ") + versionText,
                                  "https://github.com/studioBischof/polyPlaits");
    settingsOverlay->onReloadUi = [this] { reloadVoicesSection(); };
    settingsOverlay->setReloadVisible(true);

    startTimer(150);
    resized();
    setTheme((int)processor.apvts.state.getProperty("theme", 1), false);

    hostStateSeen = processor.hasHostStateRestored();

    const auto storedPreset =
        processor.apvts.state.getProperty("preset", "").toString();

    if (storedPreset.isNotEmpty())
    {
        selectPresetByName(storedPreset);
    }
    else if (processor.shouldSelectDefaultPreset())
    {
        const auto initFile = presetDirectory().getChildFile("Init.xml");

        if (selectPresetByName(initFile.getFileName()))
            processor.apvts.state.setProperty(
                "preset", initFile.getFileName(), nullptr);
    }

    lastPresetProperty =
        processor.apvts.state.getProperty("preset", "").toString();
}

void MacroSixEditor::toggleTheme()
{
    setTheme((currentTheme + 1) % 3, true);
}

void MacroSixEditor::setTheme(int index, bool saveToState)
{
    currentTheme = polytheme::clampTheme(index);
    polytheme::applyPalette(currentTheme);

    if (saveToState)
        processor.apvts.state.setProperty("theme", currentTheme, nullptr);

    applyTheme();
}

void MacroSixEditor::applyTheme()
{
    styleComponentForTheme(content);

    if (settingsOverlay != nullptr)
    {
        styleComponentForTheme(*settingsOverlay);
        settingsOverlay->setState(currentTheme, numbersMode);
        settingsOverlay->repaint();
    }

    // The dialog is a sibling of the content, so it needs its colours updated
    // explicitly when the theme changes.
    if (presetDialog != nullptr)
    {
        presetDialog->applyTheme();
        presetDialog->repaint();
    }

    // Role-specific label colours.
    titleLabel.setColour(juce::Label::textColourId, text);
    subtitleLabel.setColour(juce::Label::textColourId, dimText);
    const auto historyCaptionColour =
        atariLook ? dimText : accent.withAlpha(0.75f);
    undoLabel.setColour(juce::Label::textColourId, historyCaptionColour);
    redoLabel.setColour(juce::Label::textColourId, historyCaptionColour);

    for (auto& label : sectionLabels)
        label.setColour(juce::Label::textColourId, accent);

    tuningLabel.setColour(juce::Label::textColourId, accent);
    masterTitle.setColour(juce::Label::textColourId, accent);
    harmonicsTitle.setColour(juce::Label::textColourId, accent);
    timbreTitle.setColour(juce::Label::textColourId, accent);
    morphTitle.setColour(juce::Label::textColourId, accent);
    modSourceHeader.setColour(juce::Label::textColourId, accent);
    modDestHeader.setColour(juce::Label::textColourId, accent);
    modAmountHeader.setColour(juce::Label::textColourId, accent);

    presetBox.setColour(juce::ComboBox::textColourId, text);
    presetBox.setTextWhenNothingSelected(presetFiles.empty() ? "No presets" : "Presets");
    presetBox.setSelectedId(presetBox.getSelectedId(),
                            juce::dontSendNotification);

    auto& lf = squareLookAndFeel();
    lf.setColour(juce::ComboBox::textColourId, text);
    lf.setColour(juce::ComboBox::backgroundColourId, control);
    lf.setColour(juce::ComboBox::outlineColourId, outline);
    lf.setColour(juce::ComboBox::arrowColourId, accent);
    lf.setColour(juce::PopupMenu::backgroundColourId, panel);
    lf.setColour(juce::PopupMenu::textColourId, text);
    lf.setColour(juce::PopupMenu::highlightedBackgroundColourId,
                 accent.withAlpha(0.18f));
    lf.setColour(juce::PopupMenu::highlightedTextColourId, text);
    lf.setColour(juce::PopupMenu::headerTextColourId, dimText);

    if (scope != nullptr)
        scope->repaint();

    if (levelMeter != nullptr)
        levelMeter->repaint();

    updateHistoryButtons();

    content.repaint();
    repaint();
}

void MacroSixEditor::setNumbersMode(int mode, bool saveToState)
{
    numbersMode = juce::jlimit(0, 1, mode);

    if (saveToState)
        processor.apvts.state.setProperty("numbersMode", numbersMode, nullptr);

    applyNumbersMode();

    if (settingsOverlay != nullptr)
        settingsOverlay->setState(currentTheme, numbersMode);
}

void MacroSixEditor::applyNumbersMode()
{
    const bool showValues = numbersMode == 1;

    for (auto& control : controls)
        if (auto* knob = dynamic_cast<MacroSixKnob*>(control.get()))
            knob->setValuesEnabled(showValues);

    for (auto* section : { voicesSection.get(), filterSection.get(),
                           filterEnvSection.get(), auxEnvSection.get(),
                           ampEnvSection.get(), voiceHoldSection.get(), ampSection.get(),
                           lfoSection.get(), lfo2Section.get(), filterModsSection.get(),
                           macroOscSection.get() })
        if (section != nullptr)
            for (auto& control : section->getControls())
                if (auto* knob = dynamic_cast<MacroSixKnob*>(control.get()))
                    knob->setValuesEnabled(showValues);

    if (lfoDivisionKnob != nullptr)
        lfoDivisionKnob->setValuesEnabled(showValues);

    if (lfo2DivisionKnob != nullptr)
        lfo2DivisionKnob->setValuesEnabled(showValues);

    if (seqDivisionKnob != nullptr)
        seqDivisionKnob->setValuesEnabled(showValues);

    if (glideTimeKnob != nullptr)
        glideTimeKnob->setValuesEnabled(showValues);

    for (auto& label : modAmountValue)
        label.setVisible(false);
}

void MacroSixEditor::installFactoryPresets()
{
    const auto dir = presetDirectory();

    // Never overwrite an existing bank: only fill an empty folder.
    if (! dir.findChildFiles(juce::File::findFiles, false, "*.xml").isEmpty())
        return;

    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        int size = 0;
        const char* data =
            BinaryData::getNamedResource(BinaryData::namedResourceList[i], size);

        if (data == nullptr || size <= 0)
            continue;

        const auto name = juce::File(BinaryData::originalFilenames[i]).getFileName();
        dir.getChildFile(name).replaceWithData(data, (size_t) size);
    }
}

juce::File MacroSixEditor::presetDirectory() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                   .getChildFile("polyPlaits")
                   .getChildFile("Presets");

    dir.createDirectory();
    return dir;
}

juce::File MacroSixEditor::selectedPresetFile() const
{
    const int index = presetBox.getSelectedId() - 1;

    if (juce::isPositiveAndBelow(index, (int)presetFiles.size()))
        return presetFiles[(size_t)index];

    return {};
}

juce::String MacroSixEditor::selectedPresetName() const
{
    return selectedPresetFile().getFileName();
}

void MacroSixEditor::syncPresetSelection()
{
    const auto storedPreset =
        processor.apvts.state.getProperty("preset", "").toString();

    const bool hostJustRestored =
        !hostStateSeen && processor.hasHostStateRestored();

    if (hostJustRestored)
        hostStateSeen = true;

    if (hostJustRestored || storedPreset != lastPresetProperty)
    {
        lastPresetProperty = storedPreset;

        if (storedPreset.isEmpty())
            presetBox.setSelectedId(0, juce::dontSendNotification);
        else
            selectPresetByName(storedPreset);
    }
}

void MacroSixEditor::savePresetToFile(const juce::File& file)
{
    writePreset(file);
}

void MacroSixEditor::loadPresetFromFile(const juce::File& file)
{
    auto xml = juce::XmlDocument::parse(file);

    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml(*xml);
    state.removeProperty("theme", nullptr);
    applyPresetLoad(file, state, currentTheme);
}

bool MacroSixEditor::selectPresetByName(const juce::String& fileName)
{
    for (size_t i = 0; i < presetFiles.size(); ++i)
        if (presetFiles[i].getFileName().equalsIgnoreCase(fileName))
        {
            presetBox.setSelectedId((int)i + 1, juce::dontSendNotification);
            return true;
        }

    presetBox.setSelectedId(0, juce::dontSendNotification);
    return false;
}

void MacroSixEditor::refreshPresetList()
{
    const auto previous = selectedPresetFile();
    presetFiles.clear();

    for (const auto& entry : presetDirectory().findChildFiles(juce::File::findFiles,
                                                              false, "*.xml"))
        presetFiles.push_back(entry);

    std::sort(presetFiles.begin(), presetFiles.end(),
              [](const juce::File& a, const juce::File& b)
              {
                  return a.getFileNameWithoutExtension()
                             .compareIgnoreCase(b.getFileNameWithoutExtension()) < 0;
              });

    presetBox.clear(juce::dontSendNotification);

    for (size_t i = 0; i < presetFiles.size(); ++i)
        presetBox.addItem(presetFiles[i].getFileNameWithoutExtension(), (int)i + 1);

    presetBox.setTextWhenNothingSelected(presetFiles.empty() ? "No presets" : "Presets");

    int id = 0;

    if (previous != juce::File())
        for (size_t i = 0; i < presetFiles.size(); ++i)
            if (presetFiles[i] == previous)
            {
                id = (int)i + 1;
                break;
            }

    if (id == 0)
    {
        const auto stored = processor.apvts.state.getProperty("preset", "").toString();

        if (stored.isNotEmpty())
            for (size_t i = 0; i < presetFiles.size(); ++i)
                if (presetFiles[i].getFileName().equalsIgnoreCase(stored))
                {
                    id = (int)i + 1;
                    break;
                }
    }

    presetBox.setSelectedId(id, juce::dontSendNotification);

    const bool canStep = presetFiles.size() > 1;
    prevPresetButton.setEnabled(canStep);
    nextPresetButton.setEnabled(canStep);
}

void MacroSixEditor::applyPresetLoad(const juce::File& file,
                                     const juce::ValueTree& state, int theme)
{
    processor.loadState(state);
    processor.apvts.state.setProperty("theme", theme, nullptr);
    processor.apvts.state.setProperty("numbersMode", numbersMode, nullptr);
    processor.clearDefaultPresetLoaded();

    const auto presetName = file.getFileName();
    processor.apvts.state.setProperty("preset", presetName, nullptr);
    selectPresetByName(presetName);
    lastPresetProperty = presetName;

    setTheme(theme, false);
    applyNumbersMode();
}

void MacroSixEditor::loadPreset(const juce::File& file)
{
    auto xml = juce::XmlDocument::parse(file);

    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml(*xml);

    // The theme belongs to the plugin state, not to presets. Presets saved by
    // older versions may still contain it, so drop it before loading and keep
    // the current theme.
    const int theme = (int)processor.apvts.state.getProperty("theme", currentTheme);
    state.removeProperty("theme", nullptr);
    state.removeProperty("numbersMode", nullptr);
    state.removeProperty("seqPanel", nullptr);

    // Briefly fade out, swap the state while silent, then fade back in so a
    // preset change does not click.
    const int generation = ++presetLoadGeneration;
    processor.beginPresetFadeOut();

    juce::Component::SafePointer<MacroSixEditor> safeThis(this);
    juce::Timer::callAfterDelay(
        40, [safeThis, file, state, theme, generation]
        {
            if (safeThis == nullptr || generation != safeThis->presetLoadGeneration)
                return;

            safeThis->applyPresetLoad(file, state, theme);
            safeThis->processor.endPresetFadeOut();
        });
}

void MacroSixEditor::writePreset(const juce::File& file)
{
    auto state = processor.apvts.copyState();
    state.setProperty("ladderOrder", 2, nullptr);
    state.setProperty("lfoShapeOrder", 2, nullptr);
    state.setProperty("envModeOrder", 3, nullptr);
    state.setProperty("oscTriggerOrder", 2, nullptr);
    state.setProperty("filterTypeOrder", 2, nullptr);
    state.setProperty("harmonicsOrder", 2, nullptr);
    state.setProperty("timbreOrder", 2, nullptr);
    state.setProperty("bipolarDefaultsFixed", 2, nullptr);
    state.setProperty("preset", file.getFileName(), nullptr);
    // Presets must not carry the theme; it is part of the plugin/DAW state.
    state.removeProperty("theme", nullptr);
    state.removeProperty("numbersMode", nullptr);
    state.removeProperty("seqPanel", nullptr);
    auto xml = state.createXml();

    if (xml == nullptr)
        return;

    file.getParentDirectory().createDirectory();

    if (!xml->writeTo(file))
    {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::WarningIcon, "Preset",
            "Could not write\n" + file.getFullPathName(), "OK", this);
        return;
    }

    processor.clearDefaultPresetLoaded();

    const auto presetName = file.getFileName();
    processor.apvts.state.setProperty("preset", presetName, nullptr);
    lastPresetProperty = presetName;

    refreshPresetList();

    for (size_t i = 0; i < presetFiles.size(); ++i)
        if (presetFiles[i] == file)
        {
            presetBox.setSelectedId((int)i + 1, juce::dontSendNotification);
            break;
        }
}

void MacroSixEditor::showSavePresetDialog()
{
    const auto selected = selectedPresetFile();
    const auto initial = selected.existsAsFile()
                             ? selected.getFileNameWithoutExtension() + " Copy"
                             : juce::String("Preset");

    showPresetDialog("Save Preset as:", {}, initial, "Save",
                     [this](const juce::String& raw)
                     {
                         auto name = raw.trim();

                         for (auto c : { '\\', '/', ':', '*', '?', '"', '<', '>', '|' })
                             name = name.replaceCharacter(c, '_');

                         name = name.trimCharactersAtStart(".").substring(0, 96).trim();

                         if (name.isEmpty())
                             return;

                         const auto file = presetDirectory().getChildFile(name + ".xml");

                         if (file.existsAsFile())
                             confirmOverwrite(file);
                         else
                             writePreset(file);
                     });
}

void MacroSixEditor::confirmOverwrite(const juce::File& file)
{
    showPresetDialog("Overwrite \"" + file.getFileNameWithoutExtension() + "\"?",
                     {}, {}, "Overwrite",
                     [this, file](const juce::String&) { writePreset(file); });
}

void MacroSixEditor::showPresetDialog(const juce::String& title,
                                      const juce::String& message,
                                      const juce::String& initialName,
                                      const juce::String& acceptText,
                                      std::function<void(const juce::String&)> onAccept)
{
    if (presetDialog == nullptr)
    {
        presetDialog = std::make_unique<PresetNameDialog>();
        addChildComponent(*presetDialog);
    }

    // Give the dialog its final size first: configure() lays the name field out,
    // and at zero width the text editor scrolls the name out of view.
    presetDialog->setBounds(getLocalBounds());
    presetDialog->configure(title, message, initialName, acceptText);
    presetDialog->onCancel = [this]
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible(false);
    };
    presetDialog->onAccept = [this, onAccept](const juce::String& value)
    {
        if (presetDialog != nullptr)
            presetDialog->setVisible(false);

        if (onAccept != nullptr)
            onAccept(value);
    };

    presetDialog->setVisible(true);
    presetDialog->toFront(true);
    presetDialog->focusFirstControl();
}

void MacroSixEditor::timerCallback()
{
    const bool lfoFree =
        processor.apvts.getRawParameterValue("lfoFree")->load() > 0.5f;
    const bool synced =
        (int)processor.apvts.getRawParameterValue("lfoSync")->load() == 1
        && !lfoFree;

    lfoSyncButton.setEnabled(!lfoFree);
    lfoSyncButton.setAlpha(lfoFree ? 0.4f : 1.0f);

    const bool lfo2Free =
        processor.apvts.getRawParameterValue("lfo2Free")->load() > 0.5f;
    const bool lfo2Synced =
        (int)processor.apvts.getRawParameterValue("lfo2Sync")->load() == 1
        && !lfo2Free;
    lfo2SyncButton.setEnabled(!lfo2Free);
    lfo2SyncButton.setAlpha(lfo2Free ? 0.4f : 1.0f);

    if (lfo2Synced != lastLfo2Sync)
    {
        lastLfo2Sync = lfo2Synced;

        if (auto* rate = lfo2Section != nullptr
                             ? lfo2Section->getControlForParameter("lfo2Rate")
                             : nullptr)
            rate->setVisible(lfoPanelMode == 1 && !lfo2Synced);

        if (lfo2DivisionKnob != nullptr)
            lfo2DivisionKnob->setVisible(lfoPanelMode == 1 && lfo2Synced);
    }

    if (synced != lastLfoSync)
    {
        lastLfoSync = synced;

        if (auto* rate = lfoSection != nullptr
                             ? lfoSection->getControlForParameter("lfoRate")
                             : nullptr)
            rate->setVisible(lfoPanelMode == 0 && !synced);

        if (lfoDivisionKnob != nullptr)
            lfoDivisionKnob->setVisible(lfoPanelMode == 0 && synced);
    }

    const bool seqSynced =
        processor.apvts.getRawParameterValue("seqSync")->load() > 0.5f;
    const bool seqPanelVisible = seqPanelMode == 1;

    if (seqRateKnob != nullptr)
        seqRateKnob->setVisible(seqPanelVisible && !seqSynced);

    if (seqDivisionKnob != nullptr)
        seqDivisionKnob->setVisible(seqPanelVisible && seqSynced);

    const int savedTheme =
        (int)processor.apvts.state.getProperty("theme", 1);

    if (savedTheme != currentTheme)
        setTheme(savedTheme, false);

    syncPresetSelection();

    const int model =
        juce::jlimit(0, 15, (int)processor.apvts.getRawParameterValue("shape")->load());

    if (model != lastModel)
        updateModelText();

    const int filterType =
        juce::jlimit(0, 8, (int)processor.apvts.getRawParameterValue("filterType")->load());

    if (filterType != lastFilterType && filterSubtypeControl != nullptr)
    {
        filterSubtypeControl->setFilterType(filterType);
        lastFilterType = filterType;
    }

    // Grey out Unison when the voice count cannot supply the whole stack.
    if (voicesSection != nullptr)
        if (auto* unison = dynamic_cast<MacroSixKnob*>(
                voicesSection->getControlForParameter("unison")))
        {
            const int voices = (int)processor.apvts
                                   .getRawParameterValue("voiceCount")->load();
            const int unisonCount = (int)processor.apvts
                                        .getRawParameterValue("unison")->load();
            unison->setCentreValueDimmed(unisonCount > voices);
        }

    updateHistoryButtons();
}

void MacroSixEditor::updateHistoryButtons()
{
    auto* um = processor.apvts.undoManager;
    const bool canUndo = um != nullptr && um->canUndo();
    const bool canRedo = um != nullptr && um->canRedo();

    undoButton.setEnabled(canUndo);
    redoButton.setEnabled(canRedo);
    undoButton.setColour(juce::TextButton::textColourOffId,
                         canUndo ? accent : dimText);
    redoButton.setColour(juce::TextButton::textColourOffId,
                         canRedo ? accent : dimText);
}

void MacroSixEditor::updateModelText()
{
    const int model =
        juce::jlimit(0, 15, (int)processor.apvts.getRawParameterValue("shape")->load());
    const auto& info = plaitsModelInfo()[(size_t)model];

    if (macroOscSection != nullptr)
        macroOscSection->refreshTexts();

    lastModel = model;
    resized();
}

juce::String MacroSixEditor::modelTextFor(const juce::String& source) const
{
    const int model =
        juce::jlimit(0, 15, (int)processor.apvts.getRawParameterValue("shape")->load());
    const auto& info = plaitsModelInfo()[(size_t)model];

    if (source == "model.description")
        return info.description;
    if (source == "model.harmonics")
        return info.harmonics;
    if (source == "model.timbre")
        return info.timbre;
    if (source == "model.morph")
        return info.morph;

    return {};
}

void MacroSixEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);
}

juce::File MacroSixEditor::uiSectionFile(const juce::String& fileName) const
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("polyPlaits")
        .getChildFile("ui")
        .getChildFile(fileName);
}

juce::File MacroSixEditor::voicesSectionFile() const
{
    return uiSectionFile("voices.json");
}

void MacroSixEditor::reloadVoicesSection()
{
    if (voicesSection != nullptr)
        voicesSection->build(voicesSectionFile(), "voices", defaultVoicesSection());

    resized();
    applyNumbersMode();
    content.repaint();
}

void MacroSixEditor::setLfoPanelMode(int mode, bool store)
{
    lfoPanelMode = juce::jlimit(0, 1, mode);
    lfoTitleSwitch.setActiveIndex(lfoPanelMode);

    const bool first = lfoPanelMode == 0;

    if (lfoSection != nullptr)
        lfoSection->setVisible(first);

    if (lfo2Section != nullptr)
        lfo2Section->setVisible(!first);

    lfoFreeButton.setVisible(first);
    lfoModeButton.setVisible(first);
    lfoSyncButton.setVisible(first);
    lfo2FreeButton.setVisible(!first);
    lfo2ModeButton.setVisible(!first);
    lfo2SyncButton.setVisible(!first);

    if (auto* rate = lfoSection != nullptr
                         ? lfoSection->getControlForParameter("lfoRate")
                         : nullptr)
        rate->setVisible(first && !lastLfoSync);

    if (lfoDivisionKnob != nullptr)
        lfoDivisionKnob->setVisible(first && lastLfoSync);

    if (auto* rate = lfo2Section != nullptr
                         ? lfo2Section->getControlForParameter("lfo2Rate")
                         : nullptr)
        rate->setVisible(!first && !lastLfo2Sync);

    if (lfo2DivisionKnob != nullptr)
        lfo2DivisionKnob->setVisible(!first && lastLfo2Sync);

    processor.setScopeLfoIndex(lfoPanelMode + 1);

    if (scope != nullptr)
        scope->repaint();

    if (store)
        processor.apvts.state.setProperty("lfoPanel", lfoPanelMode, nullptr);
}

void MacroSixEditor::setEnvPanelMode(int mode, bool store)
{
    envPanelMode = juce::jlimit(0, 1, mode);
    filterEnvTitleSwitch.setActiveIndex(envPanelMode);

    if (filterEnvSection != nullptr)
        filterEnvSection->setVisible(envPanelMode == 0);

    if (auxEnvSection != nullptr)
        auxEnvSection->setVisible(envPanelMode == 1);

    if (store)
        processor.apvts.state.setProperty("envPanel", envPanelMode, nullptr);
}

void MacroSixEditor::setSeqPanelMode(int mode, bool store)
{
    seqPanelMode = juce::jlimit(0, 1, mode);
    ampEnvTitleSwitch.setActiveIndex(seqPanelMode);

    const bool seqOn = seqPanelMode == 1;

    if (ampEnvSection != nullptr)
        for (auto& control : ampEnvSection->getControls())
            control->setVisible(!seqOn);

    for (auto& fader : seqFaders)
        if (fader != nullptr)
            fader->setVisible(seqOn);

    if (seqLight != nullptr)
        seqLight->setVisible(seqOn);

    if (seqStrip != nullptr)
        seqStrip->setVisible(seqOn);

    if (seqRangeKnob != nullptr)
        seqRangeKnob->setVisible(seqOn);

    const bool seqSynced =
        processor.apvts.getRawParameterValue("seqSync")->load() > 0.5f;

    if (seqRateKnob != nullptr)
        seqRateKnob->setVisible(seqOn && !seqSynced);

    if (seqDivisionKnob != nullptr)
        seqDivisionKnob->setVisible(seqOn && seqSynced);

    seqSyncButton.setVisible(seqOn);

    if (store)
        processor.apvts.state.setProperty("seqPanel", seqPanelMode, nullptr);
}

void MacroSixEditor::layoutGlideRow(juce::Rectangle<int> frame)
{
    constexpr int buttonWidth = 66;
    constexpr int gap = 6;
    const int buttonY = frame.getY() + (frame.getHeight() - 28) / 2;

    glideButton.setBounds(frame.getX(), buttonY, buttonWidth, 28);
    glideAlwaysButton.setBounds(frame.getX() + buttonWidth + gap, buttonY,
                                buttonWidth, 28);

    if (glideTimeKnob != nullptr)
    {
        // Centre the circle on the button row; the caption sits below it.
        glideTimeKnob->setBounds(frame.getX() + 150, buttonY + 1, 38, 40);
    }
}

void MacroSixEditor::layoutModelRow(juce::Rectangle<int> frame)
{
    // Model dropdown plus the two navigation arrows.
    if (! columns[0].empty())
        columns[0][0]->setBounds(frame.getX(), frame.getY(), 138, 28);

    prevModelButton.setBounds(frame.getX() + 142, frame.getY(), 28, 28);
    nextModelButton.setBounds(frame.getX() + 172, frame.getY(), 28, 28);
}

void MacroSixEditor::layoutModMatrixSection(juce::Rectangle<int> frame,
                                            const UiNodeSpec& node)
{
    const int x = frame.getX();
    const int y = frame.getY();

    auto headerText = [&node](int index, const juce::String& fallback)
    {
        return index < node.labels.size() ? node.labels[index] : fallback;
    };

    modSourceHeader.setText(headerText(0, "SOURCE"), juce::dontSendNotification);
    modDestHeader.setText(headerText(1, "DEST"), juce::dontSendNotification);
    modAmountHeader.setText(headerText(2, "AMOUNT"), juce::dontSendNotification);

    // Content spans the same 200 px as the dropdown sections (12 px inset each side).
    // Wide dropdowns, then a short gap and the amount knob right at the inner
    // edge of the frame.
    modSourceHeader.setBounds(x - 6, y + 32, 78, 14);
    modDestHeader.setBounds(x + 76, y + 32, 78, 14);
    // Right aligned so the final T ends where the circle ends; the label box
    // extends a few pixels past the content edge to cancel the side bearing.
    modAmountHeader.setBounds(x + 139, y + 32, 62, 14);

    for (int i = 0; i < 5; ++i)
    {
        const int rowY = y + 50 + i * 42;
        modSourceBox[(size_t) i].setBounds(x, rowY, 78, 28);
        modDestBox[(size_t) i].setBounds(x + 82, rowY, 78, 28);
        modAmountSlider[(size_t) i].setBounds(x + 172, rowY + 3, 24, 24);
        modAmountValue[(size_t) i].setBounds(x + 162, rowY + 30, 40, 12);
    }
}

void MacroSixEditor::resized()
{
    content.setBounds(0, 0, 1220, 696);

    const float scale =
        juce::jmin((float)getWidth() / 1220.0f, (float)getHeight() / 696.0f);
    const float offsetX = ((float)getWidth() - 1220.0f * scale) * 0.5f;
    const float offsetY = ((float)getHeight() - 696.0f * scale) * 0.5f;

    content.setTransform(
        juce::AffineTransform::scale(scale).translated(offsetX, offsetY));

    if (settingsOverlay != nullptr)
        settingsOverlay->setBounds(getLocalBounds());

    if (presetDialog != nullptr)
        presetDialog->setBounds(getLocalBounds());

    if (modelChoice != nullptr)
        modelChoice->setPopupScale(scale);

    titleLabel.setBounds(18, 12, 220, 30);
    subtitleLabel.setBounds(20, 40, 225, 18);

    if (masterVolume != nullptr)
        masterVolume->setBounds(1220 - 268, 9, 196, 46);

    // No caption: the slider sits at the same height as the header buttons.
    masterTitle.setVisible(false);
    fullscreenButton.setBounds(1220 - 324, 10, 48, 28);

    if (levelMeter != nullptr)
        levelMeter->setBounds(1140, 10, 14, 28);

    // Flush with the right edge of the voices column (978 + 224 = 1202).
    settingsButton.setBounds(1174, 10, 28, 28);

    // Undo/redo form their own block, clearly apart from the preset group.
    constexpr int historyButtonWidth = 28;
    constexpr int historyButtonGap = 2;
    undoButton.setBounds(250, 10, historyButtonWidth, 28);
    redoButton.setBounds(250 + historyButtonWidth + historyButtonGap, 10,
                         historyButtonWidth, 28);
    undoLabel.setBounds(undoButton.getX(), 38, historyButtonWidth, 12);
    redoLabel.setBounds(redoButton.getX(), 38, historyButtonWidth, 12);

    constexpr int presetWidth = 200;
    constexpr int presetNavWidth = 28;
    constexpr int presetSaveWidth = 56;
    constexpr int presetSaveAsWidth = 74;
    constexpr int presetGap = 6;
    const int presetGroupWidth = presetWidth
                                 + presetGap + presetNavWidth + presetGap
                                 + presetNavWidth + presetGap + presetSaveWidth
                                 + presetGap + presetSaveAsWidth;
    const int presetGroupX = (1220 - presetGroupWidth) / 2;

    const int presetBoxX = presetGroupX;
    presetBox.setBounds(presetBoxX, 10, presetWidth, 28);
    constexpr int presetNavGap = 2;
    const int presetNavX = presetBoxX + presetWidth + presetGap;
    prevPresetButton.setBounds(presetNavX, 10, presetNavWidth, 28);
    nextPresetButton.setBounds(presetNavX + presetNavWidth + presetNavGap, 10,
                               presetNavWidth, 28);
    const int presetSaveX =
        presetNavX + presetNavWidth + presetNavGap + presetNavWidth + presetGap;
    presetSaveButton.setBounds(presetSaveX, 10, presetSaveWidth, 28);
    presetSaveAsButton.setBounds(presetSaveX + presetSaveWidth + presetGap, 10,
                                 presetSaveAsWidth, 28);

    // ---- TOS grid: five columns, every frame runs down to y = 702 ----
    if (glideSection != nullptr)
        glideSection->layout({ 978, 452, 224, glideSection->getSpec().height });


    // ---- Column 1: oscillator (ui/macroOsc.json + ui/scope.json) ----
    if (macroOscSection != nullptr)
        macroOscSection->layout({ 18, 64, 224, macroOscSection->getSpec().height });

    if (scopeSection != nullptr)
        scopeSection->layout({ 18, macroOscSection != nullptr ? macroOscSection->getSpec().height + 80 : 456,
                               224, scopeSection->getSpec().height });

    // ---- Column 2: filter (frame and controls come from ui/filter.json) ----
    if (filterSection != nullptr)
        filterSection->layout({ 258, 64, 224, filterSection->getSpec().height });


    if (filterModsSection != nullptr)
        filterModsSection->layout({ 258, 356, 224, filterModsSection->getSpec().height });

    // ---- Column 3: envelopes (ui/filterEnv.json + ui/ampEnv.json) ----
    if (filterEnvSection != nullptr)
        filterEnvSection->layout({ 498, 64, 224, filterEnvSection->getSpec().height });

    if (auxEnvSection != nullptr)
        auxEnvSection->layout({ 498, 64, 224, auxEnvSection->getSpec().height });

    filterEnvTitleSwitch.setBounds(508, 69, 204, 14);

    if (ampEnvSection != nullptr)
    {
        const juce::Rectangle<int> ampEnvRect {
            498, 368, 224, ampEnvSection->getSpec().height };
        ampEnvSection->layout(ampEnvRect);

        ampEnvTitleSwitch.setBounds(ampEnvRect.getX() + 10, ampEnvRect.getY() + 5,
                                    ampEnvRect.getWidth() - 20, 14);

        const int innerX = ampEnvRect.getX() + 12;
        const int innerW = ampEnvRect.getWidth() - 24;
        const int faderTop = ampEnvRect.getY() + 26;
        const int faderHeight = 146;
        const int cellWidth = innerW / 5;

        for (int i = 0; i < 5; ++i)
            if (seqFaders[(size_t)i] != nullptr)
                seqFaders[(size_t)i]->setBounds(innerX + i * cellWidth, faderTop,
                                                cellWidth, faderHeight);

        const int lightY = faderTop + faderHeight + 4;

        if (seqLight != nullptr)
            seqLight->setBounds(innerX, lightY, innerW, 12);

        seqSyncButton.setBounds(innerX + 5, lightY + 46, 44, 28);

        if (seqRangeKnob != nullptr)
            seqRangeKnob->setBounds(innerX + 53, lightY + 28, 68, 64);

        if (seqRateKnob != nullptr)
            seqRateKnob->setBounds(innerX + 127, lightY + 28, 68, 64);

        if (seqDivisionKnob != nullptr)
            seqDivisionKnob->setBounds(innerX + 127, lightY + 28, 68, 64);

        if (seqStrip != nullptr)
            seqStrip->setBounds(innerX, faderTop, innerW, faderHeight);
    }

    // ---- Column 4: LFO (ui/lfo.json) and mod matrix ----
    lfoTitleSwitch.setBounds(748, 69, 204, 14);

    if (lfoSection != nullptr)
    {
        lfoSection->layout({ 738, 64, 224, lfoSection->getSpec().height });

        if (auto* rate = lfoSection->getControlForParameter("lfoRate"))
            if (lfoDivisionKnob != nullptr)
                lfoDivisionKnob->setBounds(rate->getBounds());
    }

    if (lfo2Section != nullptr)
    {
        lfo2Section->layout({ 738, 64, 224, lfo2Section->getSpec().height });

        if (auto* rate = lfo2Section->getControlForParameter("lfo2Rate"))
            if (lfo2DivisionKnob != nullptr)
                lfo2DivisionKnob->setBounds(rate->getBounds());
    }

    if (modMatrixSection != nullptr)
        modMatrixSection->layout({ 738, 414, 224, modMatrixSection->getSpec().height });

    // ---- Column 5: voices, hold, amp ----
    if (voicesSection != nullptr)
        voicesSection->layout({ 978, 64, 224, voicesSection->getSpec().height });

    if (voiceHoldSection != nullptr)
        voiceHoldSection->layout({ 978, 366, 224, voiceHoldSection->getSpec().height });

    if (ampSection != nullptr)
        ampSection->layout({ 978, 548, 224, ampSection->getSpec().height });
}
