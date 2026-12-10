#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>

#include "../UiTheme.h"

namespace polyui
{
using namespace polytheme;

template <typename ProcessorType>
class ScopePathSwitchT : public juce::Component
{
public:
    explicit ScopePathSwitchT(ProcessorType& p)
        : processor(p)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        const auto* param = processor.apvts.getRawParameterValue("scopePost");
        const bool post = param != nullptr && param->load() > 0.5f;

        const int midX = r.getX() + r.getWidth() / 2;
        auto left = r.withRight(midX).reduced(2, 0);
        auto right = r.withLeft(midX + 1).reduced(2, 0);

        // No frame around the switch: only the active label is underlined.
        const auto normalFont = juce::Font(juce::FontOptions(10.0f));
        const auto boldFont = juce::Font(juce::FontOptions(10.0f, juce::Font::bold));

        auto drawSide = [&](const juce::String& labelText,
                            juce::Rectangle<int> area, bool active)
        {
            const auto& font = active ? boldFont : normalFont;
            g.setFont(font);
            g.setColour(active ? polytheme::text : dimText);
            g.drawText(labelText, area, juce::Justification::centred);

            if (active)
            {
                const float width =
                    juce::GlyphArrangement::getStringWidth(font, labelText);
                const float centreX = (float)area.getCentreX();
                const float underlineY = (float)area.getBottom() - 2.0f;
                g.fillRect(juce::Rectangle<float>(
                    centreX - width * 0.5f, underlineY, width, 2.0f));
            }
        };

        drawSide("PRE", left, !post);
        drawSide("POST", right, post);
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (auto* param = processor.apvts.getParameter("scopePost"))
            param->setValueNotifyingHost(param->getValue() > 0.5f ? 0.0f : 1.0f);

        repaint();
    }

private:
    ProcessorType& processor;
};

template <typename ProcessorType>
class ScopeComponentT : public juce::Component, private juce::Timer
{
public:
    explicit ScopeComponentT(ProcessorType& p)
        : processor(p), pathSwitch(p)
    {
        setInterceptsMouseClicks(true, true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible(pathSwitch);
        startTimerHz(30);
    }

    ~ScopeComponentT() override { stopTimer(); }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (auto* param = processor.apvts.getParameter("scopePost"))
            param->setValueNotifyingHost(param->getValue() > 0.5f ? 0.0f : 1.0f);

        pathSwitch.repaint();
        repaint();
    }

    void resized() override
    {
        if (framed)
            pathSwitch.setBounds(getWidth() - 70, 4, 70, 16);
        else
            pathSwitch.setBounds(getWidth() - 74, 3, 70, 18);
    }

    // When the scope lives inside a section frame the frame supplies border and
    // title, so only the waveform is drawn.
    void setFramed(bool shouldBeFramed)
    {
        framed = shouldBeFramed;
        resized();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        // A note ends the greeting immediately, even while the displayed
        // signal is still silent (for example behind a slow filter envelope).
        const auto noteOns = processor.getNoteOnCount();

        if (noteOns != lastNoteOnCount)
        {
            lastNoteOnCount = noteOns;
            hasSound = true;
            finishWelcome();
        }

        auto r = getLocalBounds().toFloat();

        if (!framed)
        {
            g.setColour(panel);
            g.fillRect(r);
            g.setColour(outline);
            g.drawRect(r.reduced(0.5f), 1.0f);

            g.setColour(dimText);
            g.setFont(juce::Font(juce::FontOptions(10.0f)));
            g.drawText("SCOPE", 8, 5, 60, 12, juce::Justification::centredLeft);
        }

        auto plot = framed ? r.reduced(6.0f, 8.0f) : r.reduced(6.0f, 22.0f);

        // Leave a header strip for PRE/POST above the waveform.
        if (framed)
            plot.removeFromTop(18.0f);

        const double sampleRate = processor.getScopeSampleRate();
        const float frequency = juce::jmax(20.0f, processor.getScopeFrequency());
        const double period = sampleRate / (double)frequency;

        int window = (int)(period * 3.0);
        window = juce::jlimit(64, 8192, window);

        std::array<float, 16384> data{};

        // Keep enough history for the trigger search, but not more than
        // necessary so the display stays reasonably close to "live".
        const int readCount = juce::jlimit(
            8192, (int)data.size(),
            window + (int)(period * 2.0) + 8);

        const int count = processor.readScopeSamples(data.data(), readCount);

        if (count < 64)
        {
            paintWelcome(g, plot);
            return;
        }

        window = juce::jmin(window, count - 2);

        float mean = 0.0f;
        for (int i = 0; i < count; ++i)
            mean += data[(size_t)i];
        mean /= (float)count;

        float posPeak = 0.0f;
        float negPeak = 0.0f;

        for (int i = 0; i < count; ++i)
        {
            data[(size_t)i] -= mean;
            posPeak = juce::jmax(posPeak, data[(size_t)i]);
            negPeak = juce::jmax(negPeak, -data[(size_t)i]);
        }

        const float peak = juce::jmax(posPeak, negPeak);

        if (peak < 1.0e-6f)
        {
            paintWelcome(g, plot);
            return;
        }

        // From the first note on the greeting is gone for good.
        hasSound = true;
        finishWelcome();

        // Plaits/Braids waveforms can cross zero several times per cycle. A low
        // threshold would pick a different wiggle almost every frame, so the
        // picture would never settle. Trigger on a high level (75 % of the
        // smaller peak) instead: for periodic tones this is the main upstroke
        // and gives a stable image. Quiet/noisy models fall back to the old
        // low threshold.
        auto findTrigger = [&](float threshold)
        {
            bool armed = false;

            for (int i = 1; i < count - window; ++i)
            {
                if (data[(size_t)i] < -threshold)
                    armed = true;
                else if (armed && data[(size_t)i] > threshold)
                    return i;
            }

            return -1;
        };

        const float usablePeak = juce::jmin(posPeak, negPeak);
        int trigger = findTrigger(juce::jmax(0.002f, usablePeak * 0.75f));

        if (trigger < 0)
            trigger = findTrigger(juce::jmax(0.0005f, peak * 0.05f));

        if (trigger < 0)
            trigger = juce::jmax(0, count - window - 1);

        if (trigger + window >= count)
            trigger = juce::jmax(0, count - window - 1);

        g.setColour(outline);
        g.drawHorizontalLine((int)plot.getCentreY(), plot.getX(), plot.getRight());

        const float displayGain =
            (plot.getHeight() * 0.45f) / juce::jmax(0.05f, peak);

        juce::Path path;

        for (int i = 0; i <= window; ++i)
        {
            const int index = trigger + i;
            if (index >= count)
                break;

            const float x = plot.getX()
                            + plot.getWidth() * (float)i / (float)juce::jmax(1, window);
            const float y = plot.getCentreY()
                            - juce::jlimit(-peak * 1.2f, peak * 1.2f,
                                           data[(size_t)index])
                                  * displayGain;

            if (i == 0)
                path.startNewSubPath(x, y);
            else
                path.lineTo(x, y);
        }

        g.setColour(accent);
        g.strokePath(path, juce::PathStrokeType(1.2f));
    }

private:
    // Until the first note the scope greets with a scrolling line of text.
    void paintWelcome(juce::Graphics& g, juce::Rectangle<float> plot)
    {
        if (hasSound || welcomeDone)
            return;

        // The greeting waits a moment after the editor opens, so the window has
        // settled before the word starts moving.
        if (welcomeStartMs <= 0.0)
            welcomeStartMs = juce::Time::getMillisecondCounterHiRes();

        if (welcomeWord.isEmpty())
        {
            static const juce::StringArray words{
                "HELLO", "HALLO", "HOLA", "CIAO",
                juce::String::fromUTF8("OL\xC3\x81"), "HEJ",
                "BONJOUR", "SALUT", "AHOJ", "HEI",
                juce::String::fromUTF8("CZE\xC5\x9A\xC4\x86"), "MERHABA"
            };

            const auto word =
                words[juce::Random::getSystemRandom().nextInt(words.size())];
            juce::String spaced;

            for (int i = 0; i < word.length(); ++i)
            {
                if (i > 0)
                    spaced += " ";

                spaced += juce::String::charToString(word[i]);
            }

            welcomeWord = spaced;
        }

        welcomeActive = true;

        // Build the glyph outline once per plot height instead of every frame.
        if (welcomeGlyphPath.isEmpty()
            || std::abs(welcomeGlyphHeight - plot.getHeight()) > 0.5f)
        {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(
                juce::Font(juce::FontOptions(
                    100.0f, juce::Font::bold | juce::Font::italic)),
                welcomeWord, 0.0f, 0.0f);

            juce::Path path;
            glyphs.createPath(path);

            const auto bounds = path.getBounds();

            if (bounds.getWidth() <= 0.0f || bounds.getHeight() <= 0.0f)
                return;

            path.applyTransform(juce::AffineTransform::scale(
                plot.getHeight() * 0.84f / bounds.getHeight()));

            welcomeGlyphPath = std::move(path);
            welcomeGlyphHeight = plot.getHeight();
        }

        const auto bounds = welcomeGlyphPath.getBounds();

        // One pass takes about 3 s, after a 3 s pause.
        constexpr double delayMs = 3000.0;
        constexpr double passMs = 3000.0;
        const float cycle = bounds.getWidth() + plot.getWidth() + 40.0f;

        const double elapsed = juce::Time::getMillisecondCounterHiRes()
                               - welcomeStartMs - delayMs;

        if (elapsed <= 0.0)
            return;

        const float x = plot.getRight() + 20.0f
                        - (float)(elapsed * (double)cycle / passMs);

        // The greeting runs through only once; afterwards the scope stays empty
        // until the first note arrives.
        if (x + bounds.getWidth() < plot.getX() - 20.0f)
        {
            finishWelcome();
            return;
        }

        // A little below the centre so the letters keep clear of PRE/POST.
        const auto transform = juce::AffineTransform::translation(
            x - bounds.getX(), plot.getCentreY() + 6.0f - bounds.getCentreY());

        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(plot.toNearestInt());
        g.setColour(accent);
        g.strokePath(welcomeGlyphPath, juce::PathStrokeType(1.2f), transform);
    }

    void finishWelcome()
    {
        if (! welcomeActive)
            return;

        welcomeActive = false;
        welcomeDone = true;
    }

    void timerCallback() override
    {
        pathSwitch.repaint();
        repaint();
    }

    ScopePathSwitchT<ProcessorType> pathSwitch;
    ProcessorType& processor;
    bool framed = false;
    bool hasSound = false;
    bool welcomeDone = false;
    bool welcomeActive = false;
    double welcomeStartMs = 0.0;
    juce::uint32 lastNoteOnCount = 0;
    juce::String welcomeWord;
    juce::Path welcomeGlyphPath;
    float welcomeGlyphHeight = -1.0f;
};

} // namespace polyui
