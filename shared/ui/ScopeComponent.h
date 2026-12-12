#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>

#include "../UiTheme.h"

namespace polyui
{
using namespace polytheme;

// Scope modes: 0 = PRE, 1 = POST, 2 = LFO (the selected LFO tab).
template <typename ProcessorType>
int scopeModeFor(ProcessorType& processor)
{
    const auto* lfo = processor.apvts.getRawParameterValue("scopeLfo");

    if (lfo != nullptr && lfo->load() > 0.5f)
        return 2;

    const auto* post = processor.apvts.getRawParameterValue("scopePost");
    return (post != nullptr && post->load() > 0.5f) ? 1 : 0;
}

template <typename ProcessorType>
void setScopeMode(ProcessorType& processor, int mode)
{
    mode = juce::jlimit(0, 2, mode);

    if (auto* lfo = processor.apvts.getParameter("scopeLfo"))
        lfo->setValueNotifyingHost(mode == 2 ? 1.0f : 0.0f);

    if (mode < 2)
        if (auto* post = processor.apvts.getParameter("scopePost"))
            post->setValueNotifyingHost(mode == 1 ? 1.0f : 0.0f);
}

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
        const int active = scopeModeFor(processor);
        static const juce::StringArray labels{ "PRE", "POST", "LFO" };

        const auto normalFont = juce::Font(juce::FontOptions(10.0f));
        const auto boldFont = juce::Font(juce::FontOptions(10.0f, juce::Font::bold));
        const int cellWidth = juce::jmax(1, r.getWidth() / labels.size());

        for (int i = 0; i < labels.size(); ++i)
        {
            const int x0 = r.getX() + i * cellWidth;
            const int x1 = i == labels.size() - 1 ? r.getRight()
                                                  : r.getX() + (i + 1) * cellWidth;
            juce::Rectangle<int> area(x0, r.getY(), x1 - x0, r.getHeight());
            const bool isActive = i == active;
            const auto& font = isActive ? boldFont : normalFont;
            const auto textArea = area.withTrimmedRight(2);

            g.setFont(font);
            g.setColour(isActive ? polytheme::text : dimText);
            g.drawText(labels[i], textArea, juce::Justification::centredRight,
                       false);

            if (isActive)
            {
                const float width =
                    juce::GlyphArrangement::getStringWidth(font, labels[i]);
                const float right = (float)textArea.getRight();
                const float underlineY = (float)area.getBottom() - 2.0f;
                g.fillRect(juce::Rectangle<float>(
                    right - width, underlineY, width, 2.0f));
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int mode = juce::jlimit(
            0, 2, e.getPosition().x * 3 / juce::jmax(1, getWidth()));
        setScopeMode(processor, mode);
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
        setScopeMode(processor, (scopeModeFor(processor) + 1) % 3);
        pathSwitch.repaint();
        repaint();
    }

    void resized() override
    {
        const int switchWidth = juce::jmin(102, getWidth());

        // Line the switch up with the frame title: the title is drawn in a
        // 13 px box starting at y = 6, so its text centre sits at y = 12.5.
        if (framed)
            pathSwitch.setBounds(getWidth() - switchWidth, 5, switchWidth, 14);
        else
            pathSwitch.setBounds(getWidth() - switchWidth, 3, switchWidth, 16);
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

        auto plot = framed ? r.reduced(8.0f, 6.0f) : r.reduced(6.0f, 22.0f);

        // Leave room for the PRE/POST/LFO switch above the waveform and centre
        // the plot in the remaining area.
        if (framed)
            plot.removeFromTop(12.0f);

        const int scopeMode = scopeModeFor(processor);
        const bool lfoMode = scopeMode >= 2;

        // Never draw samples recorded for another source (e.g. the PRE audio
        // trace) after switching to LFO. The audio thread clears the buffer,
        // but the display can repaint before the next audio block arrives.
        const int recordedSource = processor.getScopeRecordedSource();
        const int expectedSource =
            lfoMode ? processor.getScopeLfoIndex() : 0;

        if (recordedSource >= 0 && recordedSource != expectedSource)
            return;

        const double sampleRate = lfoMode ? processor.getScopeLfoSampleRate()
                                          : processor.getScopeSampleRate();
        const float frequency = juce::jmax(0.01f, processor.getScopeFrequency());
        const double period = sampleRate / (double)frequency;

        int window = (int)(period * 3.0);
        window = juce::jlimit(64, lfoMode ? 32000 : 8192, window);

        std::array<float, 32768> data{};

        // Keep enough history for the trigger search, but not more than
        // necessary so the display stays reasonably close to "live".
        int readCount = 0;

        if (lfoMode)
            readCount = juce::jlimit(64, (int)data.size(), window + 8);
        else
            readCount = juce::jlimit(
                8192, (int)data.size(),
                window + (int)(period * 2.0) + 8);

        const int count = processor.readScopeSamples(data.data(), readCount);

        if (count < 64)
        {
            if (!lfoMode)
                paintWelcome(g, plot);

            return;
        }

        // `window` stays the nominal span of the plot. When less history is
        // available (right after a source switch) the trace grows in from the
        // right instead of stretching the few samples over the whole plot.
        const int sampleSpan = window;

        float peak = 1.0f;
        float posPeak = 0.0f;
        float negPeak = 0.0f;

        if (!lfoMode)
        {
            float mean = 0.0f;
            for (int i = 0; i < count; ++i)
                mean += data[(size_t)i];
            mean /= (float)count;

            for (int i = 0; i < count; ++i)
            {
                data[(size_t)i] -= mean;
                posPeak = juce::jmax(posPeak, data[(size_t)i]);
                negPeak = juce::jmax(negPeak, -data[(size_t)i]);
            }

            peak = juce::jmax(posPeak, negPeak);

            if (peak < 1.0e-6f)
            {
                paintWelcome(g, plot);
                return;
            }

            // From the first note on the greeting is gone for good.
            hasSound = true;
            finishWelcome();
        }

        // The LFO trace deliberately keeps its absolute zero line. Removing a
        // per-window mean here would make the whole waveform drift up and down
        // while the fade in/out changes the amplitude.
        int trigger = juce::jmax(0, count - window - 1);

        if (!lfoMode)
        {
            // Plaits/Braids waveforms can cross zero several times per cycle. A
            // low threshold would pick a different wiggle almost every frame,
            // so the picture would never settle. Trigger on a high level (75 %
            // of the smaller peak) instead: for periodic tones this is the main
            // upstroke and gives a stable image. Quiet/noisy models fall back to
            // the old low threshold.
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
            trigger = findTrigger(juce::jmax(0.002f, usablePeak * 0.75f));

            if (trigger < 0)
                trigger = findTrigger(juce::jmax(0.0005f, peak * 0.05f));

            if (trigger < 0)
                trigger = juce::jmax(0, count - window - 1);
        }

        if (trigger + window >= count)
            trigger = juce::jmax(0, count - window - 1);

        g.setColour(outline);
        g.drawHorizontalLine((int)plot.getCentreY(), plot.getX(), plot.getRight());

        const float displayGain =
            lfoMode ? (plot.getHeight() * 0.45f)
                    : (plot.getHeight() * 0.45f) / juce::jmax(0.05f, peak);

        juce::Path path;

        const int available = juce::jlimit(0, sampleSpan + 1, count - trigger);
        const float xStep =
            plot.getWidth() / (float)juce::jmax(1, sampleSpan);

        for (int i = 0; i < available; ++i)
        {
            const int index = trigger + i;
            const float x = plot.getRight() - (float)(available - 1 - i) * xStep;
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

            // No space glyphs between the letters and no extra tracking: the
            // greeting uses the font's natural, much tighter spacing.
            welcomeWord = word;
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

        // One pass takes about 2.2 s, after a 3 s pause.
        constexpr double delayMs = 3000.0;
        constexpr double passMs = 2200.0;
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
        g.fillPath(welcomeGlyphPath, transform);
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
