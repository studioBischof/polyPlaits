#include "PluginEditor.h"

#include "BinaryData.h"

#include "ui/ScopeComponent.h"

#include "PlaitsModelInfo.h"

#include <algorithm>
#include <cmath>

using namespace polytheme;
using ScopeComponent = polyui::ScopeComponentT<MacroSixAudioProcessor>;

namespace
{
// GUI style is global to the editor but stored per theme; presets must not
// carry any of it.
void removePerThemeStyleProperties(juce::ValueTree& state)
{
    for (int i = 0; i < 4; ++i)
    {
        const auto suffix = juce::String(i);
        state.removeProperty("textBrightness" + suffix, nullptr);
        state.removeProperty("textTint" + suffix, nullptr);
        state.removeProperty("textSaturation" + suffix, nullptr);
        state.removeProperty("backdropBrightness" + suffix, nullptr);
        state.removeProperty("backdropTint" + suffix, nullptr);
        state.removeProperty("backdropSaturation" + suffix, nullptr);
    }

    // Keys from before the settings were split per theme.
    state.removeProperty("textBrightness", nullptr);
    state.removeProperty("textTint", nullptr);
    state.removeProperty("backdropBrightness", nullptr);
    state.removeProperty("backdropTint", nullptr);
}
}


MacroSixEditor::MacroSixEditor(MacroSixAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p), fullscreenButton(*this)
{
    setOpaque(true);
    // All buttons (header, LFO, voice hold) use the square look.
    setLookAndFeel(&squareLookAndFeel());
    setResizable(true, true);
    // Allow a compact window; the whole 1220 x 696 layout scales uniformly.
    setResizeLimits(900, 514, 3840, 2400);

    // Only proportional scaling makes sense: without this the host could make
    // the window wider or taller than the fixed content, leaving dead bands.
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio(1220.0 / 696.0);
    setSize(1220, 696);

    // GUI style is global to the user, not part of the DAW project: load the
    // last global values before anything reads the theme or value mode.
    loadGuiState();

    numbersMode = juce::jlimit(
        0, 1, (int)processor.apvts.state.getProperty("numbersMode", 1));

#if POLY_VIDEO_THEME
    // Added before the content so it stays at the back of the z-order.
    videoBackdrop = std::make_unique<VideoBackdrop>();
    addChildComponent(*videoBackdrop);
    videoBackdrop->setVisible(false);
#endif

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

    // The main-page amp volume carries the same subtle grey highlight as the
    // corresponding knob in the master FX overlay.
    if (auto* ampKnob = dynamic_cast<MacroSixKnob*>(
            ampSection->getControlForParameter("ampVolume")))
        ampKnob->setHighlighted(true);

    lfoSection = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    lfoSection->registerComponent("lfoFreeButton", &lfoFreeButton);
    lfoSection->registerComponent("lfoModeButton", &lfoModeButton);
    lfoSection->registerComponent("lfoSyncButton", &lfoSyncButton);
    lfoSection->build(uiSectionFile("lfo.json"), "lfo", defaultLfoSection(332, 6));

    lfo2Section = std::make_unique<UiSectionBuilder>(processor.apvts, content);
    lfo2Section->registerComponent("lfo2FreeButton", &lfo2FreeButton);
    lfo2Section->registerComponent("lfo2ModeButton", &lfo2ModeButton);
    lfo2Section->registerComponent("lfo2SyncButton", &lfo2SyncButton);
    lfo2Section->build(uiSectionFile("lfo2.json"), "lfo2", defaultLfo2Section(332, 6));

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
    presetBox.onShowPopup = [this] { showPresetMenu(); };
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
        killButton.flashFor();
    };

    setupPresetButton(settingsButton, "GUI options");
    settingsButton.onClick = [this]
    {
        if (settingsOverlay != nullptr)
        {
            processor.apvts.state.setProperty("settingsOpen", true, nullptr);
            settingsOverlay->setState(currentTheme, numbersMode);
            settingsOverlay->setBounds(getLocalBounds());
            settingsOverlay->setVisible(true);
            settingsOverlay->toFront(true);
        }
    };

    // Master FX chain section, in the header space next to the preset group.
    // Order follows the mockup: [bar] ER (mix) > Comp > Tape ...
    auto setupFxButton = [this](juce::Button& button, const juce::String& tip)
    {
        button.setTooltip(tip);
        content.addAndMakeVisible(button);
    };

    setupFxButton(masterFxSwitch, "Enable or bypass the whole master FX chain");
    setupFxButton(erButton, "Toggle the early reflections");
    setupFxButton(compButton, "Toggle the master compressor");
    setupFxButton(tapeButton, "Toggle the tape stage");
    setupFxButton(fxEditButton, "Edit the master FX chain");

    masterFxSwitch.setCompactBar(true);

    erButton.setClickingTogglesState(true);
    compButton.setClickingTogglesState(true);
    tapeButton.setClickingTogglesState(true);

    // Frameless stage switches: the frame belongs to the whole group, not to
    // each switch. They stay bare words without any hover feedback and use
    // the calm label weight: "on" is marked by the underline only, the same
    // weight as the Save / Save As buttons next to them.
    erButton.setDrawsBox(false);
    compButton.setDrawsBox(false);
    tapeButton.setDrawsBox(false);
    fxEditButton.setDrawsBox(false);

    erButton.setCalmText(true);
    compButton.setCalmText(true);
    tapeButton.setCalmText(true);

    // Chain-direction chevrons between mix/comp and comp/tape.
    content.addAndMakeVisible(fxChainArrow1);
    content.addAndMakeVisible(fxChainArrow2);

    // Frame around the whole group, plus the wash that greys the controls
    // while the chain is bypassed.
    content.addAndMakeVisible(masterFxFrame);
    masterFxFrame.toBack();
    content.addAndMakeVisible(masterFxDim);
    masterFxDim.setVisible(false);

    masterFxAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "masterFxEnabled", masterFxSwitch);
    erAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "irEnabled", erButton);
    compAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "compEnabled", compButton);
    tapeAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.apvts, "tapeEnabled", tapeButton);

    updateMasterFxDim();

    // Compact mix knob right next to the ER switch. It drives the same irMix
    // parameter as the overlay control; the attachments keep both in sync.
    erMixKnob = std::make_unique<MacroSixKnob>(
        processor.apvts, "irMix", "Mix", MacroSixKnobStyle::Rotary);
    erMixKnob->setLabelVisible(false);
    erMixKnob->setValueBelow(true);
    content.addAndMakeVisible(*erMixKnob);

    fxEditButton.onClick = [this]
    {
        if (masterFxOverlay != nullptr)
        {
            processor.apvts.state.setProperty("masterFxOpen", true, nullptr);
            masterFxOverlay->setBounds(getLocalBounds());
            masterFxOverlay->setVisible(true);
            masterFxOverlay->toFront(true);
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

    // Source and destination choices carry "Section/Name" labels. The combo
    // shows only the leaf name; the custom popup groups the entries as
    // alphabetically sorted submenus. The choice index (and therefore every
    // stored preset value) stays untouched by the display order.
    auto setupModCombo = [this](PresetComboBox& combo,
                                const juce::String& parameterId,
                                const juce::String& tooltip,
                                std::unique_ptr<juce::ParameterAttachment>& attachment)
    {
        combo.setColour(juce::ComboBox::backgroundColourId, control);
        combo.setColour(juce::ComboBox::textColourId, text);
        combo.setColour(juce::ComboBox::outlineColourId, outline);
        combo.setColour(juce::ComboBox::arrowColourId, accent);
        combo.setLookAndFeel(&squareLookAndFeel());

        if (auto* param = dynamic_cast<juce::AudioParameterChoice*>(
                processor.apvts.getParameter(parameterId)))
        {
            const auto fullNames = param->getAllValueStrings();

            for (int j = 0; j < fullNames.size(); ++j)
            {
                const auto full = fullNames[j];
                const auto leaf = full.contains("/")
                                      ? full.fromFirstOccurrenceOf("/", false, false)
                                      : full;
                combo.addItem(leaf, j + 1);
            }

            combo.setSelectedId(param->getIndex() + 1,
                                juce::dontSendNotification);

            combo.onChange = [&combo, param]
            {
                const int idx = combo.getSelectedId() - 1;

                if (idx >= 0 && idx < param->getAllValueStrings().size())
                    param->setValueNotifyingHost(
                        param->convertTo0to1((float)idx));
            };

            combo.onShowPopup = [&combo, param]
            {
                const auto items = param->getAllValueStrings();
                const int selectedIndex = param->getIndex();

                juce::PopupMenu menu;
                menu.setLookAndFeel(&combo.getLookAndFeel());

                struct Group
                {
                    juce::String name;
                    std::vector<std::pair<juce::String, int>> items;
                };

                std::vector<Group> groups;
                std::vector<std::pair<juce::String, int>> flatItems;

                for (int j = 0; j < items.size(); ++j)
                {
                    const auto full = items[j];

                    // "None" (and any other flat entry) stays at the top level.
                    if (! full.contains("/"))
                    {
                        flatItems.emplace_back(full, j + 1);
                        continue;
                    }

                    const auto section = full.upToFirstOccurrenceOf("/", false, false);
                    const auto leaf = full.fromFirstOccurrenceOf("/", false, false);

                    auto it = std::find_if(
                        groups.begin(), groups.end(),
                        [&section](const Group& g) { return g.name == section; });

                    if (it == groups.end())
                    {
                        groups.push_back({ section, {} });
                        it = groups.end() - 1;
                    }

                    it->items.emplace_back(leaf, j + 1);
                }

                auto byName = [](const auto& a, const auto& b)
                {
                    return a.first.compareIgnoreCase(b.first) < 0;
                };

                std::sort(flatItems.begin(), flatItems.end(), byName);
                std::sort(groups.begin(), groups.end(),
                          [](const Group& a, const Group& b)
                          {
                              return a.name.compareIgnoreCase(b.name) < 0;
                          });

                for (const auto& item : flatItems)
                    menu.addItem(item.second, item.first, true,
                                 item.second == selectedIndex + 1);

                for (auto& group : groups)
                {
                    std::sort(group.items.begin(), group.items.end(), byName);

                    juce::PopupMenu sub;
                    sub.setLookAndFeel(&combo.getLookAndFeel());

                    for (const auto& item : group.items)
                        sub.addItem(item.second, item.first, true,
                                    item.second == selectedIndex + 1);

                    menu.addSubMenu(group.name, sub);
                }

                juce::Component::SafePointer<PresetComboBox> safeCombo(&combo);

                menu.showMenuAsync(
                    juce::PopupMenu::Options().withTargetComponent(&combo)
                                              .withMinimumWidth(combo.getWidth()),
                    [safeCombo](int result)
                    {
                        if (safeCombo == nullptr)
                            return;

                        // The custom popup bypasses ComboBox::showPopup(), so
                        // the menu-active flag has to be reset manually.
                        if (result > 0)
                            safeCombo->setSelectedId(result,
                                                     juce::sendNotificationSync);

                        safeCombo->hidePopup();
                    });
            };

            attachment = std::make_unique<juce::ParameterAttachment>(
                *param,
                [&combo](float newValue)
                {
                    combo.setSelectedId(juce::roundToInt(newValue) + 1,
                                        juce::dontSendNotification);
                },
                nullptr);
        }

        combo.setTooltip(tooltip);
        setComboTextFont(combo, 10.0f);
        content.addAndMakeVisible(combo);
    };

    for (int i = 0; i < kModSlotCount; ++i)
    {
        const auto prefix = juce::String("mod") + juce::String(i + 1);

        setupModCombo(modSourceBox[(size_t)i], prefix + "Source",
                      "Mod source", modSourceAttachment[(size_t)i]);
        setupModCombo(modDestBox[(size_t)i], prefix + "Dest",
                      "Mod destination", modDestAttachment[(size_t)i]);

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

        auto& slotSwitch = modSlotSwitch[(size_t)i];
        slotSwitch.setTooltip("Enable / bypass this modulation slot");
        content.addAndMakeVisible(slotSwitch);

        if (auto* enabledParam = dynamic_cast<juce::AudioParameterBool*>(
                processor.apvts.getParameter(prefix + "Enabled")))
        {
            slotSwitch.setToggleState(enabledParam->get(),
                                      juce::dontSendNotification);

            slotSwitch.onClick = [this, i, &slotSwitch, enabledParam]
            {
                enabledParam->setValueNotifyingHost(
                    slotSwitch.getToggleState() ? 1.0f : 0.0f);
                updateModSlotVisuals(i);
            };

            modSlotSwitchAttachment[(size_t)i] =
                std::make_unique<juce::ParameterAttachment>(
                    *enabledParam,
                    [this, i, &slotSwitch](float newValue)
                    {
                        slotSwitch.setToggleState(newValue > 0.5f,
                                                  juce::dontSendNotification);
                        updateModSlotVisuals(i);
                    },
                    nullptr);
        }

        updateModSlotVisuals(i);
    }

    modAddButton.setTooltip("Add modulation slot");
    modAddButton.onClick = [this]
    {
        if (modVisibleSlots >= kModSlotCount)
            return;

        ++modVisibleSlots;
        processor.apvts.state.setProperty("modSlotCount", modVisibleSlots, nullptr);
        resized();
    };
    content.addAndMakeVisible(modAddButton);
    modAddButton.setVisible(false);

    modPageSwitch.setPageCount(2);
    modPageSwitch.onSelect = [this](int index)
    {
        modPage = index;

        // Opening the next page reveals its first slot right away.
        const int needed = modPage * kModPageSize + 1;

        if (needed > modVisibleSlots && needed <= kModSlotCount)
        {
            modVisibleSlots = needed;
            processor.apvts.state.setProperty("modSlotCount",
                                              modVisibleSlots, nullptr);
        }

        resized();
    };
    content.addAndMakeVisible(modPageSwitch);
    modPageSwitch.setVisible(false);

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

    auto meter = std::make_unique<polyui::PolyLevelMeter>(
        [this] { return processor.consumeOutputPeak(); });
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
    settingsOverlay->onTextStyleChanged =
        [this](float brightnessPercent, float saturationPercent,
               float tintHue)
        {
            const auto themeSuffix = juce::String(currentTheme);
            processor.apvts.state.setProperty(
                "textBrightness" + themeSuffix, brightnessPercent, nullptr);
            processor.apvts.state.setProperty(
                "textSaturation" + themeSuffix, saturationPercent, nullptr);
            processor.apvts.state.setProperty("textTint" + themeSuffix,
                                              tintHue, nullptr);
            setTheme(currentTheme, false);
            guiStateDirty = true;
        };
    settingsOverlay->onBackdropStyleChanged =
        [this](float brightnessPercent, float saturationPercent, float tintHue)
        {
            const auto percent =
                juce::jlimit(-100.0f, 100.0f, brightnessPercent);
            const auto themeSuffix = juce::String(currentTheme);
            processor.apvts.state.setProperty(
                "backdropBrightness" + themeSuffix, percent, nullptr);
            processor.apvts.state.setProperty(
                "backdropSaturation" + themeSuffix, saturationPercent, nullptr);
            processor.apvts.state.setProperty("backdropTint" + themeSuffix,
                                              tintHue, nullptr);
            setTheme(currentTheme, false);
            guiStateDirty = true;
        };
    settingsOverlay->onResetStyle = [this]
    {
        // Drop the per-theme overrides so setTheme() falls back to the
        // palette defaults the plugin shipped with.
        const auto suffix = juce::String(currentTheme);

        for (const char* name : { "textBrightness", "textSaturation",
                                  "textTint", "backdropBrightness",
                                  "backdropSaturation", "backdropTint" })
            processor.apvts.state.removeProperty(juce::String(name) + suffix,
                                                 nullptr);

        setTheme(currentTheme, false);
        saveGuiState();
    };
    settingsOverlay->onNumbersModeSelected =
        [this](int mode) { setNumbersMode(mode, true); };
    settingsOverlay->onClose = [this]
    {
        processor.apvts.state.setProperty("settingsOpen", false, nullptr);
        settingsOverlay->setVisible(false);
    };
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

    settingsOverlay->setAboutInfo(juce::String("v") + versionText,
                                  "https://github.com/studioBischof/polyPlaits");
    settingsOverlay->setOpenSourceCredits(
        "THANKS TO THE OPEN SOURCE FROM",
        juce::StringArray{
            "JUCE 8 - AGPLv3 / commercial",
            "Mutable Instruments Plaits & stmlib - MIT",
            "Surge Synth Team sst-filters & sst-basic-blocks - GPLv3",
            "Jatin Chowdhury - ChowTape / AnalogTapeModel - GPLv3" });

    masterFxOverlay = std::make_unique<MasterFxOverlay>(
        processor.apvts,
        [this] { return processor.peekOutputPeak(); });
    masterFxOverlay->onClose = [this]
    {
        processor.apvts.state.setProperty("masterFxOpen", false, nullptr);

        if (masterFxOverlay != nullptr)
            masterFxOverlay->setVisible(false);
    };
    addChildComponent(*masterFxOverlay);
    masterFxOverlay->setVisible(false);

    // Double click on empty title-bar space toggles the fullscreen size. The
    // Size button is gone; this is the only entry point.
    content.onTitleBarDoubleClick = [this]
    {
        fullscreenButton.toggleFullscreen();
    };

    startTimer(150);
    syncModMatrixSlots();
    resized();
    setTheme((int)processor.apvts.state.getProperty("theme", 1), false);
    saveGuiState();

    if ((bool) processor.apvts.state.getProperty("masterFxOpen", false))
    {
        masterFxOverlay->setBounds(getLocalBounds());
        masterFxOverlay->setVisible(true);
        masterFxOverlay->toFront(true);
    }

    if ((bool) processor.apvts.state.getProperty("settingsOpen", false))
    {
        settingsOverlay->setBounds(getLocalBounds());
        settingsOverlay->setVisible(true);
        settingsOverlay->toFront(true);
    }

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

MacroSixEditor::~MacroSixEditor()
{
    // Flush a style change that happened right before the editor closed.
    if (guiStateDirty)
        saveGuiState();
}

void MacroSixEditor::toggleTheme()
{
    setTheme((currentTheme + 1) % polytheme::themeCount(), true);
}

void MacroSixEditor::setTheme(int index, bool saveToState)
{
    currentTheme = polytheme::clampTheme(index);

    // Each theme carries its own text/line/fill and background styling. A
    // theme that has never been adjusted starts with the defaults (100%/Off);
    // the background brightness starts at the brightness of its own palette
    // background (Atari white = 100%).
    const int styling = currentTheme == 3 ? 2 : currentTheme;
    const auto basePalette = polytheme::paletteFor(styling);
    const double baseValue = basePalette.background.getBrightness();
    const double defaultBackdrop = 200.0 * baseValue - 100.0;

    const auto themeKey = [this](const char* name)
    {
        return juce::String(name) + juce::String(currentTheme);
    };

    const double textPercent = (double) processor.apvts.state.getProperty(
        themeKey("textBrightness"), 100.0);
    const double textTint = (double) processor.apvts.state.getProperty(
        themeKey("textTint"), -1.0);
    const double textSat = (double) processor.apvts.state.getProperty(
        themeKey("textSaturation"), 45.0);
    const double backdropPercent = (double) processor.apvts.state.getProperty(
        themeKey("backdropBrightness"), defaultBackdrop);
    const double backdropTint = (double) processor.apvts.state.getProperty(
        themeKey("backdropTint"), -1.0);
    const double backdropSat = (double) processor.apvts.state.getProperty(
        themeKey("backdropSaturation"), 35.0);

    polytheme::textBrightness =
        juce::jlimit(0.4f, 1.6f, (float) textPercent / 100.0f);
    polytheme::textTintHue =
        textTint < 0.0 ? -1.0f
                       : juce::jlimit(0.0f, 360.0f, (float) textTint);
    polytheme::textSaturation =
        juce::jlimit(0.0f, 1.0f, (float) textSat / 100.0f);
    polytheme::backdropBrightness =
        (juce::jlimit(-100.0f, 100.0f, (float) backdropPercent) + 100.0f)
        / 200.0f;
    polytheme::backdropTintHue =
        backdropTint < 0.0
            ? -1.0f
            : juce::jlimit(0.0f, 360.0f, (float) backdropTint);
    polytheme::backdropSaturation =
        juce::jlimit(0.0f, 1.0f, (float) backdropSat / 100.0f);

    polytheme::applyPalette(currentTheme);

    if (saveToState)
        processor.apvts.state.setProperty("theme", currentTheme, nullptr);

    applyTheme();

    if (saveToState)
        saveGuiState();
}

void MacroSixEditor::applyTheme()
{
    styleComponentForTheme(content);

#if POLY_VIDEO_THEME
    if (videoBackdrop != nullptr)
    {
        const bool video = polytheme::videoBackground;
        const bool wasVisible = videoBackdrop->isVisible();

        videoBackdrop->setVisible(video);

        // Only start/stop on an actual theme change, so adjusting colours does
        // not restart the clip from the first frame.
        if (video && ! wasVisible)
            videoBackdrop->startPlayback();
        else if (! video && wasVisible)
            videoBackdrop->stopPlayback();

        // A theme switch can re-add children; keep the clip at the back.
        if (video)
            videoBackdrop->toBack();
    }
#endif

    if (settingsOverlay != nullptr)
    {
        styleComponentForTheme(*settingsOverlay);
        settingsOverlay->setState(currentTheme, numbersMode);
        settingsOverlay->setTextStyle(polytheme::textBrightness * 100.0f,
                                      polytheme::textSaturation * 100.0f,
                                      polytheme::textTintHue);
        settingsOverlay->setBackdropStyle(
            200.0f * polytheme::backdropBrightness - 100.0f,
            200.0f * polytheme::paletteFor(
                        currentTheme == 3 ? 2 : currentTheme)
                        .background.getBrightness()
                - 100.0f,
            polytheme::backdropSaturation * 100.0f,
            polytheme::backdropTintHue);
        settingsOverlay->repaint();
    }

    if (masterFxOverlay != nullptr)
    {
        styleComponentForTheme(*masterFxOverlay);
        masterFxOverlay->repaint();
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
    // Menus use the control surface colour rather than the darker panel, so
    // they sit at the same brightness as the combo fields and buttons.
    lf.setColour(juce::PopupMenu::backgroundColourId, control);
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

    if (saveToState)
        saveGuiState();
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

    if (erMixKnob != nullptr)
        erMixKnob->setValuesEnabled(showValues);

    if (masterFxOverlay != nullptr)
        masterFxOverlay->setValuesEnabled(showValues);

    for (auto& label : modAmountValue)
        label.setVisible(false);
}

void MacroSixEditor::installFactoryPresets()
{
    const auto dir = presetDirectory();

    // Never overwrite an existing bank: only fill an empty folder.
    if (! dir.findChildFiles(juce::File::findFiles, true, "*.xml").isEmpty())
        return;

    const char* data = BinaryData::MacroSixPresets_zip;
    const int size = BinaryData::MacroSixPresets_zipSize;

    if (data == nullptr || size <= 0)
        return;

    // The factory bank is one zip, so subfolders (and duplicate file names
    // in different folders) survive the install.
    juce::MemoryInputStream stream(data, (size_t) size, false);
    juce::ZipFile zip(&stream, false);

    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto* entry = zip.getEntry(i);

        if (entry == nullptr || entry->filename.endsWithChar('/'))
            continue;

        auto relative = juce::String(entry->filename).replaceCharacter('\\', '/');

        while (relative.startsWith("./"))
            relative = relative.substring(2);

        if (relative.startsWith("presets/"))
            relative = relative.substring(8);

        if (relative.isEmpty() || relative.startsWith("/")
            || relative.contains(".."))
            continue;

        auto target = dir.getChildFile(relative);
        target.getParentDirectory().createDirectory();

        if (auto input = std::unique_ptr<juce::InputStream>(
                zip.createStreamForEntry(*entry)))
        {
            juce::FileOutputStream output(target);

            if (output.openedOk())
                output.writeFromInputStream(*input, -1);
        }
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

juce::String MacroSixEditor::presetKey(const juce::File& file) const
{
    const auto root = presetDirectory();

    if (file.isAChildOf(root))
        return file.getRelativePathFrom(root).replaceCharacter('\\', '/');

    return file.getFileName();
}

void MacroSixEditor::collectPresetFiles(const juce::File& folder)
{
    // Folders first, then files - both alphabetical. The order here is also
    // the order of the popup menu and of the prev/next buttons.
    auto subFolders = folder.findChildFiles(juce::File::findDirectories, false);
    auto files = folder.findChildFiles(juce::File::findFiles, false, "*.xml");

    auto byName = [](const juce::File& a, const juce::File& b)
    {
        return a.getFileNameWithoutExtension().compareIgnoreCase(b.getFileNameWithoutExtension()) < 0;
    };

    std::sort(subFolders.begin(), subFolders.end(), byName);
    std::sort(files.begin(), files.end(), byName);

    for (const auto& sub : subFolders)
        collectPresetFiles(sub);

    for (const auto& file : files)
        presetFiles.push_back(file);
}

void MacroSixEditor::addPresetFolderToMenu(const juce::File& folder,
                                           juce::PopupMenu& menu)
{
    auto subFolders = folder.findChildFiles(juce::File::findDirectories, false);
    auto files = folder.findChildFiles(juce::File::findFiles, false, "*.xml");

    auto byName = [](const juce::File& a, const juce::File& b)
    {
        return a.getFileNameWithoutExtension().compareIgnoreCase(b.getFileNameWithoutExtension()) < 0;
    };

    std::sort(subFolders.begin(), subFolders.end(), byName);
    std::sort(files.begin(), files.end(), byName);

    // Keep the root Init preset above the folder submenus.
    if (folder == presetDirectory())
    {
        for (auto it = files.begin(); it != files.end(); ++it)
        {
            if (it->getFileNameWithoutExtension().equalsIgnoreCase("Init"))
            {
                const auto index = std::find(presetFiles.begin(),
                                             presetFiles.end(), *it)
                                   - presetFiles.begin();

                if (index < (long long)presetFiles.size())
                {
                    const int id = (int)index + 1;
                    menu.addItem(id, "Init", true,
                                 id == presetBox.getSelectedId());
                }

                files.remove((int)(it - files.begin()));
                break;
            }
        }
    }

    for (const auto& sub : subFolders)
    {
        juce::PopupMenu childMenu;

        if (sub.findChildFiles(juce::File::findFiles, true, "*.xml").isEmpty())
        {
            childMenu.addItem(-1, "Empty", false, false);
        }
        else
        {
            addPresetFolderToMenu(sub, childMenu);
        }

        childMenu.setLookAndFeel(&presetBox.getLookAndFeel());
        menu.addSubMenu(sub.getFileName(), childMenu);
    }

    for (const auto& file : files)
    {
        const auto index = std::find(presetFiles.begin(), presetFiles.end(), file)
                           - presetFiles.begin();

        if (index >= (long long)presetFiles.size())
            continue;

        const int id = (int)index + 1;
        menu.addItem(id, file.getFileNameWithoutExtension(), true,
                     id == presetBox.getSelectedId());
    }
}

void MacroSixEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&presetBox.getLookAndFeel());
    addPresetFolderToMenu(presetDirectory(), menu);

    if (menu.getNumItems() == 0)
        menu.addItem(-1, "No presets", false, false);

    juce::Component::SafePointer<MacroSixEditor> safeThis(this);

    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&presetBox)
                                  .withMinimumWidth(presetBox.getWidth())
                                  .withMaximumNumColumns(0),
        [safeThis](int result)
        {
            if (safeThis == nullptr)
                return;

            // The base class resets its "menu active" flag in its own
            // completion callback; do the same here, otherwise the combo
            // cannot be reopened a second time.
            safeThis->presetBox.hidePopup();

            if (result <= 0)
                return;

            const int index = result - 1;

            if (! juce::isPositiveAndBelow(index, (int)safeThis->presetFiles.size()))
                return;

            safeThis->presetBox.setSelectedId(result, juce::dontSendNotification);

            const auto file = safeThis->presetFiles[(size_t)index];

            if (file.existsAsFile())
                safeThis->loadPreset(file);
        });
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
    {
        hostStateSeen = true;

        // The host has restored the DAW project state; global GUI style wins.
        loadGuiState();

        const int guiTheme = (int) processor.apvts.state.getProperty(
            "theme", currentTheme);
        const int guiNumbers = (int) processor.apvts.state.getProperty(
            "numbersMode", numbersMode);

        // Re-apply even when the theme index is unchanged: the project state
        // may have overwritten the per-theme style values.
        setTheme(guiTheme, false);

        if (guiNumbers != numbersMode)
            setNumbersMode(guiNumbers, false);
    }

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
    removePerThemeStyleProperties(state);
    applyPresetLoad(file, state, currentTheme);
}

bool MacroSixEditor::selectPresetByName(const juce::String& fileName)
{
    // Prefer the relative path (folder/name.xml); fall back to the bare file
    // name so state saved by older versions still selects the preset.
    for (size_t i = 0; i < presetFiles.size(); ++i)
        if (presetKey(presetFiles[i]).equalsIgnoreCase(fileName))
        {
            presetBox.setSelectedId((int)i + 1, juce::dontSendNotification);
            return true;
        }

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

    collectPresetFiles(presetDirectory());

    // Init is the bank's home base: pin it to the very top of the list (and
    // therefore of the prev/next order), even if subfolders or A-Z sorting
    // would place it elsewhere.
    {
        const auto root = presetDirectory();

        for (auto it = presetFiles.begin(); it != presetFiles.end(); ++it)
        {
            if (it->getParentDirectory() == root
                && it->getFileNameWithoutExtension().equalsIgnoreCase("Init"))
            {
                const auto initFile = *it;
                presetFiles.erase(it);
                presetFiles.insert(presetFiles.begin(), initFile);
                break;
            }
        }
    }

    presetBox.clear(juce::dontSendNotification);

    for (size_t i = 0; i < presetFiles.size(); ++i)
    {
        const auto& file = presetFiles[i];
        const auto key = presetKey(file);
        // Nested presets show their folder so identical names stay distinct.
        const auto text = key.containsChar('/')
                              ? key.upToLastOccurrenceOf("/", false, false)
                                    + "/"
                                    + file.getFileNameWithoutExtension()
                              : file.getFileNameWithoutExtension();
        presetBox.addItem(text, (int)i + 1);
    }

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
        {
            for (size_t i = 0; i < presetFiles.size(); ++i)
                if (presetKey(presetFiles[i]).equalsIgnoreCase(stored))
                {
                    id = (int)i + 1;
                    break;
                }

            if (id == 0)
                for (size_t i = 0; i < presetFiles.size(); ++i)
                    if (presetFiles[i].getFileName().equalsIgnoreCase(stored))
                    {
                        id = (int)i + 1;
                        break;
                    }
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
    const bool settingsOpen =
        (bool) processor.apvts.state.getProperty("settingsOpen", false);
    const bool masterFxOpen =
        (bool) processor.apvts.state.getProperty("masterFxOpen", false);
    processor.loadState(state);
    syncModMatrixSlots();
    processor.apvts.state.setProperty("settingsOpen", settingsOpen, nullptr);
    processor.apvts.state.setProperty("masterFxOpen", masterFxOpen, nullptr);

    // Loading a preset replaces the whole value tree; restore the global GUI
    // style (theme, value mode, per-theme colours) afterwards.
    loadGuiState();

    const int guiTheme =
        (int) processor.apvts.state.getProperty("theme", theme);
    const int guiNumbers = (int) processor.apvts.state.getProperty(
        "numbersMode", numbersMode);

    processor.apvts.state.setProperty("theme", guiTheme, nullptr);
    processor.apvts.state.setProperty("numbersMode", guiNumbers, nullptr);
    processor.clearDefaultPresetLoaded();

    const auto presetName = presetKey(file);
    processor.apvts.state.setProperty("preset", presetName, nullptr);
    selectPresetByName(presetName);
    lastPresetProperty = presetName;

    setTheme(guiTheme, false);
    setNumbersMode(guiNumbers, false);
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
    removePerThemeStyleProperties(state);
    state.removeProperty("numbersMode", nullptr);
    state.removeProperty("seqPanel", nullptr);
    state.removeProperty("settingsOpen", nullptr);
    state.removeProperty("masterFxOpen", nullptr);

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
    state.setProperty("irMixOrder", 2, nullptr);
    state.setProperty("preset", presetKey(file), nullptr);
    // Presets must not carry the theme; it is part of the plugin/DAW state.
    state.removeProperty("theme", nullptr);
    removePerThemeStyleProperties(state);
    state.removeProperty("numbersMode", nullptr);
    state.removeProperty("seqPanel", nullptr);
    state.removeProperty("settingsOpen", nullptr);
    state.removeProperty("masterFxOpen", nullptr);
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

void MacroSixEditor::updateMasterFxDim()
{
    lastMasterFxOn =
        processor.apvts.getRawParameterValue("masterFxEnabled")->load() > 0.5f;

    // The frame stays up; only the controls inside the group are greyed.
    masterFxDim.setVisible(!lastMasterFxOn);
    masterFxDim.repaint();
}

void MacroSixEditor::timerCallback()
{
    syncModMatrixSlots();

    const bool masterFxOn =
        processor.apvts.getRawParameterValue("masterFxEnabled")->load() > 0.5f;

    if (masterFxOn != lastMasterFxOn)
        updateMasterFxDim();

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

    // Style changes mark the state dirty and are written at most every timer
    // tick instead of once per slider step.
    if (guiStateDirty)
    {
        guiStateDirty = false;
        saveGuiState();
    }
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
#if POLY_VIDEO_THEME
    // The video backdrop covers the window in that theme; black underneath
    // avoids a flash while the first frame is decoded.
    g.fillAll(videoBackdrop != nullptr && videoBackdrop->isVisible()
                  ? juce::Colours::black
                  : background);
#else
    g.fillAll(background);
#endif
}

#if POLY_VIDEO_THEME
void MacroSixEditor::visibilityChanged()
{
    if (videoBackdrop == nullptr)
        return;

    if (isVisible() && polytheme::videoBackground)
        videoBackdrop->startPlayback();
    else
        videoBackdrop->stopPlayback();
}
#endif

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

juce::File MacroSixEditor::guiStateFile() const
{
    return uiSectionFile("gui-state.json");
}

void MacroSixEditor::loadGuiState()
{
    auto file = guiStateFile();

    if (! file.existsAsFile())
        return;

    const auto parsed = juce::JSON::parse(file);
    auto* obj = parsed.getDynamicObject();

    if (obj == nullptr)
        return;

    auto apply = [this, obj](const juce::String& key)
    {
        const auto value = obj->getProperty(key);

        if (! value.isVoid())
            processor.apvts.state.setProperty(key, value, nullptr);
    };

    apply("theme");
    apply("numbersMode");

    for (int i = 0; i < 4; ++i)
    {
        const auto suffix = juce::String(i);
        apply("textBrightness" + suffix);
        apply("textSaturation" + suffix);
        apply("textTint" + suffix);
        apply("backdropBrightness" + suffix);
        apply("backdropSaturation" + suffix);
        apply("backdropTint" + suffix);
    }
}

void MacroSixEditor::saveGuiState()
{
    auto* root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("theme", currentTheme);
    root->setProperty("numbersMode", numbersMode);

    auto read = [this](const juce::String& key, double fallback)
    {
        return (double) processor.apvts.state.getProperty(key, fallback);
    };

    for (int i = 0; i < 4; ++i)
    {
        const auto suffix = juce::String(i);
        const int styling = i == 3 ? 2 : i;
        const double defaultBackdrop =
            200.0 * polytheme::paletteFor(styling).background.getBrightness()
            - 100.0;

        root->setProperty("textBrightness" + suffix,
                          read("textBrightness" + suffix, 100.0));
        root->setProperty("textSaturation" + suffix,
                          read("textSaturation" + suffix, 45.0));
        root->setProperty("textTint" + suffix,
                          read("textTint" + suffix, -1.0));
        root->setProperty("backdropBrightness" + suffix,
                          read("backdropBrightness" + suffix, defaultBackdrop));
        root->setProperty("backdropSaturation" + suffix,
                          read("backdropSaturation" + suffix, 35.0));
        root->setProperty("backdropTint" + suffix,
                          read("backdropTint" + suffix, -1.0));
    }

    auto file = guiStateFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText(juce::JSON::toString(juce::var(root), true));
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
        // Wider than before so four-digit millisecond values ("2000 ms")
        // are not clipped in the caption below the circle.
        glideTimeKnob->setBounds(frame.getX() + 144, buttonY + 1, 52, 40);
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
    modSourceHeader.setBounds(x, y + 32, 78, 14);
    modDestHeader.setBounds(x + 82, y + 32, 78, 14);
    // Right aligned so the final T ends where the circle ends; the label box
    // extends a few pixels past the content edge to cancel the side bearing.
    modAmountHeader.setBounds(x + 139, y + 32, 62, 14);

    const int totalPages =
        (kModSlotCount + kModPageSize - 1) / kModPageSize;
    int pageCount = (modVisibleSlots + kModPageSize - 1) / kModPageSize;

    // A full page already makes the next page available, even before its
    // first slot exists, so the index appears as soon as page 1 is full.
    if (modVisibleSlots < kModSlotCount
        && modVisibleSlots % kModPageSize == 0)
        ++pageCount;

    pageCount = juce::jlimit(1, totalPages, pageCount);
    modPage = juce::jlimit(0, pageCount - 1, modPage);
    const int firstSlot = modPage * kModPageSize;
    const int pageSlots = juce::jlimit(0, kModPageSize,
                                       modVisibleSlots - firstSlot);

    for (int i = 0; i < kModSlotCount; ++i)
    {
        const bool onPage = i >= firstSlot && i < firstSlot + pageSlots;

        auto& src = modSourceBox[(size_t) i];
        auto& dst = modDestBox[(size_t) i];
        auto& amt = modAmountSlider[(size_t) i];
        auto& value = modAmountValue[(size_t) i];
        auto& slotSwitch = modSlotSwitch[(size_t) i];

        src.setVisible(onPage);
        dst.setVisible(onPage);
        amt.setVisible(onPage);
        value.setVisible(false);
        slotSwitch.setVisible(onPage);

        if (! onPage)
            continue;

        const int row = i - firstSlot;
        const int rowY = y + 50 + row * 42;
        // 8 px from the frame to the switch, 4 px to SOURCE. The free space
        // comes from the gap in front of the amount knob.
        slotSwitch.setBounds(x - 4, rowY, 6, 28);
        src.setBounds(x + 6, rowY, 78, 28);
        dst.setBounds(x + 88, rowY, 78, 28);
        amt.setBounds(x + 172, rowY + 3, 24, 24);
        value.setBounds(x + 162, rowY + 30, 40, 12);
    }

    // Only the last page can offer another row, and only while it has space.
    const bool canAdd = modVisibleSlots < kModSlotCount
                        && pageSlots < kModPageSize;
    modAddButton.setVisible(canAdd);

    if (canAdd)
        modAddButton.setBounds(x, y + 50 + pageSlots * 42,
                               frame.getWidth(), 34);

    // The page index only appears once a second page actually exists.
    const bool showPages = pageCount > 1;
    modPageSwitch.setVisible(showPages);

    if (showPages)
    {
        // The whole title row is clickable, not just the page numbers.
        modPageSwitch.setBounds(frame.getX() - 12, y + 5,
                                frame.getWidth() + 24, 14);
        modPageSwitch.setActivePage(modPage);

        // Stop the title rule with the same 8 px gap as after "MOD MATRIX".
        modMatrixSection->setTitleLineRightInset(
            juce::roundToInt(modPageSwitch.getContentWidth()) + 8);
    }
    else
    {
        modMatrixSection->setTitleLineRightInset(0);
    }
}

void MacroSixEditor::updateModSlotVisuals(int index)
{
    if (index < 0 || index >= kModSlotCount)
        return;

    const bool on = modSlotSwitch[(size_t)index].getToggleState();
    const float alpha = on ? 1.0f : 0.32f;

    modSourceBox[(size_t)index].setAlpha(alpha);
    modDestBox[(size_t)index].setAlpha(alpha);
    modAmountSlider[(size_t)index].setAlpha(alpha);
    modAmountValue[(size_t)index].setAlpha(alpha);

    modSourceBox[(size_t)index].setEnabled(on);
    modDestBox[(size_t)index].setEnabled(on);
    modAmountSlider[(size_t)index].setEnabled(on);
}

void MacroSixEditor::syncModMatrixSlots()
{
    int count = juce::jlimit(1, kModSlotCount,
                             (int) processor.apvts.state.getProperty("modSlotCount", 1));

    // Presets saved before the counter existed still expose every row that is
    // already in use.
    for (int i = 0; i < kModSlotCount; ++i)
    {
        const auto prefix = juce::String("mod") + juce::String(i + 1);
        const auto* source =
            processor.apvts.getRawParameterValue(prefix + "Source");
        const auto* dest =
            processor.apvts.getRawParameterValue(prefix + "Dest");
        const auto* amount =
            processor.apvts.getRawParameterValue(prefix + "Amount");

        if (source == nullptr || dest == nullptr || amount == nullptr)
            continue;

        if ((int) source->load() > 0 || (int) dest->load() > 0
            || std::abs(amount->load()) > 0.0001f)
            count = juce::jmax(count, i + 1);
    }

    if (count != modVisibleSlots)
    {
        modVisibleSlots = count;
        resized();
    }
}

void MacroSixEditor::resized()
{
    content.setBounds(0, 0, 1220, 696);

    // Anchor the fixed-size layout at the top left instead of centring it, so
    // shrinking the window never opens a dead band above or below the content.
    // Any spare room stays to the right/bottom.
    const float scale =
        juce::jmin((float)getWidth() / 1220.0f, (float)getHeight() / 696.0f);

    content.setTransform(juce::AffineTransform::scale(scale));

#if POLY_VIDEO_THEME
    if (videoBackdrop != nullptr)
        videoBackdrop->setBounds(getLocalBounds());
#endif

    if (settingsOverlay != nullptr)
        settingsOverlay->setBounds(getLocalBounds());

    if (masterFxOverlay != nullptr)
        masterFxOverlay->setBounds(getLocalBounds());

    if (presetDialog != nullptr)
        presetDialog->setBounds(getLocalBounds());

    if (modelChoice != nullptr)
        modelChoice->setPopupScale(scale);

    // Header controls share one row, vertically centred in the 64 px title
    // bar: 18 px above and 18 px below a 28 px control.
    // 4 px of clear space between the title glyphs and the subtitle.
    titleLabel.setBounds(18, 11, 220, 30);
    subtitleLabel.setBounds(20, 40, 225, 14);

    // No caption: the slider sits at the same height as the header buttons.
    masterTitle.setVisible(false);

    // Header geometry shared with the columns below: the master FX chain ends
    // with the LFO column, and the master volume starts with the VOICES column.
    constexpr int lfoColumnX = 738;      // same x as the LFO section
    constexpr int voicesColumnX = 978;   // same x as the VOICES section
    constexpr int sectionWidth = 224;
    constexpr int settingsX = 1174;

    // A horizontal MacroSixKnob draws its track 13 px inside its bounds (2 px
    // component padding + 11 px thumb radius). Offset the control so the
    // visible track starts exactly at the VOICES frame edge.
    constexpr int sliderTrackInset = 13;
    constexpr int masterSliderWidth = 196;

    if (masterVolume != nullptr)
        masterVolume->setBounds(voicesColumnX - sliderTrackInset, 17,
                                masterSliderWidth, 46);

    // [bar] ER (knob) > Comp > Tape ... — the master FX chain section, matching
    // the LFO section's width.
    {
        constexpr int fxLeft = lfoColumnX;
        constexpr int fxWidth = sectionWidth;
        constexpr int fxY = 18;
        constexpr int fxHeight = 28;
        constexpr int frameInsetX = 5;
        constexpr int tapeEditGap = 2;
        constexpr int fxRight = fxLeft + fxWidth - frameInsetX;
        constexpr int editWidth = 24;
        constexpr int tapeWidth = 38;
        constexpr int compWidth = 42;
        constexpr int erWidth = 22;
        constexpr int arrowWidth = 11;
        constexpr int mixWidth = 24;
        // Same bar width and x position as the mod-matrix row switches
        // (12 px content inset, minus the 4 px row offset).
        constexpr int modSwitchInsetX = 8;
        constexpr int masterWidth = 6;

        // Tape and the edit button keep their existing spacing on the right.
        const int tapeX = fxRight - editWidth - tapeEditGap - tapeWidth;
        fxEditButton.setBounds(fxRight - editWidth, fxY, editWidth, fxHeight);
        tapeButton.setBounds(tapeX, fxY, tapeWidth, fxHeight);

        // The chain switch lines up with the mod-matrix row switches. ER to
        // Tape then use the remaining width with equal gaps.
        const int switchX = fxLeft + modSwitchInsetX;
        masterFxSwitch.setBounds(switchX, fxY, masterWidth, fxHeight);

        const int chainX = switchX + masterWidth;
        constexpr int itemWidth = erWidth + mixWidth + arrowWidth + compWidth
                                  + arrowWidth;
        constexpr int gapCount = 6; // switch, ER, mix, >, Comp, > -> Tape
        const int freeSpace = tapeX - chainX - itemWidth;
        const int gapBase = freeSpace / gapCount;
        const int gapExtra = freeSpace % gapCount;
        int gapIndex = 0;

        int x = chainX;

        auto nextGap = [&] { return gapBase + (gapIndex++ < gapExtra ? 1 : 0); };
        auto placeFx = [&](juce::Component& comp, int width)
        {
            x += nextGap();
            comp.setBounds(x, fxY, width, fxHeight);
            x += width;
        };

        placeFx(erButton, erWidth);

        // The knob circle needs a square-ish cell; centre it on the row.
        x += nextGap();
        if (erMixKnob != nullptr)
        {
            // Keep the circle in the chain row; the value appears underneath.
            erMixKnob->setBounds(x, fxY + 2, mixWidth, 40);
        }
        x += mixWidth;

        placeFx(fxChainArrow1, arrowWidth);
        placeFx(compButton, compWidth);
        placeFx(fxChainArrow2, arrowWidth);

        masterFxFrame.setBounds(fxLeft, fxY, fxWidth, fxHeight);

        // Wash the whole frame area (including the outer border on both sides),
        // so the entire box greys out when master FX is off. Click-through.
        masterFxDim.setBounds(fxLeft, fxY, fxWidth, fxHeight);
        masterFxDim.toFront(false);
    }

    // The meter belongs to the master slider. Centre it in the gap between the
    // slider's visible track end and the settings button so the spacing matches
    // on both sides.
    const int trackRight = voicesColumnX - sliderTrackInset + masterSliderWidth
                           - sliderTrackInset;
    constexpr int meterWidth = 14;
    const int meterGap = (settingsX - trackRight - meterWidth) / 2;

    if (levelMeter != nullptr)
        levelMeter->setBounds(trackRight + meterGap, 18, meterWidth, 28);

    settingsButton.setBounds(settingsX, 18, 28, 28);

    // Undo/redo form their own block. They sit as far left as the mockup has
    // them (right after the subtitle, which ends at x = 208) so the preset
    // group and the master FX section get room for their full width.
    constexpr int historyButtonWidth = 28;
    constexpr int historyButtonGap = 2;
    constexpr int historyX = 226;
    undoButton.setBounds(historyX, 18, historyButtonWidth, 28);
    redoButton.setBounds(historyX + historyButtonWidth + historyButtonGap, 18,
                         historyButtonWidth, 28);
    undoLabel.setBounds(undoButton.getX(), 46, historyButtonWidth, 12);
    redoLabel.setBounds(redoButton.getX(), 46, historyButtonWidth, 12);

    constexpr int presetWidth = 200;
    constexpr int presetNavWidth = 28;
    constexpr int presetSaveWidth = 56;
    constexpr int presetSaveAsWidth = 74;
    constexpr int presetGap = 6;
    // Left-anchored: the group ends at x = 716, just before the master FX
    // section (frame from x = 738).
    const int presetGroupX = 306;

    const int presetBoxX = presetGroupX;
    presetBox.setBounds(presetBoxX, 18, presetWidth, 28);
    constexpr int presetNavGap = 2;
    const int presetNavX = presetBoxX + presetWidth + presetGap;
    prevPresetButton.setBounds(presetNavX, 18, presetNavWidth, 28);
    nextPresetButton.setBounds(presetNavX + presetNavWidth + presetNavGap, 18,
                               presetNavWidth, 28);
    const int presetSaveX =
        presetNavX + presetNavWidth + presetNavGap + presetNavWidth + presetGap;
    presetSaveButton.setBounds(presetSaveX, 18, presetSaveWidth, 28);
    presetSaveAsButton.setBounds(presetSaveX + presetSaveWidth + presetGap, 18,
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
        lfoSection->layout({ lfoColumnX, 64, sectionWidth,
                             lfoSection->getSpec().height });

        if (auto* rate = lfoSection->getControlForParameter("lfoRate"))
            if (lfoDivisionKnob != nullptr)
                lfoDivisionKnob->setBounds(rate->getBounds());
    }

    if (lfo2Section != nullptr)
    {
        lfo2Section->layout({ lfoColumnX, 64, sectionWidth,
                              lfo2Section->getSpec().height });

        if (auto* rate = lfo2Section->getControlForParameter("lfo2Rate"))
            if (lfo2DivisionKnob != nullptr)
                lfo2DivisionKnob->setBounds(rate->getBounds());
    }

    if (modMatrixSection != nullptr)
        modMatrixSection->layout({ lfoColumnX, 414, sectionWidth,
                                   modMatrixSection->getSpec().height });

    // ---- Column 5: voices, hold, amp ----
    if (voicesSection != nullptr)
        voicesSection->layout({ voicesColumnX, 64, sectionWidth,
                                voicesSection->getSpec().height });

    if (voiceHoldSection != nullptr)
        voiceHoldSection->layout({ voicesColumnX, 366, sectionWidth,
                                   voiceHoldSection->getSpec().height });

    if (ampSection != nullptr)
        ampSection->layout({ voicesColumnX, 548, sectionWidth,
                             ampSection->getSpec().height });
}
