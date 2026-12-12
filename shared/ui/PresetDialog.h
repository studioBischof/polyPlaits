#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../UiTheme.h"

namespace polyui
{
using namespace polytheme;

// Square, theme-coloured replacement for the system alert window: dimmed
// background, framed panel, optional name field and two buttons. Enter accepts,
// Escape cancels.
class PresetNameDialog : public juce::Component
{
public:
    PresetNameDialog()
    {
        setWantsKeyboardFocus(true);

        title.setJustificationType(juce::Justification::centred);
        title.setFont(juce::Font(juce::FontOptions(19.0f, juce::Font::bold)));
        addAndMakeVisible(title);

        message.setJustificationType(juce::Justification::centred);
        message.setFont(juce::Font(juce::FontOptions(15.0f)));
        addAndMakeVisible(message);

        nameEditor.setMultiLine(false);
        nameEditor.setReturnKeyStartsNewLine(false);
        nameEditor.setFont(juce::Font(juce::FontOptions(15.0f)));
        nameEditor.setIndents(8, 5);
        nameEditor.onReturnKey = [this] { accept(); };
        nameEditor.onEscapeKey = [this] { cancel(); };
        addChildComponent(nameEditor);

        for (auto* button : { &acceptButton, &cancelButton })
        {
            button->setClickingTogglesState(false);
            button->setLookAndFeel(&squareLookAndFeel());
            addAndMakeVisible(*button);
        }

        acceptButton.onClick = [this] { accept(); };
        cancelButton.onClick = [this] { cancel(); };
    }

    // An empty name means confirmation only: the text field is hidden.
    void configure(const juce::String& titleText, const juce::String& messageText,
                   const juce::String& initialName, const juce::String& acceptText)
    {
        title.setText(titleText, juce::dontSendNotification);
        message.setText(messageText, juce::dontSendNotification);
        acceptButton.setButtonText(acceptText);
        cancelButton.setButtonText("Cancel");

        hasName = initialName.isNotEmpty();
        hasMessage = messageText.isNotEmpty();
        message.setVisible(hasMessage);
        nameEditor.setVisible(hasName);
        nameEditor.setText(initialName, false);
        // Anchor the selection at the start of the name; focusFirstControl()
        // then extends it to the end, leaving the caret after the last character.
        nameEditor.setCaretPosition(0);

        applyTheme();
        resized();
        repaint();
    }

    void applyTheme()
    {
        title.setColour(juce::Label::textColourId, accent);
        message.setColour(juce::Label::textColourId, dimText);

        nameEditor.setColour(juce::TextEditor::backgroundColourId, control);
        nameEditor.applyColourToAllText(text, true);
        nameEditor.setColour(juce::TextEditor::outlineColourId, outline);
        nameEditor.setColour(juce::TextEditor::focusedOutlineColourId, accent);
        nameEditor.setColour(juce::TextEditor::highlightColourId, accent.withAlpha(0.3f));
        nameEditor.setColour(juce::TextEditor::highlightedTextColourId, text);
        nameEditor.setColour(juce::CaretComponent::caretColourId, accent);

        for (auto* button : { &acceptButton, &cancelButton })
        {
            button->setColour(juce::TextButton::buttonColourId, control);
            button->setColour(juce::TextButton::buttonOnColourId, accent);
            button->setColour(juce::TextButton::textColourOffId, accent);
            button->setColour(juce::TextButton::textColourOnId, background);
        }
    }

    void focusFirstControl()
    {
        if (hasName)
        {
            nameEditor.grabKeyboardFocus();
            nameEditor.moveCaretToEnd(true);
        }
        else
        {
            acceptButton.grabKeyboardFocus();
        }
    }

    std::function<void(const juce::String&)> onAccept;
    std::function<void()> onCancel;

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.6f));

        auto panel = panelBounds();
        g.setColour(background);
        g.fillRect(panel);
        g.setColour(outline);
        g.drawRect(panel, 1);
        g.setColour(accent);
        g.fillRect(panel.getX(), panel.getY(), panel.getWidth(), 2);
    }

    void resized() override
    {
        auto panel = panelBounds().reduced(24);
        title.setBounds(panel.removeFromTop(26));

        if (hasMessage)
        {
            panel.removeFromTop(12);
            message.setBounds(panel.removeFromTop(hasName ? 22 : 40));
        }

        if (hasName)
        {
            panel.removeFromTop(hasMessage ? 10 : 18);
            nameEditor.setBounds(panel.removeFromTop(30));
        }

        auto buttonRow = panel.removeFromBottom(30);
        constexpr int gap = 12;
        const int buttonWidth = juce::jmin(120, (buttonRow.getWidth() - gap) / 2);
        auto centred = buttonRow.withSizeKeepingCentre(buttonWidth * 2 + gap, 30);
        acceptButton.setBounds(centred.removeFromLeft(buttonWidth));
        centred.removeFromLeft(gap);
        cancelButton.setBounds(centred.removeFromLeft(buttonWidth));
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (! panelBounds().contains(e.getPosition()))
            cancel();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::returnKey)
        {
            accept();
            return true;
        }

        if (key == juce::KeyPress::escapeKey)
        {
            cancel();
            return true;
        }

        return false;
    }

private:
    void accept()
    {
        const auto value = nameEditor.getText().trim();

        if (hasName && value.isEmpty())
            return;

        if (onAccept != nullptr)
            onAccept(value);
    }

    void cancel()
    {
        if (onCancel != nullptr)
            onCancel();
    }

    juce::Rectangle<int> panelBounds() const
    {
        int contentHeight = 26;

        if (hasMessage)
            contentHeight += 12 + (hasName ? 22 : 40);

        if (hasName)
            contentHeight += (hasMessage ? 10 : 18) + 30;
        const int panelHeight = 24 + contentHeight + 24 + 30 + 24;

        return getLocalBounds().withSizeKeepingCentre(
            juce::jlimit(320, 460, getWidth() - 60), panelHeight);
    }

    juce::Label title;
    juce::Label message;
    juce::TextEditor nameEditor;
    FlashTextButton acceptButton;
    FlashTextButton cancelButton;
    bool hasName = true;
    bool hasMessage = true;
};

} // namespace polyui
