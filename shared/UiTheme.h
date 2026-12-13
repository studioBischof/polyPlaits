#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>

// Experimental video background theme. Off by default; see
// docs/video-theme.md for how to regenerate the frames and enable it.
#ifndef POLY_VIDEO_THEME
 #define POLY_VIDEO_THEME 0
#endif

namespace polytheme
{

// Shared slider base used by both plug-ins.
class MacroSixSlider : public juce::Slider
{
public:
    MacroSixSlider()
    {
        // Right-click should drag the control, not open a popup menu.
        setPopupMenuEnabled(false);
    }

    std::function<void(bool)> onRightMouse;

    void setDisplayDecimals(int d) { decimals = d; }
    void setDisplayScale(double s) { displayScale = s; }
    void setDisplayOffset(double o) { displayOffset = o; }
    void setNormalisedDisplay(bool shouldUse) { normalisedDisplay = shouldUse; }
    void setAbsoluteDisplay(bool shouldUse) { absoluteDisplay = shouldUse; }
    void setPercentDecimals(int d) { percentDecimals = d; }
    void setShowZeroCentre(bool shouldShow) { showZeroCentre = shouldShow; }
    bool showsZeroCentre() const noexcept { return showZeroCentre; }
    void setShowZeroMarkerOnly(bool shouldShow) { showZeroMarkerOnly = shouldShow; }
    bool showsZeroMarkerOnly() const noexcept { return showZeroMarkerOnly; }
    void setCentreValue(double v) { centreValue = v; }
    double getCentreValue() const noexcept { return centreValue; }
    void setThumbWidth(float width) { thumbWidth = width; }
    float getThumbWidth() const noexcept { return thumbWidth; }
    void setValueLabels(juce::StringArray labels)
    {
        valueLabels = std::move(labels);
        updateText();
    }

    void setValueSuffix(juce::String suffix)
    {
        valueSuffix = std::move(suffix);
        updateText();
    }

    juce::String getTextFromValue(double value) override
    {
        if (textFromValueFunction != nullptr)
            return textFromValueFunction(value);

        auto withSuffix = [this](juce::String text)
        {
            return valueSuffix.isEmpty() ? text : text + valueSuffix;
        };

        if (!valueLabels.isEmpty())
        {
            const int index = juce::jlimit(0, valueLabels.size() - 1,
                                           juce::roundToInt(value));
            return valueLabels[index];
        }

        if (normalisedDisplay)
        {
            const double percent = valueToProportionOfLength(value) * 100.0;

            if (percentDecimals <= 0)
                return withSuffix(juce::String(juce::roundToInt(percent)));

            return withSuffix(juce::String(percent, percentDecimals));
        }

        if (absoluteDisplay)
        {
            const auto scaled = std::abs(value) * displayScale;

            if (decimals > 0)
                return withSuffix(juce::String(scaled, decimals));

            return withSuffix(juce::String(juce::roundToInt(scaled)));
        }

        const auto scaled = value * displayScale + displayOffset;

        if (decimals > 0)
            return withSuffix(juce::String(scaled, decimals));

        return withSuffix(juce::String(juce::roundToInt(scaled)));
    }

    double getValueFromText(const juce::String& text) override
    {
        if (valueFromTextFunction != nullptr)
            return valueFromTextFunction(text);

        if (!valueLabels.isEmpty())
        {
            const int index = valueLabels.indexOf(text.trim(), true);
            return index >= 0 ? (double)index : getValue();
        }

        if (normalisedDisplay)
            return proportionOfLengthToValue(
                juce::jlimit(0.0, 1.0, text.getDoubleValue() / 100.0));

        return (text.getDoubleValue() - displayOffset) / displayScale;
    }

    void paint(juce::Graphics& g) override
    {
        juce::Slider::paint(g);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        rightButtonActive = e.mods.isPopupMenu();

        if (rightButtonActive && onRightMouse != nullptr)
            onRightMouse(true);

        juce::Slider::mouseDown(e);

        dragActive = true;
        fineDrag = e.mods.isShiftDown() || e.mods.isPopupMenu();
        dragValue = getValue();
        dragMouse = e.getPosition();
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragActive)
        {
            juce::Slider::mouseDrag(e);
            return;
        }

        const bool shiftNow = e.mods.isShiftDown() || e.mods.isPopupMenu();

        // Rebase when Shift or the right button is pressed or released during
        // the drag so the value does not jump.
        if (shiftNow != fineDrag)
        {
            fineDrag = shiftNow;
            dragValue = getValue();
            dragMouse = e.getPosition();
        }

        const int extent = dragExtent();

        if (fineDrag)
        {
            const double pixelDelta = isHorizontal()
                                          ? (double)(e.getPosition().x - dragMouse.x)
                                          : (double)(dragMouse.y - e.getPosition().y);

            if (normalisedDisplay)
            {
                double proportion =
                    valueToProportionOfLength(dragValue) + pixelDelta * 0.001;
                proportion = juce::jlimit(0.0, 1.0, proportion);

                setValue(proportionOfLengthToValue(proportion),
                         juce::sendNotificationSync);
            }
            else
            {
                const double rangeSpan = getMaximum() - getMinimum();
                const double displayStep =
                    std::pow(10.0, -juce::jmax(0, decimals))
                    / juce::jmax(0.0001, displayScale);
                const double interval = getInterval();

                // Never go below a tenth of the control's interval per pixel:
                // the slider snaps to that interval, so a smaller fine step
                // would be swallowed and the knob would appear stuck.
                const double fineStep = juce::jmax(
                    juce::jmax(rangeSpan / 10000.0, displayStep),
                    interval > 0.0 ? interval * 0.1 : 0.0);

                setValue(juce::jlimit(getMinimum(), getMaximum(),
                                      dragValue + pixelDelta * fineStep),
                         juce::sendNotificationSync);
            }
        }
        else
        {
            double delta = isHorizontal()
                               ? (double)(e.getPosition().x - dragMouse.x)
                                     / (double)extent
                               : (double)(dragMouse.y - e.getPosition().y)
                                     / (double)extent;

            if (isRotary())
                delta *= 0.5;

            double proportion = valueToProportionOfLength(dragValue) + delta;
            proportion = juce::jlimit(0.0, 1.0, proportion);

            setValue(proportionOfLengthToValue(proportion), juce::sendNotificationSync);
        }
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        dragActive = false;
        fineDrag = false;
        juce::Slider::mouseUp(e);

        if (rightButtonActive)
        {
            rightButtonActive = false;

            if (onRightMouse != nullptr)
                onRightMouse(false);
        }
    }

private:
    int dragExtent() const
    {
        if (isHorizontal())
        {
            int extent = getWidth();
            const auto pos = getTextBoxPosition();

            if (pos == juce::Slider::TextBoxLeft || pos == juce::Slider::TextBoxRight)
                extent -= getTextBoxWidth();

            return juce::jmax(1, extent);
        }

        int extent = getHeight();
        const auto pos = getTextBoxPosition();

        if (pos == juce::Slider::TextBoxAbove || pos == juce::Slider::TextBoxBelow)
            extent -= getTextBoxHeight();

        return juce::jmax(1, extent);
    }

    int decimals = 2;
    int percentDecimals = 0;
    double displayScale = 1.0;
    double displayOffset = 0.0;
    bool normalisedDisplay = false;
    bool absoluteDisplay = false;
    bool showZeroCentre = false;
    bool showZeroMarkerOnly = false;
    double centreValue = 0.0;
    float thumbWidth = 11.0f;
    juce::StringArray valueLabels;
    juce::String valueSuffix;
    bool dragActive = false;
    bool fineDrag = false;
    bool rightButtonActive = false;
    double dragValue = 0.0;
    juce::Point<int> dragMouse;
};

// --- Theme palette / state -------------------------------------------------

struct Palette
{
    juce::Colour background;
    juce::Colour panel;
    juce::Colour control;
    juce::Colour text;
    juce::Colour dimText;
    juce::Colour accent;
    juce::Colour outline;
};

// Shared theme state. Both plugins read these colours, so a palette change
// here immediately applies to polyBraids and polyPlaits.
inline juce::Colour background { 0xff1b1d22 };
inline juce::Colour panel { 0xff14161a };
inline juce::Colour control { 0xff2a2e36 };
inline juce::Colour text { 0xffe8ecf2 };
inline juce::Colour dimText { 0xff8a919e };
inline juce::Colour accent { 0xff6fd6c0 };
inline juce::Colour outline { 0xff3a3f4a };
inline int activeTheme = 0;
inline bool atariLook = false;
// Theme 3 ("Video") uses the inverse palette but replaces the page background
// with the looping clip. Editors query this flag to show/hide the backdrop.
inline bool videoBackground = false;
// Optional global styling of fonts and lines. Brightness is a factor around
// 1.0; a tint hue below zero keeps the palette's own colours. Saturation
// 0..1 controls how strongly the tint colour is applied (0 = neutral/grey for
// colours that already had a hue).
inline float textBrightness = 1.0f;
inline float textTintHue = -1.0f;
inline float textSaturation = 0.45f;
// Styling for the page background and its fills. The brightness is the
// target HSB value: 1 = white (Atari), 0 = black. The sliders show it on a
// -100..100 scale; 0 is half brightness.
inline float backdropBrightness = 1.0f;
inline float backdropBaseValue = 1.0f;
inline float backdropTintHue = -1.0f;
inline float backdropSaturation = 0.35f;

// Applies the font/line tint and brightness to a palette colour. Hue and
// saturation are changed, the value is kept so dark lines stay dark. Pure
// black (Atari text/outlines) is lifted to a dark tint instead of staying
// black, so the colour is visible there too.
inline juce::Colour stylizeTextColour(juce::Colour colour)
{
    if (textTintHue >= 0.0f)
    {
        const auto saturation = juce::jlimit(0.0f, 1.0f, textSaturation);
        float value = colour.getBrightness();

        if (saturation > 0.0f && value < 0.06f)
            value = 0.45f;

        colour = juce::Colour::fromHSV(
            juce::jlimit(0.0f, 1.0f, textTintHue / 360.0f), saturation,
            value, colour.getAlpha());
    }

    return colour.withMultipliedBrightness(
        juce::jlimit(0.4f, 1.6f, textBrightness));
}

// Applies only the background tint (hue/saturation); the value is handled
// separately so the brightness control can set an absolute background value.
inline juce::Colour stylizeBackdropTint(juce::Colour colour)
{
    if (backdropTintHue >= 0.0f)
        colour = juce::Colour::fromHSV(
            juce::jlimit(0.0f, 1.0f, backdropTintHue / 360.0f),
            juce::jlimit(0.0f, 1.0f, backdropSaturation),
            colour.getBrightness(), colour.getAlpha());

    return colour;
}

inline juce::Colour setBackdropValue(juce::Colour colour, float value)
{
    return juce::Colour::fromHSV(colour.getHue(), colour.getSaturation(),
                                 juce::jlimit(0.0f, 1.0f, value),
                                 colour.getAlpha());
}

// Number of selectable themes. The fourth (video) theme is experimental and
// compiled in only when POLY_VIDEO_THEME is enabled.
inline int themeCount()
{
    return POLY_VIDEO_THEME ? 4 : 3;
}

inline int clampTheme(int index)
{
    return juce::jlimit(0, themeCount() - 1, index);
}

inline Palette paletteFor(int index)
{
    switch (clampTheme(index))
    {
    case 1:
        return { juce::Colour(0xffffffff), juce::Colour(0xffffffff),
                 juce::Colour(0xffffffff), juce::Colour(0xff000000),
                 juce::Colour(0xff555555), juce::Colour(0xff000000),
                 juce::Colour(0xff000000) };
    case 2:
    case 3:
        // Inverse: dark ground with light strokes. Text and accent are kept
        // near-white and the outlines are lifted, so the contrast against the
        // dark background is stronger than the earlier mid-greys. The video
        // theme shares the palette; only the page background differs.
        return { juce::Colour(0xff2a2a2a), juce::Colour(0xff151515),
                 juce::Colour(0xff3a3a3a), juce::Colour(0xfff7f7f7),
                 juce::Colour(0xffa8a8a8), juce::Colour(0xfffdfdfd),
                 juce::Colour(0xffbcbcbc) };
    default:
        return { juce::Colour(0xff1b1d22), juce::Colour(0xff14161a),
                 juce::Colour(0xff2a2e36), juce::Colour(0xffe8ecf2),
                 juce::Colour(0xff8a919e), juce::Colour(0xff6fd6c0),
                 juce::Colour(0xff3a3f4a) };
    }
}

inline void applyPalette(int index)
{
    const int selected = clampTheme(index);
    // The video theme is painted with the inverse palette; only the page
    // background is replaced. Keep activeTheme on the styling index so every
    // look-and-feel branch that checks for 1/2 keeps working unchanged.
    const int styling = selected == 3 ? 2 : selected;
    const auto p = paletteFor(styling);
    const float baseValue = juce::jmax(0.001f, p.background.getBrightness());
    const float targetValue = juce::jlimit(0.0f, 1.0f, backdropBrightness);
    backdropBaseValue = baseValue;
    background = setBackdropValue(stylizeBackdropTint(p.background),
                                  targetValue);
    // Fills belong to the text/line styling: knobs, combos and buttons share
    // the font/line tint and brightness so they do not stay at a fixed grey.
    panel = stylizeTextColour(p.panel);
    control = stylizeTextColour(p.control);
    text = stylizeTextColour(p.text);
    dimText = stylizeTextColour(p.dimText);
    accent = stylizeTextColour(p.accent);
    outline = stylizeTextColour(p.outline);
    activeTheme = styling;
    atariLook = activeTheme != 0;
    videoBackground = selected == 3;
}

// Floor colour for modal overlay panels: a touch darker than the page/section
// tone, so framed sections read as raised cards. The pure-white Atari theme
// needs only a gentle step (otherwise the window turns grey), the dark themes
// take a stronger one.
inline juce::Colour overlayFloorColour()
{
    return background.darker(activeTheme == 1 ? 0.10f : 0.30f);
}

// --- Shared look-and-feel --------------------------------------------------

class SquareLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawComboBox(juce::Graphics& g, int width, int height, bool,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override
    {
        // Integer bounds so the border is as crisp and as wide as the
        // toggle backgrounds next to it.
        const auto full = juce::Rectangle<int>(0, 0, width, height);
        g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
        g.fillRect(full);
        g.setColour(box.findColour(juce::ComboBox::outlineColourId));
        g.drawRect(full, 1);

        const float cx = (float)buttonX + (float)buttonW * 0.5f;
        const float cy = (float)buttonY + (float)buttonH * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath(cx - 4.0f, cy - 2.0f);
        arrow.lineTo(cx, cy + 2.0f);
        arrow.lineTo(cx + 4.0f, cy - 2.0f);
        g.setColour(box.findColour(juce::ComboBox::arrowColourId));
        g.strokePath(arrow, juce::PathStrokeType(1.5f));
    }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds(2, 1, box.getWidth() - 20, box.getHeight() - 2);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool, bool) override
    {
        const auto full = button.getLocalBounds();
        g.setColour(backgroundColour);
        g.fillRect(full);
        g.setColour(button.getToggleState()
                        ? button.findColour(juce::TextButton::buttonOnColourId)
                        : button.findColour(juce::ComboBox::outlineColourId));
        g.drawRect(full, 1);
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);

        if (slider.isRotary())
        {
            label->setJustificationType(juce::Justification::centredLeft);
            label->setBorderSize(juce::BorderSize<int>(0));
        }

        return label;
    }

    juce::Label* createComboBoxTextBox(juce::ComboBox& box) override
    {
        auto* label = juce::LookAndFeel_V4::createComboBoxTextBox(box);
        label->setBorderSize(juce::BorderSize<int>(0, 4, 0, 4));
        label->setJustificationType(juce::Justification::centredLeft);
        label->setColour(juce::Label::textColourId,
                         box.findColour(juce::ComboBox::textColourId));
        return label;
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat();
        const float radius =
            juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.5f;

        if (radius <= 0.0f)
            return;

        // Controls with a saturation ring keep the normal knob size; the arc
        // sits clearly outside the knob outline in the slider's margin.
        const bool hasSatRing = slider.getProperties().contains("polySatStart");
        const float circleRadius = radius;

        const auto centre = bounds.getCentre();
        const auto circle =
            juce::Rectangle<float>(circleRadius * 2.0f, circleRadius * 2.0f)
                .withCentre(centre);

        // Optional grey highlight fill (set by MacroSixKnob::setHighlighted).
        const bool highlighted =
            (bool) slider.getProperties()["polyKnobHighlight"];

        if (highlighted)
        {
            const auto highlightFill = stylizeTextColour(
                activeTheme == 1
                    ? juce::Colour(0xffe4e4e4)
                    : (activeTheme == 2 ? juce::Colour(0xff4a4a4a)
                                        : juce::Colour(0xff363b44)));
            g.setColour(highlightFill);
        }
        else
        {
            g.setColour(control);
        }

        g.fillEllipse(circle);
        g.setColour(outline);
        g.drawEllipse(circle, 1.5f);

        const float angle =
            rotaryStartAngle
            + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        // Knobs with a permanent value in the middle keep their marker at the
        // rim so three-digit values have room.
        const bool centreValue =
            (bool) slider.getProperties()["polyCentreValue"];
        const float inner = circleRadius * (centreValue ? 0.48f : 0.35f);
        const float outer = circleRadius * 0.82f;
        const juce::Point<float> from(centre.x + std::sin(angle) * inner,
                                      centre.y - std::cos(angle) * inner);
        const juce::Point<float> to(centre.x + std::sin(angle) * outer,
                                    centre.y - std::cos(angle) * outer);

        g.setColour(accent);
        g.drawLine(juce::Line<float>(from, to), 2.5f);

        // Saturation ring: controls that mark a threshold (currently Amp
        // Volume) get a thin arc just outside the knob outline. It starts a
        // little after the threshold and ends a little before the maximum, so
        // it reads as a shorter arc on the right side, fading from light grey
        // to near black.
        if (hasSatRing)
        {
            const auto startValue =
                (float)slider.getProperties()["polySatStart"];
            const auto minValue = (float)slider.getMinimum();
            const auto maxValue = (float)slider.getMaximum();

            if (maxValue > minValue)
            {
                const float t0 = juce::jlimit(
                    0.0f, 1.0f, (startValue - minValue) / (maxValue - minValue));

                // The arc starts exactly at the saturation threshold (12
                // o'clock) fully transparent and fades to near black towards
                // the end. Near the start it lies slightly outside the slider
                // bounds, but is invisible there because the colour is
                // transparent.
                constexpr float arcEndT = 0.97f;
                const float tStart = t0;
                const float tEnd = arcEndT;

                if (tEnd > tStart)
                {
                    const auto angleAt = [rotaryStartAngle, rotaryEndAngle](float t)
                    {
                        return rotaryStartAngle
                               + t * (rotaryEndAngle - rotaryStartAngle);
                    };

                    const float arcStart = angleAt(tStart);
                    const float arcEnd = angleAt(tEnd);
                    const float ringRadius = circleRadius + 3.5f;
                    const auto transparentWhite = juce::Colour(0x00ffffff);
                    const auto darkBlack = juce::Colour(0xff0a0a0a);

                    constexpr int segments = 48;

                    for (int i = 0; i < segments; ++i)
                    {
                        const float p0 = (float)i / (float)segments;
                        const float p1 = (float)(i + 1) / (float)segments;
                        const float angle0 = arcStart + p0 * (arcEnd - arcStart);
                        const float angle1 = arcStart + p1 * (arcEnd - arcStart);

                        g.setColour(transparentWhite.interpolatedWith(
                            darkBlack, (p0 + p1) * 0.5f));

                        const juce::Point<float> arcFrom(
                            centre.x + std::sin(angle0) * ringRadius,
                            centre.y - std::cos(angle0) * ringRadius);
                        const juce::Point<float> arcTo(
                            centre.x + std::sin(angle1) * ringRadius,
                            centre.y - std::cos(angle1) * ringRadius);
                        g.drawLine(juce::Line<float>(arcFrom, arcTo), 1.5f);
                    }
                }
            }
        }
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearHorizontal
            && style != juce::Slider::LinearVertical)
        {
            juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
                                                   minSliderPos, maxSliderPos, style,
                                                   slider);
            return;
        }

        const auto trackColour =
            activeTheme == 0
                ? slider.findColour(juce::Slider::backgroundColourId)
                : (activeTheme == 1
                       ? stylizeTextColour(juce::Colour(0xffe4e4e4))
                       : stylizeTextColour(juce::Colour(0xff3a3a3a)));
        const auto fillColour =
            activeTheme == 0
                ? slider.findColour(juce::Slider::trackColourId)
                : (activeTheme == 1
                       ? stylizeTextColour(juce::Colour(0xffb3b3b3))
                       : stylizeTextColour(juce::Colour(0xffececec)));
        // Inverse theme: the thumb sits slightly above the background instead
        // of being a hard black block.
        const auto thumbColour =
            activeTheme == 0
                ? slider.findColour(juce::Slider::thumbColourId)
                : (activeTheme == 1
                       ? stylizeTextColour(juce::Colour(0xffffffff))
                       : stylizeTextColour(juce::Colour(0xff4a4a4a)));

        bool showMarker = false;
        bool fillFromMarker = false;
        float markerPos = 0.0f;
        float macroThumbWidth = 11.0f;
        const auto markerColour =
            activeTheme == 2
                ? stylizeTextColour(juce::Colour(0xff9a9a9a))
                : slider.findColour(juce::Slider::textBoxTextColourId)
                      .withAlpha(0.8f);

        if (auto* macroSlider = dynamic_cast<MacroSixSlider*>(&slider))
        {
            macroThumbWidth = macroSlider->getThumbWidth();

            if (macroSlider->showsZeroCentre())
            {
                showMarker = true;
                fillFromMarker = ! macroSlider->showsZeroMarkerOnly();
                markerPos = slider.getPositionOfValue(macroSlider->getCentreValue());
            }
        }

        if (style == juce::Slider::LinearHorizontal)
        {
            const float trackHeight = 6.0f;
            auto track = juce::Rectangle<float>(
                (float)x, (float)y + (float)height * 0.5f - trackHeight * 0.5f,
                (float)width, trackHeight);

            g.setColour(trackColour);
            g.fillRect(track);
            g.setColour(fillColour);

            const float fillFrom = fillFromMarker ? markerPos : track.getX();
            const float fillLeft =
                juce::jlimit(track.getX(), track.getRight(),
                             juce::jmin(fillFrom, sliderPos));
            const float fillRight =
                juce::jlimit(track.getX(), track.getRight(),
                             juce::jmax(fillFrom, sliderPos));
            g.fillRect(track.withLeft(fillLeft).withRight(fillRight));
            g.setColour(outline);
            g.drawRect(track, 1.0f);

            // Centre mark behind the handle: it only shows above and below it.
            if (showMarker)
            {
                g.setColour(markerColour);
                g.fillRect(markerPos - 0.5f, 0.0f, 1.0f, (float)height);
            }

            const float thumbWidth = macroThumbWidth;
            const float thumbHeight = juce::jmin(14.0f, (float)height - 2.0f);
            juce::Rectangle<float> thumb(
                sliderPos - thumbWidth * 0.5f,
                (float)y + (float)height * 0.5f - thumbHeight * 0.5f,
                thumbWidth, thumbHeight);

            g.setColour(thumbColour);
            g.fillRect(thumb);
            g.setColour(outline);
            g.drawRect(thumb, 1.0f);
        }
        else
        {
            const float trackWidth = 6.0f;
            auto track = juce::Rectangle<float>(
                (float)x + (float)width * 0.5f - trackWidth * 0.5f, (float)y,
                trackWidth, (float)height);

            g.setColour(trackColour);
            g.fillRect(track);
            g.setColour(fillColour);

            const float fillFrom = fillFromMarker ? markerPos : track.getBottom();
            const float fillTop =
                juce::jlimit(track.getY(), track.getBottom(),
                             juce::jmin(fillFrom, sliderPos));
            const float fillBottom =
                juce::jlimit(track.getY(), track.getBottom(),
                             juce::jmax(fillFrom, sliderPos));
            g.fillRect(track.withTop(fillTop).withBottom(fillBottom));
            g.setColour(outline);
            g.drawRect(track, 1.0f);

            if (showMarker)
            {
                g.setColour(markerColour);
                g.fillRect(1.0f, markerPos - 0.5f, (float)width - 2.0f, 1.0f);
            }

            const float thumbWidth = juce::jmin(18.0f, (float)width - 2.0f);
            const float thumbHeight = 11.0f;
            juce::Rectangle<float> thumb(
                (float)x + (float)width * 0.5f - thumbWidth * 0.5f,
                sliderPos - thumbHeight * 0.5f, thumbWidth, thumbHeight);

            g.setColour(thumbColour);
            g.fillRect(thumb);
            g.setColour(outline);
            g.drawRect(thumb, 1.0f);
        }
    }
};

inline juce::LookAndFeel_V4& squareLookAndFeel()
{
    static SquareLookAndFeel lookAndFeel;
    return lookAndFeel;
}

inline void styleComponentForTheme(juce::Component& c)
{
    if (auto* label = dynamic_cast<juce::Label*>(&c))
    {
        const bool caption = (bool) label->getProperties()["polyCaption"];
        const bool dimmed = (bool) label->getProperties()["polyCentreDimmed"];
        label->setColour(juce::Label::textColourId,
                         caption ? accent
                                 : (dimmed ? dimText.brighter(0.5f) : text));
    }
    else if (auto* slider = dynamic_cast<juce::Slider*>(&c))
    {
        slider->setColour(juce::Slider::backgroundColourId, outline);
        slider->setColour(juce::Slider::trackColourId, accent.withAlpha(0.35f));
        slider->setColour(juce::Slider::thumbColourId, accent);
        slider->setColour(juce::Slider::textBoxTextColourId, text);
        slider->setColour(juce::Slider::textBoxOutlineColourId,
                          juce::Colours::transparentBlack);
        slider->setColour(juce::Slider::textBoxBackgroundColourId,
                          juce::Colours::transparentBlack);
        slider->setColour(juce::Slider::textBoxHighlightColourId,
                          accent.withAlpha(0.25f));
    }
    else if (auto* combo = dynamic_cast<juce::ComboBox*>(&c))
    {
        combo->setColour(juce::ComboBox::backgroundColourId, control);
        combo->setColour(juce::ComboBox::textColourId, text);
        combo->setColour(juce::ComboBox::outlineColourId, outline);
        combo->setColour(juce::ComboBox::arrowColourId, accent);
    }
    else if (auto* editor = dynamic_cast<juce::TextEditor*>(&c))
    {
        editor->setColour(juce::TextEditor::backgroundColourId,
                          juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::textColourId,
                          atariLook ? text : dimText);
        editor->setColour(juce::TextEditor::outlineColourId,
                          juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::highlightColourId,
                          accent.withAlpha(0.25f));
        editor->applyFontToAllText(editor->getFont());
    }
    else if (auto* button = dynamic_cast<juce::TextButton*>(&c))
    {
        button->setColour(juce::TextButton::buttonColourId, control);
        button->setColour(juce::TextButton::buttonOnColourId, accent);
        button->setColour(juce::TextButton::textColourOffId, accent);
        button->setColour(juce::TextButton::textColourOnId, background);
        button->setColour(juce::ComboBox::outlineColourId, outline);
    }

    for (auto* child : c.getChildren())
        styleComponentForTheme(*child);
}

} // namespace polytheme
