#pragma once
#include "PluginProcessor.h"

//==============================================================================
// One pad on screen: choose what the button does and which sound it uses.
class PadCell : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    PadCell (PadForgeProcessor& p, int padIndex);

    void setLayer (int newLayer);
    void refresh();
    void setLit (bool shouldBeLit);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void apply();
    void updateVisibility (pf::PadMode m);
    void showSampleMenu();
    void useSample (std::shared_ptr<const pf::SampleData> s);

    PadForgeProcessor& proc;
    int pad = 0, layer = 0;
    bool lit = false, updating = false;

    juce::ComboBox modeBox, rootBox, chordBox;
    juce::TextButton sampleBtn;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
// A tile you can drag out of the plugin into FL Studio (or Explorer).
class DragTile : public juce::Component
{
public:
    explicit DragTile (juce::String title) : heading (std::move (title)) {}
    void setFile (const juce::File& f) { file = f; repaint(); }
    void paint (juce::Graphics& g) override;
    void mouseDrag (const juce::MouseEvent& e) override;

private:
    juce::String heading;
    juce::File file;
};

//==============================================================================
class PadForgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PadForgeEditor (PadForgeProcessor&);
    ~PadForgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setEditLayer (int l);

    juce::LookAndFeel_V4 laf;
    PadForgeProcessor& proc;
    int editLayer = 0;

    std::array<std::unique_ptr<PadCell>, pf::kNumPads> cells;
    std::array<juce::TextButton, pf::kNumLayers> layerBtns;

    static constexpr int kNumKnobs = 5;
    std::array<juce::Slider, kNumKnobs> knobs;
    std::array<juce::Label, kNumKnobs> knobLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, kNumKnobs> knobAtt;

    juce::ToggleButton midiOutBtn { "MIDI out (pads as notes)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiOutAtt;

    juce::TextButton recMidiBtn { "REC MIDI" }, recAudioBtn { "REC AUDIO" }, folderBtn { "Open folder" };
    DragTile midiTile { "Last MIDI take - drag into FL" }, audioTile { "Last audio take - drag into FL" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadForgeEditor)
};
