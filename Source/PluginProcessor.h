#pragma once
#include "Common.h"
#include "PadModel.h"
#include "Gamepad.h"

class PadForgeProcessor : public juce::AudioProcessor
{
public:
    PadForgeProcessor();
    ~PadForgeProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                  { return true; }

    const juce::String getName() const override      { return "PadForge"; }
    bool acceptsMidi() const override                { return true; }
    bool producesMidi() const override               { return true; }
    bool isMidiEffect() const override               { return false; }
    double getTailLengthSeconds() const override     { return 3.0; }

    int getNumPrograms() override                    { return 1; }
    int getCurrentProgram() override                 { return 0; }
    void setCurrentProgram (int) override            {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    // Pad configuration (message thread)
    pf::PadConfig getPad (int layer, int pad);
    void setPad (int layer, int pad, const pf::PadConfig& cfg);
    std::shared_ptr<const pf::SampleData> loadSampleFile (const juce::File& file);
    std::shared_ptr<const pf::SampleData> getBuiltin (int id) const { return builtins[(size_t) id]; }

    // Recording (message thread)
    void startMidiRecord();
    juce::File stopMidiRecord();
    bool isMidiRecording() const  { return midiRecording.load(); }
    void startAudioRecord();
    juce::File stopAudioRecord();
    bool isAudioRecording() const { return audioRecording.load(); }
    static juce::File getRecordingsFolder();

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    Gamepad gamepad;

    std::atomic<int> liveLayer { 0 };            // which layer the triggers currently select
    std::atomic<int> octaveShift { 0 };          // chord octave shift (Start / Back)
    std::atomic<uint64_t> padLit { 0 };          // bit (layer*10+pad) set while a pad is held
    std::atomic<double> hostBpm { 120.0 };

private:
    struct Voice
    {
        bool active = false, releasing = false, gated = false, isSample = false;
        int key = -1;
        unsigned age = 0;
        float env = 0.0f, gain = 1.0f;
        // sample
        std::shared_ptr<const pf::SampleData> sample;
        double pos = 0.0, ratio = 1.0;
        // synth
        double freq = 440.0;
        float phase1 = 0.0f, phase2 = 0.0f;
    };

    struct RecEvent { double t; int note; bool on; int vel; };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void loadDefaultPads();

    void handleEvent (const Gamepad::Event& e);
    void triggerPad (int layer, int pad, int velocity, bool fromController, double timeMs);
    void releasePad (int layer, int pad, bool fromController, double timeMs);
    Voice* allocVoice();
    void startSampleVoice (int key, const std::shared_ptr<const pf::SampleData>& s, double pitchRatio, float gain, bool gated);
    void startSynthVoice (int key, int note, float gain);
    void renderVoices (juce::AudioBuffer<float>& buf, float bendRatio);
    void recordMidiEvent (int note, bool on, int vel, double timeMs);

    double sampleRate = 44100.0;
    std::array<Voice, 64> voices;
    unsigned voiceCounter = 0;

    juce::SpinLock configLock;
    std::array<std::array<pf::PadConfig, pf::kNumPads>, pf::kNumLayers> pads;
    std::array<std::shared_ptr<const pf::SampleData>, 10> builtins;
    juce::AudioFormatManager formatManager;

    bool ltHeld = false, rtHeld = false;
    int currentLayer = 0;
    std::array<int, pf::kNumPads> padLayerAtPress {};
    std::array<float, 4> stick {};
    float bendRatio = 1.0f, cutoffNow = 18000.0f;
    bool midiOutOn = false;
    juce::MidiBuffer outMidi;

    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::Reverb reverb;

    // MIDI take
    juce::SpinLock midiRecLock;
    std::vector<RecEvent> midiTake;
    double midiRecStartMs = 0.0;
    std::atomic<bool> midiRecording { false };

    // Audio take
    juce::TimeSliceThread writerThread;
    juce::SpinLock writerLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::AudioFormatWriter::ThreadedWriter* activeWriter = nullptr;
    std::atomic<bool> audioRecording { false };

public:
    juce::File lastMidiFile, lastAudioFile;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadForgeProcessor)
};
