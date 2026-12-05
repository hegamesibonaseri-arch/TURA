#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class TuraLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TuraLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff0b0b0e));
        setColour (juce::ComboBox::backgroundColourId,        juce::Colour (0xff14141a));
        setColour (juce::ComboBox::textColourId,              juce::Colour (0xfff5efe0));
        setColour (juce::ComboBox::outlineColourId,           juce::Colour (0xff6e5a22));
        setColour (juce::ComboBox::arrowColourId,             juce::Colour (0xffd4af37));

        setColour (juce::PopupMenu::backgroundColourId,            juce::Colour (0xff14141a));
        setColour (juce::PopupMenu::textColourId,                  juce::Colour (0xfff5efe0));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffd4af37));
        setColour (juce::PopupMenu::highlightedTextColourId,       juce::Colour (0xff0b0b0e));

        setColour (juce::TextButton::buttonColourId,          juce::Colour (0xff1a1a22));
        setColour (juce::TextButton::buttonOnColourId,        juce::Colour (0xff2c1a1a));
        setColour (juce::TextButton::textColourOffId,         juce::Colour (0xfff5efe0));
        setColour (juce::TextButton::textColourOnId,          juce::Colour (0xff8a7d65));

        setColour (juce::Slider::textBoxTextColourId,         juce::Colour (0xfff5efe0));
        setColour (juce::Slider::textBoxBackgroundColourId,   juce::Colour (0xff14141a));
        setColour (juce::Slider::textBoxOutlineColourId,      juce::Colour (0xff3a3118));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override
    {
        const float radius = (float) juce::jmin (width / 2, height / 2) - 6.0f;
        const float cx = (float) x + (float) width * 0.5f;
        const float cy = (float) y + (float) height * 0.5f;
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (juce::Colour (0xff26231c));
        g.strokePath (bgArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path valArc;
        valArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        g.setColour (juce::Colour (0xffd4af37));
        g.strokePath (valArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float bodyR = radius - 6.0f;
        g.setColour (juce::Colour (0xff14141a));
        g.fillEllipse (cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (juce::Colour (0xff5c4b1e));
        g.drawEllipse (cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.5f);

        juce::Path pointer;
        pointer.addRoundedRectangle (-2.0f, -bodyR + 3.0f, 4.0f, bodyR * 0.55f, 2.0f);
        g.setColour (juce::Colour (0xfff2cf66));
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (cx, cy));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour&, bool isHighlighted, bool isDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
        const bool toggled = button.getToggleState();

        auto fill   = toggled ? juce::Colour (0xff121216) : juce::Colour (0xff1a1916);
        auto border = toggled ? juce::Colour (0xff453e30) : juce::Colour (0xff9e8232);

        if (isDown)             { fill = juce::Colour (0xff2a2518); border = juce::Colour (0xfff2cf66); }
        else if (isHighlighted) { fill = fill.brighter (0.08f);     border = juce::Colour (0xffd4af37); }

        g.setColour (fill);
        g.fillRoundedRectangle (bounds, 7.0f);
        g.setColour (border);
        g.drawRoundedRectangle (bounds, 7.0f, 1.3f);
    }
};

// Gold drag bar (partFilter = -1 for All, 0 = Keys, 1 = Bass, 2 = Guitar)
class DragHandle : public juce::Component
{
public:
    DragHandle (TuraProcessor& p, const juce::String& labelText, int partIndex = -1, bool compactStyle = false)
        : proc (p), text (labelText), partFilter (partIndex), compact (compactStyle)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        if (compact)
        {
            auto fill = juce::Colour (0xff241f14);
            auto border = juce::Colour (0xffd4af37);
            if (dragging)     fill = fill.darker (0.25f);
            else if (hovered) fill = fill.brighter (0.15f);

            g.setColour (fill);
            g.fillRoundedRectangle (bounds, 6.0f);
            g.setColour (border);
            g.drawRoundedRectangle (bounds, 6.0f, 1.2f);
            g.setColour (juce::Colour (0xfff5efe0));
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (text, getLocalBounds(), juce::Justification::centred);
            return;
        }

        auto topCol = juce::Colour (0xfff2cf66);
        auto botCol = juce::Colour (0xffb88a1e);

        if (dragging)     { topCol = topCol.darker (0.2f);   botCol = botCol.darker (0.2f); }
        else if (hovered) { topCol = topCol.brighter (0.1f); botCol = botCol.brighter (0.1f); }

        g.setGradientFill (juce::ColourGradient (topCol, bounds.getTopLeft(), botCol, bounds.getBottomLeft(), false));
        g.fillRoundedRectangle (bounds, 8.0f);

        g.setColour (juce::Colour (0xff0b0b0e));
        g.setFont (juce::FontOptions (14.5f, juce::Font::bold));
        g.drawText (text, getLocalBounds(), juce::Justification::centred);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 6) return;
        dragging = true;
        repaint();
        auto f = proc.exportMidiToTemp (partFilter);
        if (f.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        dragging = false;
        repaint();
    }

private:
    TuraProcessor& proc;
    juce::String text;
    int partFilter = -1;
    bool compact = false;
    bool dragging = false;
    bool hovered = false;
};

class TuraEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TuraEditor (TuraProcessor&);
    ~TuraEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void saveMidiWithDialog();
    void updateHistoryButtons();
    void refreshStyleWarnings();
    void showStyleErrors();

    TuraLookAndFeel lookAndFeel;
    TuraProcessor& proc;
    int shownVersion = -1;
    double shownPlayhead = -1.0;

    juce::ComboBox styleBox, keyBox, barsBox;
    juce::TextButton playBtn  { "Play" };
    juce::TextButton soundBtn { "Sound" };
    juce::Label infoLabel;

    // Shown only when one or more style files were rejected; click for details.
    juce::TextButton styleWarnBtn;

    juce::Slider energy, complexity, looseness, swing;
    juce::Label energyL, complexityL, loosenessL, swingL;

    juce::TextButton muteKeysBtn   { "Keys" };
    juce::TextButton muteBassBtn   { "Bass" };
    juce::TextButton muteGuitarBtn { "Guitar" };

    DragHandle dragKeysHandle;
    DragHandle dragBassHandle;
    DragHandle dragGuitarHandle;

    juce::TextButton undoSeedBtn { "<" };
    juce::TextButton redoSeedBtn { ">" };
    juce::TextButton generateBtn { "Generate Idea" };
    juce::TextButton saveBtn     { "Save .mid..." };
    DragHandle dragHandle;
    std::unique_ptr<juce::FileChooser> fileChooser;

    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<CA> styleA, keyA, barsA;
    std::unique_ptr<SA> energyA, complexityA, loosenessA, swingA;
    std::unique_ptr<BA> muteKeysA, muteBassA, muteGuitarA, soundA;

    juce::Rectangle<int> laneArea;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuraEditor)
};
