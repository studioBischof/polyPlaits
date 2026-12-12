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
// composition, spacing and texts. Both plug-ins use the same builder.
class UiSectionBuilder
{
public:
    UiSectionBuilder(juce::AudioProcessorValueTreeState& state,
                     juce::Component& parentComponent)
        : apvts(state), parent(parentComponent)
    {
    }

    // Resolves dynamic texts such as "model.timbre".
    std::function<juce::String(const juce::String& source)> resolveText;

    // Existing member widgets can take part in the layout ("component" nodes).
    void registerComponent(const juce::String& id, juce::Component* component)
    {
        registry[id] = component;
    }

    // Bespoke content (mod matrix, model row, scope) keeps its layout in the
    // editor; the JSON still provides frame, title and height.
    void registerCustomLayout(const juce::String& id,
                              std::function<void(juce::Rectangle<int>,
                                                 const UiNodeSpec&)> layoutFn)
    {
        customLayouts[id] = std::move(layoutFn);
    }

    juce::Component* getComponent(const juce::String& id) const
    {
        const auto found = registry.find(id);
        return found != registry.end() ? found->second : nullptr;
    }

    juce::Component* getControlForParameter(const juce::String& parameterId) const
    {
        const auto found = controlsByParameter.find(parameterId);
        return found != controlsByParameter.end() ? found->second : nullptr;
    }

    bool build(const juce::File& jsonFile, const juce::String& sectionId,
               const UiSectionSpec& fallbackSpec)
    {
        clear();

        UiSectionSpec parsed;
        juce::String error;
        const bool ok = parseUiSectionFile(jsonFile, sectionId, parsed, error);

        // Older schema versions are migrated by rewriting the file.
        const bool staleVersion = uiFileVersion(jsonFile) < uiSchemaVersion;

        // A section that references a custom layout which no longer exists is
        // stale (older file layout) - use the built-in spec instead.
        bool stale = staleVersion;

        if (ok)
            for (const auto& node : parsed.children)
                if (node.type == "custom"
                    && customLayouts.find(node.componentId) == customLayouts.end())
                    stale = true;

        const bool useParsed = ok && ! stale;
        spec = useParsed ? parsed : fallbackSpec;
        parsedFromFile = useParsed;

        if (! useParsed && (! jsonFile.existsAsFile() || stale))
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
            const auto& node = spec.children[i];
            y += node.spaceBefore;

            if (node.type == "custom")
            {
                const auto found = customLayouts.find(node.componentId);

                if (found != customLayouts.end() && found->second != nullptr)
                    found->second({ x, y, width, node.height }, node);

                y += node.height;
                continue;
            }

            if (i >= nodeComponents.size())
                continue;

            auto& comps = nodeComponents[i];
            const bool gridded = node.type == "knobRow" || node.type == "vSliderRow"
                                 || node.type == "knobGrid" || node.type == "componentRow";

            // Knob rows: equal columns, so the row is symmetric around the
            // section centre. Each circle sits in the middle of its column and
            // the caption is centred underneath it; a column only grows as far
            // as its caption needs.
            if (node.type == "knobRow" && comps.size() > 1)
            {
                // Three knobs get 66 px each in the 200 px content area.
                const int innerGap = comps.size() == 3 ? 1 : 6;
                const int count = (int) comps.size();
                const int itemWidth = (width - innerGap * (count - 1)) / count;

                for (int i = 0; i < count; ++i)
                {
                    auto* knob = dynamic_cast<MacroSixKnob*>(comps[(size_t) i]);
                    const int centre = x + i * (itemWidth + innerGap) + itemWidth / 2;
                    int compWidth = itemWidth;

                    if (knob != nullptr)
                    {
                        knob->setRotaryAlign(MacroSixKnob::RotaryAlign::Centre);
                        knob->setCaptionJustification(juce::Justification::centred);
                        compWidth = juce::jmax(itemWidth,
                                               knob->getCaptionPreferredWidth() + 2);
                    }

                    // A caption that would leave the content area moves inward.
                    compWidth = juce::jmin(compWidth, width);
                    const int left = juce::jlimit(x, x + width - compWidth,
                                                  centre - compWidth / 2);

                    comps[(size_t) i]->setBounds(left, y, compWidth, node.height);
                }

                y += node.height;
                continue;
            }

            // Envelope fader rows with curve switches interleaved between the
            // four faders (A | curve | D | curve | S | curve | R).
            if (node.type == "vSliderRow" && node.curveParameters.size() == 3
                && comps.size() == node.parameters.size() + 3)
            {
                constexpr int curveWidth = 22;
                constexpr int curveHeight = 40;
                const int sliderCount = juce::jmax(1, (int)node.parameters.size());
                const int sliderWidth = (width - curveWidth * 3) / sliderCount;
                const int curveTop =
                    y + (node.height - 14 - curveHeight) / 2;
                int posX = x;
                int sliderIndex = 0;

                for (size_t c = 0; c < comps.size(); ++c)
                {
                    auto* component = comps[c];

                    if (dynamic_cast<EnvelopeShapeButton*>(component) != nullptr)
                    {
                        component->setBounds(posX, curveTop, curveWidth, curveHeight);
                        posX += curveWidth;
                    }
                    else
                    {
                        const bool lastSlider = sliderIndex == sliderCount - 1;
                        const int thisWidth = lastSlider ? (x + width - posX)
                                                         : sliderWidth;
                        component->setBounds(posX, y, thisWidth, node.height);
                        posX += thisWidth;
                        ++sliderIndex;
                    }
                }

                y += node.height;
                continue;
            }

            if (gridded && comps.size() > 1)
            {
                constexpr int innerGap = 6;
                const int count = (int) comps.size();
                const int columns = node.type == "knobGrid" ? 2 : count;
                const int rows = (count + columns - 1) / columns;
                const int rowHeight = rows > 0 ? node.height / rows : node.height;
                const int itemWidth = (width - innerGap * (columns - 1)) / columns;

                for (int c = 0; c < count; ++c)
                {
                    const int col = c % columns;
                    const int row = c / columns;
                    comps[(size_t) c]->setBounds(x + col * (itemWidth + innerGap),
                                                 y + row * rowHeight, itemWidth, rowHeight);
                }
            }
            else
            {
                for (auto* component : comps)
                    component->setBounds(x, y, width, node.height);
            }

            y += node.height;
        }
    }

    void clear()
    {
        for (auto& component : controls)
            parent.removeChildComponent(component.get());

        controls.clear();
        nodeComponents.clear();
        controlsByParameter.clear();
        frameComponent.reset();
    }

    // Re-resolves every text node that reads from a dynamic source, e.g. the
    // model descriptions of the macro oscillator.
    void refreshTexts()
    {
        if (resolveText == nullptr)
            return;

        for (auto& entry : dynamicTexts)
            entry.setter(resolveText(entry.source));
    }

    void setTitleLineRightInset(int inset)
    {
        if (frameComponent != nullptr)
            frameComponent->setTitleLineRightInset(inset);
    }

    void setVisible(bool shouldBeVisible)
    {
        if (frameComponent != nullptr)
            frameComponent->setVisible(shouldBeVisible);

        for (auto& control : controls)
            control->setVisible(shouldBeVisible);
    }

    const UiSectionSpec& getSpec() const noexcept { return spec; }

    const std::vector<std::unique_ptr<juce::Component>>& getControls() const noexcept
    {
        return controls;
    }
    bool loadedFromFile() const noexcept { return parsedFromFile; }

private:
    void buildNode(const UiNodeSpec& node, std::vector<juce::Component*>& made)
    {
        const auto text = resolveNodeText(node);

        auto add = [&](std::unique_ptr<juce::Component> component,
                       const juce::String& parameterId)
        {
            auto* raw = component.get();
            parent.addAndMakeVisible(*raw);

            if (parameterId.isNotEmpty())
                controlsByParameter[parameterId] = raw;

            made.push_back(raw);
            controls.push_back(std::move(component));
        };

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
                add(std::move(knob), node.parameters[i]);
            }

            return;
        }

        if (node.type == "vSliderRow")
        {
            const bool hasCurves = node.curveParameters.size() == 3;

            for (int i = 0; i < node.parameters.size(); ++i)
            {
                if (apvts.getParameter(node.parameters[i]) == nullptr)
                    continue;

                const auto label = i < node.labels.size() ? node.labels[i] : juce::String();

                auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameters[i], label,
                                                           MacroSixKnobStyle::Vertical);
                add(std::move(knob), node.parameters[i]);

                // The envelope curve switches sit between the faders: after
                // Attack (rising) and after Decay / Sustain (falling).
                if (hasCurves && i < 3)
                {
                    if (apvts.getParameter(node.curveParameters[i]) == nullptr)
                        continue;

                    auto curve = std::make_unique<EnvelopeShapeButton>(
                        apvts, node.curveParameters[i], i == 0);
                    add(std::move(curve), node.curveParameters[i]);
                }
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
                add(std::move(knob), node.parameters[i]);
            }

            return;
        }

        if (node.type == "curveSwitch")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto curve = std::make_unique<LfoCurveSlider>(apvts, node.parameter);
            add(std::move(curve), node.parameter);
            return;
        }

        if (node.type == "slider")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameter, text,
                                                       MacroSixKnobStyle::Horizontal);

            if (! node.showTitle)
                knob->setLabelVisible(false);

            add(std::move(knob), node.parameter);
            return;
        }

        if (node.type == "knob")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto knob = std::make_unique<MacroSixKnob>(apvts, node.parameter, text,
                                                       MacroSixKnobStyle::Rotary);
            knob->setTextBoxWidth(42);
            add(std::move(knob), node.parameter);
            return;
        }

        if (node.type == "toggle")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto toggle = std::make_unique<MacroSixToggle>(apvts, node.parameter, text);
            toggle->setLabelVisible(false);
            add(std::move(toggle), node.parameter);
            return;
        }

        if (node.type == "choice")
        {
            if (apvts.getParameter(node.parameter) == nullptr)
                return;

            auto choice = std::make_unique<MacroSixChoice>(apvts, node.parameter, text);
            choice->setLabelVisible(node.showTitle);

            if (node.sortItems)
                choice->setSortedItems(true);

            add(std::move(choice), node.parameter);
            return;
        }

        if (node.type == "title" || node.type == "caption")
        {
            auto label = std::make_unique<juce::Label>();
            label->setText(text, juce::dontSendNotification);
            styleCaptionLabel(*label);
            label->setJustificationType(juce::Justification::centredLeft);
            label->setInterceptsMouseClicks(false, false);

            if (node.componentId.isNotEmpty())
                registry[node.componentId] = label.get();

            if (node.textFrom.isNotEmpty())
            {
                auto* raw = label.get();
                dynamicTexts.push_back({ [raw](const juce::String& value)
                                         {
                                             raw->setText(value,
                                                          juce::dontSendNotification);
                                         },
                                         node.textFrom });
            }

            add(std::move(label), {});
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

            if (node.componentId.isNotEmpty())
                registry[node.componentId] = editor.get();

            if (node.textFrom.isNotEmpty())
            {
                auto* raw = editor.get();
                dynamicTexts.push_back({ [raw](const juce::String& value)
                                         {
                                             raw->setText(value, false);
                                         },
                                         node.textFrom });
            }

            add(std::move(editor), {});
            return;
        }

        if (node.type == "component" || node.type == "componentRow")
        {
            const auto& ids = node.type == "component" ? juce::StringArray{ node.componentId }
                                                       : node.parameters;

            for (const auto& id : ids)
            {
                const auto found = registry.find(id);

                if (found != registry.end() && found->second != nullptr)
                    made.push_back(found->second);
            }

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
        root->setProperty("version", uiSchemaVersion);
        root->setProperty("sections", sections);
        return juce::JSON::toString(juce::var(root), true);
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::Component& parent;
    UiSectionSpec spec;
    std::unique_ptr<MacroSixSectionFrame> frameComponent;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<std::vector<juce::Component*>> nodeComponents;
    std::map<juce::String, juce::Component*> registry;

    struct DynamicText
    {
        std::function<void(const juce::String&)> setter;
        juce::String source;
    };

    std::vector<DynamicText> dynamicTexts;
    std::map<juce::String, std::function<void(juce::Rectangle<int>,
                                              const UiNodeSpec&)>> customLayouts;
    std::map<juce::String, juce::Component*> controlsByParameter;
    bool parsedFromFile = false;
};

} // namespace polyui
