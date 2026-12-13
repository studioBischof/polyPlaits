#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>

#include <cstdlib>
#include <iostream>
#include <vector>

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    // Development helper: render one GUI theme to a PNG. Usage:
    //   MacroSixRender --theme-snapshot out.png [themeIndex]
    if (argc > 1 && juce::String(argv[1]) == "--theme-snapshot")
    {
        const juce::String outName = argc > 2 ? argv[2] : "theme_snapshot.png";
        const int theme = argc > 3 ? std::atoi(argv[3]) : 3;
        const float brightness = argc > 4 ? (float) std::atof(argv[4]) : 100.0f;
        const float tint = argc > 5 ? (float) std::atof(argv[5]) : -1.0f;
        const bool showSettings = argc > 6 ? std::atoi(argv[6]) != 0 : false;
        const float backdropBrightness =
            argc > 7 ? (float) std::atof(argv[7]) : -999.0f;
        const float backdropTint =
            argc > 8 ? (float) std::atof(argv[8]) : -1.0f;
        const float textSaturation =
            argc > 9 ? (float) std::atof(argv[9]) : 45.0f;
        const float backdropSaturation =
            argc > 10 ? (float) std::atof(argv[10]) : 35.0f;

        // Both objects are large enough to overflow the stack.
        auto processor = std::make_unique<MacroSixAudioProcessor>();
        processor->apvts.state.setProperty("theme", theme, nullptr);
        processor->apvts.state.setProperty(
            "textBrightness" + juce::String(theme), brightness, nullptr);
        processor->apvts.state.setProperty("textTint" + juce::String(theme),
                                           tint, nullptr);
        processor->apvts.state.setProperty(
            "textSaturation" + juce::String(theme), textSaturation, nullptr);

        if (backdropBrightness > -900.0f)
            processor->apvts.state.setProperty(
                "backdropBrightness" + juce::String(theme), backdropBrightness,
                nullptr);

        processor->apvts.state.setProperty(
            "backdropTint" + juce::String(theme), backdropTint, nullptr);
        processor->apvts.state.setProperty(
            "backdropSaturation" + juce::String(theme), backdropSaturation,
            nullptr);
        processor->apvts.state.setProperty("settingsOpen", showSettings, nullptr);

        auto editor = std::make_unique<MacroSixEditor>(*processor);
        editor->setSize(1220, 696);
        editor->setVisible(true);

        const auto image =
            editor->createComponentSnapshot(editor->getLocalBounds());
        const auto outFile =
            juce::File::getCurrentWorkingDirectory().getChildFile(outName);

        // FileOutputStream appends instead of truncating on this JUCE version.
        outFile.deleteFile();
        juce::FileOutputStream stream(outFile);

        if (stream.openedOk())
            juce::PNGImageFormat().writeImageToStream(image, stream);

        std::cout << "theme=" << theme
                  << " activeTheme=" << polytheme::activeTheme
                  << " videoBackground=" << (int) polytheme::videoBackground
                  << " -> " << outFile.getFullPathName() << "\n";
        return 0;
    }

    const float cutoff = argc > 1 ? (float)std::atof(argv[1]) : 70.1f;
    const float resonance = argc > 2 ? (float)std::atof(argv[2]) : 0.425f;
    const float egAmount = argc > 3 ? (float)std::atof(argv[3]) : 0.5f;
    const int note = argc > 4 ? std::atoi(argv[4]) : 60;
    const juce::String outName = argc > 5 ? argv[5] : "polyplaits_render.wav";
    const int filterSubtype = argc > 6 ? std::atoi(argv[6]) : 2;
    const int modSource = argc > 7 ? std::atoi(argv[7]) : 0;
    const int modDest = argc > 8 ? std::atoi(argv[8]) : 0;
    const float modAmount = argc > 9 ? (float)std::atof(argv[9]) : 0.0f;
    const float ampAttackArg = argc > 10 ? (float)std::atof(argv[10]) : 0.18f;
    const float filterAttackArg = argc > 11 ? (float)std::atof(argv[11]) : 0.004f;
    const int retrigger = argc > 12 ? std::atoi(argv[12]) : 0;
    const int filterTypeArg = argc > 13 ? std::atoi(argv[13]) : 0;
    const int ladderSubtypeArg = argc > 14 ? std::atoi(argv[14]) : 0;
    const float driveArg = argc > 15 ? (float)std::atof(argv[15]) : 0.0f;
    const int chordSize = argc > 16 ? juce::jmax(1, std::atoi(argv[16])) : 1;
    const float ampReleaseArg = argc > 17 ? (float)std::atof(argv[17]) : 0.746f;
    const float filterReleaseArg = argc > 18 ? (float)std::atof(argv[18]) : 0.204f;
    const int voiceCountArg = argc > 19 ? std::atoi(argv[19]) : 6;
    const int stealModeArg = argc > 20 ? std::atoi(argv[20]) : 1;
    const int envModeArg = argc > 21 ? std::atoi(argv[21]) : 0;
    const int sustainArg = argc > 22 ? std::atoi(argv[22]) : 0;
    const int obxd2SubtypeArg = argc > 23 ? std::atoi(argv[23]) : 0;
    const int obxd4SubtypeArg = argc > 24 ? std::atoi(argv[24]) : 3;
    const int filterModeArg = argc > 25 ? std::atoi(argv[25]) : 0;
    const float filterDecayArg = argc > 26 ? (float)std::atof(argv[26]) : 0.428f;
    const float filterSustainArg = argc > 27 ? (float)std::atof(argv[27]) : 0.307f;
    const float velocityToAmpArg = argc > 28 ? (float)std::atof(argv[28]) : 1.0f;
    const int oscTriggerArg = argc > 29 ? std::atoi(argv[29]) : 0;
    const int velocityArg = argc > 30 ? std::atoi(argv[30]) : 100;
    const int shapeArg = argc > 31 ? std::atoi(argv[31]) : 0;
    const float spreadArg = argc > 32 ? (float)std::atof(argv[32]) : 0.5f;
    const float lfoToAmpArg = argc > 33 ? (float)std::atof(argv[33]) : 0.0f;

    auto processor = std::make_unique<MacroSixAudioProcessor>();

    if (argc > 1 && juce::String(argv[1]) == "--preset-render")
    {
        const juce::String presetName = argc > 2 ? argv[2] : "Rings.xml";
        const juce::String outName = argc > 3 ? argv[3] : "preset_render.wav";
        const int presetNote = argc > 4 ? std::atoi(argv[4]) : 60;
        const int presetChord = argc > 5 ? juce::jmax(1, std::atoi(argv[5])) : 1;

        auto presetFile = juce::File::getCurrentWorkingDirectory().getChildFile(presetName);

        if (!presetFile.existsAsFile())
            presetFile = juce::File(presetName);

        auto xml = juce::XmlDocument::parse(presetFile);

        if (xml == nullptr)
        {
            std::cerr << "Could not read preset " << presetFile.getFullPathName() << "\n";
            return 1;
        }

        processor->loadState(juce::ValueTree::fromXml(*xml));
        processor->setPlayConfigDetails(0, 2, sampleRate, blockSize);
        processor->prepareToPlay(sampleRate, blockSize);

        juce::AudioBuffer<float> buffer(2, blockSize);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, presetNote, (juce::uint8)100), 0);

        for (int i = 1; i < presetChord; ++i)
            midi.addEvent(juce::MidiMessage::noteOn(1, presetNote + i, (juce::uint8)100), 0);

        const auto outFile = juce::File::getCurrentWorkingDirectory().getChildFile(outName);
        outFile.deleteFile();

        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::FileOutputStream> stream(outFile.createOutputStream());

        if (stream == nullptr)
        {
            std::cerr << "Could not create output file\n";
            return 1;
        }

        std::unique_ptr<juce::AudioFormatWriter> writer(
            wavFormat.createWriterFor(stream.get(), sampleRate, 2, 24, {}, 0));

        if (writer != nullptr)
            stream.release();

        const int totalBlocks = (int)(sampleRate * 2.0 / blockSize);
        const int releaseBlock = (int)(sampleRate * 1.0 / blockSize);
        float peak = 0.0f;
        float rms = 0.0f;
        int rmsBlocks = 0;

        for (int block = 0; block < totalBlocks; ++block)
        {
            if (block == releaseBlock)
            {
                for (int i = 0; i < presetChord; ++i)
                    midi.addEvent(juce::MidiMessage::noteOff(1, presetNote + i), 0);
            }

            buffer.clear();
            processor->processBlock(buffer, midi);
            midi.clear();

            peak = juce::jmax(peak, buffer.getMagnitude(0, 0, blockSize));
            rms += buffer.getRMSLevel(0, 0, blockSize);
            ++rmsBlocks;

            if (writer != nullptr)
                writer->writeFromAudioSampleBuffer(buffer, 0, blockSize);
        }

        if (writer != nullptr)
            writer.reset();

        std::cout << "Wrote " << outFile.getFullPathName() << "\n";
        std::cout << "Peak: " << peak << "\n";
        std::cout << "RMS:  " << rms / (float)juce::jmax(1, rmsBlocks) << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-default")
    {
        auto value = [&](const char* id)
        {
            return processor->apvts.getRawParameterValue(id)->load();
        };

        std::cout << "filterType=" << value("filterType")
                  << " shape=" << value("shape")
                  << " cutoff=" << value("cutoff") << "\n";

        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());

        std::cout << "editorFilterType=" << value("filterType")
                  << " editorShape=" << value("shape") << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-bipolar")
    {
        auto makeState = [&](float harmonics, float morph, float timbre,
                             bool withMarker)
        {
            auto state = processor->apvts.copyState();

            for (auto child : state)
            {
                const auto id = child.getProperty("id").toString();

                if (id == "harmonics" || id == "morph" || id == "timbre")
                {
                    const float value = id == "harmonics" ? harmonics
                                        : id == "morph"   ? morph
                                                          : timbre;
                    child.setProperty("value", value, nullptr);
                }
            }

            if (withMarker)
            {
                state.setProperty("harmonicsOrder", 2, nullptr);
                state.setProperty("timbreOrder", 2, nullptr);
            }
            else
            {
                state.removeProperty("harmonicsOrder", nullptr);
                state.removeProperty("timbreOrder", nullptr);
            }

            state.removeProperty("bipolarDefaultsFixed", nullptr);

            return state;
        };

        processor->loadState(makeState(0.5f, 0.25f, 0.75f, false));
        std::cout << "legacy harmonics="
                  << processor->apvts.getRawParameterValue("harmonics")->load()
                  << " morph="
                  << processor->apvts.getRawParameterValue("morph")->load()
                  << " timbre="
                  << processor->apvts.getRawParameterValue("timbre")->load()
                  << " order="
                  << (int)processor->apvts.state.getProperty("harmonicsOrder", 0)
                  << "\n";

        processor->loadState(makeState(0.0f, -0.5f, -0.25f, true));
        std::cout << "current harmonics="
                  << processor->apvts.getRawParameterValue("harmonics")->load()
                  << " morph="
                  << processor->apvts.getRawParameterValue("morph")->load()
                  << " timbre="
                  << processor->apvts.getRawParameterValue("timbre")->load()
                  << "\n";

        processor->loadState(makeState(-1.0f, -1.0f, -0.99f, true));
        std::cout << "repaired harmonics="
                  << processor->apvts.getRawParameterValue("harmonics")->load()
                  << " morph="
                  << processor->apvts.getRawParameterValue("morph")->load()
                  << " timbre="
                  << processor->apvts.getRawParameterValue("timbre")->load()
                  << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-fullscreen")
    {
        auto editor =
            std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        editor->setSize(1220, 696);
        editor->resized();
        editor->setVisible(true);

        // The Size button is gone: a double click on the empty title bar
        // toggles fullscreen instead.
        MacroSixContent* titleBar = nullptr;
        std::function<void(juce::Component&)> walk = [&](juce::Component& c)
        {
            for (auto* child : c.getChildren())
            {
                if (auto* content = dynamic_cast<MacroSixContent*>(child))
                    titleBar = content;

                walk(*child);
            }
        };
        walk(*editor);

        const int beforeWidth = editor->getWidth();
        const int beforeHeight = editor->getHeight();

        auto doubleClickTitleBar = [&]
        {
            if (titleBar == nullptr)
                return;

            const juce::Point<float> pos(40.0f, 20.0f);
            const juce::Time now = juce::Time::getCurrentTime();
            const juce::MouseEvent e(
                juce::Desktop::getInstance().getMainMouseSource(), pos,
                juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f,
                0.0f, titleBar, titleBar, now, pos, now, 2, false);
            titleBar->mouseDoubleClick(e);
        };

        doubleClickTitleBar();

        std::cout << "before=" << beforeWidth << "x" << beforeHeight
                  << " full=" << editor->getWidth() << "x"
                  << editor->getHeight() << "\n";

        doubleClickTitleBar();

        std::cout << "restored=" << editor->getWidth() << "x"
                  << editor->getHeight() << "\n";

        return 0;
    }
    if (argc > 1 && juce::String(argv[1]) == "--check-latch")
    {
        auto setParam = [&](const char* id, float value)
        {
            if (auto* p = processor->apvts.getParameter(id))
                p->setValueNotifyingHost(p->convertTo0to1(value));
        };

        setParam("latch", 1.0f);
        setParam("ampSustain", 1.0f);
        setParam("filterSustain", 1.0f);
        setParam("ampRelease", 0.05f);
        setParam("filterRelease", 0.05f);

        processor->prepareToPlay(48000.0, 512);

        juce::AudioBuffer<float> buffer(2, 512);
        juce::MidiBuffer midi;

        auto renderBlocks = [&](int blocks, int note, bool noteOn, bool noteOff)
        {
            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();

                if (b == 0)
                {
                    if (noteOn)
                        midi.addEvent(juce::MidiMessage::noteOn(1, note, (juce::uint8)100), 0);

                    if (noteOff)
                        midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
                }

                processor->processBlock(buffer, midi);
                midi.clear();
            }
        };

        renderBlocks(20, 60, true, false);
        renderBlocks(40, 60, false, true);

        float sustained = 0.0f;
        for (int b = 0; b < 10; ++b)
        {
            buffer.clear();
            processor->processBlock(buffer, midi);
            midi.clear();
            sustained += buffer.getRMSLevel(0, 0, 512);
        }
        sustained /= 10.0f;

        processor->killLatchedNotes();
        renderBlocks(40, 60, false, false);

        float killed = 0.0f;
        for (int b = 0; b < 10; ++b)
        {
            buffer.clear();
            processor->processBlock(buffer, midi);
            midi.clear();
            killed += buffer.getRMSLevel(0, 0, 512);
        }
        killed /= 10.0f;

        std::cout << "latched=" << sustained << " killed=" << killed << "\n";
        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-theme")
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        auto* macro = dynamic_cast<MacroSixEditor*>(editor.get());

        if (macro != nullptr)
        {
            macro->toggleTheme();
            macro->toggleTheme();
        }

        std::cout << "theme="
                  << (int)processor->apvts.state.getProperty("theme", -1) << "\n";

        juce::MemoryBlock state;
        processor->getStateInformation(state);
        const std::string xml((const char*)state.getData(), state.getSize());

        std::cout << "savedTheme="
                  << (xml.find("theme=\"0\"") != std::string::npos) << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-preset-theme")
    {
        auto editor =
            std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        auto* macro = dynamic_cast<MacroSixEditor*>(editor.get());

        if (macro == nullptr)
        {
            std::cout << "no editor\n";
            return 1;
        }

        macro->toggleTheme();
        macro->toggleTheme(); // 1 -> 0

        juce::MemoryBlock state;
        processor->getStateInformation(state);
        const std::string xml((const char*)state.getData(), state.getSize());
        std::cout << "stateHasTheme="
                  << (xml.find("theme=\"0\"") != std::string::npos) << "\n";

        auto tmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("polyPlaits_theme_test.xml");
        macro->savePresetToFile(tmp);

        auto presetXml = juce::XmlDocument::parse(tmp);
        std::cout << "presetHasTheme="
                  << (presetXml != nullptr && presetXml->hasAttribute("theme"))
                  << "\n";

        macro->toggleTheme(); // 2 -> 0
        macro->loadPresetFromFile(tmp);
        std::cout << "themeAfterLoad="
                  << (int)processor->apvts.state.getProperty("theme", -1) << "\n";

        tmp.deleteFile();
        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-preset-fade")
    {
        processor->setPlayConfigDetails(0, 2, sampleRate, blockSize);
        processor->prepareToPlay(sampleRate, blockSize);

        juce::AudioBuffer<float> buffer(2, blockSize);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);

        auto render = [&](int blocks)
        {
            float peak = 0.0f;

            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();
                processor->processBlock(buffer, midi);
                midi.clear();
                peak = juce::jmax(peak,
                                  buffer.getMagnitude(0, buffer.getNumSamples()));
            }

            return peak;
        };

        const float fullPeak = render(20);
        processor->beginPresetFadeOut();
        render(4);
        const float mutedPeak = render(4);
        processor->endPresetFadeOut();
        const float backPeak = render(8);

        std::cout << "full=" << fullPeak << " muted=" << mutedPeak
                  << " back=" << backPeak << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-undo")
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        auto* um = processor->apvts.undoManager;
        std::cout << "editor canUndo=" << (um != nullptr && um->canUndo()) << "\n";

        auto value = processor->apvts.getParameterAsValue("cutoff");

        std::cout << "before=" << (float)value.getValue()
                  << " canUndo=" << (um != nullptr && um->canUndo()) << "\n";

        value.setValue(1234.0);

        std::cout << "after=" << (float)value.getValue()
                  << " canUndo=" << (um != nullptr && um->canUndo()) << "\n";

        if (um != nullptr)
            um->undo();

        std::cout << "undo=" << (float)value.getValue()
                  << " canRedo=" << (um != nullptr && um->canRedo()) << "\n";

        if (um != nullptr)
            um->redo();

        std::cout << "redo=" << (float)value.getValue() << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-preset-title")
    {
        const juce::String presetName = argc > 2 ? argv[2] : "Rings.xml";

        // Simulate a host project that remembers the selected preset.
        processor->apvts.state.setProperty("preset", presetName, nullptr);

        juce::MemoryBlock state;
        processor->getStateInformation(state);

        {
            auto editor =
                std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
            auto* macro = dynamic_cast<MacroSixEditor*>(editor.get());

            std::cout << "selected="
                      << (macro != nullptr ? macro->selectedPresetName() : juce::String())
                      << "\n";
        }

        // Simulate a host restoring the state after the editor already exists.
        auto second = std::make_unique<MacroSixAudioProcessor>();
        auto editor =
            std::unique_ptr<juce::AudioProcessorEditor>(second->createEditor());
        auto* macro = dynamic_cast<MacroSixEditor*>(editor.get());

        second->setStateInformation((const void*)state.getData(),
                                    (int)state.getSize());

        if (macro != nullptr)
            macro->syncPresetSelection();

        std::cout << "restored="
                  << (macro != nullptr ? macro->selectedPresetName() : juce::String())
                  << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-preset")
    {
        const juce::String presetName = argc > 2 ? argv[2] : "Basic Saw.xml";
        auto presetFile = juce::File::getCurrentWorkingDirectory().getChildFile(presetName);

        if (!presetFile.existsAsFile())
            presetFile = juce::File(presetName);

        auto setPresetParam = [&](const char* id, float value)
        {
            if (auto* p = processor->apvts.getParameter(id))
                p->setValueNotifyingHost(p->convertTo0to1(value));
        };

        // Deliberately non-default values before loading an old preset.
        setPresetParam("velocityToAmp", 0.0f);
        setPresetParam("oscTrigger", 1.0f);
        setPresetParam("ladderSubtype", 5.0f);

        auto xml = juce::XmlDocument::parse(presetFile);

        if (xml == nullptr)
        {
            std::cerr << "Could not read preset " << presetFile.getFullPathName() << "\n";
            return 1;
        }

        processor->loadState(juce::ValueTree::fromXml(*xml));

        auto value = [&](const char* id)
        {
            return processor->apvts.getRawParameterValue(id)->load();
        };

        std::cout << "velocityToAmp=" << value("velocityToAmp")
                  << " oscTrigger=" << value("oscTrigger")
                  << " ladderSubtype=" << value("ladderSubtype")
                  << " lfoShape=" << value("lfoShape")
                  << " filterType=" << value("filterType") << "\n";

        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-value-label")
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        editor->setSize(1220, 696);
        editor->resized();

        auto findKnob = [](auto&& self, juce::Component& c,
                           const juce::String& title) -> MacroSixKnob*
        {
            if (auto* knob = dynamic_cast<MacroSixKnob*>(&c))
                for (auto* child : knob->getChildren())
                    if (auto* label = dynamic_cast<juce::Label*>(child))
                        if (label->getText().equalsIgnoreCase(title))
                            return knob;

            for (auto* child : c.getChildren())
                if (auto* found = self(self, *child, title))
                    return found;

            return nullptr;
        };

        auto checkKnob = [&](const juce::String& title) -> bool
        {
            auto* knob = findKnob(findKnob, *editor, title);

            if (knob == nullptr)
            {
                std::cout << title << ": knob not found\n";
                return false;
            }

            juce::Slider* slider = nullptr;
            std::vector<juce::Label*> labels;

            for (auto* child : knob->getChildren())
            {
                if (auto* l = dynamic_cast<juce::Label*>(child))
                    labels.push_back(l);

                if (auto* s = dynamic_cast<juce::Slider*>(child))
                    slider = s;
            }

            if (labels.empty() || slider == nullptr || !slider->onDragStart)
            {
                std::cout << title << ": parts missing\n";
                return false;
            }

            std::vector<juce::String> before;
            for (auto* l : labels)
                before.push_back(l->getText());

            slider->onDragStart();
            slider->setValue(slider->proportionOfLengthToValue(0.5),
                             juce::dontSendNotification);

            if (slider->onValueChange)
                slider->onValueChange();

            const auto expected = slider->getTextFromValue(slider->getValue());
            bool shown = false;
            for (auto* l : labels)
                if (l->getText() == expected)
                    shown = true;

            slider->onDragEnd();

            bool restored = true;
            for (size_t i = 0; i < labels.size(); ++i)
                if (labels[i]->getText() != before[i])
                    restored = false;

            std::cout << title << ": value=" << expected
                      << " shown=" << (shown ? "yes" : "no")
                      << " restored=" << (restored ? "yes" : "no") << "\n";

            return shown && restored;
        };

        const bool ok = checkKnob("Keytrack") && checkKnob("Voices")
                        && checkKnob("Cutoff");
        return ok ? 0 : 1;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-title-values")
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        editor->setSize(1220, 696);
        editor->resized();
        editor->setVisible(true);

        auto findLabel = [](auto&& self, juce::Component& c,
                            const juce::String& text) -> juce::Label*
        {
            if (auto* label = dynamic_cast<juce::Label*>(&c))
                if (label->getText().equalsIgnoreCase(text))
                    return label;

            for (auto* child : c.getChildren())
                if (auto* found = self(self, *child, text))
                    return found;

            return nullptr;
        };

        auto findKnob = [](auto&& self, juce::Component& c,
                           const juce::String& text) -> MacroSixKnob*
        {
            if (auto* knob = dynamic_cast<MacroSixKnob*>(&c))
                for (auto* child : knob->getChildren())
                    if (auto* label = dynamic_cast<juce::Label*>(child))
                        if (label->getText().equalsIgnoreCase(text))
                            return knob;

            for (auto* child : c.getChildren())
                if (auto* found = self(self, *child, text))
                    return found;

            return nullptr;
        };

        auto* title = findLabel(findLabel, *editor, "TIMBRE");
        auto* knob = findKnob(findKnob, *editor, "Timbre");

        if (title == nullptr || knob == nullptr)
        {
            std::cout << "title or knob not found\n";
            return 1;
        }

        juce::Slider* slider = nullptr;
        for (auto* child : knob->getChildren())
            if (auto* s = dynamic_cast<juce::Slider*>(child))
                slider = s;

        if (slider == nullptr || !slider->onDragStart)
        {
            std::cout << "slider not found\n";
            return 1;
        }

        slider->onDragStart();
        slider->setValue(slider->proportionOfLengthToValue(0.5),
                         juce::dontSendNotification);

        if (slider->onValueChange)
            slider->onValueChange();

        const auto expected = slider->getTextFromValue(slider->getValue());
        const bool shown = title->getText() == expected;
        slider->onDragEnd();
        const bool restored = title->getText() == "TIMBRE";

        std::cout << "title value=" << expected
                  << " shown=" << (shown ? "yes" : "no")
                  << " restored=" << (restored ? "yes" : "no") << "\n";

        return (shown && restored) ? 0 : 1;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-numbers-mode")
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        editor->setSize(1220, 696);
        editor->resized();
        editor->setVisible(true);

        auto findButton = [](auto&& self, juce::Component& c,
                             const juce::String& text) -> juce::TextButton*
        {
            if (auto* button = dynamic_cast<juce::TextButton*>(&c))
                if (button->getButtonText().equalsIgnoreCase(text))
                    return button;

            for (auto* child : c.getChildren())
                if (auto* found = self(self, *child, text))
                    return found;

            return nullptr;
        };

        if (auto* open = findButton(findButton, *editor, "..."))
            if (open->onClick)
                open->onClick();

        if (auto* hide = findButton(findButton, *editor, "Hidden"))
        {
            if (hide->onClick)
                hide->onClick();
        }
        else
        {
            std::cout << "hide button not found\n";
            return 1;
        }

        auto findKnob = [](auto&& self, juce::Component& c,
                           const juce::String& title) -> MacroSixKnob*
        {
            if (auto* knob = dynamic_cast<MacroSixKnob*>(&c))
                for (auto* child : knob->getChildren())
                    if (auto* label = dynamic_cast<juce::Label*>(child))
                        if (label->getText().equalsIgnoreCase(title))
                            return knob;

            for (auto* child : c.getChildren())
                if (auto* found = self(self, *child, title))
                    return found;

            return nullptr;
        };

        auto* knob = findKnob(findKnob, *editor, "Voices");

        if (knob == nullptr)
        {
            std::cout << "knob not found\n";
            return 1;
        }

        juce::Slider* slider = nullptr;
        std::vector<juce::Label*> labels;

        for (auto* child : knob->getChildren())
        {
            if (auto* l = dynamic_cast<juce::Label*>(child))
                labels.push_back(l);

            if (auto* s = dynamic_cast<juce::Slider*>(child))
                slider = s;
        }

        if (slider == nullptr || !slider->onDragStart)
        {
            std::cout << "slider not found\n";
            return 1;
        }

        slider->onDragStart();
        slider->setValue(slider->proportionOfLengthToValue(0.5),
                         juce::dontSendNotification);

        if (slider->onValueChange)
            slider->onValueChange();

        const auto expected = slider->getTextFromValue(slider->getValue());
        bool valueShown = false;

        for (auto* l : labels)
            if (l->getText() == expected)
                valueShown = true;

        slider->onDragEnd();

        std::cout << "mode=hide value=" << expected
                  << " shown=" << (valueShown ? "yes" : "no") << "\n";

        return valueShown ? 1 : 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--check-scope-switch")
    {
        auto setParam = [&](const char* id, float value)
        {
            if (auto* p = processor->apvts.getParameter(id))
                p->setValueNotifyingHost(p->convertTo0to1(value));
        };

        processor->setPlayConfigDetails(0, 2, sampleRate, blockSize);
        processor->prepareToPlay(sampleRate, blockSize);

        juce::AudioBuffer<float> buffer(2, blockSize);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);

        auto run = [&](int blocks)
        {
            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();
                processor->processBlock(buffer, midi);
                midi.clear();
            }
        };

        std::vector<float> scope((size_t)32768);
        auto history = [&] { return processor->readScopeSamples(scope.data(), 32768); };

        setParam("scopeLfo", 0.0f);
        run(40);
        const int preHistory = history();

        processor->setScopeLfoIndex(1);
        setParam("scopeLfo", 1.0f);
        run(1);
        const int lfo1History = history();

        run(20);
        const int lfo1Full = history();

        processor->setScopeLfoIndex(2);
        run(1);
        const int lfo2History = history();

        std::cout << "pre=" << preHistory << " lfo1AfterSwitch=" << lfo1History
                  << " lfo1After20Blocks=" << lfo1Full
                  << " lfo2AfterSwitch=" << lfo2History << "\n";

        const bool ok = preHistory >= blockSize
                        && lfo1History <= blockSize * 2
                        && lfo2History <= blockSize * 2;
        return ok ? 0 : 1;
    }

    if (argc > 1 && juce::String(argv[1]) == "--snapshot-settings")
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        editor->setSize(1220, 696);
        editor->resized();
        editor->setVisible(true);

        auto findSettings = [](auto&& self, juce::Component& c) -> juce::TextButton*
        {
            if (auto* button = dynamic_cast<juce::TextButton*>(&c))
                if (button->getButtonText() == "...")
                    return button;

            for (auto* child : c.getChildren())
                if (auto* found = self(self, *child))
                    return found;

            return nullptr;
        };

        if (auto* button = findSettings(findSettings, *editor))
            if (button->onClick)
                button->onClick();

        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile("settings.png");
        file.deleteFile();

        if (auto out = file.createOutputStream())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream(image, *out);
        }

        std::cout << "Wrote " << file.getFullPathName() << "\n";
        return 0;
    }

    if (argc > 1 && juce::String(argv[1]) == "--snapshot")
    {
        const int snapWidth = argc > 2 ? std::atoi(argv[2]) : 980;
        const int snapHeight = argc > 3 ? std::atoi(argv[3]) : 520;
        const juce::String snapName = argc > 4 ? argv[4] : "editor.png";
        const bool withAudio = argc > 5 && juce::String(argv[5]) == "--audio";
        const int snapNote = argc > 6 ? std::atoi(argv[6]) : 60;
        const int snapFilterType = argc > 7 ? std::atoi(argv[7]) : -1;
        const int snapLadderSubtype = argc > 8 ? std::atoi(argv[8]) : 0;
        const int snapScopePost = argc > 9 ? std::atoi(argv[9]) : 0;
        const int snapTheme = argc > 10 ? std::atoi(argv[10]) : 0;
        const int snapLfoSync = argc > 11 ? std::atoi(argv[11]) : -1;

        auto setSnapParam = [&](const char* id, float value)
        {
            if (auto* p = processor->apvts.getParameter(id))
                p->setValueNotifyingHost(p->convertTo0to1(value));
        };

        if (snapFilterType >= 0)
            setSnapParam("filterType", (float)snapFilterType);
        setSnapParam("ladderSubtype", (float)snapLadderSubtype);
        setSnapParam("scopePost", (float)snapScopePost);

        if (snapLfoSync >= 0)
            setSnapParam("lfoSync", (float)snapLfoSync);

        if (withAudio)
        {
            processor->setPlayConfigDetails(0, 2, sampleRate, blockSize);
            processor->prepareToPlay(sampleRate, blockSize);

            juce::AudioBuffer<float> buffer(2, blockSize);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, snapNote, (juce::uint8)100), 0);

            const int blocks = (int)(sampleRate * 0.5 / blockSize);
            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();
                processor->processBlock(buffer, midi);
                midi.clear();
            }
        }

        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
        editor->setSize(snapWidth, snapHeight);
        editor->resized();
        editor->setVisible(true);

        if (snapTheme > 0)
            if (auto* macro = dynamic_cast<MacroSixEditor*>(editor.get()))
                for (int i = 0; i < snapTheme; ++i)
                    macro->toggleTheme();


        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(snapName);
        file.deleteFile();

        if (auto out = file.createOutputStream())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream(image, *out);
        }

        std::cout << "Wrote " << file.getFullPathName() << "\n";
        return 0;
    }

    processor->setPlayConfigDetails(0, 2, sampleRate, blockSize);
    processor->prepareToPlay(sampleRate, blockSize);

    auto setParam = [&](const char* id, float value)
    {
        if (auto* p = processor->apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(value));
    };

    setParam("cutoff", cutoff);
    setParam("resonance", resonance);
    setParam("filterEnvAmount", egAmount);
    setParam("filterSubtype", (float)filterSubtype);
    setParam("velocityToCutoff", 0.0f);
    setParam("keytrack", 0.0f);
    setParam("mod1Source", (float)modSource);
    setParam("mod1Dest", (float)modDest);
    setParam("mod1Amount", modAmount);
    setParam("ampAttack", ampAttackArg);
    setParam("filterAttack", filterAttackArg);
    setParam("ampRelease", ampReleaseArg);
    setParam("filterRelease", filterReleaseArg);
    setParam("filterType", (float)filterTypeArg);
    setParam("ladderSubtype", (float)ladderSubtypeArg);
    setParam("obxd2Subtype", (float)obxd2SubtypeArg);
    setParam("obxd4Subtype", (float)obxd4SubtypeArg);
    setParam("filterMode", (float)filterModeArg);
    setParam("filterDecay", filterDecayArg);
    setParam("filterSustain", filterSustainArg);
    setParam("filterRelease", filterReleaseArg);
    setParam("velocityToAmp", velocityToAmpArg);
    setParam("oscTrigger", (float)oscTriggerArg);
    setParam("shape", (float)shapeArg);
    setParam("spread", spreadArg);
    setParam("lfoToAmp", lfoToAmpArg);
    setParam("drive", driveArg);
    setParam("voiceCount", (float)voiceCountArg);
    setParam("stealMode", (float)stealModeArg);
    setParam("envMode", (float)envModeArg);

    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;

    const auto outFile = juce::File::getCurrentWorkingDirectory().getChildFile(outName);
    outFile.deleteFile();

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::FileOutputStream> stream(outFile.createOutputStream());

    if (stream == nullptr)
    {
        std::cerr << "Could not create output file\n";
        return 1;
    }

    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(stream.get(), sampleRate, 2, 24, {}, 0));

    if (writer != nullptr)
        stream.release();

    midi.addEvent(juce::MidiMessage::noteOn(1, note, (juce::uint8)velocityArg), 0);

    if (sustainArg != 0)
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);

    for (int i = 1; i < chordSize; ++i)
        midi.addEvent(juce::MidiMessage::noteOn(1, note + i, (juce::uint8)velocityArg), 0);

    const int totalBlocks = (int)(sampleRate * 2.0 / blockSize);
    const int releaseBlock = (int)(sampleRate * 1.0 / blockSize);
    const int sustainUpBlock = releaseBlock + (int)(sampleRate * 0.25 / blockSize);
    const int retriggerBlock = (int)(sampleRate * 0.25 / blockSize);

    float peak = 0.0f;
    float rms = 0.0f;
    int rmsBlocks = 0;
    float tailRms = 0.0f;
    int tailBlocks = 0;
    const int tailStart = totalBlocks - (int)(sampleRate * 0.25 / blockSize);

    for (int block = 0; block < totalBlocks; ++block)
    {
        if (block == releaseBlock)
        {
            midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);

            for (int i = 1; i < chordSize; ++i)
                midi.addEvent(juce::MidiMessage::noteOff(1, note + i), 0);
        }

        if (retrigger != 0 && block == retriggerBlock)
            midi.addEvent(juce::MidiMessage::noteOn(1, note, (juce::uint8)velocityArg), 0);

        if (sustainArg != 0 && block == sustainUpBlock)
            midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);

        buffer.clear();
        processor->processBlock(buffer, midi);
        midi.clear();

        peak = juce::jmax(peak, buffer.getMagnitude(0, 0, blockSize));
        rms += buffer.getRMSLevel(0, 0, blockSize);
        ++rmsBlocks;

        if (block >= tailStart)
        {
            tailRms += buffer.getRMSLevel(0, 0, blockSize);
            ++tailBlocks;
        }

        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer(buffer, 0, blockSize);
    }

    if (writer != nullptr)
        writer.reset();

    std::cout << "Wrote " << outFile.getFullPathName() << "\n";
    std::cout << "Peak: " << peak << "\n";
    std::cout << "RMS:  " << (rmsBlocks > 0 ? rms / rmsBlocks : 0.0f) << "\n";
    std::cout << "Tail: " << (tailBlocks > 0 ? tailRms / tailBlocks : 0.0f) << "\n";

    return 0;
}
