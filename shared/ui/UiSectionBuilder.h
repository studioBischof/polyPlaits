#pragma once

#include "PolyWidgets.h"
#include "UiLayout.h"

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace polyui
{

// Builds one UI section (frame + children) from a UiSectionSpec.
// The widgets come from the kit in PolyWidgets.h; the spec only describes
// composition, spacing and texts. Both plug-ins use the same builder, so a
// section looks and behaves identically in polyBraids and polyPlaits.
class UiSectionBuilder
{
public:
    UiSectionBuilder(juce::AudioProcessorValueTreeState& state,
                     juce::Component& parentComponent)
        : apvts(state), parent(parentComponent)
    {
    }

    // Resolves dynamic texts such as "model.timbre". Return an empty string to
    // fall back to the static "text" of the node.
    std::function<juce::String(const juce::String& source)> resolveText;

    // Existing member widgets (buttons, special controls) that live in the
    // editor can take part in the layout via "component" nodes.
    void registerComponent(const juce::String& id, juce::Component* component)
    {
        registry[id] = component;
    }

    // Loads the JSON file; when it is missing or invalid the fallback spec is
    // used instead. Widgets are created here.
    bool build(const juce::File& jsonFile, const juce::String& sectionId,
               const UiSectionSpec& fallbackSpec)
    {
        clear();

        UiSectionSpec parsed;
        juce::String error;
        const bool ok = parseUiSectionFile(jsonFile, sectionId, parsed, error);

        spec = ok ? parsed : fallbackSpec;
        parsedFromFile = ok;

        if (ok)
        {
            // Make sure the file is usable next time as well.
            const auto sanitized = spec;
            spec = sanitized;
        }
        else if (! jsonFile.existsAsFile())
        {
            jsonFile.getParentDirectory().createDirectory();
            jsonFile.replaceWithText(uiSpecToJson(fallbackSpec));
        }

        frameComponent = std::make_unique<MacroSixSectionFrame>(spec.title);
        parent.addAndMakeVisible(*frameComponent);

        for (const auto& node : spec.children)
        {
            std::vector<juce::Component*> made;
            buildNode(node, made);
            nodeComponents.push_back(made);
        }

        frameComponent->toBack();
        return ok;
    }

    // Positions the frame and stacks the children vertically.
    void layout(const juce::Rectangle<int>& frameBounds)
    {
        if (frameComponent == nullptr)
            return;

        frameComponent->setBounds(frameBounds);

        const int inset = 12;
        const int x = frameBounds.getX() + inset;
        const int width = frameBounds.getWidth() - inset * 2;
        int y = frameBounds.getY() + spec.spaceAfterSectionTitle;

        for (size_t i = 0; i < spec.children.size(); ++i)
        {
            if (i >= nodeComponents.size())
                break;

            const auto& node = spec.children[i];
            auto& comps = nodeComponents[i];

            y += node.spaceBefore;

            const bool horizontal = (node.type == "knobRow" || node.type == "vSliderRow"
                                     || node.type == "knobGrid")
                                    && comps.size() > 1;

            if (horizontal)
            {
                constexpr int innerGap = 6;
                const int count = (int) comps.size();
                const int columns = node.type == "knobGrid" ? 2 : count;
                const int rows = (count + columns - 1) / columns;
                const int rowHeight = rows > 0 ? node.height / rows : node.height;
                const int itemWidth = (width - innerGap * (columns - 1)) / columns;

                for (int i = 0; i < count; ++i)
                {
                    const int col = i % columns;
                    const int row = i / columns;
                    comps[(size_t) i]->setBounds(x + col * (itemWidth + innerGap),
                                                 y + row * rowHeight, itemWidth, rowHeight);
                }
            }
            else
            {
                for (auto* c : comps)
                    c->setBounds(x, y, width, node.height);
            }

            y += node.height;
        }
    }

    void clear()
    {
        for (auto& c : controls)
            parent.removeChildComponent(c.get());

        controls.clear();
        nodeComponents.clear();
        frameComponent.reset();
    }

    const UiSectionSpec& getSpec() const noexcept { return spec; }
    bool loadedFromFile() const noexcept { return parsedFromFile; }
    const std::vector<std::unique_ptr<juce::Component>>& getControls() const noexcept
    {
        return controls;
    }

private:
    void buildNode(const UiNodeSpec& node, std::vector<juce::Component*>& made)
    {
        const auto text = resolveNodeText(node);

        if (node.type == "slider")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameter, text,
                                                       MacroSixKnobStyle::Horizontal);
            parent.addAndMakeVisible(*knob);
            made.push_back(knob.get());
            controls.push_back(std::move(knob));
            return;
        }

        if (node.type == "vSliderRow")
        {
            for (int i = 0; i < node.parameters.size(); ++i)
            {
                if (apvts.getParameter(node.parameters[i]) == nullptr)
                    continue;

                const auto label = i < node.labels.size() ? node.labels[i] : juce::String();

                auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameters[i], label,
                                                           MacroSixKnobStyle::Vertical);
                parent.addAndMakeVisible(*knob);
                made.push_back(knob.get());
                controls.push_back(std::move(knob));
            }

            return;
        }

        if (node.type == "knobGrid")
        {
            for (int i = 0; i < node.parameters.size(); ++i)
            {
                if (apvts.getParameter(node.parameters[i]) == nullptr)
                    continue;

                const auto label = i < node.labels.size() ? node.labels[i] : juce::String();

                auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameters[i], label,
                                                           MacroSixKnobStyle::Rotary);
                knob->setTextBoxWidth(42);
                parent.addAndMakeVisible(*knob);
                made.push_back(knob.get());
                controls.push_back(std::move(knob));
            }

            return;
        }

        if (node.type == "component")
        {
            const auto found = registry.find(node.componentId);

            if (found != registry.end() && found->second != nullptr)
                made.push_back(found->second);

            return;
        }

        if (node.type == "knobRow")
        {
            for (int i = 0; i < node.parameters.size(); ++i)
            {
                if (apvts.getParameter(node.parameters[i]) == nullptr)
                    continue;

                const auto label = i < node.labels.size() ? node.labels[i] : juce::String();

                auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameters[i], label,
                                                           MacroSixKnobStyle::Rotary);
                knob->setTextBoxWidth(42);
                parent.addAndMakeVisible(*knob);
                made.push_back(knob.get());
                controls.push_back(std::move(knob));
            }

            return;
        }

        if (node.type == "knob")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameter, text,
                                                       MacroSixKnobStyle::Rotary);
            knob->setTextBoxWidth(42);
            parent.addAndMakeVisible(*knob);
            made.push_back(knob.get());
            controls.push_back(std::move(knob));
            return;
        }

        if (node.type == "toggle")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto toggle = std::make_unique<MacroSixToggle>(apvts, node.parameter, text);
            toggle->setLabelVisible(false);
            parent.addAndMakeVisible(*toggle);
            made.push_back(toggle.get());
            controls.push_back(std::move(toggle));
            return;
        }

        if (node.type == "choice")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto choice = std::make_unique<MacroSixChoice>(apvts, node.parameter, text);
            choice->setLabelVisible(node.showCaption);
            parent.addAndMakeVisible(*choice);
            made.push_back(choice.get());
            controls.push_back(std::move(choice));
            return;
        }

        if (node.type == "title" || node.type == "caption")
        {
            // "caption" is accepted as a legacy alias.
            auto label = std::make_unique<juce::Label>();
            label->setText(text, juce::dontSendNotification);
            styleCaptionLabel(*label);
            label->setJustificationType(juce::Justification::centredLeft);
            label->setInterceptsMouseClicks(false, false);
            parent.addAndMakeVisible(*label);
            made.push_back(label.get());
            controls.push_back(std::move(label));
            return;
        }

        if (node.type == "description")
        {
            auto editor = std::make_unique<juce::TextEditor>();
            editor->setMultiLine(true);
            editor->setReadOnly(true);
            editor->setCaretVisible(false);
            editor->setScrollbarsShown(false);
            editor->setPopupMenuEnabled(false);
            editor->setColour(juce::TextEditor::backgroundColourId,
                              juce::Colours::transparentBlack);
            editor->setColour(juce::TextEditor::textColourId, dimText);
            editor->setColour(juce::TextEditor::outlineColourId,
                              juce::Colours::transparentBlack);
            editor->setColour(juce::TextEditor::focusedOutlineColourId,
                              juce::Colours::transparentBlack);
            editor->setFont(juce::Font(juce::FontOptions(13.0f)));
            editor->setJustification(juce::Justification::topLeft);
            editor->setInterceptsMouseClicks(false, false);
            editor->setText(text, false);
            parent.addAndMakeVisible(*editor);
            made.push_back(editor.get());
            controls.push_back(std::move(editor));
            return;
        }
    }

    juce::String resolveNodeText(const UiNodeSpec& node) const
    {
        if (node.textFrom.isNotEmpty() && resolveText != nullptr)
        {
            const auto resolved = resolveText(node.textFrom);

            if (resolved.isNotEmpty())
                return resolved;
        }

        return node.text;
    }

    static juce::String uiSpecToJson(const UiSectionSpec& s)
    {
        auto* root = new juce::DynamicObject();
        juce::Array<juce::var> sections;
        sections.add(uiSectionToVar(s));
        root->setProperty("version", 1);
        root->setProperty("sections", sections);
        return juce::JSON::toString(juce::var(root), true);
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::Component& parent;
    std::map<juce::String, juce::Component*> registry;
    UiSectionSpec spec;
    std::unique_ptr<MacroSixSectionFrame> frameComponent;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<std::vector<juce::Component*>> nodeComponents;
    bool parsedFromFile = false;
};

} // namespace polyui
