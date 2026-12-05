#include "PluginEditor.h"
#include <cmath>

namespace
{
void fillBox (juce::ComboBox& box, juce::AudioProcessorValueTreeState& apvts, const char* id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
        box.addItemList (p->choices, 1);
}

void setupKnob (juce::Component& parent, juce::Slider& s, juce::Label& l, const juce::String& text)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setColour (juce::Label::textColourId, juce::Colour (0xffd4af37));
    parent.addAndMakeVisible (s);
    parent.addAndMakeVisible (l);
}

void setupMuteButton (juce::Component& parent, juce::TextButton& b, const juce::String& label)
{
    b.setClickingTogglesState (true);
    b.setTooltip ("Click to mute/unmute " + label);
    parent.addAndMakeVisible (b);
}
} // namespace

TuraEditor::TuraEditor (TuraProcessor& p)
    : AudioProcessorEditor (&p),
      proc (p),
      dragKeysHandle   (p, "Drag Keys",   PartKeys,   true),
      dragBassHandle   (p, "Drag Bass",   PartBass,   true),
      dragGuitarHandle (p, "Drag Guitar", PartGuitar, true),
      dragHandle       (p, "Drag All MIDI to DAW", -1, false)
{
    setLookAndFeel (&lookAndFeel);
    setResizable (true, true);
    setResizeLimits (760, 440, 1280, 760);
    setSize (860, 480);

    fillBox (styleBox, proc.apvts, "style");
    fillBox (keyBox,   proc.apvts, "key");
    fillBox (barsBox,  proc.apvts, "bars");
    addAndMakeVisible (styleBox);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (barsBox);

    playBtn.onClick = [this]
    {
        const bool next = ! proc.isInternalPlaying();
        proc.setInternalPlaying (next);
        playBtn.setButtonText (next ? "Stop" : "Play");
    };
    soundBtn.setClickingTogglesState (true);
    soundBtn.setTooltip ("Toggle built-in preview synth");
    addAndMakeVisible (playBtn);
    addAndMakeVisible (soundBtn);

    infoLabel.setJustificationType (juce::Justification::centredRight);
    infoLabel.setColour (juce::Label::textColourId, juce::Colour (0xffc9b47a));
    addAndMakeVisible (infoLabel);

    // Rejected style files must not fail silently: show a warning strip that
    // opens the details (the same list is also written next to the style folder).
    styleWarnBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffe0a860));
    styleWarnBtn.onClick = [this] { showStyleErrors(); };
    addChildComponent (styleWarnBtn);

    styleA = std::make_unique<CA> (proc.apvts, "style", styleBox);
    keyA   = std::make_unique<CA> (proc.apvts, "key", keyBox);
    barsA  = std::make_unique<CA> (proc.apvts, "bars", barsBox);
    soundA = std::make_unique<BA> (proc.apvts, "previewSound", soundBtn);

    setupKnob (*this, energy, energyL, "Energy");
    setupKnob (*this, complexity, complexityL, "Complexity");
    setupKnob (*this, looseness, loosenessL, "Looseness");
    setupKnob (*this, swing, swingL, "Swing");
    energyA     = std::make_unique<SA> (proc.apvts, "energy", energy);
    complexityA = std::make_unique<SA> (proc.apvts, "complexity", complexity);
    loosenessA  = std::make_unique<SA> (proc.apvts, "looseness", looseness);
    swingA      = std::make_unique<SA> (proc.apvts, "swing", swing);

    setupMuteButton (*this, muteKeysBtn,   "Keys");
    setupMuteButton (*this, muteBassBtn,   "Bass");
    setupMuteButton (*this, muteGuitarBtn, "Guitar");
    muteKeysBtn.onClick   = [this] { repaint(); };
    muteBassBtn.onClick   = [this] { repaint(); };
    muteGuitarBtn.onClick = [this] { repaint(); };
    muteKeysA   = std::make_unique<BA> (proc.apvts, "muteKeys",   muteKeysBtn);
    muteBassA   = std::make_unique<BA> (proc.apvts, "muteBass",   muteBassBtn);
    muteGuitarA = std::make_unique<BA> (proc.apvts, "muteGuitar", muteGuitarBtn);

    addAndMakeVisible (dragKeysHandle);
    addAndMakeVisible (dragBassHandle);
    addAndMakeVisible (dragGuitarHandle);

    undoSeedBtn.setTooltip ("Previous idea");
    redoSeedBtn.setTooltip ("Next idea");
    undoSeedBtn.onClick = [this] { proc.undoSeed(); updateHistoryButtons(); };
    redoSeedBtn.onClick = [this] { proc.redoSeed(); updateHistoryButtons(); };
    generateBtn.onClick = [this] { proc.regenerate (true); updateHistoryButtons(); };
    saveBtn.onClick     = [this] { saveMidiWithDialog(); };

    addAndMakeVisible (undoSeedBtn);
    addAndMakeVisible (redoSeedBtn);
    addAndMakeVisible (generateBtn);
    addAndMakeVisible (saveBtn);
    addAndMakeVisible (dragHandle);

    updateHistoryButtons();
    refreshStyleWarnings();
    resized();
    startTimerHz (30);
}

TuraEditor::~TuraEditor()
{
    setLookAndFeel (nullptr);
}

void TuraEditor::updateHistoryButtons()
{
    undoSeedBtn.setEnabled (proc.canUndoSeed());
    redoSeedBtn.setEnabled (proc.canRedoSeed());
}

void TuraEditor::refreshStyleWarnings()
{
    const auto errors = proc.getStyleLoadErrors();
    const int count = errors.size();

    styleWarnBtn.setVisible (count > 0);
    if (count > 0)
    {
        styleWarnBtn.setButtonText ((count == 1 ? juce::String ("1 style file was skipped - click for details")
                                                : juce::String (count) + " style files were skipped - click for details"));
        styleWarnBtn.setTooltip (errors.joinIntoString ("\n"));
    }
    else
    {
        styleWarnBtn.setTooltip ({});
    }
}

void TuraEditor::showStyleErrors()
{
    const auto errors = proc.getStyleLoadErrors();
    if (errors.isEmpty()) return;

    juce::String message = errors.joinIntoString ("\n");
    message << "\n\nStyle files are read from:\n" << StyleLibrary::getUserStylesDirectory().getFullPathName()
            << "\n\nThe same details are written to Tura-style-errors.log in the folder above."
            << "\nReopen the plugin after fixing the file(s).";

    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                            "Tura: style files were skipped",
                                            message,
                                            "OK");
}

void TuraEditor::saveMidiWithDialog()
{
    const auto clip = proc.getClipCopy();
    const auto cleanStyle = clip.styleName.removeCharacters (" /\\:*?\"<>|");
    const auto defaultName = "Tura_" + cleanStyle + ".mid";

    fileChooser = std::make_unique<juce::FileChooser> (
        "Save Generated MIDI",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (defaultName),
        "*.mid");

    const auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        const auto target = fc.getResult();
        if (target != juce::File())
            proc.writeMidiFile (target.withFileExtension ("mid"));
    });
}

void TuraEditor::timerCallback()
{
    bool needsRepaint = false;

    if (proc.getClipVersion() != shownVersion)
    {
        shownVersion = proc.getClipVersion();
        const auto clip = proc.getClipCopy();
        infoLabel.setText (juce::String (clip.bpm, 1) + " BPM  |  " + juce::String ((int) clip.notes.size()) + " notes",
                           juce::dontSendNotification);
        updateHistoryButtons();
        needsRepaint = true;
    }

    const double ph = proc.getPlayheadPpq();
    if (std::abs (ph - shownPlayhead) > 1e-4)
    {
        shownPlayhead = ph;
        needsRepaint = true;
    }

    playBtn.setButtonText (proc.isInternalPlaying() ? "Stop" : "Play");

    if (needsRepaint)
        repaint();
}

void TuraEditor::resized()
{
    auto r = getLocalBounds().reduced (16);

    // Top bar: Style, Key, Bars, Play, Sound, Info
    auto top = r.removeFromTop (30);
    styleBox.setBounds (top.removeFromLeft (230));
    top.removeFromLeft (8);  keyBox.setBounds (top.removeFromLeft (68));
    top.removeFromLeft (8);  barsBox.setBounds (top.removeFromLeft (68));
    top.removeFromLeft (10); playBtn.setBounds (top.removeFromLeft (64));
    top.removeFromLeft (6);  soundBtn.setBounds (top.removeFromLeft (68));
    top.removeFromLeft (10); infoLabel.setBounds (top);

    if (styleWarnBtn.isVisible())
    {
        r.removeFromTop (6);
        styleWarnBtn.setBounds (r.removeFromTop (22));
    }

    r.removeFromTop (10);
    laneArea = r.removeFromTop (164);

    // Part strip: Mute + individual Drag chips
    r.removeFromTop (8);
    auto partBar = r.removeFromTop (28);
    const int partColW = (partBar.getWidth() - 16) / 3;
    auto placePartPair = [&] (juce::Rectangle<int> cell, juce::TextButton& muteB, DragHandle& dragH)
    {
        muteB.setBounds (cell.removeFromLeft (cell.getWidth() / 2 - 3));
        cell.removeFromLeft (6);
        dragH.setBounds (cell);
    };
    placePartPair (partBar.removeFromLeft (partColW), muteKeysBtn, dragKeysHandle);
    partBar.removeFromLeft (8);
    placePartPair (partBar.removeFromLeft (partColW), muteBassBtn, dragBassHandle);
    partBar.removeFromLeft (8);
    placePartPair (partBar, muteGuitarBtn, dragGuitarHandle);

    // Bottom action bar: < > Generate, Drag All MIDI, Save .mid
    r.removeFromTop (10);
    auto bottom = r.removeFromBottom (42);
    undoSeedBtn.setBounds (bottom.removeFromLeft (34));
    bottom.removeFromLeft (4);
    redoSeedBtn.setBounds (bottom.removeFromLeft (34));
    bottom.removeFromLeft (8);
    generateBtn.setBounds (bottom.removeFromLeft (155));
    bottom.removeFromLeft (12);
    saveBtn.setBounds (bottom.removeFromRight (115));
    bottom.removeFromRight (12);
    dragHandle.setBounds (bottom);

    // Knobs in the middle
    r.removeFromBottom (6);
    auto knobs = r;
    const int w = knobs.getWidth() / 4;
    for (const auto& pair : { std::make_pair (&energy, &energyL), std::make_pair (&complexity, &complexityL),
                              std::make_pair (&looseness, &loosenessL), std::make_pair (&swing, &swingL) })
    {
        auto cell = knobs.removeFromLeft (w);
        pair.second->setBounds (cell.removeFromTop (18));
        pair.first->setBounds (cell);
    }
}

void TuraEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b0b0e));

    g.setColour (juce::Colour (0xff14141a));
    g.fillRoundedRectangle (laneArea.toFloat(), 8.0f);
    g.setColour (juce::Colour (0xff3a3118));
    g.drawRoundedRectangle (laneArea.toFloat(), 8.0f, 1.2f);

    const auto clip = proc.getClipCopy();
    if (clip.lengthPpq <= 0.0) return;

    auto lane = laneArea.reduced (8);
    const float pxPerPpq = (float) lane.getWidth() / (float) clip.lengthPpq;
    auto chordRow = lane.removeFromTop (44);

    const bool isPlaying = (shownPlayhead >= 0.0 && shownPlayhead <= clip.lengthPpq);

    // 1. Chord lane with active gold glow
    for (size_t i = 0; i < clip.chords.size(); ++i)
    {
        const auto& c = clip.chords[i];
        auto box = juce::Rectangle<float> (chordRow.getX() + (float) c.startPpq * pxPerPpq,
                                           (float) chordRow.getY(),
                                           std::max (4.0f, (float) c.lenPpq * pxPerPpq - 3.0f),
                                           (float) chordRow.getHeight());

        const bool isActive = isPlaying
                              && shownPlayhead >= c.startPpq
                              && shownPlayhead < (c.startPpq + c.lenPpq);

        if (isActive)
        {
            g.setColour (juce::Colour (0xfff2cf66).withAlpha (0.14f));
            g.fillRoundedRectangle (box.expanded (4.0f), 9.0f);
            g.setColour (juce::Colour (0xfff2cf66).withAlpha (0.28f));
            g.fillRoundedRectangle (box.expanded (2.0f), 7.5f);

            g.setGradientFill (juce::ColourGradient (
                juce::Colour (0xff4a3c16), box.getTopLeft(),
                juce::Colour (0xff2a220e), box.getBottomLeft(), false));
            g.fillRoundedRectangle (box, 6.0f);

            g.setColour (juce::Colour (0xffffe89e));
            g.drawRoundedRectangle (box, 6.0f, 2.0f);
        }
        else
        {
            g.setColour (juce::Colour (0xff1e1b14));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (juce::Colour (0xffd4af37).withAlpha (0.75f));
            g.drawRoundedRectangle (box, 6.0f, 1.2f);
        }

        g.setColour (isActive ? juce::Colours::white : juce::Colour (0xfff5efe0));
        g.setFont (juce::FontOptions (isActive ? 17.0f : 16.0f, juce::Font::bold));
        g.drawText (c.name, box.toNearestInt(), juce::Justification::centred);
    }

    // 2. Mini piano-roll with active note glow
    lane.removeFromTop (6);
    int lo = 127, hi = 0;
    for (const auto& n : clip.notes)
    {
        lo = std::min (lo, n.pitch);
        hi = std::max (hi, n.pitch);
    }
    const float range = (float) std::max (12, hi - lo + 1);
    const juce::Colour cols[3] = {
        juce::Colour (0xfff2cf66), // Keys: bright gold
        juce::Colour (0xffb8860b), // Bass: deep bronze-gold
        juce::Colour (0xfffff3c4)  // Guitar/Arp: pale champagne
    };

    for (const auto& n : clip.notes)
    {
        const int partIdx = juce::jlimit (0, 2, n.part);
        const bool muted = proc.isPartMuted (partIdx);
        const bool noteActive = isPlaying && ! muted
                                && shownPlayhead >= n.startPpq
                                && shownPlayhead < (n.startPpq + n.lenPpq);

        const float x = lane.getX() + (float) n.startPpq * pxPerPpq;
        const float y = lane.getBottom() - ((float) (n.pitch - lo + 1) / range) * (float) lane.getHeight();
        const float w = std::max (2.0f, (float) n.lenPpq * pxPerPpq - 1.0f);

        if (noteActive)
        {
            g.setColour (cols[partIdx].withAlpha (0.35f));
            g.fillRoundedRectangle (x - 1.5f, y - 2.0f, w + 3.0f, 7.0f, 2.5f);
            g.setColour (juce::Colour (0xfffff7d6));
            g.fillRoundedRectangle (x, y - 0.5f, w, 4.0f, 1.5f);
        }
        else
        {
            const float alpha = muted ? 0.14f : (0.45f + 0.55f * (float) n.vel / 127.0f);
            g.setColour (cols[partIdx].withAlpha (alpha));
            g.fillRect (x, y, w, 3.0f);
        }
    }

    // 3. Moving gold playhead cursor
    if (isPlaying)
    {
        const float px = (float) lane.getX() + (float) shownPlayhead * pxPerPpq;
        const float topY = (float) laneArea.getY() + 4.0f;
        const float botY = (float) laneArea.getBottom() - 4.0f;

        g.setColour (juce::Colour (0xfff2cf66).withAlpha (0.28f));
        g.fillRect (px - 2.5f, topY, 5.0f, botY - topY);

        g.setColour (juce::Colour (0xffffe28a));
        g.drawLine (px, topY, px, botY, 1.8f);

        juce::Path cap;
        cap.addTriangle (px - 5.0f, topY, px + 5.0f, topY, px, topY + 7.0f);
        g.fillPath (cap);
    }
}
