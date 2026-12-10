#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

#include "UiTheme.h"
#include "ui/PolyWidgets.h"
#include "ui/PresetDialog.h"
#include "ui/UiSectionBuilder.h"

using namespace polyui;

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

class MacroSixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MacroSixEditor(MacroSixAudioProcessor&);
    ~MacroSixEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;
    void toggleTheme();

    juce::String selectedPresetName() const;
    void syncPresetSelection();
    void savePresetToFile(const juce::File& file);
    void loadPresetFromFile(const juce::File& file);

private:
    void timerCallback() override;
    void setTheme(int index, bool saveToState);
    void updateModelText();
    juce::String modelTextFor(const juce::String& source) const;
    void updateHistoryButtons();
    void applyTheme();
    void setNumbersMode(int mode, bool saveToState);
    void applyNumbersMode();

    juce::File presetDirectory() const;
    juce::File selectedPresetFile() const;
    void refreshPresetList();
    bool selectPresetByName(const juce::String& fileName);
    void loadPreset(const juce::File& file);
    void applyPresetLoad(const juce::File& file, const juce::ValueTree& state,
                         int theme);
    void writePreset(const juce::File& file);
    void showSavePresetDialog();
    void showPresetDialog(const juce::String& title,
                          const juce::String& message,
                          const juce::String& initialName,
                          const juce::String& acceptText,
                          std::function<void(const juce::String&)> onAccept);
    void confirmOverwrite(const juce::File& file);

    MacroSixAudioProcessor& processor;

    MacroSixContent content;
    FullscreenButton fullscreenButton;
    LogoLabel titleLabel;
    LogoLabel subtitleLabel;
    int currentTheme = 0;
    int numbersMode = 1;
    bool hostStateSeen = false;
    juce::String lastPresetProperty;
    int presetLoadGeneration = 0;
    MacroSixChoice* modelChoice = nullptr;
    juce::TextButton lfoFreeButton{ "Free" };
    juce::TextButton lfoModeButton{ "Mono LFO" };
    juce::TextButton lfoSyncButton{ "Synced" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoFreeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoSyncAttachment;
    std::unique_ptr<MacroSixKnob> lfoDivisionKnob;
    bool lastLfoSync = false;
    juce::TextButton lfo2FreeButton{ "Free" };
    juce::TextButton lfo2ModeButton{ "Mono LFO" };
    juce::TextButton lfo2SyncButton{ "Synced" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfo2FreeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfo2ModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfo2SyncAttachment;
    std::unique_ptr<MacroSixKnob> lfo2DivisionKnob;
    bool lastLfo2Sync = false;
    SectionTitleSwitch lfoTitleSwitch;
    int lfoPanelMode = 0;
    void setLfoPanelMode(int mode, bool store);
    juce::TextButton prevModelButton{ "<" };
    juce::TextButton nextModelButton{ ">" };
    FilterSubtypeChoice* filterSubtypeControl = nullptr;
    int lastFilterType = -1;
    juce::ComboBox presetBox;
    juce::TextButton prevPresetButton{ "<" };
    juce::TextButton nextPresetButton{ ">" };
    juce::TextButton presetSaveButton{ "Save" };
    juce::TextButton presetSaveAsButton{ "Save As" };
    MacroSixPushButton glideButton{ "Glide" };
    MacroSixPushButton glideAlwaysButton{ "Always" };
    std::unique_ptr<MacroSixKnob> glideTimeKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> glideAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        glideAlwaysAttachment;
    MacroSixPushButton latchButton{ "Latch" };
    MacroSixPushButton killButton{ "Kill" };
    juce::TextButton settingsButton{ "..." };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> latchAttachment;
    juce::TextButton undoButton{ "<" };
    juce::TextButton redoButton{ ">" };
    juce::Label undoLabel;
    juce::Label redoLabel;
    std::vector<juce::File> presetFiles;
    MacroSixKnob* masterVolume = nullptr;
    std::unique_ptr<GuiSettingsOverlay> settingsOverlay;
    std::unique_ptr<juce::Component> scope;
    std::unique_ptr<juce::Component> levelMeter;

    std::vector<std::unique_ptr<juce::Component>> controls;
    std::array<std::vector<juce::Component*>, 5> columns;
    std::array<juce::Label, 5> sectionLabels;

    std::array<juce::ComboBox, 5> modSourceBox;
    std::array<juce::ComboBox, 5> modDestBox;
    juce::Label modSourceHeader;
    juce::Label modDestHeader;
    juce::Label modAmountHeader;
    HorizontalSeparator modSeparator;
    std::array<MacroSixSlider, 5> modAmountSlider;
    std::array<juce::Label, 5> modAmountValue;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 5>
        modSourceAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 5>
        modDestAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 5>
        modAmountAttachment;

    juce::Label tuningLabel;
    juce::Label harmonicsTitle;
    juce::Label timbreTitle;
    juce::Label morphTitle;
    juce::Label masterTitle;





    // Voices section built from ui/voices.json (defaults when missing).
    std::unique_ptr<UiSectionBuilder> voicesSection;
    std::unique_ptr<UiSectionBuilder> filterSection;
    std::unique_ptr<UiSectionBuilder> filterEnvSection;
    std::unique_ptr<UiSectionBuilder> auxEnvSection;
    std::unique_ptr<UiSectionBuilder> ampEnvSection;
    std::unique_ptr<UiSectionBuilder> glideSection;
    std::unique_ptr<UiSectionBuilder> voiceHoldSection;
    std::unique_ptr<UiSectionBuilder> ampSection;
    std::unique_ptr<UiSectionBuilder> lfoSection;
    std::unique_ptr<UiSectionBuilder> lfo2Section;
    std::unique_ptr<UiSectionBuilder> macroOscSection;
    std::unique_ptr<UiSectionBuilder> modMatrixSection;
    std::unique_ptr<UiSectionBuilder> scopeSection;
    std::unique_ptr<UiSectionBuilder> filterModsSection;
    std::unique_ptr<PresetNameDialog> presetDialog;

    // Sequencer panel behind the AMP ENV section.
    SectionTitleSwitch ampEnvTitleSwitch;
    SectionTitleSwitch filterEnvTitleSwitch;
    int envPanelMode = 0;
    void setEnvPanelMode(int mode, bool store);
    std::array<std::unique_ptr<MacroSixKnob>, 5> seqFaders;
    std::unique_ptr<SeqStepLight> seqLight;
    std::unique_ptr<SeqFaderStrip> seqStrip;
    std::unique_ptr<MacroSixKnob> seqRangeKnob;
    std::unique_ptr<MacroSixKnob> seqRateKnob;
    std::unique_ptr<MacroSixKnob> seqDivisionKnob;
    MacroSixPushButton seqSyncButton{ "Sync" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        seqSyncAttachment;
    int seqPanelMode = 0;
    void setSeqPanelMode(int mode, bool store);
    void layoutGlideRow(juce::Rectangle<int> frame);
    void layoutModelRow(juce::Rectangle<int> frame);
    void layoutModMatrixSection(juce::Rectangle<int> frame, const UiNodeSpec& node);
    juce::File voicesSectionFile() const;
    juce::File uiSectionFile(const juce::String& fileName) const;
    void installFactoryPresets();
    void reloadVoicesSection();
    int lastModel = -1;
};
