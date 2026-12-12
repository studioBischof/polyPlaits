#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <vector>

#include "ui/PolyWidgets.h"

namespace polyui
{

// Click-through wash that greys the chain box while the master FX chain is
// bypassed, mirroring MasterFxDimOverlay on the main page.
class ChainDimWash : public juce::Component
{
public:
    ChainDimWash() { setInterceptsMouseClicks(false, false); }

    void paint(juce::Graphics& g) override
    {
        g.setColour(background.withAlpha(0.62f));
        g.fillRect(getLocalBounds());
    }
};

// Overlay panel for the master FX chain (IR, compressor, tape). Mirrors the
// look of GuiSettingsOverlay: dimmed backdrop, framed panel, captioned rows.
// The knobs bind themselves to the APVTS; a parameter that is not registered
// yet is skipped instead of failing.
//
// The whole panel is laid out in virtual 920 x 590 coordinates and scaled
// uniformly with the editor, exactly like the main page (1220 x 696).
class MasterFxOverlay : public juce::Component, private juce::Timer
{
public:
    MasterFxOverlay(juce::AudioProcessorValueTreeState& state,
                    std::function<float()> peakSource)
        : meter(std::move(peakSource))
    {
        addAndMakeVisible(panel);
        panel.setDarkenedFloor(true);
        panel.addAndMakeVisible(meter);

        panel.onPaint = [this](juce::Graphics& g) { paintPanelDecoration(g); };

        title.setText("MASTER FX CHAIN", juce::dontSendNotification);
        title.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        title.setColour(juce::Label::textColourId, text);
        title.setJustificationType(juce::Justification::centredLeft);
        title.setInterceptsMouseClicks(false, false);
        panel.addAndMakeVisible(title);

        // Chain on/off switches in row A. They mirror the title-bar buttons and
        // stay in sync through the parameter tree.
        auto setupToggle = [this, &state](juce::Button& button,
                                          const juce::String& paramID,
                                          const juce::String& tip)
        {
            button.setTooltip(tip);
            button.setClickingTogglesState(true);

            if (state.getParameter(paramID) == nullptr)
            {
                button.setVisible(false);
                return;
            }

            panel.addAndMakeVisible(button);
            toggleAttachments.push_back(std::make_unique<
                juce::AudioProcessorValueTreeState::ButtonAttachment>(
                    state, paramID, button));
        };

        setupToggle(irToggle, "irEnabled", "Enable early reflections");
        setupToggle(compToggle, "compEnabled", "Enable the master compressor");
        setupToggle(tapeToggle, "tapeEnabled", "Enable the tape stage");
        setupToggle(chainMasterSwitch, "masterFxEnabled",
                    "Enable the whole master FX chain");
        chainMasterSwitch.setCompactBar(true);
        setupToggle(wowSyncToggle, "wowSync", "Tempo-sync the wow rate");
        setupToggle(flutterSyncToggle, "flutterSync",
                    "Tempo-sync the flutter rate");

        // Chain stages read as calmly as the title bar words: regular weight,
        // the underline alone marks "on" (see MacroSixPushButton::setCalmText).
        // The chain sits in one frame (drawn on the panel); the words inside
        // are boxless exactly like ER / COMP / TAPE in the title bar.
        irToggle.setCalmText(true);
        compToggle.setCalmText(true);
        tapeToggle.setCalmText(true);

        irToggle.setDrawsBox(false);
        compToggle.setDrawsBox(false);
        tapeToggle.setDrawsBox(false);

        // Section frames in the main page's TOS style. They are plain
        // decoration behind the controls, with no fill of their own.
        // The chain frame has no title: it mirrors the master FX box on the
        // main page, which is only an outline around the bar and stage words.
        setupFrame(chainFrame, "");
        setupFrame(frameEr, "EARLY REFLECTIONS IR");
        setupFrame(frameComp, "COMP");
        setupFrame(frameTape, "TAPE");

        setupCaption(irLabel, "IR");
        setupCaption(ipsCaption, "IPS SPEED");

        // The compressor frame carries its own MID / SIDE sub-captions.
        setupCaption(compMidCaption, "MID");
        setupCaption(compSideCaption, "SIDE");

        setupCaption(wowCaption, "WOW");
        setupCaption(flutterCaption, "FLUTTER");

        irLabel.setJustificationType(juce::Justification::centredLeft);
        ipsCaption.setJustificationType(juce::Justification::centred);

        // IR selection: one entry for now, deliberately not a parameter (the
        // dropdown is a placeholder for a later IR list).
        irBox.setColour(juce::ComboBox::backgroundColourId, control);
        irBox.setColour(juce::ComboBox::textColourId, text);
        irBox.setColour(juce::ComboBox::outlineColourId, outline);
        irBox.setColour(juce::ComboBox::arrowColourId, accent);
        irBox.setLookAndFeel(&squareLookAndFeel());
        irBox.addItem("Studio B Close", 1);
        irBox.setSelectedId(1, juce::dontSendNotification);
        setComboTextFont(irBox, 13.0f);
        irBox.onChange = [] { /* reserved for IR selection */ };
        panel.addAndMakeVisible(irBox);

        irPreDelay = addKnob(state, "irPreDelay", "Pre Delay");
        irLowCut = addKnob(state, "irLowCut", "Low Cut");
        irMix = addKnob(state, "irMix", "Mix");
        ampVolume = addKnob(state, "ampVolume", "Amp Volume");
        masterVolume = addKnob(state, "gain", "Master Volume");

        compThrMid = addKnob(state, "compThrMid", "Mid Thresh");
        compRatioMid = addKnob(state, "compRatioMid", "Mid Ratio");
        compAttackMid = addKnob(state, "compAttackMid", "Mid Attack");
        compReleaseMid = addKnob(state, "compReleaseMid", "Mid Release");

        compThrSide = addKnob(state, "compThrSide", "Side Thresh");
        compRatioSide = addKnob(state, "compRatioSide", "Side Ratio");
        compAttackSide = addKnob(state, "compAttackSide", "Side Attack");
        compReleaseSide = addKnob(state, "compReleaseSide", "Side Release");

        compMakeupMid = addKnob(state, "compMakeupMid", "Mid Makeup");
        compMakeupSide = addKnob(state, "compMakeupSide", "Side Makeup");

        tapeDrive = addKnob(state, "tapeDrive", "Drive");
        tapeSaturation = addKnob(state, "tapeSaturation", "Saturation");
        tapeBias = addKnob(state, "tapeBias", "Bias");
        tapeInGain = addKnob(state, "tapeInGain", "Input");
        tapeOutGain = addKnob(state, "tapeOutGain", "Output");

        wowDepth = addKnob(state, "wowDepth", "Wow Depth");
        wowRate = addKnob(state, "wowRate", "Wow Rate");
        wowDivision = addKnob(state, "wowDivision", "Wow Rate");
        wowVariance = addKnob(state, "wowVariance", "Variance");
        wowDrift = addKnob(state, "wowDrift", "Drift");
        flutterDepth = addKnob(state, "flutterDepth", "Flutter Depth");
        flutterRate = addKnob(state, "flutterRate", "Flutter Rate");
        flutterDivision = addKnob(state, "flutterDivision", "Flutter Rate");

        const juce::StringArray divisionLabels{
            "128/1", "64/1", "32/1", "16/1", "8/1", "4/1", "2/1", "1/1",
            "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"};

        if (wowDivision != nullptr)
            wowDivision->setValueLabels(divisionLabels);

        if (flutterDivision != nullptr)
            flutterDivision->setValueLabels(divisionLabels);

        // Subtle grey-body highlights (see SquareLookAndFeel::drawRotarySlider).
        for (auto* knob : { ampVolume, masterVolume, irMix, compMakeupMid,
                            compMakeupSide, tapeInGain, tapeOutGain, wowDepth,
                            flutterDepth })
            if (knob != nullptr)
                knob->setHighlighted(true);

        setupIpsSpeed(state);

        closeButton.setButtonText("Close");
        closeButton.setClickingTogglesState(false);
        closeButton.setTooltip("Close the master FX panel");
        closeButton.setColour(juce::TextButton::buttonColourId, control);
        closeButton.setColour(juce::TextButton::buttonOnColourId, accent);
        closeButton.setColour(juce::TextButton::textColourOffId, text);
        closeButton.setColour(juce::TextButton::textColourOnId, background);
        closeButton.setLookAndFeel(&squareLookAndFeel());
        panel.addAndMakeVisible(closeButton);
        closeButton.onClick = [this]
        {
            if (onClose != nullptr)
                onClose();
        };

        // Grey the chain box out while master FX is bypassed, like the wash on
        // the main page. Seeded from the current toggle state so a preset that
        // loads with the chain off starts washed.
        panel.addAndMakeVisible(chainDim);
        lastMasterFxOn = chainMasterSwitch.getToggleState();
        chainDim.setVisible(!lastMasterFxOn);

        // Keep the rate/division knob swap in sync with the sync toggles
        // (also covers automation/preset loads via the button state).
        // Seed the cached state from the actual toggle state so the initial
        // visibility is correct even when a preset loads with sync already on.
        lastWowSync = wowSyncToggle.getToggleState();
        lastFlutterSync = flutterSyncToggle.getToggleState();
        startTimerHz(30);
        updateSyncVisibility();
    }

    std::function<void()> onClose;

    // Matches the settings overlay's "show values while dragging" switch.
    void setValuesEnabled(bool shouldShow)
    {
        for (auto& knob : knobs)
            if (knob != nullptr)
                knob->setValuesEnabled(shouldShow);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.6f));
    }

    void resized() override
    {
        constexpr int virtWidth = 920;
        constexpr int virtHeight = 590;
        constexpr int pad = 24;

        // Same scale factor as the main page (1220 x 696), so the overlay
        // grows and shrinks exactly with the editor content.
        const float scale = juce::jmin((float)getWidth() / 1220.0f,
                                       (float)getHeight() / 696.0f);
        const int ox = juce::roundToInt(
            ((float)getWidth() - (float)virtWidth * scale) * 0.5f);
        const int oy = juce::roundToInt(
            ((float)getHeight() - (float)virtHeight * scale) * 0.5f);

        panel.setBounds(ox, oy, virtWidth, virtHeight);
        panel.setTransform(juce::AffineTransform::scale(scale));
        visiblePanelBounds = { ox, oy,
                               juce::roundToInt((float)virtWidth * scale),
                               juce::roundToInt((float)virtHeight * scale) };

        // Body-local column grid: 9 columns in 3 groups, 20 px group gaps.
        auto colX = [](int index)
        {
            return index * 92 + (index >= 3 ? 20 : 0) + (index >= 6 ? 20 : 0);
        };

        auto cell = [colX, pad](int column, int rowY)
        {
            return juce::Rectangle<int>(pad + colX(column), pad + rowY, 92, 54);
        };

        auto placeKnob = [&cell](MacroSixKnob* knob, int column, int rowY)
        {
            if (knob != nullptr)
                knob->setBounds(cell(column, rowY));
        };

        // Title.
        title.setBounds(pad, pad, 420, 24);

        // Row A: signal flow. The chain sits in one box, exactly like the
        // master FX group on the main page, directly between the two volume
        // knobs. No direction triangles — the panel paints small chevrons
        // between the stage words instead.
        placeKnob(ampVolume, 0, 36);
        chainFrame.setBounds(pad + 126, pad + 40, 320, 32);
        chainDim.setBounds(pad + 126, pad + 40, 320, 32);
        chainDim.toFront(false);
        chainMasterSwitch.setBounds(pad + 152, pad + 44, 6, 24);
        irToggle.setBounds(pad + 168, pad + 44, 40, 24);
        compToggle.setBounds(pad + 247, pad + 44, 70, 24);
        tapeToggle.setBounds(pad + 358, pad + 44, 62, 24);
        meter.setBounds(pad + 580, pad + 42, 14, 28);
        placeKnob(masterVolume, 5, 36);

        // Row B: ER / comp mid / comp side, inside the two upper frames.
        frameEr.setBounds(pad, pad + 114, 276, 174);
        frameComp.setBounds(pad + 296, pad + 114, 572, 174);
        frameTape.setBounds(pad, pad + 312, 572, 188);

        compMidCaption.setBounds(pad + 306, pad + 138, 276, 14);
        compSideCaption.setBounds(pad + 602, pad + 138, 276, 14);

        placeKnob(irPreDelay, 0, 160);
        placeKnob(irLowCut, 1, 160);
        placeKnob(irMix, 2, 160);
        placeKnob(compThrMid, 3, 160);
        placeKnob(compRatioMid, 4, 160);
        placeKnob(compMakeupMid, 5, 160);
        placeKnob(compThrSide, 6, 160);
        placeKnob(compRatioSide, 7, 160);
        placeKnob(compMakeupSide, 8, 160);

        // Row C: IR dropdown + attack/release.
        irLabel.setBounds(pad + 26, pad + 235, 20, 14);
        irBox.setBounds(pad + 46, pad + 229, 204, 26);
        placeKnob(compAttackMid, 3, 222);
        placeKnob(compReleaseMid, 4, 222);
        placeKnob(compAttackSide, 6, 222);
        placeKnob(compReleaseSide, 7, 222);

        // Row D: tape. No group separation inside the tape section: Drive sits
        // directly on the 92 px grid after Saturation (276 instead of col3's
        // 296), and the IPS box plus Output follow 20 px to the left.
        placeKnob(tapeInGain, 0, 336);
        placeKnob(tapeBias, 1, 336);
        placeKnob(tapeSaturation, 2, 336);
        if (tapeDrive != nullptr)
            tapeDrive->setBounds(pad + 276, pad + 336, 92, 54);
        if (tapeOutGain != nullptr)
            tapeOutGain->setBounds(pad + 460, pad + 336, 92, 54);

        // IPS speed: one box with three segments, separators drawn by the
        // panel between the segments. The box follows the compact tape row.
        ipsOffButton.setBounds(pad + 364, pad + 344, 33, 24);
        ipsFifteenButton.setBounds(pad + 397, pad + 344, 34, 24);
        ipsThirtyButton.setBounds(pad + 431, pad + 344, 33, 24);
        ipsCaption.setBounds(pad + 368, pad + 376, 92, 14);

        // Row E: wow / flutter. Same rule: Drift directly after Variance, and
        // the whole flutter group follows 20 px to the left.
        wowCaption.setBounds(pad + 10, pad + 406, 358, 20);
        flutterCaption.setBounds(pad + 368, pad + 406, 184, 20);
        wowSyncToggle.setBounds(pad + 114, pad + 406, 48, 20);
        flutterSyncToggle.setBounds(pad + 482, pad + 406, 48, 20);

        placeKnob(wowDepth, 0, 434);
        placeKnob(wowRate, 1, 434);
        placeKnob(wowDivision, 1, 434);       // same cell as wowRate
        placeKnob(wowVariance, 2, 434);
        if (wowDrift != nullptr)
            wowDrift->setBounds(pad + 276, pad + 434, 92, 54);
        if (flutterDepth != nullptr)
            flutterDepth->setBounds(pad + 368, pad + 434, 92, 54);
        if (flutterRate != nullptr)
            flutterRate->setBounds(pad + 460, pad + 434, 92, 54);
        if (flutterDivision != nullptr)
            flutterDivision->setBounds(pad + 460, pad + 434, 92, 54);

        closeButton.setBounds(pad + 772, pad + 514, 100, 28);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!visiblePanelBounds.contains(e.getPosition()) && onClose != nullptr)
            onClose();
    }

private:
    // Painted on the panel layer: the small chain chevrons and the single IPS
    // speed box with its two separators.
    void paintPanelDecoration(juce::Graphics& g)
    {
        constexpr int pad = 24;

        // The complete signal-flow row sits on its own card, like the three
        // section cards below it. Body-local (0,30) to (604,96): 6 px above the
        // knob circles, 6 px below the caption cells, 10 px right of the meter.
        g.setColour(background);
        g.fillRect(pad, pad + 30, 604, 66);
        g.setColour(outline);
        g.drawRect(pad, pad + 30, 604, 66, 1);

        // The section cards keep the normal page tone; the panel around them
        // is slightly darker (PolyOverlayPanel::setDarkenedFloor), so the
        // framed sections read as raised panels.
        g.setColour(background);
        g.fillRect(pad, pad + 114, 276, 174);
        g.fillRect(pad + 296, pad + 114, 572, 174);
        g.fillRect(pad, pad + 312, 572, 188);

        // Chain direction chevrons between ER/COMP and COMP/TAPE, centred in
        // the 32 px chain box at y=40. Same proportions as the title bar's
        // painted chevrons (FxChainArrow).
        auto drawChevron = [&g](float bodyX)
        {
            constexpr float halfHeight = 5.0f;
            constexpr float halfWidth = 3.0f;
            const float centreY = (float)(pad + 40 + 16);

            juce::Path chevron;
            chevron.startNewSubPath(bodyX - halfWidth, centreY - halfHeight);
            chevron.lineTo(bodyX + halfWidth, centreY);
            chevron.lineTo(bodyX - halfWidth, centreY + halfHeight);

            g.setColour(text);
            g.strokePath(chevron, juce::PathStrokeType(
                                       1.6f, juce::PathStrokeType::curved,
                                       juce::PathStrokeType::rounded));
        };

        drawChevron((float)(pad + 225.5));
        drawChevron((float)(pad + 337.5));

        if (ipsAvailable)
        {
            const juce::Rectangle<int> box(pad + 364, pad + 344, 100, 24);
            g.setColour(background);
            g.fillRect(box);
            g.setColour(outline);
            g.drawRect(box, 1);
            g.drawVerticalLine(pad + 397, (float)(pad + 344),
                               (float)(pad + 368));
            g.drawVerticalLine(pad + 431, (float)(pad + 344),
                               (float)(pad + 368));
        }
    }

    void timerCallback() override
    {
        const bool wowSync = wowSyncToggle.getToggleState();
        const bool flutterSync = flutterSyncToggle.getToggleState();

        if (wowSync != lastWowSync || flutterSync != lastFlutterSync)
        {
            lastWowSync = wowSync;
            lastFlutterSync = flutterSync;
            updateSyncVisibility();
        }

        // Covers clicks, automation and preset loads alike.
        const bool masterFxOn = chainMasterSwitch.getToggleState();

        if (masterFxOn != lastMasterFxOn)
        {
            lastMasterFxOn = masterFxOn;
            chainDim.setVisible(!masterFxOn);
        }
    }

    void updateSyncVisibility()
    {
        if (wowRate != nullptr) wowRate->setVisible(!lastWowSync);
        if (wowDivision != nullptr) wowDivision->setVisible(lastWowSync);
        if (flutterRate != nullptr) flutterRate->setVisible(!lastFlutterSync);
        if (flutterDivision != nullptr) flutterDivision->setVisible(lastFlutterSync);
    }

    // IPS speed as a three-segment radio group bound to tapeSpeed. The
    // parameter order is 0 = Off, 1 = 30 IPS, 2 = 15 IPS; display order is
    // OFF / 15 / 30, so the display index maps to {0, 2, 1}.
    void setupIpsSpeed(juce::AudioProcessorValueTreeState& state)
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(
            state.getParameter("tapeSpeed"));

        if (ranged == nullptr)
        {
            ipsAvailable = false;
            ipsOffButton.setVisible(false);
            ipsFifteenButton.setVisible(false);
            ipsThirtyButton.setVisible(false);
            return;
        }

        ipsAvailable = true;

        ipsOffButton.setTooltip("Tape speed off");
        ipsFifteenButton.setTooltip("15 IPS tape speed");
        ipsThirtyButton.setTooltip("30 IPS tape speed");

        auto setupSegment = [this](MacroSixPushButton& button, int displayIndex)
        {
            button.setDrawsBox(false);
            button.setClickingTogglesState(false);
            panel.addAndMakeVisible(button);

            button.onClick = [this, displayIndex]
            {
                if (tapeSpeedAttachment == nullptr)
                    return;

                // Display order OFF / 15 / 30 maps to tapeSpeed 0 / 2 / 1.
                const int paramIndex = displayIndex == 1
                                           ? 2
                                           : (displayIndex == 2 ? 1 : 0);
                tapeSpeedAttachment->setValueAsCompleteGesture(
                    (float)paramIndex);
            };
        };

        setupSegment(ipsOffButton, 0);
        setupSegment(ipsFifteenButton, 1);
        setupSegment(ipsThirtyButton, 2);

        tapeSpeedAttachment = std::make_unique<juce::ParameterAttachment>(
            *ranged,
            [this](float value)
            {
                // ParameterAttachment delivers the denormalised choice index.
                const int paramIndex =
                    juce::jlimit(0, 2, juce::roundToInt(value));
                const int displayIndex = paramIndex == 1
                                             ? 2
                                             : (paramIndex == 2 ? 1 : 0);

                ipsOffButton.setToggleState(displayIndex == 0,
                                            juce::dontSendNotification);
                ipsFifteenButton.setToggleState(displayIndex == 1,
                                                juce::dontSendNotification);
                ipsThirtyButton.setToggleState(displayIndex == 2,
                                               juce::dontSendNotification);
            },
            state.undoManager);

        tapeSpeedAttachment->sendInitialUpdate();
    }

    MacroSixKnob* addKnob(juce::AudioProcessorValueTreeState& state,
                          const juce::String& paramID,
                          const juce::String& labelText)
    {
        if (state.getParameter(paramID) == nullptr)
            return nullptr;

        auto knob = std::make_unique<MacroSixKnob>(
            state, paramID, labelText, MacroSixKnobStyle::Rotary);
        panel.addAndMakeVisible(*knob);
        knobs.push_back(std::move(knob));
        return knobs.back().get();
    }

    void setupCaption(juce::Label& label, const juce::String& captionText)
    {
        label.setText(captionText, juce::dontSendNotification);
        styleCaptionLabel(label);
        // Captions span the full section width and may sit above a SYNC box;
        // they must never take the click away from the control beneath.
        label.setInterceptsMouseClicks(false, false);
        panel.addAndMakeVisible(label);
    }

    // Section frame in the main page's TOS style (1 px outline, accent title
    // with a hairline). Purely decorative, so it sits behind the controls.
    void setupFrame(MacroSixSectionFrame& frame, const juce::String& frameTitle)
    {
        frame.setTitle(frameTitle);
        panel.addAndMakeVisible(frame);
        frame.toBack();
    }

    PolyOverlayPanel panel;
    PolyLevelMeter meter;

    juce::Label title;
    MacroSixSectionFrame chainFrame;
    ChainDimWash chainDim;
    MacroSixSectionFrame frameEr;
    MacroSixSectionFrame frameComp;
    MacroSixSectionFrame frameTape;
    juce::Label compMidCaption;
    juce::Label compSideCaption;
    juce::Label wowCaption;
    juce::Label flutterCaption;
    juce::Label irLabel;
    juce::Label ipsCaption;
    juce::ComboBox irBox;

    std::vector<std::unique_ptr<MacroSixKnob>> knobs;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>>
        toggleAttachments;

    MacroSixPushButton irToggle{ "ER" };
    MacroSixPushButton compToggle{ "COMP" };
    MacroSixPushButton tapeToggle{ "TAPE" };
    ModSlotSwitch chainMasterSwitch;
    MacroSixPushButton wowSyncToggle{ "SYNC" };
    MacroSixPushButton flutterSyncToggle{ "SYNC" };

    MacroSixPushButton ipsOffButton{ "OFF" };
    MacroSixPushButton ipsFifteenButton{ "15" };
    MacroSixPushButton ipsThirtyButton{ "30" };
    std::unique_ptr<juce::ParameterAttachment> tapeSpeedAttachment;
    bool ipsAvailable = false;

    MacroSixKnob* irPreDelay = nullptr;
    MacroSixKnob* irLowCut = nullptr;
    MacroSixKnob* irMix = nullptr;
    MacroSixKnob* ampVolume = nullptr;
    MacroSixKnob* masterVolume = nullptr;
    MacroSixKnob* compThrMid = nullptr;
    MacroSixKnob* compRatioMid = nullptr;
    MacroSixKnob* compAttackMid = nullptr;
    MacroSixKnob* compReleaseMid = nullptr;
    MacroSixKnob* compThrSide = nullptr;
    MacroSixKnob* compRatioSide = nullptr;
    MacroSixKnob* compAttackSide = nullptr;
    MacroSixKnob* compReleaseSide = nullptr;
    MacroSixKnob* compMakeupMid = nullptr;
    MacroSixKnob* compMakeupSide = nullptr;
    MacroSixKnob* tapeDrive = nullptr;
    MacroSixKnob* tapeSaturation = nullptr;
    MacroSixKnob* tapeBias = nullptr;
    MacroSixKnob* tapeInGain = nullptr;
    MacroSixKnob* tapeOutGain = nullptr;
    MacroSixKnob* wowDepth = nullptr;
    MacroSixKnob* wowRate = nullptr;
    MacroSixKnob* wowDivision = nullptr;
    MacroSixKnob* wowVariance = nullptr;
    MacroSixKnob* wowDrift = nullptr;
    MacroSixKnob* flutterDepth = nullptr;
    MacroSixKnob* flutterRate = nullptr;
    MacroSixKnob* flutterDivision = nullptr;

    bool lastWowSync = false;
    bool lastFlutterSync = false;
    bool lastMasterFxOn = true;
    juce::Rectangle<int> visiblePanelBounds;

    FlashTextButton closeButton;
};

} // namespace polyui
