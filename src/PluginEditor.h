#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

#include "UiTheme.h"
#include "ui/PolyWidgets.h"
#include "ui/PresetDialog.h"
#include "ui/UiSectionBuilder.h"
#include "MasterFxOverlay.h"
#if POLY_VIDEO_THEME
#include "VideoBackdrop.h"
#endif

using namespace polyui;

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

// Chevron between the master FX chain stages. Painted rather than set as a
// ">" label so it stays legible at the small height of the title row.
class FxChainArrow : public juce::Component
{
public:
    FxChainArrow() { setInterceptsMouseClicks(false, false); }

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float halfHeight = juce::jmin(5.0f, r.getHeight() * 0.32f);
        const float halfWidth = juce::jmin(3.0f, r.getWidth() * 0.32f);
        const auto centre = r.getCentre();

        juce::Path chevron;
        chevron.startNewSubPath(centre.x - halfWidth, centre.y - halfHeight);
        chevron.lineTo(centre.x + halfWidth, centre.y);
        chevron.lineTo(centre.x - halfWidth, centre.y + halfHeight);

        g.setColour(polytheme::text);
        g.strokePath(chevron, juce::PathStrokeType(
                                   1.6f, juce::PathStrokeType::curved,
                                   juce::PathStrokeType::rounded));
    }
};

// Translucent wash over the master FX controls while the chain is bypassed.
// Never takes mouse clicks, so the master bar below it stays clickable.
class MasterFxDimOverlay : public juce::Component
{
public:
    MasterFxDimOverlay() { setInterceptsMouseClicks(false, false); }

    void paint(juce::Graphics& g) override
    {
        g.setColour(polytheme::background.withAlpha(0.62f));
        g.fillRect(getLocalBounds());
    }
};

class MacroSixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MacroSixEditor(MacroSixAudioProcessor&);
    ~MacroSixEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
#if POLY_VIDEO_THEME
    void visibilityChanged() override;
#endif
    void toggleTheme();

    juce::String selectedPresetName() const;
    void syncPresetSelection();
    void savePresetToFile(const juce::File& file);
    void loadPresetFromFile(const juce::File& file);

private:
    static constexpr int kModSlotCount = 10;
    static constexpr int kModPageSize = 5;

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
    juce::File guiStateFile() const;
    void loadGuiState();
    void saveGuiState();
    void refreshPresetList();
    bool selectPresetByName(const juce::String& fileName);
    juce::String presetKey(const juce::File& file) const;
    void collectPresetFiles(const juce::File& folder);
    void addPresetFolderToMenu(const juce::File& folder, juce::PopupMenu& menu);
    void showPresetMenu();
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
#if POLY_VIDEO_THEME
    // Sits behind the content and is only visible in the video theme.
    std::unique_ptr<VideoBackdrop> videoBackdrop;
#endif
    FullscreenButton fullscreenButton;
    LogoLabel titleLabel;
    LogoLabel subtitleLabel;
    int currentTheme = 0;
    int numbersMode = 1;
    bool guiStateDirty = false;
    bool hostStateSeen = false;
    juce::String lastPresetProperty;
    int presetLoadGeneration = 0;
    MacroSixChoice* modelChoice = nullptr;
    MacroSixPushButton lfoFreeButton{ "Free" };
    MacroSixPushButton lfoModeButton{ "Mono LFO" };
    MacroSixPushButton lfoSyncButton{ "Synced" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoFreeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        lfoSyncAttachment;
    std::unique_ptr<MacroSixKnob> lfoDivisionKnob;
    bool lastLfoSync = false;
    MacroSixPushButton lfo2FreeButton{ "Free" };
    MacroSixPushButton lfo2ModeButton{ "Mono LFO" };
    MacroSixPushButton lfo2SyncButton{ "Synced" };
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
    FlashTextButton prevModelButton{ "<" };
    FlashTextButton nextModelButton{ ">" };
    FilterSubtypeChoice* filterSubtypeControl = nullptr;
    int lastFilterType = -1;
    PresetComboBox presetBox;
    FlashTextButton prevPresetButton{ "<" };
    FlashTextButton nextPresetButton{ ">" };
    FlashTextButton presetSaveButton{ "Save" };
    FlashTextButton presetSaveAsButton{ "Save As" };
    MacroSixPushButton glideButton{ "Glide" };
    MacroSixPushButton glideAlwaysButton{ "Always" };
    std::unique_ptr<MacroSixKnob> glideTimeKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> glideAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        glideAlwaysAttachment;
    MacroSixPushButton latchButton{ "Latch" };
    MacroSixPushButton killButton{ "Kill" };
    // Master FX chain section in the title bar, left to right as in the
    // mockup: [bar] ER (mix) > Comp > Tape ... . The bar is the master
    // bypass in the mod-slot switch style, the "..." button opens the
    // overlay. Parameter IDs stay irEnabled/irMix/compEnabled/tapeEnabled/
    // masterFxEnabled.
    ModSlotSwitch masterFxSwitch;
    MacroSixPushButton erButton{ "ER" };
    std::unique_ptr<MacroSixKnob> erMixKnob;
    FxChainArrow fxChainArrow1;
    FxChainArrow fxChainArrow2;
    MacroSixPushButton compButton{ "COMP" };
    MacroSixPushButton tapeButton{ "TAPE" };
    MacroSixPushButton fxEditButton{ "..." };
    // Frame around the whole chain plus the grey wash used while it is off.
    MacroSixSectionFrame masterFxFrame;
    MasterFxDimOverlay masterFxDim;
    bool lastMasterFxOn = true;
    void updateMasterFxDim();
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        masterFxAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> erAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        compAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        tapeAttachment;
    FlashTextButton settingsButton{ "..." };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> latchAttachment;
    FlashTextButton undoButton{ "<" };
    FlashTextButton redoButton{ ">" };
    juce::Label undoLabel;
    juce::Label redoLabel;
    std::vector<juce::File> presetFiles;
    MacroSixKnob* masterVolume = nullptr;
    std::unique_ptr<GuiSettingsOverlay> settingsOverlay;
    std::unique_ptr<MasterFxOverlay> masterFxOverlay;
    std::unique_ptr<juce::Component> scope;
    std::unique_ptr<juce::Component> levelMeter;

    std::vector<std::unique_ptr<juce::Component>> controls;
    std::array<std::vector<juce::Component*>, 5> columns;
    std::array<juce::Label, 5> sectionLabels;

    // Both mod combos use a custom popup so sections appear as submenus.
    std::array<PresetComboBox, kModSlotCount> modSourceBox;
    std::array<PresetComboBox, kModSlotCount> modDestBox;
    juce::Label modSourceHeader;
    juce::Label modDestHeader;
    juce::Label modAmountHeader;
    HorizontalSeparator modSeparator;
    std::array<MacroSixSlider, kModSlotCount> modAmountSlider;
    std::array<juce::Label, kModSlotCount> modAmountValue;
    std::array<ModSlotSwitch, kModSlotCount> modSlotSwitch;
    std::array<std::unique_ptr<juce::ParameterAttachment>,
               kModSlotCount> modSlotSwitchAttachment;
    // Keeps the source/dest combos in sync with preset/automation changes. A
    // plain combo attachment cannot be used because the item text is the leaf
    // name while the item id stays the choice index + 1.
    std::array<std::unique_ptr<juce::ParameterAttachment>, kModSlotCount> modSourceAttachment;
    std::array<std::unique_ptr<juce::ParameterAttachment>, kModSlotCount> modDestAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,
               kModSlotCount> modAmountAttachment;

    // The matrix starts with one row and grows on demand. Once a page is full,
    // the title switch exposes the next page of slots.
    SectionPageSwitch modPageSwitch;
    DashedAddButton modAddButton;
    int modVisibleSlots = 1;
    int modPage = 0;
    void syncModMatrixSlots();
    void updateModSlotVisuals(int index);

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

    int lastModel = -1;
};
