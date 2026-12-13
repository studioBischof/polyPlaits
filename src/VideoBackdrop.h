#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "PlaitsThemeData.h"
#include "UiTheme.h"

// Looping clip behind the "Video" GUI theme. The plug-in cannot decode MP4 at
// runtime, so the frames are baked into a compact JPEG blob (see
// tools/pack-theme-video.ps1). Playback runs forward and then backward, which
// hides the fact that the source clip has no seamless loop point.
class VideoBackdrop : public juce::Component, private juce::Timer
{
public:
    VideoBackdrop()
    {
        // Purely decorative: never steal mouse events from the controls above.
        setInterceptsMouseClicks(false, false);
        setOpaque(true);
        loadIndex();
    }

    ~VideoBackdrop() override { stopTimer(); }

    bool isReady() const noexcept { return frameCount > 0; }


    // Starts at the first frame. Called when the video theme is selected and
    // when the editor becomes visible again.
    void startPlayback()
    {
        stopTimer();

        if (! isReady())
            return;

        playhead = 0;
        direction = 1;
        updateFrame();

        // Half the source rate: the pan already moves slowly, and the lower
        // rate keeps the JPEG decoding load on the message thread small.
        startTimer(juce::roundToInt(1000.0 / (fps * kSpeed)));
    }

    void stopPlayback() { stopTimer(); }

    void paint(juce::Graphics& g) override
    {
        // If the first frame has not been decoded yet (e.g. a snapshot is
        // taken before the editor is shown), decode it here so the clip is
        // never missing from the first paint.
        if (! currentImage.isValid() && isReady())
        {
            auto frame = decodeFrame(playhead);

            if (frame.isValid())
            {
                currentImage = std::move(frame);
                decodedFrame = playhead;
            }
        }

        if (! currentImage.isValid())
        {
            g.fillAll(polytheme::background);
            return;
        }

        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        // fillDestination scales to cover the window and crops the overflow.
        g.drawImage(currentImage, getLocalBounds().toFloat(),
                    juce::RectanglePlacement::fillDestination, false);

        // Optional colour cast for the background. A mid-bright, saturated
        // overlay keeps the forest texture visible instead of replacing it.
        if (polytheme::backdropTintHue >= 0.0f)
        {
            g.setColour(juce::Colour::fromHSV(
                polytheme::backdropTintHue / 360.0f, 0.85f, 0.9f, 0.28f));
            g.fillRect(getLocalBounds());
        }

        // The 100% setting keeps the original ~22% wash; the value is relative
        // to the theme's base background brightness.
        const float factor =
            0.78f * (polytheme::backdropBrightness
                     / juce::jmax(0.01f, polytheme::backdropBaseValue));

        if (factor < 1.0f)
            g.setColour(juce::Colours::black.withAlpha(
                juce::jlimit(0.0f, 0.85f, 1.0f - factor)));
        else
            g.setColour(juce::Colours::white.withAlpha(
                juce::jlimit(0.0f, 0.6f, (factor - 1.0f) * 1.5f)));

        if (factor != 1.0f)
            g.fillRect(getLocalBounds());
    }

private:
    // Playback speed relative to the frame rate stored in the blob.
    static constexpr double kSpeed = 0.5;
    static constexpr uint32_t kMaxFrames = 4000;
    static constexpr int kHeaderSize = 20;

    void timerCallback() override
    {
        if (! isReady())
            return;

        if (frameCount > 1)
        {
            // Ping-pong with the end frames shown once: 0, 1, ... N-1,
            // N-2, ... 1, 0, ... so the loop has no repeated frame.
            if (direction > 0)
            {
                if (playhead == frameCount - 1)
                {
                    direction = -1;
                    --playhead;
                }
                else
                {
                    ++playhead;
                }
            }
            else
            {
                if (playhead == 0)
                {
                    direction = 1;
                    ++playhead;
                }
                else
                {
                    --playhead;
                }
            }
        }

        updateFrame();
    }

    void updateFrame()
    {
        if (playhead == decodedFrame)
            return;

        auto frame = decodeFrame(playhead);

        if (! frame.isValid())
            return;

        currentImage = std::move(frame);
        decodedFrame = playhead;
        repaint();
    }

    void loadIndex()
    {
        const auto* data = PlaitsTheme::forest_960_bin;
        const auto size = (size_t) PlaitsTheme::forest_960_binSize;

        if (data == nullptr || size < (size_t) kHeaderSize)
            return;

        juce::MemoryInputStream in(data, size, false);

        char magic[4] = {};

        if (in.read(magic, 4) != 4 || std::memcmp(magic, "PPVF", 4) != 0)
            return;

        if (in.readShortBigEndian() != 1)
            return;

        fps = juce::jlimit(1, 60, (int) in.readShortBigEndian());

        const auto count = (uint32_t) in.readIntBigEndian();
        const auto frameWidth = (uint32_t) in.readIntBigEndian();
        const auto frameHeight = (uint32_t) in.readIntBigEndian();

        if (count == 0 || count > kMaxFrames
            || frameWidth == 0 || frameHeight == 0)
            return;

        const auto indexBytes = (size_t) count * sizeof(uint32_t);

        if ((size_t) kHeaderSize + indexBytes > size)
            return;

        std::vector<uint32_t> sizes;
        sizes.reserve(count);
        uint64_t payload = 0;

        for (uint32_t i = 0; i < count; ++i)
        {
            const auto frameSize = (uint32_t) in.readIntBigEndian();
            sizes.push_back(frameSize);
            payload += frameSize;
        }

        if ((uint64_t) kHeaderSize + indexBytes + payload > (uint64_t) size)
            return;

        // Precompute the absolute offset of every frame so decoding is a
        // single pointer lookup.
        offsets.reserve(count);
        uint64_t offset = (uint64_t) kHeaderSize + indexBytes;

        for (uint32_t i = 0; i < count; ++i)
        {
            offsets.push_back((uint32_t) offset);
            offset += sizes[(size_t) i];
        }

        blob = data;
        frameSizes = std::move(sizes);
        frameCount = (int) count;
    }

    juce::Image decodeFrame(int index) const
    {
        if (blob == nullptr || index < 0 || index >= frameCount)
            return {};

        return juce::ImageFileFormat::loadFrom(
            blob + offsets[(size_t) index],
            (size_t) frameSizes[(size_t) index]);
    }

    const char* blob = nullptr;
    std::vector<uint32_t> frameSizes;
    std::vector<uint32_t> offsets;
    int frameCount = 0;
    int fps = 15;
    int playhead = 0;
    int direction = 1;
    int decodedFrame = -1;
    juce::Image currentImage;
};
