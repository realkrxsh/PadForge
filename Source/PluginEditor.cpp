#include "PluginEditor.h"

using namespace pf;

namespace
{
    const juce::Colour kBg      { 0xff14171c };
    const juce::Colour kPanel   { 0xff1e232b };
    const juce::Colour kAccent  { 0xffff9f1c };
    const juce::Colour kLayerColours[kNumLayers] = { juce::Colour (0xffff9f1c), juce::Colour (0xff4cc9f0),
                                                     juce::Colour (0xfff72585), juce::Colour (0xff80ed99) };
}

//==============================================================================
PadCell::PadCell (PadForgeProcessor& p, int padIndex) : proc (p), pad (padIndex)
{
    modeBox.addItem ("Off", 1);
    modeBox.addItem ("Sample", 2);
    modeBox.addItem ("Chord - synth", 3);
    modeBox.addItem ("Chord - sample", 4);

    for (int m = 24; m <= 95; ++m)
        rootBox.addItem (juce::MidiMessage::getMidiNoteName (m, true, true, 5), m + 1);

    for (size_t i = 0; i < chordTypes().size(); ++i)
        chordBox.addItem (chordTypes()[i].name, (int) i + 1);

    auto changed = [this] { if (! updating) apply(); };
    modeBox.onChange = changed;
    rootBox.onChange = changed;
    chordBox.onChange = changed;
    sampleBtn.onClick = [this] { showSampleMenu(); };

    addAndMakeVisible (modeBox);
    addAndMakeVisible (sampleBtn);
    addAndMakeVisible (rootBox);
    addAndMakeVisible (chordBox);
    refresh();
}

void PadCell::setLayer (int newLayer) { layer = newLayer; refresh(); repaint(); }

void PadCell::setLit (bool l)
{
    if (lit != l) { lit = l; repaint(); }
}

void PadCell::refresh()
{
    updating = true;
    const auto c = proc.getPad (layer, pad);
    modeBox.setSelectedId ((int) c.mode + 1, juce::dontSendNotification);
    rootBox.setSelectedId (c.root + 1, juce::dontSendNotification);
    chordBox.setSelectedId (c.chordType + 1, juce::dontSendNotification);
    sampleBtn.setButtonText (c.sample != nullptr ? c.sample->name : juce::String ("(no sample - click)"));
    updateVisibility (c.mode);
    updating = false;
}

void PadCell::updateVisibility (PadMode m)
{
    sampleBtn.setVisible (m == PadMode::Sample || m == PadMode::ChordSample);
    rootBox.setVisible (m == PadMode::ChordSynth || m == PadMode::ChordSample);
    chordBox.setVisible (m == PadMode::ChordSynth || m == PadMode::ChordSample);
}

void PadCell::apply()
{
    auto c = proc.getPad (layer, pad);
    c.mode = (PadMode) juce::jlimit (0, 3, modeBox.getSelectedId() - 1);
    if (rootBox.getSelectedId() > 0)  c.root = rootBox.getSelectedId() - 1;
    if (chordBox.getSelectedId() > 0) c.chordType = chordBox.getSelectedId() - 1;
    proc.setPad (layer, pad, c);
    updateVisibility (c.mode);
}

void PadCell::useSample (std::shared_ptr<const SampleData> s)
{
    auto c = proc.getPad (layer, pad);
    c.sample = s;
    c.samplePath = s != nullptr ? s->path : juce::String();
    if (s != nullptr && c.mode == PadMode::Off) c.mode = PadMode::Sample;
    proc.setPad (layer, pad, c);
    refresh();
}

void PadCell::showSampleMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Load sample file...");
    m.addItem (2, "Clear sample");
    m.addSeparator();
    for (int i = 0; i < 10; ++i)
        m.addItem (100 + i, juce::String ("Built-in: ") + proc.getBuiltin (i)->name);

    juce::Component::SafePointer<PadCell> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sampleBtn), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1)
        {
            safe->chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File(),
                                                                 "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                        [safe] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (safe != nullptr && f.existsAsFile())
                    safe->useSample (safe->proc.loadSampleFile (f));
            });
        }
        else if (r == 2)  safe->useSample (nullptr);
        else if (r >= 100) safe->useSample (safe->proc.getBuiltin (r - 100));
    });
}

bool PadCell::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() > 0;
}

void PadCell::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.isEmpty()) return;
    if (auto s = proc.loadSampleFile (juce::File (files[0])))
        useSample (s);
}

void PadCell::mouseDown (const juce::MouseEvent& e)
{
    if (e.y < 26)   // click the title strip to audition a pad without a controller
        proc.gamepad.push (Gamepad::make (Gamepad::Direct, layer * kNumPads + pad, 1.0f));
}

void PadCell::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() || e.y < 26)
        proc.gamepad.push (Gamepad::make (Gamepad::Direct, layer * kNumPads + pad, 0.0f));
}

void PadCell::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    const auto col = kLayerColours[layer];
    g.setColour (lit ? col.withAlpha (0.35f) : kPanel);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (lit ? col : col.withAlpha (0.35f));
    g.drawRoundedRectangle (b, 8.0f, lit ? 2.5f : 1.0f);

    g.setColour (col);
    g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    g.drawText (padNames[pad], getLocalBounds().reduced (12, 6).removeFromTop (22), juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (12.0f);
    g.drawText ("note " + juce::String (padNote (layer, pad)), getLocalBounds().reduced (12, 6).removeFromTop (22), juce::Justification::centredRight);
}

void PadCell::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromTop (24);
    modeBox.setBounds (r.removeFromTop (26)); r.removeFromTop (5);
    sampleBtn.setBounds (r.removeFromTop (26)); r.removeFromTop (5);
    auto row = r.removeFromTop (26);
    rootBox.setBounds (row.removeFromLeft (row.getWidth() / 2 - 2));
    row.removeFromLeft (4);
    chordBox.setBounds (row);
}

//==============================================================================
void DragTile::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (kPanel);
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (file.existsAsFile() ? kAccent : juce::Colours::grey);
    g.drawRoundedRectangle (b, 6.0f, 1.0f);
    g.setFont (12.0f);
    g.drawText (heading, getLocalBounds().reduced (10, 4).removeFromTop (18), juce::Justification::centredLeft);
    g.setColour (juce::Colours::white);
    g.setFont (13.0f);
    g.drawText (file.existsAsFile() ? file.getFileName() : juce::String ("nothing recorded yet"),
                getLocalBounds().reduced (10, 4).removeFromBottom (22), juce::Justification::centredLeft, true);
}

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (file.existsAsFile() && e.getDistanceFromDragStart() > 6)
        juce::DragAndDropContainer::performExternalDragDropOfFiles (juce::StringArray { file.getFullPathName() }, false, this);
}

//==============================================================================
PadForgeEditor::PadForgeEditor (PadForgeProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    laf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    setLookAndFeel (&laf);

    for (int i = 0; i < kNumPads; ++i)
    {
        cells[(size_t) i] = std::make_unique<PadCell> (proc, i);
        addAndMakeVisible (*cells[(size_t) i]);
    }

    for (int l = 0; l < kNumLayers; ++l)
    {
        auto& b = layerBtns[(size_t) l];
        b.setButtonText (juce::String ("Edit: ") + layerNames[l]);
        b.setRadioGroupId (1);
        b.setClickingTogglesState (true);
        b.setColour (juce::TextButton::buttonOnColourId, kLayerColours[l].withAlpha (0.7f));
        b.onClick = [this, l] { setEditLayer (l); };
        addAndMakeVisible (b);
    }
    layerBtns[0].setToggleState (true, juce::dontSendNotification);

    static const char* ids[kNumKnobs]   = { "cutoff", "resonance", "reverb", "release", "volume" };
    static const char* names[kNumKnobs] = { "Cutoff\nL-stick left/right", "Resonance\nL-stick up",
                                            "Reverb\nR-stick right", "Release", "Volume" };
    for (int i = 0; i < kNumKnobs; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        addAndMakeVisible (k);
        knobAtt[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ids[i], k);

        auto& l = knobLabels[(size_t) i];
        l.setText (names[i], juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (juce::Font (juce::FontOptions (12.0f)));
        addAndMakeVisible (l);
    }

    addAndMakeVisible (midiOutBtn);
    midiOutAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "midiout", midiOutBtn);

    recMidiBtn.setClickingTogglesState (true);
    recAudioBtn.setClickingTogglesState (true);
    recMidiBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd62828));
    recAudioBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd62828));

    recMidiBtn.onClick = [this]
    {
        if (recMidiBtn.getToggleState()) proc.startMidiRecord();
        else midiTile.setFile (proc.stopMidiRecord());
    };
    recAudioBtn.onClick = [this]
    {
        if (recAudioBtn.getToggleState()) proc.startAudioRecord();
        else audioTile.setFile (proc.stopAudioRecord());
    };
    folderBtn.onClick = [] { auto f = PadForgeProcessor::getRecordingsFolder(); f.createDirectory(); f.revealToUser(); };

    addAndMakeVisible (recMidiBtn);
    addAndMakeVisible (recAudioBtn);
    addAndMakeVisible (folderBtn);
    addAndMakeVisible (midiTile);
    addAndMakeVisible (audioTile);
    midiTile.setFile (proc.lastMidiFile);
    audioTile.setFile (proc.lastAudioFile);

    setSize (960, 700);
    startTimerHz (30);
}

PadForgeEditor::~PadForgeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PadForgeEditor::setEditLayer (int l)
{
    editLayer = l;
    for (auto& c : cells) c->setLayer (l);
}

void PadForgeEditor::timerCallback()
{
    const auto lit = proc.padLit.load();
    for (int p = 0; p < kNumPads; ++p)
        cells[(size_t) p]->setLit (((lit >> (editLayer * kNumPads + p)) & 1ull) != 0);

    recMidiBtn.setToggleState (proc.isMidiRecording(), juce::dontSendNotification);
    recAudioBtn.setToggleState (proc.isAudioRecording(), juce::dontSendNotification);
    recMidiBtn.setButtonText (proc.isMidiRecording() ? "STOP MIDI" : "REC MIDI");
    recAudioBtn.setButtonText (proc.isAudioRecording() ? "STOP AUDIO" : "REC AUDIO");
    repaint (0, 0, getWidth(), 64);
}

void PadForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    g.setColour (kAccent);
    g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
    g.drawText ("PadForge", 20, 8, 180, 36, juce::Justification::centredLeft);

    const bool connected = proc.gamepad.isConnected();
    g.setFont (13.0f);
    g.setColour (connected ? juce::Colour (0xff80ed99) : juce::Colour (0xffff6b6b));
    g.drawText (connected ? "Controller connected" : "No controller found (use a wired / XInput pad)",
                20, 40, 360, 18, juce::Justification::centredLeft);

    // live layer chips
    const int live = proc.liveLayer.load();
    for (int l = 0; l < kNumLayers; ++l)
    {
        juce::Rectangle<float> chip (420.0f + l * 100.0f, 14.0f, 92.0f, 30.0f);
        g.setColour (l == live ? kLayerColours[l] : kPanel);
        g.fillRoundedRectangle (chip, 6.0f);
        g.setColour (l == live ? juce::Colours::black : juce::Colours::grey);
        g.setFont (13.0f);
        g.drawText (layerNames[l], chip.toNearestInt(), juce::Justification::centred);
    }
    g.setColour (juce::Colours::grey);
    g.setFont (12.0f);
    g.drawText ("Chord octave: " + juce::String (proc.octaveShift.load()) + "  (Start +, Back -)   |   hold LT / RT to switch layer",
                420, 46, 520, 16, juce::Justification::centredLeft);

    g.setColour (juce::Colours::grey);
    g.setFont (12.0f);
    g.drawText ("Tip: drop a sample file on any pad.  Click a pad's title strip to test it.", 20, 100, 700, 16,
                juce::Justification::centredLeft);
}

void PadForgeEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    r.removeFromTop (60);

    auto tabs = r.removeFromTop (32);
    const int tw = tabs.getWidth() / kNumLayers;
    for (auto& b : layerBtns) b.setBounds (tabs.removeFromLeft (tw).reduced (3, 0));

    r.removeFromTop (22);   // tip line

    auto grid = r.removeFromTop (310);
    const int cw = grid.getWidth() / 5, ch = grid.getHeight() / 2;
    for (int i = 0; i < kNumPads; ++i)
        cells[(size_t) i]->setBounds (grid.getX() + (i % 5) * cw, grid.getY() + (i / 5) * ch, cw, ch);

    r.removeFromTop (10);
    auto knobRow = r.removeFromTop (130);
    auto left = knobRow.removeFromLeft (knobRow.getWidth() * 3 / 4);
    const int kw = left.getWidth() / kNumKnobs;
    for (int i = 0; i < kNumKnobs; ++i)
    {
        auto cell = left.removeFromLeft (kw);
        knobLabels[(size_t) i].setBounds (cell.removeFromTop (34));
        knobs[(size_t) i].setBounds (cell);
    }
    midiOutBtn.setBounds (knobRow.reduced (10, 40));

    r.removeFromTop (8);
    auto rec = r.removeFromTop (44);
    recMidiBtn.setBounds (rec.removeFromLeft (150).reduced (3));
    recAudioBtn.setBounds (rec.removeFromLeft (150).reduced (3));
    folderBtn.setBounds (rec.removeFromRight (130).reduced (3));

    r.removeFromTop (6);
    auto tiles = r.removeFromTop (54);
    midiTile.setBounds (tiles.removeFromLeft (tiles.getWidth() / 2).reduced (3));
    audioTile.setBounds (tiles.reduced (3));
}
