#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

#include "../UiTheme.h"

namespace polyui
{
using namespace polytheme;

enum class MacroSixKnobStyle
{
    Horizontal,
    Vertical,
    Rotary
};

inline void styleCaptionLabel(juce::Label& label)
{
    label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    label.setColour(juce::Label::textColourId, accent);
    label.getProperties().set("polyCaption", true);
}

// JUCE keeps the combo's text label private; this sets its font so long item
// names fit instead of being cut off with an ellipsis.
inline void setComboTextFont(juce::ComboBox& box, float height)
{
    for (auto* child : box.getChildren())
        if (auto* label = dynamic_cast<juce::Label*>(child))
            label->setFont(juce::Font(juce::FontOptions(height)));
}

// ComboBox whose popup can be replaced by a custom menu. The preset list uses
// this to show folders as submenus instead of one flat list.
class PresetComboBox : public juce::ComboBox
{
public:
    std::function<void()> onShowPopup;

    void showPopup() override
    {
        if (onShowPopup != nullptr)
        {
            onShowPopup();
            return;
        }

        juce::ComboBox::showPopup();
    }
};

// TOS-style section frame: 1px outline, title at the top left and a hairline
// running from the title to the right edge.
class MacroSixSectionFrame : public juce::Component
{
public:
    explicit MacroSixSectionFrame(const juce::String& titleText = {})
    {
        setInterceptsMouseClicks(false, false);
        setTitle(titleText);
    }

    void setTitle(const juce::String& text)
    {
        title = text;
        repaint();
    }

    // Stops the title rule before a right-aligned title accessory.
    void setTitleLineRightInset(int inset)
    {
        titleLineRightInset = inset;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        // Draw on the integer bounds like the normal buttons: a float-aligned
        // 1 px stroke gets antialiased across two pixels and reads as a
        // noticeably thicker line, especially when the UI is scaled.
        g.setColour(outline);
        g.drawRect(getLocalBounds(), 1);

        if (title.isEmpty())
            return;

        const juce::Font titleFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.setFont(titleFont);
        g.setColour(accent);

        constexpr int titleInset = 10;
        constexpr int titleTop = 6;

        g.drawText(title, titleInset, titleTop, getWidth() - titleInset * 2, 13,
                   juce::Justification::centredLeft, false);

        const float textWidth =
            juce::GlyphArrangement::getStringWidth(titleFont, title);
        const float lineStart = (float)titleInset + textWidth + 8.0f;
        const float lineEnd =
            (float)getWidth() - (float)titleInset - (float)titleLineRightInset;

        if (lineEnd > lineStart)
        {
            g.setColour(outline);
            g.drawHorizontalLine(titleTop + 6,
                                 lineStart, lineEnd);
        }
    }

private:
    juce::String title;
    int titleLineRightInset = 0;
};

class MacroSixKnob : public juce::Component
{
public:
    MacroSixKnob(juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                 const juce::String& labelText,
                 MacroSixKnobStyle style = MacroSixKnobStyle::Horizontal)
        : style(style)
    {
        titleText = labelText.toUpperCase();
        label.setText(titleText, juce::dontSendNotification);
        label.setJustificationType(style == MacroSixKnobStyle::Vertical
                                       || style == MacroSixKnobStyle::Rotary
                                           ? juce::Justification::centred
                                           : juce::Justification::centredLeft);
        styleCaptionLabel(label);
        label.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(label);

        valueLabel.setJustificationType(juce::Justification::centred);
        valueLabel.setColour(juce::Label::textColourId, text);
        valueLabel.setFont(juce::Font(juce::FontOptions(13.0f)));
        valueLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(valueLabel);

        if (style == MacroSixKnobStyle::Vertical)
        {
            slider.setSliderStyle(juce::Slider::LinearVertical);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 48, 16);
        }
        else if (style == MacroSixKnobStyle::Rotary)
        {
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 18);
            slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f,
                                       juce::MathConstants<float>::pi * 2.8f,
                                       true);
        }
        else
        {
            slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 18);
        }

        slider.setColour(juce::Slider::backgroundColourId, outline);
        slider.setColour(juce::Slider::trackColourId, accent.withAlpha(0.35f));
        slider.setColour(juce::Slider::thumbColourId, accent);
        slider.setColour(juce::Slider::textBoxTextColourId, text);
        slider.setColour(juce::Slider::textBoxOutlineColourId,
                         juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxBackgroundColourId,
                         juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxHighlightColourId,
                         accent.withAlpha(0.25f));
        slider.setLookAndFeel(&squareLookAndFeel());

        int decimals = 2;
        double centreValue = 0.0;

        if (auto* p = state.getParameter(paramID))
        {
            const auto range = p->getNormalisableRange();
            slider.setRange(range.start, range.end, range.interval);

            // The noise range is symmetric-skewed so small amounts around
            // zero get a much larger part of the travel.
            if (paramID == "noise")
                slider.setSkewFactor(range.skew, range.symmetricSkew);

            decimals = range.interval >= 1.0f ? 0 : (range.end >= 1000.0f ? 1 : 3);

            if (paramID == "gain")
            {
                decimals = 1;
                slider.setValueSuffix(" dB");
                slider.setShowZeroMarkerOnly(true);
            }
            else if (paramID.startsWith("compMakeup"))
            {
                // Makeup gains are dB values like the master gain.
                decimals = 1;
                slider.setValueSuffix(" dB");
            }
            else if (paramID == "tapeInGain" || paramID == "tapeOutGain")
            {
                // Tape input/output gains are dB values as well. The tape
                // output's neutral point is +15 dB (the stage compensates its
                // own level loss there), so the control ranges 20 dB around it.
                decimals = 1;
                slider.setValueSuffix(" dB");

                if (paramID == "tapeOutGain")
                {
                    // Display is relative to the +15 dB null: the centre shows
                    // 0 dB, the ends read -20 / +20 dB.
                    centreValue = 15.0;
                    slider.setDisplayOffset(-15.0);
                }
            }

            // Envelope times and sustain are shown on a 0..100 scale.
            const bool isAdsrParam =
                paramID.startsWith("filter") || paramID.startsWith("amp")
                || paramID.startsWith("aux");

            if (isAdsrParam && (paramID.endsWith("Attack")
                                || paramID.endsWith("Decay")
                                || paramID.endsWith("Release")))
            {
                slider.setNormalisedDisplay(true);
                decimals = 0;
            }
            else if (isAdsrParam && paramID.endsWith("Sustain"))
            {
                slider.setNormalisedDisplay(true);
                slider.setPercentDecimals(0);
                decimals = 0;
            }
            else if (paramID == "cutoff" || paramID == "resonance"
                     || paramID == "spread")
            {
                slider.setNormalisedDisplay(true);
                slider.setPercentDecimals(paramID == "cutoff" ? 2 : 1);
                decimals = 0;
            }
            else if (paramID == "filterEnvAmount" || paramID == "velocityToCutoff"
                     || paramID == "keytrack" || paramID == "pan")
            {
                slider.setDisplayScale(100.0);
                decimals = 0;
                slider.setShowZeroCentre(true);
            }
            else if (paramID == "velocityToAmp")
            {
                slider.setDisplayScale(100.0);
                decimals = 0;
            }
            else if (paramID == "tuning")
            {
                // Stored as octaves, displayed as semitones (-24..+24).
                slider.setDisplayScale(12.0);
                decimals = 0;
                slider.setShowZeroCentre(true);
            }
            else if (paramID == "lfoRate" || paramID == "lfo2Rate")
            {
                // Fine drag in 0.01 Hz steps; the text formatter shows Hz.
                decimals = 2;
            }
            else if (paramID == "ampVolume")
            {
                // Fine drag follows the perceived gain, not the linear value.
                slider.setNormalisedDisplay(true);
            }
            else if (paramID == "detune")
            {
                // Detune is stored in 0.1-cent steps; one decimal is enough.
                decimals = 1;
            }
            else if (paramID == "irPreDelay")
            {
                // Stored in milliseconds; one decimal is plenty.
                decimals = 1;
                slider.setValueSuffix(" ms");
            }
            else if (paramID == "irLowCut")
            {
                decimals = 0;
                slider.setValueSuffix(" Hz");
            }
            else if (paramID == "irMix")
            {
                decimals = 0;
                slider.setValueSuffix(" %");
            }
            else if (paramID == "tapeBias" || paramID == "tapeSaturation"
                     || paramID == "tapeDrive" || paramID == "wowRate"
                     || paramID == "flutterRate")
            {
                decimals = 2;
            }
            else if (paramID.startsWith("compThr")
                     || paramID.startsWith("compOutput")
                     || paramID.startsWith("compRatio")
                     || paramID == "fxIrLevel"
                     || paramID == "tapeAmount")
            {
                decimals = 1;
            }
            else if (paramID == "lfoDelay" || paramID == "lfoFade"
                     || paramID == "lfoFadeOut" || paramID == "lfo2Delay"
                     || paramID == "lfo2Fade" || paramID == "lfo2FadeOut"
                     || paramID == "glideTime")
            {
                // Stored in seconds, displayed as milliseconds.
                slider.setDisplayScale(1000.0);
                slider.setValueSuffix(" ms");
                decimals = 0;
            }
            else if (paramID.startsWith("compAttack")
                     || paramID.startsWith("compRelease")
                     || paramID == "compLink"
                     || paramID == "compMix"
                     || paramID == "fxIrMix"
                     || paramID == "tapeMix")
            {
                decimals = 0;
            }

            if (range.start < 0.0f && range.end > 0.0f)
            {
                slider.setDoubleClickReturnValue(true, centreValue);
                slider.setCentreValue(centreValue);

                // Master Volume also marks 0 dB, like the Noise control; the
                // tape output marks its +15 dB neutral point.
                slider.setShowZeroCentre(true);
            }
        }

        addAndMakeVisible(slider);

        centreValueLabel.setJustificationType(juce::Justification::centred);
        centreValueLabel.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        centreValueLabel.setColour(juce::Label::textColourId, text);
        centreValueLabel.setInterceptsMouseClicks(false, false);
        centreValueLabel.setBorderSize(juce::BorderSize<int>(0));
        centreValueLabel.setVisible(false);
        addAndMakeVisible(centreValueLabel);

        slider.setDisplayDecimals(decimals);
        attachment =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                state, paramID, slider);

        // COARSE/FINE are small rotary knobs whose value sits in a 36 px
        // centre readout. Units do not fit there, so the editor shows the
        // number only. The host parameter list keeps the full "st"/"ct" text.
        if (paramID == "tuning")
        {
            slider.textFromValueFunction = [](double value)
            {
                return juce::String(juce::roundToInt(value * 12.0));
            };
        }
        else if (paramID == "fineTuning")
        {
            slider.textFromValueFunction = [](double value)
            {
                return juce::String(juce::roundToInt(value));
            };
        }

        // Tape Bias defaults to 0.5. Pin the double-click target explicitly so
        // a host that cached the old 0.4 default cannot override it.
        if (paramID == "tapeBias")
            slider.setDoubleClickReturnValue(true, 0.5);

        // SliderAttachment resets the double-click value to the parameter
        // default, so enforce the control's centre for bipolar controls after
        // attaching (0 dB normally, +15 dB for the tape output).
        if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
            slider.setDoubleClickReturnValue(true, centreValue);

        slider.onDragStart = [this]
        {
            dragging = true;
            updateLabelText();
        };
        slider.onDragEnd = [this]
        {
            dragging = false;
            updateLabelText();
        };
        slider.onValueChange = [this]
        {
            updateCentreValue();

            if (dragging)
                updateLabelText();
        };

        // Voices and Unison keep their current value visible inside the knob.
        // Coarse and Fine do the same, but only while they are away from 0.
        centreValueWhenNonZero = paramID == "tuning" || paramID == "fineTuning";
        setCentreValueVisible(paramID == "voiceCount" || paramID == "unison"
                              || centreValueWhenNonZero);
        slider.onRightMouse = [this](bool down)
        {
            rightShowing = down;
            updateLabelText();
        };

        // All controls replace their title with the value while dragging;
        // the settings overlay can switch this off globally.
        setValueInLabel(true);
        setLabelBelow(style == MacroSixKnobStyle::Vertical
                      || style == MacroSixKnobStyle::Rotary);
    }

    void setValueLabels(const juce::StringArray& labels)
    {
        slider.setValueLabels(labels);
    }

    void setTextBoxWidth(int width)
    {
        if (valueBelow || valueInLabel
            || slider.getTextBoxPosition() == juce::Slider::NoTextBox)
            return;

        const auto position = slider.getTextBoxPosition();
        slider.setTextBoxStyle(
            position, false, width,
            position == juce::Slider::TextBoxBelow ? 16 : 18);
    }

    // Width the caption needs to sit centred underneath the circle.
    int getCaptionPreferredWidth() const
    {
        return juce::roundToInt(
            juce::GlyphArrangement::getStringWidth(label.getFont(), titleText));
    }

    // Updates the caption (used for model-dependent descriptions).
    void setTitleText(const juce::String& newTitle)
    {
        titleText = newTitle;
        updateLabelText();
    }

    // Hides the caption but keeps the control usable; the freed space goes to
    // the slider.
    void setLabelVisible(bool shouldBeVisible)
    {
        showLabel = shouldBeVisible;
        label.setVisible(shouldBeVisible);
        resized();
    }

    // Called with the formatted value while dragging and with an empty string
    // when the drag ends.
    std::function<void(const juce::String&)> onDragText;

    // Aligns the knob circle inside its component (labels keep the full width).
    enum class RotaryAlign { Centre, Left, Right };

    void setRotaryAlign(RotaryAlign alignment)
    {
        rotaryAlign = alignment;
        resized();
    }

    // Caption alignment for the row edge knobs.
    void setCaptionJustification(juce::Justification justification)
    {
        captionJustification = justification;
        resized();
    }

    // Places the caption underneath the control instead of above it.
    void setLabelBelow(bool shouldBeBelow)
    {
        labelBelow = shouldBeBelow;

        if (shouldBeBelow)
            label.setJustificationType(captionJustification);
        else
            label.setJustificationType(style == MacroSixKnobStyle::Vertical
                                           || style == MacroSixKnobStyle::Rotary
                                               ? juce::Justification::centred
                                               : juce::Justification::centredLeft);

        resized();
    }

    // While the control is being dragged its caption is replaced by the
    // current value; the caption returns as soon as the drag ends.
    void setValueInLabel(bool shouldUse)
    {
        valueInLabel = shouldUse;

        if (valueInLabel)
        {
            slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        }
        else
        {
            if (style == MacroSixKnobStyle::Vertical)
                slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 48, 16);
            else if (style == MacroSixKnobStyle::Rotary)
                slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 18);
            else
                slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 18);
        }

        updateLabelText();
    }

    void setValuesEnabled(bool shouldShow)
    {
        valuesEnabled = shouldShow;
        updateLabelText();
    }

    // Subtle grey fill for the knob body (a per-control highlight, not a
    // theme role). Drawn by SquareLookAndFeel::drawRotarySlider.
    void setHighlighted(bool shouldHighlight)
    {
        slider.getProperties().set("polyKnobHighlight", shouldHighlight);
        slider.repaint();
    }

    // Shows the current value permanently inside a rotary knob.
    void setCentreValueVisible(bool shouldShow)
    {
        centreValueVisible = shouldShow;
        slider.getProperties().set("polyCentreValue", shouldShow);
        centreValueLabel.setVisible(shouldShow);
        updateCentreValue();
        resized();
    }

    // Dim the centre value, e.g. when Unison is limited by the voice count.
    void setCentreValueDimmed(bool shouldDim)
    {
        if (centreValueDimmed == shouldDim)
            return;

        centreValueDimmed = shouldDim;
        centreValueLabel.getProperties().set("polyCentreDimmed", shouldDim);
        centreValueLabel.setColour(juce::Label::textColourId,
                                   shouldDim ? dimText.brighter(0.5f) : text);
    }

    // Horizontal/vertical sliders: no permanent value box, instead the value
    // appears centred underneath while dragging.
    void setValueBelow(bool shouldShow)
    {
        valueBelow = shouldShow;

        if (valueBelow)
        {
            slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        }
        else
        {
            if (style == MacroSixKnobStyle::Vertical)
                slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 48, 16);
            else if (style == MacroSixKnobStyle::Rotary)
                slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 18);
            else
                slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 18);
        }

        resized();
        updateLabelText();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        juce::Rectangle<int> labelArea;
        juce::Rectangle<int> valueArea;

        if (showLabel)
            labelArea = labelBelow ? r.removeFromBottom(14)
                                   : r.removeFromTop(14);

        if (valueBelow)
            valueArea = r.removeFromBottom(16);

        if (style == MacroSixKnobStyle::Vertical)
        {
            slider.setBounds(r.reduced(4, 5));
        }
        else if (style == MacroSixKnobStyle::Rotary)
        {
            const int diameter = juce::jmin(r.getWidth(), r.getHeight());
            auto area = r;

            if (rotaryAlign == RotaryAlign::Left)
                area = r.withWidth(juce::jmax(1, diameter));
            else if (rotaryAlign == RotaryAlign::Right)
                area = r.withLeft(r.getRight() - juce::jmax(1, diameter));

            slider.setBounds(area.reduced(2, 0));

            // The caption belongs to its circle. At the row edges it starts at
            // the circle and grows inward, so it never leaves the content area.
            if (showLabel)
            {
                if (rotaryAlign == RotaryAlign::Left)
                {
                    labelArea.setLeft(area.getX());
                    label.setJustificationType(juce::Justification::centredLeft);
                }
                else if (rotaryAlign == RotaryAlign::Right)
                {
                    labelArea.setRight(area.getRight());
                    label.setJustificationType(juce::Justification::centredRight);
                }
                else
                {
                    label.setJustificationType(captionJustification);
                }
            }
        }
        else
        {
            r.reduce(2, 4);
            slider.setBounds(r.removeFromTop(30));
        }

        if (centreValueVisible)
        {
            auto valueBounds = slider.getBounds().withSizeKeepingCentre(36, 16);
            valueBounds.translate(0, -1);
            centreValueLabel.setBounds(valueBounds);
        }

        label.setBounds(labelArea);
        valueLabel.setBounds(valueArea);
    }

private:
    void updateCentreValue()
    {
        if (! centreValueVisible)
            return;

        const double value = slider.getValue();
        centreValueLabel.setVisible(centreValueVisible
                                    && (! centreValueWhenNonZero
                                        || std::abs(value) > 1.0e-9));
        centreValueLabel.setText(slider.getTextFromValue(value),
                                 juce::dontSendNotification);
    }

    void updateLabelText()
    {
        const auto valueText = slider.getTextFromValue(slider.getValue());
        const bool shiftDown =
            juce::ModifierKeys::getCurrentModifiers().isShiftDown();
        const bool showValue =
            valueInLabel && !centreValueVisible
            && ((dragging && (valuesEnabled || shiftDown)) || rightShowing);

        if (valueBelow)
            valueLabel.setText((dragging && (valuesEnabled || shiftDown))
                                   || rightShowing
                               ? valueText
                               : juce::String(),
                               juce::dontSendNotification);

        if (showValue)
        {
            label.setText(valueText, juce::dontSendNotification);

            if (onDragText != nullptr)
                onDragText(valueText);
        }
        else
        {
            label.setText(titleText, juce::dontSendNotification);

            if (onDragText != nullptr)
                onDragText({});
        }
    }

    juce::Label label;
    juce::Label valueLabel;
    juce::Label centreValueLabel;
    MacroSixSlider slider;
    MacroSixKnobStyle style;
    juce::String titleText;
    bool labelBelow = false;
    bool valueInLabel = false;
    bool valueBelow = false;
    bool valuesEnabled = true;
    bool dragging = false;
    bool rightShowing = false;
    bool showLabel = true;
    bool centreValueVisible = false;
    bool centreValueDimmed = false;
    bool centreValueWhenNonZero = false;
    RotaryAlign rotaryAlign = RotaryAlign::Centre;
    juce::Justification captionJustification = juce::Justification::centred;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class ModelComboBox : public juce::ComboBox
{
public:
    using ModelItemFactory =
        std::function<std::unique_ptr<juce::PopupMenu::CustomComponent>(int index,
                                                                       float scale)>;

    void showPopup() override
    {
        if (!useModelDescriptions || modelItemFactory == nullptr)
        {
            juce::ComboBox::showPopup();
            return;
        }

        juce::PopupMenu menu;
        menu.setLookAndFeel(&squareLookAndFeel());
        const float scale = juce::jmax(1.0f, popupScale);
        const int count = getNumItems();

        for (int i = 0; i < count; ++i)
        {
            if (auto item = modelItemFactory(i, scale))
            {
                // Same behaviour as the standard combo popups: the selected
                // entry carries a tick on the left.
                item->getProperties().set("ticked", (i + 1) == getSelectedId());
                menu.addCustomItem(i + 1, std::move(item));
            }
            else
                menu.addItem(i + 1, getItemText(i));
        }

        juce::Component::SafePointer<ModelComboBox> safeThis(this);

        auto options = juce::PopupMenu::Options()
                           .withTargetComponent(this)
                           .withMaximumNumColumns(1)
                           .withInitiallySelectedItem(getSelectedId())
                           .withStandardItemHeight(juce::roundToInt(34.0f * scale));

        if (popupMinimumWidth > 0.0f)
            options = options.withMinimumWidth(
                juce::roundToInt(popupMinimumWidth * scale));

        menu.showMenuAsync(
            options,
            [safeThis](int result)
            {
                if (safeThis != nullptr)
                {
                    // The base class sets menuActive before calling showPopup();
                    // reset it here, otherwise the combo cannot be reopened.
                    safeThis->hidePopup();

                    if (result > 0)
                        safeThis->setSelectedId(result, juce::sendNotificationSync);
                }
            });
    }

    void setModelItemFactory(ModelItemFactory factory)
    {
        modelItemFactory = std::move(factory);
    }

    bool useModelDescriptions = false;
    float popupScale = 1.0f;
    float popupMinimumWidth = 0.0f;

private:
    ModelItemFactory modelItemFactory;
};

class MacroSixChoice : public juce::Component
{
public:
    MacroSixChoice(juce::AudioProcessorValueTreeState& stateIn, const juce::String& paramID,
                   const juce::String& labelText)
        : state(stateIn), paramId(paramID)
    {
        label.setText(labelText.toUpperCase(), juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centredLeft);
        styleCaptionLabel(label);
        addAndMakeVisible(label);

        box.setColour(juce::ComboBox::backgroundColourId, control);
        box.setColour(juce::ComboBox::textColourId, text);
        box.setColour(juce::ComboBox::outlineColourId, outline);
        box.setColour(juce::ComboBox::arrowColourId, accent);
        box.setLookAndFeel(&squareLookAndFeel());

        if (auto* choice =
                dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(paramID)))
        {
            choices = choice->choices;
            box.addItemList(choices, 1);
        }

        addAndMakeVisible(box);
        attachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                state, paramID, box);
    }

    // Shows the items alphabetically while keeping the parameter indices. The
    // standard combo attachment works with item indices, so it is replaced by
    // a ParameterAttachment that maps the sorted positions back to the
    // parameter values.
    void setSortedItems(bool shouldSort)
    {
        if (! shouldSort || choices.isEmpty())
            return;

        auto* ranged =
            dynamic_cast<juce::RangedAudioParameter*>(state.getParameter(paramId));

        if (ranged == nullptr)
            return;

        std::vector<int> order((size_t) choices.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [this](int a, int b)
        {
            return choices[a].compareIgnoreCase(choices[b]) < 0;
        });

        displayToParam = order;
        attachment.reset();
        box.clear(juce::dontSendNotification);

        for (int paramIndex : order)
            box.addItem(choices[paramIndex], paramIndex + 1);

        sortedAttachment = std::make_unique<juce::ParameterAttachment>(
            *ranged,
            [this](float newValue)
            {
                const int count = (int) displayToParam.size();

                if (count <= 0)
                    return;

                const int paramIndex =
                    juce::jlimit(0, count - 1, juce::roundToInt(newValue));
                const auto it =
                    std::find(displayToParam.begin(), displayToParam.end(), paramIndex);

                box.setSelectedItemIndex(it == displayToParam.end()
                                             ? 0
                                             : (int)(it - displayToParam.begin()),
                                         juce::dontSendNotification);
            },
            state.undoManager);

        box.onChange = [this, ranged]
        {
            const int itemIndex = box.getSelectedItemIndex();

            if (! juce::isPositiveAndBelow(itemIndex, (int) displayToParam.size()))
                return;

            const int count = (int) displayToParam.size();
            const int paramIndex = displayToParam[(size_t) itemIndex];
            ranged->setValueNotifyingHost(
                (float) paramIndex / (float) juce::jmax(1, count - 1));
        };

        sortedAttachment->sendInitialUpdate();
    }

    void resized() override
    {
        auto r = getLocalBounds();

        if (showLabel)
        {
            if (compact)
                label.setBounds(r.removeFromTop(16));
            else
                label.setBounds(r.removeFromTop(18));
        }

        if (compact)
            box.setBounds(r.removeFromTop(24));
        else
            box.setBounds(r.removeFromTop(28));
    }

    void setPopupScale(float scale) { box.popupScale = scale; }
    void setCompact(bool shouldBeCompact) { compact = shouldBeCompact; }
    void setLabelVisible(bool shouldBeVisible)
    {
        showLabel = shouldBeVisible;
        label.setVisible(shouldBeVisible);
        resized();
    }
    void setModelDescriptions(bool shouldUse) { box.useModelDescriptions = shouldUse; }
    void setModelPopupWidth(float width) { box.popupMinimumWidth = width; }
    void setModelItemFactory(ModelComboBox::ModelItemFactory factory)
    {
        box.setModelItemFactory(std::move(factory));
    }

private:
    juce::AudioProcessorValueTreeState& state;
    juce::Label label;
    ModelComboBox box;
    juce::StringArray choices;
    juce::String paramId;
    std::vector<int> displayToParam;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    std::unique_ptr<juce::ParameterAttachment> sortedAttachment;
    bool compact = false;
    bool showLabel = true;
};

class MacroSixToggle : public juce::Component
{
public:
    MacroSixToggle(juce::AudioProcessorValueTreeState& state,
                   const juce::String& paramID, const juce::String& labelText)
    {
        label.setText(labelText, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centredLeft);
        styleCaptionLabel(label);
        addAndMakeVisible(label);

        setMouseCursor(juce::MouseCursor::PointingHandCursor);

        if (auto* choice =
                dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(paramID)))
        {
            choiceParam = choice;
            numChoices = juce::jmax(2, choice->choices.size());

            attachment = std::make_unique<juce::ParameterAttachment>(
                *choice,
                [this](float value)
                {
                    // ParameterAttachment delivers the denormalised value.
                    currentIndex =
                        juce::jlimit(0, numChoices - 1, juce::roundToInt(value));
                    repaint();
                },
                nullptr);

            attachment->sendInitialUpdate();
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int switchWidth = juce::jmin(
            132, juce::roundToInt((float)r.getWidth() * 0.62f));
        auto switchArea = showLabel ? r.removeFromRight(switchWidth) : r;
        label.setBounds(r.withTrimmedRight(6));
        switchBounds = showLabel
                           ? switchArea.withSizeKeepingCentre(switchArea.getWidth(), 20)
                           : switchArea;
    }

    // Hides the caption and lets the switch use the whole component.
    void setLabelVisible(bool shouldBeVisible)
    {
        showLabel = shouldBeVisible;
        label.setVisible(shouldBeVisible);
        resized();
    }

    void paint(juce::Graphics& g) override
    {
        if (numChoices < 2)
            return;

        auto bounds = switchBounds;
        g.setColour(outline);
        g.drawRect(bounds, 1);

        const bool second = currentIndex > 0;
        const int midX = bounds.getX() + bounds.getWidth() / 2;
        auto left = bounds.withRight(midX).reduced(1, 0);
        auto right = bounds.withLeft(midX + 1).reduced(1, 0);

        g.setColour(outline);
        g.drawVerticalLine(midX, (float)bounds.getY(), (float)bounds.getBottom());

        // Restrained toggle: active side is set in bold and marked with a 2px
        // underline instead of a filled block.
        const auto toggleHeight =
            juce::jmin(13.0f, (float)getHeight() * 0.85f);
        const auto normalFont = juce::Font(juce::FontOptions(toggleHeight));
        const auto boldFont =
            juce::Font(juce::FontOptions(toggleHeight, juce::Font::bold));

        auto drawSide = [&](const juce::String& labelText,
                            juce::Rectangle<int> area, bool active)
        {
            const auto& font = active ? boldFont : normalFont;
            g.setFont(font);
            g.setColour(active ? polytheme::text : dimText);
            g.drawFittedText(labelText, area, juce::Justification::centred, 1, 0.8f);

            if (active)
            {
                const float width =
                    juce::GlyphArrangement::getStringWidth(font, labelText);
                const float centreX = (float)area.getCentreX();
                const float underlineY = (float)area.getBottom() - 5.0f;

                g.fillRect(juce::Rectangle<float>(
                    centreX - width * 0.5f, underlineY, width, 2.0f));
            }
        };

        drawSide(choiceName(0), left, !second);
        drawSide(choiceName(1), right, second);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (attachment == nullptr || choiceParam == nullptr
            || !switchBounds.contains(e.getPosition()))
            return;

        const int next = currentIndex > 0 ? 0 : 1;
        attachment->setValueAsCompleteGesture((float)next);
    }

private:
    juce::String choiceName(int index) const
    {
        if (choiceParam != nullptr && index < choiceParam->choices.size())
            return choiceParam->choices[index];

        return {};
    }

    juce::Label label;
    juce::AudioParameterChoice* choiceParam = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::Rectangle<int> switchBounds;
    int numChoices = 0;
    int currentIndex = 0;
    bool showLabel = true;
};
inline void drawCurveIcon(juce::Graphics& g, juce::Rectangle<float> icon,
                          int shapeIndex, bool ascending,
                          juce::Colour colour = accent)
{
    if (icon.getWidth() < 4.0f || icon.getHeight() < 4.0f)
        return;

    const float left = icon.getX();
    const float right = icon.getRight();
    const float top = icon.getY();
    const float bottom = icon.getBottom();
    const float w = icon.getWidth();
    const float h = icon.getHeight();

    juce::Path path;

    if (shapeIndex == 0)
    {
        // Linear.
        path.startNewSubPath(left, ascending ? bottom : top);
        path.lineTo(right, ascending ? top : bottom);
    }
    else if (ascending)
    {
        path.startNewSubPath(left, bottom);

        if (shapeIndex == 1)
        {
            // Curve up: rises strongly, then levels off.
            path.cubicTo(left, top, left + w * 0.45f, top, right, top);
        }
        else
        {
            // Curve down: stays low, then rises steeply.
            path.cubicTo(left + w * 0.55f, bottom, right, bottom, right, top);
        }
    }
    else
    {
        path.startNewSubPath(left, top);

        if (shapeIndex == 1)
        {
            // Curve up: holds the level, then falls steeply.
            path.cubicTo(left + w * 0.55f, top, right, top, right, bottom);
        }
        else
        {
            // Curve down: falls quickly, then flattens out.
            path.cubicTo(left, top + h * 0.55f, left, bottom, right, bottom);
        }
    }

    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType(
                           1.6f, juce::PathStrokeType::curved,
                           juce::PathStrokeType::rounded));
}

inline void drawPulseIcon(juce::Graphics& g, juce::Rectangle<float> icon,
                          bool rounded, juce::Colour colour = accent)
{
    if (icon.getWidth() < 4.0f || icon.getHeight() < 4.0f)
        return;

    const float left = icon.getX();
    const float right = icon.getRight();
    const float top = icon.getY() + 2.0f;
    const float bottom = icon.getBottom() - 2.0f;
    const float w = right - left;
    const float riseX = left + w * 0.28f;
    const float fallX = right - w * 0.28f;
    const float low = bottom;
    const float high = top;

    juce::Path path;

    if (! rounded)
    {
        path.startNewSubPath(left, low);
        path.lineTo(riseX, low);
        path.lineTo(riseX, high);
        path.lineTo(fallX, high);
        path.lineTo(fallX, low);
        path.lineTo(right, low);
    }
    else
    {
        const float radius = juce::jmin(w * 0.18f, (bottom - top) * 0.35f);

        path.startNewSubPath(left, low);
        path.lineTo(riseX - radius, low);
        path.quadraticTo(riseX, low, riseX, low - radius);
        path.lineTo(riseX, high + radius);
        path.quadraticTo(riseX, high, riseX + radius, high);
        path.lineTo(fallX - radius, high);
        path.quadraticTo(fallX, high, fallX, high + radius);
        path.lineTo(fallX, low - radius);
        path.quadraticTo(fallX, low, fallX + radius, low);
        path.lineTo(right, low);
    }

    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType(
                           1.6f, juce::PathStrokeType::curved,
                           juce::PathStrokeType::rounded));
}

class EnvelopeShapeButton : public juce::Component
{
public:
    EnvelopeShapeButton(juce::AudioProcessorValueTreeState& state,
                        const juce::String& paramID, bool shouldAscend)
        : ascending(shouldAscend)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);

        if (auto* choice =
                dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(paramID)))
        {
            choiceParam = choice;
            numChoices = juce::jmax(1, choice->choices.size());

            attachment = std::make_unique<juce::ParameterAttachment>(
                *choice,
                [this](float normalised)
                {
                    updateFromNormalised(normalised);
                },
                nullptr);
            attachment->sendInitialUpdate();
        }
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();

        if (dragging)
        {
            // Pressed feedback only: no hover wash, so the icon behaves like
            // a knob, which has no hover state either.
            g.setColour(accent.withAlpha(0.12f));
            g.fillRect(bounds);
        }

        drawCurveIcon(g, bounds.reduced(3, 4).toFloat(), currentIndex, ascending);
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        dragging = true;
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        dragging = false;
        repaint();

        if (choiceParam == nullptr || attachment == nullptr
            || !getLocalBounds().contains(e.getPosition()))
            return;

        cycle();
    }

    // Advances to the next shape: linear -> curve up -> curve down.
    void cycle()
    {
        if (choiceParam == nullptr || attachment == nullptr)
            return;

        const int next = numChoices > 0 ? (currentIndex + 1) % numChoices : 0;
        currentIndex = next;
        repaint();
        attachment->setValueAsCompleteGesture((float)next);
    }

private:
    void updateFromNormalised(float value)
    {
        if (choiceParam == nullptr)
            return;

        // ParameterAttachment delivers the denormalised value.
        currentIndex = juce::jlimit(0, juce::jmax(0, numChoices - 1),
                                    juce::roundToInt(value));
        repaint();
    }

    juce::AudioParameterChoice* choiceParam = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int numChoices = 0;
    int currentIndex = 0;
    bool ascending = true;
    bool dragging = false;
};

// Continuous LFO shape control. Saw/Triangle use the curve parameter; Pulse
// and S&H use the rounding parameter (sharp left, rounded right).
class LfoCurveSlider : public MacroSixSlider
{
public:
    LfoCurveSlider(juce::AudioProcessorValueTreeState& state,
                   const juce::String& paramID)
        : statePtr(&state), curveParamId(paramID)
    {
        roundParamId = paramID == "lfo2Curve" ? "lfo2Round" : "lfoRound";

        setSliderStyle(juce::Slider::LinearHorizontal);
        setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        setDoubleClickReturnValue(true, 0.0);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setInterceptsMouseClicks(true, false);

        const auto shapeID = paramID == "lfo2Curve" ? "lfo2Shape" : "lfoShape";

        if (auto* shape =
                dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(shapeID)))
        {
            shapeParam = shape;
            shapeAttachment = std::make_unique<juce::ParameterAttachment>(
                *shape,
                [this](float)
                {
                    updateMode();
                },
                nullptr);
            shapeAttachment->sendInitialUpdate();
        }

        updateMode();
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();

        if (r.getWidth() < 20.0f || r.getHeight() < 10.0f)
            return;

        const bool active = isEnabled();
        const auto frameColour = active ? outline : dimText.withAlpha(0.50f);
        const auto iconColour = active ? accent : dimText.withAlpha(0.60f);

        g.setColour(frameColour);
        g.drawRect(r.reduced(0.5f), 1.0f);

        const float centreY = r.getCentreY();
        constexpr float handleWidth = 26.0f;
        const float trackLeft = handleWidth * 0.5f;
        const float trackRight = r.getWidth() - handleWidth * 0.5f;

        if (trackRight <= trackLeft)
            return;

        if (roundMode)
        {
            auto drawPulseAt = [&](float centreX, bool rounded)
            {
                auto icon = juce::Rectangle<float>(0.0f, 0.0f, 14.0f, 16.0f)
                                .withCentre({ centreX, centreY });
                drawPulseIcon(g, icon, rounded, iconColour);
            };

            // Left: sharp pulse, right: rounded pulse.
            drawPulseAt(trackLeft, false);
            drawPulseAt(trackRight, true);
        }
        else
        {
            auto drawAt = [&](float centreX, int shape, bool ascending)
            {
                auto icon = juce::Rectangle<float>(0.0f, 0.0f, 14.0f, 16.0f)
                                .withCentre({ centreX, centreY });
                drawCurveIcon(g, icon, shape, ascending, iconColour);
            };

            // Left: curved down, centre: straight, right: curved up.
            // All three run from bottom-left to top-right, like the ADSR icons.
            drawAt(trackLeft, 2, true);
            drawAt(r.getCentreX(), 0, true);
            drawAt(trackRight, 1, true);
        }

        if (! active)
            return;

        const float proportion = (float)((getValue() - getMinimum())
                                         / juce::jmax(1.0e-9, getMaximum() - getMinimum()));
        const float thumbX = trackLeft + proportion * (trackRight - trackLeft);

        auto box = juce::Rectangle<float>(handleWidth, r.getHeight() - 2.0f)
                       .withCentre({ thumbX, centreY });

        // In the two dark themes the handle stays translucent but uses a
        // darker grey; only the light (Atari) theme keeps the pale block.
        const auto handleFill = polytheme::activeTheme == 1
                                    ? stylizeTextColour(
                                          juce::Colour(0xffe4e4e4)).withAlpha(0.50f)
                                    : dimText.withAlpha(0.50f);
        g.setColour(handleFill);
        g.fillRect(box);
        g.setColour(outline.withAlpha(0.80f));
        g.drawRect(box, 1.0f);

        // No continuous handle line: mark only the top and bottom of the handle.
        g.setColour(accent);
        g.drawVerticalLine((int)std::round(thumbX), box.getY(),
                           box.getY() + 4.0f);
        g.drawVerticalLine((int)std::round(thumbX), box.getBottom() - 4.0f,
                           box.getBottom());
    }

private:
    void updateMode()
    {
        const int shape = shapeParam != nullptr ? shapeParam->getIndex() : 0;
        const bool useRound = shape == 3 || shape == 5;
        const bool active = useRound || shape == 1 || shape == 2 || shape == 4;

        if (attachment == nullptr || useRound != roundMode)
        {
            roundMode = useRound;
            attachment.reset();

            if (roundMode)
                setRange(0.0, 1.0, 0.001);
            else
                setRange(-1.0, 1.0, 0.001);

            setDoubleClickReturnValue(true, 0.0);

            if (statePtr != nullptr)
                attachment = std::make_unique<
                    juce::AudioProcessorValueTreeState::SliderAttachment>(
                    *statePtr, roundMode ? roundParamId : curveParamId, *this);
        }

        setEnabled(active);
        setInterceptsMouseClicks(active, false);
        setMouseCursor(active ? juce::MouseCursor::PointingHandCursor
                              : juce::MouseCursor::NormalCursor);
        repaint();
    }

    juce::AudioProcessorValueTreeState* statePtr = nullptr;
    juce::String curveParamId;
    juce::String roundParamId;
    bool roundMode = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>
        attachment;
    std::unique_ptr<juce::ParameterAttachment> shapeAttachment;
    juce::AudioParameterChoice* shapeParam = nullptr;
};

// Square push button: active state is shown with bold text and a 2px
// underline instead of a filled block (used for latched toggles).
class MacroSixPushButton : public juce::Button
{
public:
    explicit MacroSixPushButton(const juce::String& text) : juce::Button(text)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    // Latched toggles in the title bar are only a word with an underline, so
    // they can be switched to "text only" without their frame. Everything
    // else keeps the boxed look.
    void setDrawsBox(bool shouldDrawBox)
    {
        drawsBox = shouldDrawBox;
        repaint();
    }

    // Chain stage words (ER / COMP / TAPE) read like normal labels: regular
    // weight, "on" is marked by the underline alone. Switches that should stay
    // loud (IPS / SYNC) keep the bold-on look.
    void setCalmText(bool shouldUseCalmText)
    {
        calmText = shouldUseCalmText;
        repaint();
    }

    // Momentary inverse feedback, e.g. for the kill button.
    void flashFor(int milliseconds = 50)
    {
        flashing = true;
        repaint();

        juce::Component::SafePointer<MacroSixPushButton> safeThis(this);
        juce::Timer::callAfterDelay(
            milliseconds,
            [safeThis]
            {
                if (safeThis != nullptr)
                {
                    safeThis->flashing = false;
                    safeThis->repaint();
                }
            });
    }

    void paintButton(juce::Graphics& g, bool /*highlighted*/, bool /*down*/) override
    {
        const auto r = getLocalBounds();
        const bool on = getToggleState();

        auto font = juce::Font(juce::FontOptions(
            juce::jmin(15.0f, (float)getHeight() * 0.85f)));

        if (on && !calmText)
            font = font.boldened();

        if (flashing)
        {
            g.setColour(accent);
            g.fillRect(r);
        }

        if (drawsBox)
        {
            g.setColour(outline);
            g.drawRect(r, 1);
        }

        g.setFont(font);

        if (flashing)
            g.setColour(polytheme::background);
        else if (calmText && !on)
            g.setColour(polytheme::dimText);
        else
            g.setColour(polytheme::text);

        g.drawFittedText(getButtonText(), r.reduced(2, 0),
                         juce::Justification::centred, 1, 0.7f);

        if (on)
        {
            const float width =
                juce::GlyphArrangement::getStringWidth(font, getButtonText());
            g.setColour(accent);
            g.fillRect(juce::Rectangle<float>(
                (float)r.getCentreX() - width * 0.5f,
                (float)r.getBottom() - 5.0f, width, 2.0f));
        }
    }

private:
    bool flashing = false;
    bool drawsBox = true;
    bool calmText = false;
};

// Panel frame shared by the modal overlays: solid background, 1px outline and
// a 2px accent strip along the top edge. The overlay itself only paints the
// dimmed backdrop.
class PolyOverlayPanel : public juce::Component
{
public:
    // Optional extra drawing on top of the frame (e.g. the settings panel's
    // link underline).
    std::function<void(juce::Graphics&)> onPaint;

    // Master-FX uses a slightly darker floor than its section cards, so the
    // framed sections stand out (see overlayFloorColour()).
    void setDarkenedFloor(bool shouldDarken)
    {
        darkenedFloor = shouldDarken;
        repaint();
    }

    juce::Colour getFloorColour() const
    {
        return darkenedFloor ? overlayFloorColour() : background;
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();

        g.setColour(getFloorColour());
        g.fillRect(bounds);
        g.setColour(outline);
        g.drawRect(bounds, 1);
        g.setColour(accent);
        g.fillRect(bounds.getX(), bounds.getY(), bounds.getWidth(), 2);

        if (onPaint != nullptr)
            onPaint(g);
    }

private:
    bool darkenedFloor = false;
};

// Shared output meter. The peak source is polled at 30 Hz; a clip condition
// holds a small marker at the top for 30 ticks and the bar decays by 0.92 per
// tick. Named PolyLevelMeter to stay clear of the local LevelMeter classes in
// the plug-in editors.
class PolyLevelMeter : public juce::Component, private juce::Timer
{
public:
    explicit PolyLevelMeter(std::function<float()> peakSource = {})
        : getPeak(std::move(peakSource))
    {
        setInterceptsMouseClicks(false, false);
        startTimerHz(30);
    }

    ~PolyLevelMeter() override { stopTimer(); }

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
        g.setColour(polytheme::activeTheme == 1
                        ? stylizeTextColour(juce::Colour(0xffb3b3b3))
                        : accent);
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
        const float peak = getPeak != nullptr ? getPeak() : 0.0f;
        displayLevel = juce::jmax(peak, displayLevel * 0.92f);

        if (peak >= 1.0f)
            clipHold = 30;
        else if (clipHold > 0)
            --clipHold;

        repaint();
    }

    std::function<float()> getPeak;
    float displayLevel = 0.0f;
    int clipHold = 0;
};

// Text button with a short, uniform inverse flash on click. Buttons that stay
// active (toggles) are left alone; momentary buttons all animate the same way.
class FlashTextButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;

    int flashLengthMs = 50;

protected:
    void clicked() override
    {
        setToggleState(true, juce::dontSendNotification);
        juce::TextButton::clicked();

        juce::Component::SafePointer<FlashTextButton> safeThis(this);
        juce::Timer::callAfterDelay(
            flashLengthMs,
            [safeThis]
            {
                if (safeThis != nullptr)
                    safeThis->setToggleState(false, juce::dontSendNotification);
            });
    }
};

class MacroSixChoiceButton : public juce::TextButton
{
public:
    MacroSixChoiceButton(juce::AudioProcessorValueTreeState& state,
                         const juce::String& paramID)
    {
        setClickingTogglesState(false);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);

        if (auto* choice =
                dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(paramID)))
        {
            choiceParam = choice;
            numChoices = juce::jmax(1, choice->choices.size());

            attachment = std::make_unique<juce::ParameterAttachment>(
                *choice,
                [this](float normalised)
                {
                    updateFromNormalised(normalised);
                },
                nullptr);
            attachment->sendInitialUpdate();
        }

        onClick = [this] { trigger(); };
    }

private:
    void updateFromNormalised(float normalised)
    {
        if (choiceParam == nullptr)
            return;

        juce::ignoreUnused(normalised);
        currentIndex = juce::jlimit(0, numChoices - 1,
                                    choiceParam->getIndex());

        if (currentIndex < choiceParam->choices.size())
            setButtonText(choiceParam->choices[currentIndex]);
    }

    void setIndex(int index)
    {
        if (choiceParam == nullptr || attachment == nullptr)
            return;

        index = juce::jlimit(0, numChoices - 1, index);
        attachment->setValueAsCompleteGesture((float)index);
    }

    void trigger()
    {
        if (choiceParam == nullptr)
            return;

        if (numChoices <= 2)
        {
            setIndex(currentIndex == 0 ? 1 : 0);
            return;
        }

        juce::PopupMenu menu;
        menu.setLookAndFeel(&squareLookAndFeel());

        for (int i = 0; i < numChoices; ++i)
            menu.addItem(i + 1, choiceParam->choices[i], true,
                         i == currentIndex);

        juce::Component::SafePointer<MacroSixChoiceButton> safeThis(this);
        menu.showMenuAsync(
            juce::PopupMenu::Options().withTargetComponent(this),
            [safeThis](int result)
            {
                if (safeThis != nullptr && result > 0)
                    safeThis->setIndex(result - 1);
            });
    }

    juce::AudioParameterChoice* choiceParam = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int numChoices = 0;
    int currentIndex = 0;
};
// Label that behaves like a hyperlink (used for the project URL).
class MacroSixLinkLabel : public juce::Label
{
public:
    std::function<void()> onClick;

    MacroSixLinkLabel()
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setJustificationType(juce::Justification::centredLeft);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (contains(e.getPosition()) && onClick != nullptr)
            onClick();
    }
};

// Labels of the GUI options panel. They live in ui/settings.json so the
// wording can be changed without a rebuild.
struct GuiSettingsTexts
{
    juce::String title       { "GUI OPTIONS" };
    juce::String theme       { "THEME" };
    juce::String valueLabels { "VALUE LABELS" };
    juce::String hint        { "Values still appear while holding shift or the right mouse button." };
    juce::String atari       { "Atari" };
    juce::String inverse     { "Inverse" };
    juce::String video       { "Video" };
    juce::String dark        { "Dark" };
    juce::String textStyle   { "TEXT + LINES + FILLS" };
    juce::String backdrop    { "BACKGROUND" };
    juce::String brightness  { "BRIGHTNESS" };
    juce::String saturation  { "SATURATION" };
    juce::String tint        { "TINT" };
    juce::String themeHint   { "Theme adjustments are saved separately from the presets." };
    juce::String reset       { "Reset" };
    juce::String hidden      { "Hidden" };
    juce::String dragging    { "While Dragging" };
    juce::String folder      { "PRESET FOLDER" };
    juce::String rescan      { "Rescan Folder" };
    juce::String openFolder  { "Open Folder" };
    juce::String close       { "Close" };
};

inline constexpr int guiSettingsSchemaVersion = 9;

inline juce::String guiSettingsTextsToJson(const GuiSettingsTexts& t)
{
    auto* root = new juce::DynamicObject();
    root->setProperty("version", guiSettingsSchemaVersion);
    root->setProperty("title", t.title);
    root->setProperty("theme", t.theme);
    root->setProperty("valueLabels", t.valueLabels);
    root->setProperty("hint", t.hint);
    root->setProperty("atari", t.atari);
    root->setProperty("inverse", t.inverse);
    root->setProperty("video", t.video);
    root->setProperty("dark", t.dark);
    root->setProperty("textStyle", t.textStyle);
    root->setProperty("backdrop", t.backdrop);
    root->setProperty("brightness", t.brightness);
    root->setProperty("saturation", t.saturation);
    root->setProperty("tint", t.tint);
    root->setProperty("themeHint", t.themeHint);
    root->setProperty("reset", t.reset);
    root->setProperty("hidden", t.hidden);
    root->setProperty("dragging", t.dragging);
    root->setProperty("folder", t.folder);
    root->setProperty("rescan", t.rescan);
    root->setProperty("openFolder", t.openFolder);
    root->setProperty("close", t.close);
    return juce::JSON::toString(juce::var(root), true);
}

inline GuiSettingsTexts loadGuiSettingsTexts(const juce::File& file,
                                             const GuiSettingsTexts& fallback = {})
{
    auto texts = fallback;

    if (! file.existsAsFile())
    {
        file.getParentDirectory().createDirectory();
        file.replaceWithText(guiSettingsTextsToJson(texts));
        return texts;
    }

    const auto parsed = juce::JSON::parse(file);

    if (auto* obj = parsed.getDynamicObject())
    {
        // Older files keep outdated captions ("FOLDER", "Rescan"); rewrite
        // them from the current defaults so the new wording applies.
        if ((int) obj->getProperty("version") < guiSettingsSchemaVersion)
        {
            file.replaceWithText(guiSettingsTextsToJson(texts));
            return texts;
        }

        auto take = [obj](const char* key, juce::String& target)
        {
            const auto value = obj->getProperty(key).toString();

            if (value.isNotEmpty())
                target = value;
        };

        take("title", texts.title);
        take("theme", texts.theme);
        take("valueLabels", texts.valueLabels);
        take("hint", texts.hint);
        take("atari", texts.atari);
        take("inverse", texts.inverse);
        take("video", texts.video);
        take("dark", texts.dark);
        take("textStyle", texts.textStyle);
        take("backdrop", texts.backdrop);
        take("brightness", texts.brightness);
        take("saturation", texts.saturation);
        take("tint", texts.tint);
        take("themeHint", texts.themeHint);
        take("reset", texts.reset);
        take("hidden", texts.hidden);
        take("dragging", texts.dragging);
        take("folder", texts.folder);
        take("rescan", texts.rescan);
        take("openFolder", texts.openFolder);
        take("close", texts.close);
    }

    return texts;
}

class GuiSettingsOverlay : public juce::Component,
                           private juce::Timer
{
public:
    explicit GuiSettingsOverlay(const GuiSettingsTexts& textsIn = {})
        : texts(textsIn)
    {
        addAndMakeVisible(panel);

        // The link underline belongs to the panel now that the link is a child
        // of the scaled panel.
        panel.onPaint = [this](juce::Graphics& g)
        {
            const auto linkArea = linkLabel.getBounds();
            const auto linkBorder = linkLabel.getBorderSize();
            const juce::Font linkFont(juce::FontOptions(13.0f));
            const float textWidth = juce::GlyphArrangement::getStringWidth(
                linkFont, linkLabel.getText());

            if (textWidth > 0.0f)
                g.fillRect((float)(linkArea.getX() + linkBorder.getLeft()),
                           (float)linkArea.getBottom() - 1.0f, textWidth, 1.0f);
        };

        title.setText(texts.title, juce::dontSendNotification);
        title.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        title.setColour(juce::Label::textColourId, text);
        title.setJustificationType(juce::Justification::centredLeft);
        panel.addAndMakeVisible(title);

        themeCaption.setText(texts.theme, juce::dontSendNotification);
        styleCaptionLabel(themeCaption);
        panel.addAndMakeVisible(themeCaption);

        numbersCaption.setText(texts.valueLabels, juce::dontSendNotification);
        styleCaptionLabel(numbersCaption);
        panel.addAndMakeVisible(numbersCaption);

        folderCaption.setText(texts.folder, juce::dontSendNotification);
        styleCaptionLabel(folderCaption);
        panel.addAndMakeVisible(folderCaption);

        hintLabel.setText(texts.hint, juce::dontSendNotification);
        hintLabel.setFont(juce::Font(juce::FontOptions(13.0f)));
        hintLabel.setColour(juce::Label::textColourId, dimText);
        hintLabel.setJustificationType(juce::Justification::centredLeft);
        panel.addAndMakeVisible(hintLabel);

        // Hint and reset sit in one row below the theme sliders; the note is
        // left-aligned while the reset button lines up with the right edge of
        // the "While Dragging" button above.
        styleHintLabel.setText(texts.themeHint, juce::dontSendNotification);
        styleHintLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
        styleHintLabel.setColour(juce::Label::textColourId, dimText);
        styleHintLabel.setJustificationType(juce::Justification::centredLeft);
        panel.addAndMakeVisible(styleHintLabel);

        textStyleCaption.setText(texts.textStyle, juce::dontSendNotification);
        styleCaptionLabel(textStyleCaption);
        panel.addAndMakeVisible(textStyleCaption);

        brightnessCaption.setText(texts.brightness, juce::dontSendNotification);
        styleCaptionLabel(brightnessCaption);
        panel.addAndMakeVisible(brightnessCaption);

        tintCaption.setText(texts.tint, juce::dontSendNotification);
        styleCaptionLabel(tintCaption);
        panel.addAndMakeVisible(tintCaption);

        textSaturationCaption.setText(texts.saturation,
                                      juce::dontSendNotification);
        styleCaptionLabel(textSaturationCaption);
        panel.addAndMakeVisible(textSaturationCaption);

        backdropCaption.setText(texts.backdrop, juce::dontSendNotification);
        styleCaptionLabel(backdropCaption);
        panel.addAndMakeVisible(backdropCaption);

        backdropBrightnessCaption.setText(texts.brightness,
                                          juce::dontSendNotification);
        styleCaptionLabel(backdropBrightnessCaption);
        panel.addAndMakeVisible(backdropBrightnessCaption);

        backdropTintCaption.setText(texts.tint, juce::dontSendNotification);
        styleCaptionLabel(backdropTintCaption);
        panel.addAndMakeVisible(backdropTintCaption);

        backdropSaturationCaption.setText(texts.saturation,
                                          juce::dontSendNotification);
        styleCaptionLabel(backdropSaturationCaption);
        panel.addAndMakeVisible(backdropSaturationCaption);

        auto setupTextSlider = [this](MacroSixSlider& s, double minimum,
                                      double maximum, double initial)
        {
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setRange(minimum, maximum, 1.0);
            s.setDisplayDecimals(0);
            s.setDoubleClickReturnValue(true, initial);
            s.setValue(initial, juce::dontSendNotification);
            s.setPopupMenuEnabled(false);
            s.setLookAndFeel(&squareLookAndFeel());
            panel.addAndMakeVisible(s);
        };

        const auto tintText = [](double value)
        {
            return value < 0.0
                       ? juce::String("Off")
                       : juce::String(juce::roundToInt(value))
                             + juce::String::fromUTF8("\xc2\xb0");
        };

        setupTextSlider(brightnessSlider, 40.0, 160.0, 100.0);
        brightnessSlider.setValueSuffix("%");
        brightnessSlider.setShowZeroCentre(true);
        brightnessSlider.setShowZeroMarkerOnly(true);
        brightnessSlider.setCentreValue(100.0);
        brightnessSlider.onValueChange = [this] { notifyTextStyle(); };

        setupTextSlider(tintSlider, -1.0, 360.0, -1.0);
        tintSlider.textFromValueFunction = tintText;
        tintSlider.onValueChange = [this] { notifyTextStyle(); };
        tintSlider.updateText();

        setupTextSlider(textSaturationSlider, 0.0, 100.0, 45.0);
        textSaturationSlider.setValueSuffix("%");
        textSaturationSlider.onValueChange = [this] { notifyTextStyle(); };

        setupTextSlider(backdropBrightnessSlider, -100.0, 100.0, 100.0);
        backdropBrightnessSlider.setValueSuffix("%");
        backdropBrightnessSlider.onValueChange = [this] { notifyBackdropStyle(); };

        setupTextSlider(backdropTintSlider, -1.0, 360.0, -1.0);
        backdropTintSlider.textFromValueFunction = tintText;
        backdropTintSlider.onValueChange = [this] { notifyBackdropStyle(); };
        backdropTintSlider.updateText();

        setupTextSlider(backdropSaturationSlider, 0.0, 100.0, 35.0);
        backdropSaturationSlider.setValueSuffix("%");
        backdropSaturationSlider.onValueChange = [this] { notifyBackdropStyle(); };

        auto bindValueLabel = [this](MacroSixSlider& slider, juce::Label& label,
                                     const juce::String& title)
        {
            label.setJustificationType(juce::Justification::centredLeft);

            slider.onDragStart = [this, &slider, &label, title]
            {
                beginValueDisplay(slider, label, title);
            };
            slider.onDragEnd = [this] { endValueDisplay(); };
            slider.onRightMouse = [this, &slider, &label, title](bool down)
            {
                if (down)
                    beginValueDisplay(slider, label, title);
                else
                    endValueDisplay();
            };
        };

        bindValueLabel(brightnessSlider, brightnessCaption, texts.brightness);
        bindValueLabel(tintSlider, tintCaption, texts.tint);
        bindValueLabel(textSaturationSlider, textSaturationCaption,
                       texts.saturation);
        bindValueLabel(backdropBrightnessSlider, backdropBrightnessCaption,
                       texts.brightness);
        bindValueLabel(backdropTintSlider, backdropTintCaption, texts.tint);
        bindValueLabel(backdropSaturationSlider, backdropSaturationCaption,
                       texts.saturation);

        brightnessSlider.setTooltip(texts.textStyle + ": " + texts.brightness);
        tintSlider.setTooltip(texts.textStyle + ": " + texts.tint);
        textSaturationSlider.setTooltip(texts.textStyle + ": "
                                        + texts.saturation);
        backdropBrightnessSlider.setTooltip(texts.backdrop + ": "
                                            + texts.brightness);
        backdropTintSlider.setTooltip(texts.backdrop + ": " + texts.tint);
        backdropSaturationSlider.setTooltip(texts.backdrop + ": "
                                            + texts.saturation);

        auto setup = [this](juce::TextButton& button, const juce::String& text)
        {
            button.setButtonText(text);
            button.setClickingTogglesState(false);
            button.setColour(juce::TextButton::buttonColourId, control);
            button.setColour(juce::TextButton::buttonOnColourId, accent);
            button.setColour(juce::TextButton::textColourOffId, accent);
            button.setColour(juce::TextButton::textColourOnId, background);
            button.setLookAndFeel(&squareLookAndFeel());
            panel.addAndMakeVisible(button);
        };

        // Order: light theme first (default), then inverse, the inverse
        // variant with the video backdrop, and the coloured dark theme.
        setup(atariButton, texts.atari);
        setup(inverseButton, texts.inverse);
#if POLY_VIDEO_THEME
        setup(videoButton, texts.video);
#endif
        setup(darkButton, texts.dark);
        setup(hideButton, texts.hidden);
        setup(dragButton, texts.dragging);
        setup(rescanButton, texts.rescan);
        setup(openFolderButton, texts.openFolder);
        setup(resetStyleButton, texts.reset);
        setup(closeButton, texts.close);

        rescanButton.setTooltip("Reload the preset folder");
        openFolderButton.setTooltip("Show the preset folder in the file browser");
        resetStyleButton.setTooltip("Reset the theme colours to their defaults");
#if POLY_VIDEO_THEME
        videoButton.setTooltip("Inverse palette with the looping video backdrop");
#endif
        rescanButton.onClick = [this] { if (onRescan) onRescan(); };
        openFolderButton.onClick = [this] { if (onOpenFolder) onOpenFolder(); };
        resetStyleButton.onClick = [this] { if (onResetStyle) onResetStyle(); };

        closeButton.setColour(juce::TextButton::textColourOffId, text);

        versionLabel.setJustificationType(juce::Justification::centredLeft);
        versionLabel.setFont(juce::Font(juce::FontOptions(13.0f)));
        versionLabel.setColour(juce::Label::textColourId, dimText);
        panel.addAndMakeVisible(versionLabel);

        linkLabel.setFont(juce::Font(juce::FontOptions(13.0f)));
        linkLabel.setColour(juce::Label::textColourId, accent);
        linkLabel.setTooltip("Open project page");
        linkLabel.onClick = [this]
        {
            if (linkUrl.isNotEmpty())
                juce::URL(linkUrl).launchInDefaultBrowser();
        };
        panel.addAndMakeVisible(linkLabel);

        // Optional open-source credits under the project link. Hidden unless a
        // plugin supplies them, so the shared overlay stays generic.
        creditsTitle.setFont(
            juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        creditsTitle.setColour(juce::Label::textColourId, accent);
        creditsTitle.setJustificationType(juce::Justification::centredLeft);
        creditsTitle.setInterceptsMouseClicks(false, false);
        panel.addAndMakeVisible(creditsTitle);
        creditsTitle.setVisible(false);

        for (auto& line : creditLines)
        {
            line.setFont(juce::Font(juce::FontOptions(12.0f)));
            line.setColour(juce::Label::textColourId, dimText);
            line.setJustificationType(juce::Justification::centredLeft);
            line.setInterceptsMouseClicks(false, false);
            panel.addAndMakeVisible(line);
            line.setVisible(false);
        }

        darkButton.onClick = [this] { if (onThemeSelected) onThemeSelected(0); };
        atariButton.onClick = [this] { if (onThemeSelected) onThemeSelected(1); };
        inverseButton.onClick = [this] { if (onThemeSelected) onThemeSelected(2); };
#if POLY_VIDEO_THEME
        videoButton.onClick = [this] { if (onThemeSelected) onThemeSelected(3); };
#endif
        hideButton.onClick = [this] { if (onNumbersModeSelected) onNumbersModeSelected(0); };
        dragButton.onClick = [this] { if (onNumbersModeSelected) onNumbersModeSelected(1); };
        closeButton.onClick = [this] { if (onClose) onClose(); };
    }

    std::function<void(int)> onThemeSelected;
    std::function<void(int)> onNumbersModeSelected;
    std::function<void()> onClose;
    std::function<void()> onRescan;
    std::function<void()> onOpenFolder;
    // Restores the six theme sliders to the defaults of the current theme.
    std::function<void()> onResetStyle;
    // Brightness in percent (40..160), saturation in percent (0..100) and
    // tint hue in degrees; a negative hue means "Off".
    std::function<void(float, float, float)> onTextStyleChanged;
    // Same controls for the background; brightness on the -100..100 scale.
    std::function<void(float, float, float)> onBackdropStyleChanged;

    void setTextStyle(float brightnessPercent, float saturationPercent,
                      float tintHue)
    {
        // Leave the slider the user is currently dragging alone; writing it
        // back mid-drag can fight the mouse movement.
        if (activeValueSlider != &brightnessSlider)
            brightnessSlider.setValue(brightnessPercent,
                                      juce::dontSendNotification);

        if (activeValueSlider != &textSaturationSlider)
            textSaturationSlider.setValue(saturationPercent,
                                          juce::dontSendNotification);

        if (activeValueSlider != &tintSlider)
        {
            tintSlider.setValue(tintHue, juce::dontSendNotification);
            tintSlider.updateText();
        }
    }

    void setBackdropStyle(float brightnessPercent, float defaultPercent,
                          float saturationPercent, float tintHue)
    {
        backdropBrightnessSlider.setDoubleClickReturnValue(true,
                                                            defaultPercent);

        if (activeValueSlider != &backdropBrightnessSlider)
            backdropBrightnessSlider.setValue(brightnessPercent,
                                              juce::dontSendNotification);

        if (activeValueSlider != &backdropSaturationSlider)
            backdropSaturationSlider.setValue(saturationPercent,
                                              juce::dontSendNotification);

        if (activeValueSlider != &backdropTintSlider)
        {
            backdropTintSlider.setValue(tintHue, juce::dontSendNotification);
            backdropTintSlider.updateText();
        }
    }

    // Version string and project page shown at the bottom of the panel.
    void setAboutInfo(const juce::String& versionText, const juce::String& url)
    {
        versionLabel.setText(versionText, juce::dontSendNotification);

        if (url.isNotEmpty())
        {
            linkUrl = url;
            linkLabel.setText(url, juce::dontSendNotification);
        }
    }

    // Optional open-source credits, shown as a section below the project link.
    // Pass an empty list to keep the section hidden (default for polyPlaits).
    void setOpenSourceCredits(const juce::String& heading,
                              const juce::StringArray& lines)
    {
        creditsTitle.setText(heading, juce::dontSendNotification);
        creditsTitle.setVisible(lines.size() > 0);

        creditLineCount = juce::jmin((int)creditLines.size(), lines.size());

        for (int i = 0; i < (int)creditLines.size(); ++i)
        {
            const bool used = i < creditLineCount;
            creditLines[(size_t)i].setText(
                used ? lines[i] : juce::String(), juce::dontSendNotification);
            creditLines[(size_t)i].setVisible(used);
        }

        creditsVisible = creditLineCount > 0;
        resized();
    }

    void setState(int themeIndex, int numbersMode)
    {
        darkButton.setToggleState(themeIndex == 0, juce::dontSendNotification);
        atariButton.setToggleState(themeIndex == 1, juce::dontSendNotification);
        inverseButton.setToggleState(themeIndex == 2, juce::dontSendNotification);
#if POLY_VIDEO_THEME
        videoButton.setToggleState(themeIndex == 3, juce::dontSendNotification);
#endif
        hideButton.setToggleState(numbersMode == 0, juce::dontSendNotification);
        dragButton.setToggleState(numbersMode == 1, juce::dontSendNotification);

        versionLabel.setColour(juce::Label::textColourId, dimText);
        hintLabel.setColour(juce::Label::textColourId, dimText);
        styleHintLabel.setColour(juce::Label::textColourId, dimText);
        linkLabel.setColour(juce::Label::textColourId, accent);
        creditsTitle.setColour(juce::Label::textColourId, accent);

        for (auto& line : creditLines)
            line.setColour(juce::Label::textColourId, dimText);

        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        // While a colour slider is being dragged, leave the rest of the
        // editor undimmed so the change can be judged on the real UI.
        if (! adjustingStyle)
            g.fillAll(juce::Colours::black.withAlpha(0.6f));
    }

    void resized() override
    {
        constexpr float virtWidth = 520.0f;
        const float virtHeight = creditsVisible ? 680.0f : 580.0f;

        // Same scale factor as the main page (1220 x 676), so the overlay
        // grows and shrinks exactly with the editor content.
        const float scale = juce::jmin((float)getWidth() / 1220.0f,
                                       (float)getHeight() / 676.0f);
        const int ox = juce::roundToInt(((float)getWidth() - virtWidth * scale) * 0.5f);
        const int oy = juce::roundToInt(((float)getHeight() - virtHeight * scale) * 0.5f);

        panel.setBounds(ox, oy, (int)virtWidth, (int)virtHeight);
        panel.setTransform(juce::AffineTransform::scale(scale));
        visiblePanelBounds = { ox, oy, juce::roundToInt(virtWidth * scale),
                               juce::roundToInt(virtHeight * scale) };

        auto body = juce::Rectangle<int>(0, 0, (int)virtWidth, (int)virtHeight)
                        .reduced(24);

        title.setBounds(body.removeFromTop(20));
        body.removeFromTop(18);

        themeCaption.setBounds(body.removeFromTop(14));
        body.removeFromTop(8);

        auto themeRow = body.removeFromTop(30);
        constexpr int gap = 10;
#if POLY_VIDEO_THEME
        const int themeWidth = (themeRow.getWidth() - gap * 3) / 4;
        atariButton.setBounds(themeRow.removeFromLeft(themeWidth));
        themeRow.removeFromLeft(gap);
        inverseButton.setBounds(themeRow.removeFromLeft(themeWidth));
        themeRow.removeFromLeft(gap);
        videoButton.setBounds(themeRow.removeFromLeft(themeWidth));
        themeRow.removeFromLeft(gap);
        darkButton.setBounds(themeRow);
#else
        const int themeWidth = (themeRow.getWidth() - gap * 2) / 3;
        atariButton.setBounds(themeRow.removeFromLeft(themeWidth));
        themeRow.removeFromLeft(gap);
        inverseButton.setBounds(themeRow.removeFromLeft(themeWidth));
        themeRow.removeFromLeft(gap);
        darkButton.setBounds(themeRow);
#endif

        body.removeFromTop(14);

        auto styleBlock = body.removeFromTop(110);
        constexpr int styleGap = 20;
        const int styleWidth = (styleBlock.getWidth() - styleGap) / 2;
        auto textColumn = styleBlock.removeFromLeft(styleWidth);
        styleBlock.removeFromLeft(styleGap);
        auto backdropColumn = styleBlock;

        auto layoutStyleColumn = [](juce::Rectangle<int> column,
                                    juce::Label& caption,
                                    juce::Label& brightnessLabel,
                                    MacroSixSlider& brightness,
                                    juce::Label& tintLabel,
                                    MacroSixSlider& tint,
                                    juce::Label& saturationLabel,
                                    MacroSixSlider& saturation)
        {
            caption.setBounds(column.removeFromTop(14));
            column.removeFromTop(6);

            auto row = column.removeFromTop(26);
            brightnessLabel.setBounds(row.removeFromLeft(80));
            brightness.setBounds(row);

            column.removeFromTop(6);

            row = column.removeFromTop(26);
            tintLabel.setBounds(row.removeFromLeft(80));
            tint.setBounds(row);

            column.removeFromTop(6);

            row = column.removeFromTop(26);
            saturationLabel.setBounds(row.removeFromLeft(80));
            saturation.setBounds(row);
        };

        layoutStyleColumn(textColumn, textStyleCaption, brightnessCaption,
                          brightnessSlider, tintCaption, tintSlider,
                          textSaturationCaption, textSaturationSlider);
        layoutStyleColumn(backdropColumn, backdropCaption,
                          backdropBrightnessCaption, backdropBrightnessSlider,
                          backdropTintCaption, backdropTintSlider,
                          backdropSaturationCaption, backdropSaturationSlider);

        // One row under the sliders: note on the left, reset on the right.
        body.removeFromTop(8);
        auto styleHintRow = body.removeFromTop(30);
        resetStyleButton.setBounds(styleHintRow.removeFromRight(110));
        styleHintRow.removeFromRight(gap);
        styleHintLabel.setBounds(styleHintRow);

        body.removeFromTop(14);
        numbersCaption.setBounds(body.removeFromTop(14));
        body.removeFromTop(8);

        auto numbersRow = body.removeFromTop(30);
        const int numbersWidth = (numbersRow.getWidth() - gap) / 2;
        hideButton.setBounds(numbersRow.removeFromLeft(numbersWidth));
        numbersRow.removeFromLeft(gap);
        dragButton.setBounds(numbersRow);

        body.removeFromTop(14);
        hintLabel.setBounds(body.removeFromTop(18));

        body.removeFromTop(16);
        folderCaption.setBounds(body.removeFromTop(14));
        body.removeFromTop(8);

        auto folderRow = body.removeFromTop(30);
        const int folderWidth = (folderRow.getWidth() - gap) / 2;
        rescanButton.setBounds(folderRow.removeFromLeft(folderWidth));
        folderRow.removeFromLeft(gap);
        openFolderButton.setBounds(folderRow);

        // Footer pinned to the bottom with generous spacing.
        auto closeRow = body.removeFromBottom(30);
        closeButton.setBounds(closeRow.removeFromRight(120));

        if (creditsVisible)
        {
            body.removeFromBottom(16);

            constexpr int creditLineHeight = 15;
            constexpr int creditLineGap = 2;
            const int creditsHeight =
                14 + 6 + creditLineCount * creditLineHeight
                + (creditLineCount > 0 ? (creditLineCount - 1) * creditLineGap : 0);

            auto creditsBlock = body.removeFromBottom(creditsHeight);
            creditsTitle.setBounds(creditsBlock.removeFromTop(14));
            creditsBlock.removeFromTop(6);

            for (int i = 0; i < creditLineCount; ++i)
            {
                creditLines[(size_t)i].setBounds(
                    creditsBlock.removeFromTop(creditLineHeight));

                if (i + 1 < creditLineCount)
                    creditsBlock.removeFromTop(creditLineGap);
            }

            body.removeFromBottom(14);
        }
        else
        {
            body.removeFromBottom(20);
        }

        auto aboutRow = body.removeFromBottom(46);
        versionLabel.setBounds(aboutRow.removeFromTop(18));
        aboutRow.removeFromTop(4);
        linkLabel.setBounds(aboutRow.removeFromTop(18));
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!visiblePanelBounds.contains(e.getPosition()) && onClose != nullptr)
            onClose();
    }

private:
    juce::Rectangle<int> visiblePanelBounds;

    void notifyTextStyle()
    {
        updateActiveValue();

        // Coalesce bursts of slider steps: the full theme restyle is too
        // expensive to run on every mouse event. The timer applies the latest
        // values at ~60 Hz instead.
        textStylePending = true;

        if (! isTimerRunning())
            startTimerHz(60);
    }

    void notifyBackdropStyle()
    {
        updateActiveValue();

        backdropStylePending = true;

        if (! isTimerRunning())
            startTimerHz(60);
    }

    void timerCallback() override
    {
        if (textStylePending)
        {
            textStylePending = false;

            if (onTextStyleChanged != nullptr)
                onTextStyleChanged((float) brightnessSlider.getValue(),
                                   (float) textSaturationSlider.getValue(),
                                   (float) tintSlider.getValue());
        }

        if (backdropStylePending)
        {
            backdropStylePending = false;

            if (onBackdropStyleChanged != nullptr)
                onBackdropStyleChanged(
                    (float) backdropBrightnessSlider.getValue(),
                    (float) backdropSaturationSlider.getValue(),
                    (float) backdropTintSlider.getValue());
        }

        if (! textStylePending && ! backdropStylePending)
            stopTimer();
    }

    // Applies the last pending step immediately (used on mouse-up so the final
    // value is never dropped when the drag ends between two timer ticks).
    void flushPendingStyle()
    {
        if (textStylePending || backdropStylePending)
            timerCallback();
    }

    void beginValueDisplay(MacroSixSlider& slider, juce::Label& label,
                           const juce::String& title)
    {
        activeValueSlider = &slider;
        activeValueLabel = &label;
        activeValueTitle = title;
        label.setText(slider.getTextFromValue(slider.getValue()),
                      juce::dontSendNotification);
        setAdjustingStyle(true);
    }

    void endValueDisplay()
    {
        flushPendingStyle();

        if (activeValueLabel != nullptr)
            activeValueLabel->setText(activeValueTitle,
                                      juce::dontSendNotification);

        activeValueSlider = nullptr;
        activeValueLabel = nullptr;
        activeValueTitle.clear();
        setAdjustingStyle(false);
    }

    void updateActiveValue()
    {
        if (activeValueSlider != nullptr && activeValueLabel != nullptr)
            activeValueLabel->setText(
                activeValueSlider->getTextFromValue(
                    activeValueSlider->getValue()),
                juce::dontSendNotification);
    }

    void setAdjustingStyle(bool shouldAdjust)
    {
        if (adjustingStyle != shouldAdjust)
        {
            adjustingStyle = shouldAdjust;
            repaint();
        }
    }

    juce::Label title;
    juce::Label themeCaption;
    juce::Label textStyleCaption;
    juce::Label brightnessCaption;
    juce::Label tintCaption;
    juce::Label textSaturationCaption;
    juce::Label backdropCaption;
    juce::Label backdropBrightnessCaption;
    juce::Label backdropTintCaption;
    juce::Label backdropSaturationCaption;
    juce::Label numbersCaption;
    juce::Label folderCaption;
    PolyOverlayPanel panel;
    juce::TextButton darkButton;
    juce::TextButton atariButton;
    juce::TextButton inverseButton;
#if POLY_VIDEO_THEME
    juce::TextButton videoButton;
#endif
    juce::TextButton hideButton;
    juce::TextButton dragButton;
    MacroSixSlider brightnessSlider;
    MacroSixSlider tintSlider;
    MacroSixSlider textSaturationSlider;
    MacroSixSlider backdropBrightnessSlider;
    MacroSixSlider backdropTintSlider;
    MacroSixSlider backdropSaturationSlider;
    FlashTextButton rescanButton;
    FlashTextButton openFolderButton;
    FlashTextButton resetStyleButton;
    FlashTextButton closeButton;
    GuiSettingsTexts texts;
    juce::Label versionLabel;
    juce::Label hintLabel;
    juce::Label styleHintLabel;
    MacroSixLinkLabel linkLabel;
    juce::String linkUrl;
    juce::Label creditsTitle;
    std::array<juce::Label, 6> creditLines;
    bool creditsVisible = false;
    int creditLineCount = 0;
    bool adjustingStyle = false;
    bool textStylePending = false;
    bool backdropStylePending = false;
    MacroSixSlider* activeValueSlider = nullptr;
    juce::Label* activeValueLabel = nullptr;
    juce::String activeValueTitle;
};

// Two section titles side by side; the active one is underlined and the rest
// of the row is ruled like a normal section title.
// Vertical bar toggle for the mod matrix: dark when the slot is active, grey
// when it is bypassed.
class ModSlotSwitch : public juce::Button
{
public:
    ModSlotSwitch() : juce::Button("Mod slot enabled")
    {
        setClickingTogglesState(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    // Compact bar for the master FX group in the title bar: the vertical bar
    // keeps a small inset above and below (mod matrix rows use 1 px).
    void setCompactBar(bool shouldUseCompactBar)
    {
        compactBar = shouldUseCompactBar;
        repaint();
    }

    void paintButton(juce::Graphics& g, bool /*highlighted*/, bool /*down*/) override
    {
        const auto r = getLocalBounds().toFloat();
        const float barWidth = juce::jmin(6.0f, r.getWidth());
        // Mod matrix rows keep their 1 px inset; the compact master FX bar
        // gets a slightly larger one so it reads as a bar inside the frame
        // instead of a divider touching the top and bottom lines.
        const float barInset = compactBar ? 4.0f : 1.0f;
        const float barHeight = juce::jmax(1.0f, r.getHeight() - barInset * 2.0f);
        const auto bar = juce::Rectangle<float>(
            r.getCentreX() - barWidth * 0.5f,
            r.getY() + barInset,
            barWidth, barHeight);

        // No hover feedback: the bar looks the same whether or not the
        // pointer is over it, like the knobs and sliders.
        if (getToggleState())
            g.setColour(polytheme::text);
        else
            g.setColour(stylizeTextColour(
                juce::Colour(0xffb3b3b3)).withAlpha(0.55f));

        g.fillRect(bar);
    }

private:
    bool compactBar = false;
};

// Dashed placeholder that adds another row/slot to a section on demand.
class DashedAddButton : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    DashedAddButton()
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    std::function<void()> onClick;

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(1.0f);
        const float dashes[] = { 6.0f, 4.0f };

        // Dimmed palette tone, no hover change: the pointer must not alter the
        // outline or the plus icon. Goes through the font/line styling so the
        // placeholder follows a custom tint like the rest of the matrix.
        g.setColour(stylizeTextColour(juce::Colour(0xffb3b3b3)));
        g.drawDashedLine(juce::Line<float>(r.getTopLeft(), r.getTopRight()),
                         dashes, 2, 1.2f);
        g.drawDashedLine(juce::Line<float>(r.getTopRight(), r.getBottomRight()),
                         dashes, 2, 1.2f);
        g.drawDashedLine(juce::Line<float>(r.getBottomRight(), r.getBottomLeft()),
                         dashes, 2, 1.2f);
        g.drawDashedLine(juce::Line<float>(r.getBottomLeft(), r.getTopLeft()),
                         dashes, 2, 1.2f);

        const float centreX = r.getCentreX();
        const float centreY = r.getCentreY();
        constexpr float arm = 13.0f;
        constexpr float thickness = 4.0f;

        g.fillRect(centreX - arm * 0.5f, centreY - thickness * 0.5f,
                   arm, thickness);
        g.fillRect(centreX - thickness * 0.5f, centreY - arm * 0.5f,
                   thickness, arm);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick != nullptr)
            onClick();
    }
};

// Page index in a section title row. Unlike SectionTitleSwitch the whole row
// is clickable, so the page can be changed without aiming at the number.
class SectionPageSwitch : public juce::Component
{
public:
    SectionPageSwitch()
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setPageCount(int count)
    {
        pageCount = juce::jmax(1, count);
        active = juce::jlimit(0, pageCount - 1, active);
        repaint();
    }

    void setActivePage(int index)
    {
        active = juce::jlimit(0, pageCount - 1, index);
        repaint();
    }

    int getActivePage() const noexcept { return active; }

    // Width of the page numbers plus their connector, used by the section
    // title so the rule stops with the same gap as on the left.
    float getContentWidth() const
    {
        if (pageCount < 2)
            return 0.0f;

        const juce::Font font(juce::FontOptions(11.0f, juce::Font::bold));
        float totalWidth = pageGap * (float) (pageCount - 1);

        for (int i = 0; i < pageCount; ++i)
        {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(font, juce::String(i + 1), 0.0f, 0.0f);
            totalWidth += glyphs.getBoundingBox(0, glyphs.getNumGlyphs(), true)
                              .getWidth();
        }

        return totalWidth;
    }

    std::function<void(int)> onSelect;

    void paint(juce::Graphics& g) override
    {
        if (pageCount < 2)
            return;

        const juce::Font font(juce::FontOptions(11.0f, juce::Font::bold));
        g.setFont(font);

        struct PageGlyphs
        {
            juce::GlyphArrangement glyphs;
            juce::Rectangle<float> ink;
        };

        std::vector<PageGlyphs> pages((size_t) pageCount);
        constexpr float gap = pageGap;
        float totalWidth = gap * (float) (pageCount - 1);

        for (int i = 0; i < pageCount; ++i)
        {
            auto& page = pages[(size_t) i];
            page.glyphs.addLineOfText(font, juce::String(i + 1), 0.0f, 0.0f);
            page.ink = page.glyphs.getBoundingBox(0, page.glyphs.getNumGlyphs(),
                                                  true);
            totalWidth += page.ink.getWidth();
        }

        float x = (float) getWidth() - 10.0f - totalWidth;
        const float textCentre = (float) getHeight() * 0.5f;

        for (int i = 0; i < pageCount; ++i)
        {
            auto& page = pages[(size_t) i];
            const float dy = textCentre - page.ink.getCentreY();

            {
                juce::Graphics::ScopedSaveState state(g);
                g.setColour(accent);
                g.addTransform(juce::AffineTransform::translation(
                    x - page.ink.getX(), dy));
                page.glyphs.draw(g);
            }

            if (i == active)
                g.fillRect(x, (float) getHeight() - 2.0f,
                           page.ink.getWidth(), 2.0f);

            x += page.ink.getWidth();

            if (i < pageCount - 1)
            {
                g.setColour(outline);
                g.drawHorizontalLine(juce::roundToInt(textCentre),
                                     x + 4.0f, x + gap - 4.0f);
                x += gap;
            }
        }
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (pageCount < 2)
            return;

        // The whole title row toggles; no need to hit the number itself.
        const int wanted = (active + 1) % pageCount;

        if (wanted != active)
        {
            active = wanted;
            repaint();

            if (onSelect != nullptr)
                onSelect(active);
        }
    }

private:
    static constexpr float pageGap = 16.0f;
    int pageCount = 1;
    int active = 0;
};

class SectionTitleSwitch : public juce::Component
{
public:
    SectionTitleSwitch()
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setTitles(const juce::String& first, const juce::String& second)
    {
        titleA = first;
        titleB = second;
        repaint();
    }

    void setActiveIndex(int index)
    {
        active = juce::jlimit(0, 1, index);
        repaint();
    }

    int getActiveIndex() const noexcept { return active; }

    std::function<void(int)> onSelect;

    void paint(juce::Graphics& g) override
    {
        const juce::Font font(juce::FontOptions(11.0f, juce::Font::bold));
        g.setFont(font);
        g.setColour(accent);

        juce::GlyphArrangement glyphsA, glyphsB;
        glyphsA.addLineOfText(font, titleA, 0.0f, 0.0f);
        glyphsB.addLineOfText(font, titleB, 0.0f, 0.0f);

        const auto inkA = glyphsA.getBoundingBox(0, glyphsA.getNumGlyphs(), true);
        const auto inkB = glyphsB.getBoundingBox(0, glyphsB.getNumGlyphs(), true);

        // Both titles share one baseline so they always sit at the same height.
        const float textCentre = (float)getHeight() * 0.5f;
        const float dy = textCentre - inkA.getCentreY();

        auto drawTitle = [&](juce::GlyphArrangement& glyphs,
                             const juce::Rectangle<float>& ink,
                             bool rightAligned) -> juce::Rectangle<float>
        {
            const float targetLeft = rightAligned
                                         ? (float)getWidth() - 1.0f - ink.getWidth()
                                         : 0.0f;

            juce::Graphics::ScopedSaveState state(g);
            g.addTransform(juce::AffineTransform::translation(
                targetLeft - ink.getX(), dy));
            glyphs.draw(g);

            return { targetLeft, (float)getHeight() - 2.0f, ink.getWidth(), 2.0f };
        };

        g.setColour(accent);
        const auto aUnderline = drawTitle(glyphsA, inkA, false);
        const auto bUnderline = drawTitle(glyphsB, inkB, true);

        if (active == 0)
            g.fillRect(aUnderline);
        else
            g.fillRect(bUnderline);

        const float lineStart = aUnderline.getRight() + 8.0f;
        const float lineEnd = bUnderline.getX() - 8.0f;

        if (lineEnd > lineStart)
        {
            // The connector points exactly at the middle of the lettering.
            g.setColour(outline);
            g.drawHorizontalLine((int)std::round(textCentre), lineStart, lineEnd);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        // The whole title row switches the view.
        const int wanted = 1 - active;

        if (wanted != active)
        {
            active = wanted;
            repaint();

            if (onSelect != nullptr)
                onSelect(active);
        }
    }

private:
    juce::String titleA { "AMP ENV" };
    juce::String titleB { "SEQ" };
    int active = 0;
};

// Running light for the step sequencer: five boxes, the current step filled.
class SeqStepLight : public juce::Component, private juce::Timer
{
public:
    explicit SeqStepLight(std::function<int()> stepProvider)
        : getStep(std::move(stepProvider))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        startTimerHz(30);
    }

    ~SeqStepLight() override { stopTimer(); }

    std::function<bool(int)> isStepEnabled;
    std::function<void(int)> onStepClicked;

    void paint(juce::Graphics& g) override
    {
        const int count = 5;
        const int cellWidth = getWidth() / count;
        const int size = juce::jmin(10, juce::jmax(6, cellWidth - 8));
        const int active = getStep != nullptr ? getStep() : 0;

        for (int i = 0; i < count; ++i)
        {
            juce::Rectangle<int> cell(i * cellWidth, 0, cellWidth, getHeight());
            auto box = juce::Rectangle<int>(0, 0, size, size).withCentre(
                cell.getCentre());

            const bool enabled =
                isStepEnabled == nullptr || isStepEnabled(i);

            if (! enabled)
            {
                // Skipped step: pale grey on the light panel, a darker grey on
                // the dark ones so it stays below the active accent.
                const bool darkPanel = background.getPerceivedBrightness() < 0.5f;
                g.setColour(darkPanel
                                ? stylizeTextColour(juce::Colour(0xff2b2b2b))
                                : stylizeTextColour(juce::Colour(0xffe4e4e4)));
                g.fillRect(box);
            }
            else if (i == active)
            {
                g.setColour(accent);
                g.fillRect(box);
            }
            else
            {
                g.setColour(outline);
                g.drawRect(box, 1);
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int cellWidth = juce::jmax(1, getWidth() / 5);
        const int index = juce::jlimit(0, 4, e.x / cellWidth);

        if (onStepClicked != nullptr)
            onStepClicked(index);
    }

private:
    void timerCallback() override { repaint(); }

    std::function<int()> getStep;
};

// Invisible strip over the sequencer faders: dragging the mouse across it
// draws the step values in one gesture.
class SeqFaderStrip : public juce::Component
{
public:
    SeqFaderStrip()
    {
        setInterceptsMouseClicks(true, false);
    }

    std::function<void(int step, float value)> onPaintValue;

    void mouseDown(const juce::MouseEvent& e) override { paintAt(e.position); }
    void mouseDrag(const juce::MouseEvent& e) override { paintAt(e.position); }

private:
    void paintAt(juce::Point<float> p)
    {
        const float cellWidth = (float)getWidth() / 5.0f;
        const int step = juce::jlimit(0, 4, (int)(p.x / juce::jmax(1.0f, cellWidth)));
        const float value = juce::jlimit(
            0.0f, 1.0f, 1.0f - p.y / juce::jmax(1.0f, (float)getHeight()));

        if (onPaintValue != nullptr)
            onPaintValue(step, value);
    }
};

class MacroSixContent : public juce::Component
{
public:
    // Optional: a double click on empty title-bar space toggles the editor's
    // fullscreen size. Child controls consume their own mouse events, so the
    // callback only fires on the bare background. Left unset this does nothing,
    // which keeps the other plug-ins that share this widget unchanged.
    std::function<void()> onTitleBarDoubleClick;

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (e.position.y < 56.0f && onTitleBarDoubleClick != nullptr)
            onTitleBarDoubleClick();
    }
};

class HorizontalSeparator : public juce::Component
{
public:
    void paint(juce::Graphics& g) override
    {
        g.setColour(outline);
        g.fillRect(0, getHeight() / 2, getWidth(), 1);
    }
};

class FilterSubtypeChoice : public juce::Component
{
public:
    explicit FilterSubtypeChoice(juce::AudioProcessorValueTreeState& s)
        : state(s)
    {
        label.setJustificationType(juce::Justification::centredLeft);
        styleCaptionLabel(label);
        addAndMakeVisible(label);

        box.setColour(juce::ComboBox::backgroundColourId, control);
        box.setColour(juce::ComboBox::textColourId, text);
        box.setColour(juce::ComboBox::outlineColourId, outline);
        box.setColour(juce::ComboBox::arrowColourId, accent);
        box.setLookAndFeel(&squareLookAndFeel());
        addAndMakeVisible(box);

        setFilterType(0);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds(r.removeFromTop(18));
        box.setBounds(r.removeFromTop(28));
    }

    void setFilterType(int type)
    {
        type = juce::jlimit(0, 8, type);

        if (type == currentType)
            return;

        currentType = type;

        const char* labelText = "Saturation";
        const char* paramID = "filterSubtype";

        switch (type)
        {
        case 1:
            labelText = "Compensation";
            paramID = "ladderSubtype";
            break;
        case 2:
        case 6:
        case 7:
        case 8:
            labelText = "Type";
            paramID = "obxd2Subtype";
            break;
        case 3:
            labelText = "Slope";
            paramID = "obxd4Subtype";
            break;
        case 4:
            labelText = "Slope";
            paramID = "diodeSubtype";
            break;
        default:
            // 0 (LP K35) and 5 (HP K35): Saturation.
            break;
        }

        label.setText(juce::String(labelText).toUpperCase(),
                      juce::dontSendNotification);

        attachment.reset();
        box.clear(juce::dontSendNotification);

        if (auto* choice =
                dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(paramID)))
            box.addItemList(choice->choices, 1);

        attachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                state, paramID, box);
    }

private:
    juce::AudioProcessorValueTreeState& state;
    juce::Label label;
    ModelComboBox box;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    int currentType = -1;
};

class LogoLabel : public juce::Label
{
public:
    std::function<void()> onClick;

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (contains(e.getPosition()) && onClick != nullptr)
            onClick();
    }
};

class FullscreenButton : public FlashTextButton
{
public:
    explicit FullscreenButton(juce::AudioProcessorEditor& editorToUse)
        : editor(editorToUse)
    {
        setButtonText("Size");
        setTooltip("Fill the screen with the editor");
        onClick = [this] { toggleFullscreen(); };
    }

    // Public entry point so the editor can trigger it from a title-bar
    // double click; the button itself is no longer shown.
    void toggleFullscreen() { toggle(); }

private:
    void toggle()
    {
        if (!fullscreen)
        {
            storedWidth = editor.getWidth();
            storedHeight = editor.getHeight();

            auto& displays = juce::Desktop::getInstance().getDisplays();
            auto* display = displays.getDisplayForRect(editor.getScreenBounds());

            if (display == nullptr)
                display = displays.getPrimaryDisplay();

            if (display == nullptr)
                return;

            auto area = display->userArea.reduced(12);

            if (area.getWidth() <= 0 || area.getHeight() <= 0)
                return;

            // Use the editor's content aspect (1220 x 676) so the scaled
            // content fills the fullscreen window to the bottom edge.
            const float scale =
                juce::jmin((float)area.getWidth() / 1220.0f,
                           (float)area.getHeight() / 676.0f);

            editor.setSize(juce::roundToInt(1220.0f * scale),
                           juce::roundToInt(676.0f * scale));
            fullscreen = true;
        }
        else
        {
            editor.setSize(storedWidth, storedHeight);
            fullscreen = false;
        }
    }

    juce::AudioProcessorEditor& editor;
    bool fullscreen = false;
    int storedWidth = 1180;
    int storedHeight = 700;
};

template <typename Info>
class ModelMenuItem : public juce::PopupMenu::CustomComponent
{
public:
    ModelMenuItem(const Info& modelInfo, float scale, float nameWidth = 60.0f)
        : CustomComponent(true), info(modelInfo), uiScale(scale),
          nameWidth(nameWidth)
    {
    }

    void getIdealSize(int& width, int& height) override
    {
        const int pad = juce::roundToInt(12.0f * uiScale);
        const int namePixels = juce::roundToInt(nameWidth * uiScale);
        const juce::Font font(juce::FontOptions(16.0f * uiScale));
        const int descPixels = juce::roundToInt(
            juce::GlyphArrangement::getStringWidth(font, info.description));

        width = pad * 2 + namePixels + descPixels
                + juce::roundToInt(8.0f * uiScale)
                + juce::roundToInt(16.0f * uiScale);   // space for the tick
        height = juce::roundToInt(34.0f * uiScale);
    }

    void paint(juce::Graphics& g) override
    {
        if (isMouseOver())
            g.fillAll(accent.withAlpha(0.15f));

        const int pad = juce::roundToInt(12.0f * uiScale);
        const int namePixels = juce::roundToInt(nameWidth * uiScale);
        const bool ticked = (bool) getProperties()["ticked"];

        // Reserve the tick column for every row so all texts align.
        const int nameOffset = juce::roundToInt(16.0f * uiScale);

        if (ticked)
        {
            // Same tick shape and colour as the standard combo popups.
            const auto tick = squareLookAndFeel().getTickShape(1.0f);
            auto tickArea = juce::Rectangle<float>(
                8.0f * uiScale,
                (float) getHeight() * 0.5f - 7.0f * uiScale,
                15.0f * uiScale,
                14.0f * uiScale);

            g.setColour(text);
            g.fillPath(tick, tick.getTransformToScaleToFit(tickArea, true));
        }

        g.setColour(text);
        g.setFont(juce::Font(juce::FontOptions(16.0f * uiScale, juce::Font::bold)));
        g.drawText(info.name, pad + nameOffset, 0, namePixels, getHeight(),
                   juce::Justification::centredLeft);

        g.setColour(dimText);
        g.setFont(juce::Font(juce::FontOptions(16.0f * uiScale)));
        g.drawFittedText(info.description, pad + nameOffset + namePixels, 0,
                         getWidth() - pad * 2 - namePixels - nameOffset, getHeight(),
                         juce::Justification::centredLeft, 1, 0.9f);
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    const Info& info;
    float uiScale;
    float nameWidth;
};

} // namespace polyui
