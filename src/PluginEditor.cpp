#include "PluginEditor.h"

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
    setSize(1180, 700);

    numbersMode = juce::jlimit(
        0, 1, (int)processor.apvts.state.getProperty("numbersMode", 1));

    addAndMakeVisible(content);
    content.setBounds(0, 0, 1180, 700);

    // Section frames sit behind the controls and define the TOS-style grid.
    for (auto* frame : { &macroOscFrame, &scopeFrame, &filterFrame,
                         &filterModsFrame, &filterEnvFrame, &ampEnvFrame,
                         &lfoFrame, &modMatrixFrame, &voicesFrame,
                         &voiceHoldFrame, &ampFrame })
        content.addAndMakeVisible(*frame);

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

    addKnob(0, "tuning", "Coarse", MacroSixKnobStyle::Rotary, 56);
    addKnob(0, "fineTuning", "Fine", MacroSixKnobStyle::Rotary, 56);
    addKnob(0, "harmonics", "Harmonics");
    addKnob(0, "timbre", "Timbre");
    addKnob(0, "morph", "Morph");
    addKnob(0, "noise", "NOISE");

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

    addChoice(1, "filterType", "Filter");
    addToggle(1, "filterMode", "Filter Mode");

    // The frame supplies the caption, so the control captions are hidden.
    if (auto* filterChoice = dynamic_cast<MacroSixChoice*>(columns[1][0]))
        filterChoice->setLabelVisible(false);

    if (auto* filterModeToggle = dynamic_cast<MacroSixToggle*>(columns[1][1]))
        filterModeToggle->setLabelVisible(false);
    addKnob(1, "cutoff", "Cutoff");
    addKnob(1, "resonance", "Resonance");
    addKnob(1, "drive", "Drive");
    addKnob(1, "keytrack", "Keytrack", MacroSixKnobStyle::Rotary, 42);
    addKnob(1, "filterEnvAmount", "EG Amount", MacroSixKnobStyle::Rotary, 42);
    addKnob(1, "lfoAmount", "LFO Amount", MacroSixKnobStyle::Rotary, 42);
    addKnob(1, "velocityToCutoff", "Velocity Amount", MacroSixKnobStyle::Rotary, 42);

    auto subtypeChoice = std::make_unique<FilterSubtypeChoice>(processor.apvts);
    filterSubtypeControl = subtypeChoice.get();
    content.addAndMakeVisible(*subtypeChoice);
    columns[1].push_back(filterSubtypeControl);
    controls.push_back(std::move(subtypeChoice));

    const int initialFilterType =
        juce::jlimit(0, 5, (int)processor.apvts.getRawParameterValue("filterType")->load());
    filterSubtypeControl->setFilterType(initialFilterType);
    lastFilterType = initialFilterType;

    addKnob(2, "filterAttack", "A", MacroSixKnobStyle::Vertical);
    addKnob(2, "filterDecay", "D", MacroSixKnobStyle::Vertical);
    addKnob(2, "filterSustain", "S", MacroSixKnobStyle::Vertical);
    addKnob(2, "filterRelease", "R", MacroSixKnobStyle::Vertical);
    addKnob(2, "ampAttack", "A", MacroSixKnobStyle::Vertical);
    addKnob(2, "ampDecay", "D", MacroSixKnobStyle::Vertical);
    addKnob(2, "ampSustain", "S", MacroSixKnobStyle::Vertical);
    addKnob(2, "ampRelease", "R", MacroSixKnobStyle::Vertical);
    addChoice(2, "envMode", "Env Mode");
    addChoice(2, "ampEnvMode", "Env Mode");

    addKnob(3, "voiceCount", "Voices", MacroSixKnobStyle::Rotary, 42);
    addToggle(3, "oscTrigger", "Voice Phase");
    addToggle(3, "stealMode", "Steal Mode");
    addKnob(3, "spread", "Pan Spread", MacroSixKnobStyle::Rotary, 42);
    addKnob(3, "velocityToAmp", "Vel > Amp", MacroSixKnobStyle::Rotary, 42);
    addKnob(3, "lfoToAmp", "LFO > Amp", MacroSixKnobStyle::Rotary, 42);

    // Steal mode and voice phase use captions above the switch, so the
    // toggle's own inline caption is hidden.
    for (int i = 1; i <= 2; ++i)
        if (auto* toggle = dynamic_cast<MacroSixToggle*>(columns[3][(size_t)i]))
            toggle->setLabelVisible(false);

    addChoice(4, "lfoShape", "Shape");
    {
        auto stylePushButton = [this](juce::Button& button)
        {
            content.addAndMakeVisible(button);
        };

        stylePushButton(lfoModeButton);
        stylePushButton(lfoSyncButton);
        lfoModeButton.setClickingTogglesState(true);
        lfoSyncButton.setClickingTogglesState(true);
        lfoModeAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfoMode", lfoModeButton);
        lfoSyncAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.apvts, "lfoSync", lfoSyncButton);
        columns[4].push_back(&lfoModeButton);
    }
    addKnob(4, "lfoRate", "LFO Rate", MacroSixKnobStyle::Rotary, 42);
    addKnob(4, "lfoDelay", "LFO Delay", MacroSixKnobStyle::Rotary, 52);
    addKnob(4, "lfoFade", "LFO Fade In", MacroSixKnobStyle::Rotary, 52);
    addKnob(4, "lfoFadeOut", "LFO Fade Out", MacroSixKnobStyle::Rotary, 52);

    {
        auto divisionKnob = std::make_unique<MacroSixKnob>(
            processor.apvts, "lfoDivision", "LFO Rate",
            MacroSixKnobStyle::Rotary);
        divisionKnob->setValueLabels(juce::StringArray{
            "1/128", "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1/1",
            "2/1", "4/1", "8/1", "16/1", "32/1", "64/1", "128/1"});
        divisionKnob->setVisible(false);
        content.addAndMakeVisible(*divisionKnob);
        lfoDivisionKnob = std::move(divisionKnob);
    }

    auto masterControl =
        std::make_unique<MacroSixKnob>(processor.apvts, "gain", "Master");
    masterControl->setLabelVisible(false);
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

    setupPresetButton(presetRescanButton, "Rescan preset folder");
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

    presetRescanButton.onClick = [this] { refreshPresetList(); };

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

    refreshPresetList();

    const juce::StringArray modSources{ "None", "Mod Wheel", "Velocity", "Aftertouch",
                                        "LFO", "Amp Env", "Filter Env", "Random1" };
    const juce::StringArray modDests{ "None", "Harmonics", "Timbre", "Morph", "Cutoff",
                                      "Resonance", "Pan", "Pitch", "Amp",
                                      "Trigger", "Noise" };

    for (int i = 0; i < 4; ++i)
    {
        const auto prefix = juce::String("mod") + juce::String(i + 1);

        auto& src = modSourceBox[(size_t)i];
        src.setColour(juce::ComboBox::backgroundColourId, control);
        src.setColour(juce::ComboBox::textColourId, text);
        src.setColour(juce::ComboBox::outlineColourId, outline);
        src.setColour(juce::ComboBox::arrowColourId, accent);
        src.setLookAndFeel(&squareLookAndFeel());
        src.addItemList(modSources, 1);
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
        dst.addItemList(modDests, 1);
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
    modAmountHeader.setJustificationType(juce::Justification::centred);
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

    auto setupDimCaption = [this](juce::Label& label, const juce::String& caption)
    {
        label.setText(caption, juce::dontSendNotification);
        label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        label.setColour(juce::Label::textColourId, accent);
        label.setJustificationType(juce::Justification::centredLeft);
        content.addAndMakeVisible(label);
    };

    setupDimCaption(stealModeCaption, "STEAL MODE FILTER+AMP");
    setupDimCaption(voicePhaseCaption, "VOICE PHASE");

    // The large column headers are gone; the first column uses a compact
    // heading in the same style as TUNING.
    for (auto& label : sectionLabels)
        label.setVisible(false);

    auto setupDescription = [this](juce::TextEditor& editor)
    {
        editor.setMultiLine(true);
        editor.setReadOnly(true);
        editor.setCaretVisible(false);
        editor.setScrollbarsShown(false);
        editor.setPopupMenuEnabled(false);
        editor.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        editor.setColour(juce::TextEditor::textColourId, dimText);
        editor.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor.setColour(juce::TextEditor::focusedOutlineColourId,
                         juce::Colours::transparentBlack);
        editor.setFont(juce::Font(juce::FontOptions(13.0f)));
        editor.setJustification(juce::Justification::topLeft);
        editor.setInterceptsMouseClicks(false, false);
        content.addAndMakeVisible(editor);
    };

    setupDescription(modelDescription);
    setupDescription(harmonicsDescription);
    setupDescription(timbreDescription);
    setupDescription(morphDescription);

    // Harmonics/timbre/morph carry a short model-dependent description line
    // under the heading.
    harmonicsDescription.setFont(juce::Font(juce::FontOptions(13.0f)));
    timbreDescription.setFont(juce::Font(juce::FontOptions(13.0f)));
    morphDescription.setFont(juce::Font(juce::FontOptions(13.0f)));

    auto scopeComponent = std::make_unique<ScopeComponent>(processor);
    scopeComponent->setFramed(true);
    scope = std::move(scopeComponent);
    content.addAndMakeVisible(*scope);

    auto meter = std::make_unique<LevelMeter>(processor);
    levelMeter = std::move(meter);
    content.addAndMakeVisible(*levelMeter);

    updateModelText();

    lastLfoSync =
        (int)processor.apvts.getRawParameterValue("lfoSync")->load() == 1;

    if (columns[4].size() > 2)
        columns[4][2]->setVisible(!lastLfoSync);

    if (lfoDivisionKnob != nullptr)
        lfoDivisionKnob->setVisible(lastLfoSync);

    applyNumbersMode();

    settingsOverlay = std::make_unique<GuiSettingsOverlay>();
    settingsOverlay->onThemeSelected = [this](int index) { setTheme(index, true); };
    settingsOverlay->onNumbersModeSelected =
        [this](int mode) { setNumbersMode(mode, true); };
    settingsOverlay->onClose = [this] { settingsOverlay->setVisible(false); };
    addChildComponent(*settingsOverlay);
    settingsOverlay->setVisible(false);
    settingsOverlay->setState(currentTheme, numbersMode);

    auto versionText = juce::String(POLY_VERSION_STRING);

    if (versionText.endsWith(".0"))
        versionText = versionText.dropLastCharacters(2);

    settingsOverlay->setAboutInfo(juce::String("Version ") + versionText,
                                  "https://github.com/studioBischof/polyPlaits");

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
    stealModeCaption.setColour(juce::Label::textColourId, accent);
    voicePhaseCaption.setColour(juce::Label::textColourId, accent);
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

    if (lfoDivisionKnob != nullptr)
        lfoDivisionKnob->setValuesEnabled(showValues);

    for (auto& label : modAmountValue)
        label.setVisible(false);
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
    state.setProperty("harmonicsOrder", 2, nullptr);
    state.setProperty("timbreOrder", 2, nullptr);
    state.setProperty("bipolarDefaultsFixed", 2, nullptr);
    state.setProperty("preset", file.getFileName(), nullptr);
    // Presets must not carry the theme; it is part of the plugin/DAW state.
    state.removeProperty("theme", nullptr);
    state.removeProperty("numbersMode", nullptr);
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

    auto* alert = new juce::AlertWindow("Save Preset", "Name for the preset:",
                                        juce::MessageBoxIconType::NoIcon, this);
    alert->addTextEditor("name", initial, "Preset name");
    alert->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    // The text editor keeps keyboard focus, so Return/Escape are handled
    // there first; wire them directly to the dialog result.
    if (auto* nameEditor = alert->getTextEditor("name"))
    {
        nameEditor->onReturnKey = [alert] { alert->exitModalState(1); };
        nameEditor->onEscapeKey = [alert] { alert->exitModalState(0); };
    }

    juce::Component::SafePointer<MacroSixEditor> safeThis(this);

    alert->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safeThis, alert](int result)
        {
            if (result != 1 || safeThis == nullptr)
                return;

            auto name = alert->getTextEditorContents("name").trim();

            for (auto c : { '\\', '/', ':', '*', '?', '"', '<', '>', '|' })
                name = name.replaceCharacter(c, '_');

            name = name.trimCharactersAtStart(".").substring(0, 96).trim();

            if (name.isEmpty())
                return;

            const auto file = safeThis->presetDirectory()
                                  .getChildFile(name + ".xml");

            if (file.existsAsFile())
            {
                juce::MessageManager::callAsync([safeThis, file]
                {
                    if (safeThis != nullptr)
                        safeThis->confirmOverwrite(file);
                });
            }
            else
            {
                safeThis->writePreset(file);
            }
        }),
        true);
}

void MacroSixEditor::confirmOverwrite(const juce::File& file)
{
    auto* alert = new juce::AlertWindow(
        "Overwrite Preset",
        "Overwrite \"" + file.getFileNameWithoutExtension() + "\"?",
        juce::MessageBoxIconType::QuestionIcon, this);
    alert->addButton("Overwrite", 1, juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MacroSixEditor> safeThis(this);

    alert->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safeThis, file](int result)
        {
            if (result == 1 && safeThis != nullptr)
                safeThis->writePreset(file);
        }),
        true);
}

void MacroSixEditor::timerCallback()
{
    const bool synced =
        (int)processor.apvts.getRawParameterValue("lfoSync")->load() == 1;

    if (synced != lastLfoSync)
    {
        lastLfoSync = synced;

        if (columns[4].size() > 2)
            columns[4][2]->setVisible(!synced);

        if (lfoDivisionKnob != nullptr)
            lfoDivisionKnob->setVisible(synced);
    }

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
        juce::jlimit(0, 5, (int)processor.apvts.getRawParameterValue("filterType")->load());

    if (filterType != lastFilterType && filterSubtypeControl != nullptr)
    {
        filterSubtypeControl->setFilterType(filterType);
        lastFilterType = filterType;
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

    modelDescription.setText(info.description, false);
    harmonicsDescription.setText(info.harmonics, false);
    timbreDescription.setText(info.timbre, false);
    morphDescription.setText(info.morph, false);
    lastModel = model;
    resized();
}

void MacroSixEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);
}

void MacroSixEditor::resized()
{
    content.setBounds(0, 0, 1180, 700);

    const float scale =
        juce::jmin((float)getWidth() / 1180.0f, (float)getHeight() / 700.0f);
    const float offsetX = ((float)getWidth() - 1180.0f * scale) * 0.5f;
    const float offsetY = ((float)getHeight() - 700.0f * scale) * 0.5f;

    content.setTransform(
        juce::AffineTransform::scale(scale).translated(offsetX, offsetY));

    if (settingsOverlay != nullptr)
        settingsOverlay->setBounds(getLocalBounds());

    if (modelChoice != nullptr)
        modelChoice->setPopupScale(scale);

    titleLabel.setBounds(18, 12, 220, 30);
    subtitleLabel.setBounds(20, 40, 225, 18);

    if (masterVolume != nullptr)
        masterVolume->setBounds(1180 - 268, 10, 196, 28);

    // No caption: the slider sits at the same height as the header buttons.
    masterTitle.setVisible(false);
    fullscreenButton.setBounds(1180 - 324, 10, 48, 28);

    if (levelMeter != nullptr)
        levelMeter->setBounds(1100, 10, 14, 28);

    // Flush with the right edge of the voices column (978 + 184 = 1162).
    settingsButton.setBounds(1134, 10, 28, 28);

    // Undo/redo form their own block, clearly apart from the preset group.
    constexpr int historyButtonWidth = 28;
    constexpr int historyButtonGap = 2;
    undoButton.setBounds(250, 10, historyButtonWidth, 28);
    redoButton.setBounds(250 + historyButtonWidth + historyButtonGap, 10,
                         historyButtonWidth, 28);
    undoLabel.setBounds(undoButton.getX(), 38, historyButtonWidth, 12);
    redoLabel.setBounds(redoButton.getX(), 38, historyButtonWidth, 12);

    constexpr int presetRescanWidth = 72;
    constexpr int presetWidth = 200;
    constexpr int presetNavWidth = 28;
    constexpr int presetSaveWidth = 56;
    constexpr int presetSaveAsWidth = 74;
    constexpr int presetGap = 6;
    const int presetGroupWidth = presetRescanWidth + presetGap + presetWidth
                                 + presetGap + presetNavWidth + presetGap
                                 + presetNavWidth + presetGap + presetSaveWidth
                                 + presetGap + presetSaveAsWidth;
    const int presetGroupX = (1180 - presetGroupWidth) / 2;

    presetRescanButton.setBounds(presetGroupX, 10, presetRescanWidth, 28);
    const int presetBoxX = presetGroupX + presetRescanWidth + presetGap;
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

    // ---- TOS grid: five columns, every frame runs down to y = 682 ----
    macroOscFrame.setBounds(18, 64, 224, 420);
    scopeFrame.setBounds(18, 500, 224, 182);
    filterFrame.setBounds(258, 64, 224, 268);
    filterModsFrame.setBounds(258, 348, 224, 334);
    filterEnvFrame.setBounds(498, 64, 224, 300);
    ampEnvFrame.setBounds(498, 380, 224, 302);
    lfoFrame.setBounds(738, 64, 224, 320);
    modMatrixFrame.setBounds(738, 400, 224, 282);
    voicesFrame.setBounds(978, 64, 184, 264);
    voiceHoldFrame.setBounds(978, 344, 184, 84);
    ampFrame.setBounds(978, 444, 184, 238);

    // ---- Column 1: oscillator (Plaits has four parameter sliders) ----
    if (!columns[0].empty())
        columns[0][0]->setBounds(26, 90, 138, 28);      // model

    prevModelButton.setBounds(168, 90, 28, 28);
    nextModelButton.setBounds(198, 90, 28, 28);
    modelDescription.setBounds(26, 122, 208, 34);

    harmonicsTitle.setBounds(26, 160, 208, 12);
    harmonicsDescription.setBounds(26, 174, 208, 16);

    if (columns[0].size() > 3)
        columns[0][3]->setBounds(26, 194, 208, 24);     // harmonics

    timbreTitle.setBounds(26, 224, 208, 12);
    timbreDescription.setBounds(26, 238, 208, 16);

    if (columns[0].size() > 4)
        columns[0][4]->setBounds(26, 258, 208, 24);     // timbre

    morphTitle.setBounds(26, 288, 208, 12);
    morphDescription.setBounds(26, 302, 208, 16);

    if (columns[0].size() > 5)
        columns[0][5]->setBounds(26, 322, 208, 24);     // morph

    if (columns[0].size() > 6)
        columns[0][6]->setBounds(26, 352, 208, 38);     // noise (with caption)

    tuningLabel.setBounds(26, 394, 208, 12);

    if (columns[0].size() > 2)
    {
        columns[0][1]->setBounds(26, 408, 104, 64);     // coarse
        columns[0][2]->setBounds(130, 408, 104, 64);    // fine
    }

    if (scope != nullptr)
        scope->setBounds(26, 518, 208, 156);

    // ---- Column 2: filter ----
    if (columns[1].size() > 0)
        columns[1][0]->setBounds(270, 84, 200, 28);     // filter type
    if (columns[1].size() > 1)
        columns[1][1]->setBounds(270, 116, 200, 28);    // poly/paraphonic
    if (columns[1].size() > 2)
        columns[1][2]->setBounds(270, 148, 200, 42);    // cutoff
    if (columns[1].size() > 3)
        columns[1][3]->setBounds(270, 190, 200, 42);    // resonance
    if (columns[1].size() > 4)
        columns[1][4]->setBounds(270, 232, 200, 42);    // drive

    if (filterSubtypeControl != nullptr)
        filterSubtypeControl->setBounds(270, 274, 200, 46);

    if (columns[1].size() > 5)
        columns[1][5]->setBounds(270, 428, 104, 64);    // keytrack
    if (columns[1].size() > 6)
        columns[1][6]->setBounds(366, 428, 104, 64);    // eg amount
    if (columns[1].size() > 7)
        columns[1][7]->setBounds(270, 548, 104, 64);    // lfo amount
    if (columns[1].size() > 8)
        columns[1][8]->setBounds(366, 548, 104, 64);    // velocity amount

    // ---- Column 3: envelopes, each with its own mode ----
    for (int i = 0; i < 4 && i < (int)columns[2].size(); ++i)
        columns[2][(size_t)i]->setBounds(510 + i * 52, 94, 44, 210);

    for (int i = 0; i < 4 && i + 4 < (int)columns[2].size(); ++i)
        columns[2][(size_t)(4 + i)]->setBounds(510 + i * 52, 410, 44, 202);

    if (columns[2].size() > 8)
        columns[2][8]->setBounds(506, 308, 208, 46);    // filter env mode
    if (columns[2].size() > 9)
        columns[2][9]->setBounds(506, 626, 208, 46);    // amp env mode

    // ---- Column 4: LFO and mod matrix ----
    if (columns[4].size() > 0)
        columns[4][0]->setBounds(746, 86, 208, 46);     // shape

    if (columns[4].size() > 1)
        columns[4][1]->setBounds(746, 136, 102, 28);    // mono lfo

    lfoSyncButton.setBounds(850, 136, 104, 28);

    if (columns[4].size() > 2)
        columns[4][2]->setBounds(746, 196, 104, 64);    // rate

    if (columns[4].size() > 3)
        columns[4][3]->setBounds(850, 196, 104, 64);    // delay

    if (columns[4].size() > 4)
        columns[4][4]->setBounds(746, 292, 104, 64);    // fade in

    if (columns[4].size() > 5)
        columns[4][5]->setBounds(850, 292, 104, 64);    // fade out

    if (lfoDivisionKnob != nullptr)
        lfoDivisionKnob->setBounds(746, 196, 104, 64);

    modSourceHeader.setBounds(750, 424, 80, 14);
    modDestHeader.setBounds(836, 424, 80, 14);
    modAmountHeader.setBounds(902, 424, 64, 14);

    for (int i = 0; i < 4; ++i)
    {
        const int rowY = 442 + i * 64;
        modSourceBox[(size_t)i].setBounds(750, rowY, 82, 28);
        modDestBox[(size_t)i].setBounds(836, rowY, 82, 28);
        modAmountSlider[(size_t)i].setBounds(922, rowY + 2, 24, 24);
        modAmountValue[(size_t)i].setBounds(910, rowY + 28, 48, 12);
    }

    // ---- Column 5: voices, hold, amp ----
    if (columns[3].size() >= 6)
    {
        columns[3][0]->setBounds(990, 108, 78, 64);     // voices
        columns[3][3]->setBounds(1074, 108, 78, 64);    // pan spread

        // Caption box 18 px tall so the gap matches COMPENSATION in the filter.
        stealModeCaption.setBounds(990, 190, 160, 18);
        columns[3][2]->setBounds(990, 208, 160, 28);    // steal mode

        voicePhaseCaption.setBounds(990, 242, 160, 18);
        columns[3][1]->setBounds(990, 260, 160, 28);    // voice phase
    }

    latchButton.setBounds(990, 376, 76, 28);
    killButton.setBounds(1074, 376, 76, 28);

    if (columns[3].size() >= 6)
    {
        columns[3][4]->setBounds(990, 500, 78, 64);     // vel > amp
        columns[3][5]->setBounds(1074, 500, 78, 64);    // lfo > amp
    }
}
