#pragma once
#include "Common.h"

// Data model shared by the engine and the editor.
namespace pf
{
    constexpr int kNumLayers = 4;   // BASE, LT, RT, LT+RT
    constexpr int kNumPads   = 10;  // A B X Y UP DOWN LEFT RIGHT LB RB

    inline const char* padNames[kNumPads]     = { "A", "B", "X", "Y", "UP", "DOWN", "LEFT", "RIGHT", "LB", "RB" };
    inline const char* layerNames[kNumLayers] = { "BASE", "LT", "RT", "LT + RT" };

    enum class PadMode { Off = 0, Sample = 1, ChordSynth = 2, ChordSample = 3 };

    // Indices into chordTypes()
    enum Chord { Maj = 0, Min, Dim, Aug, Sus2, Sus4, Pow5, Maj7, Min7, Dom7, Dim7, M7b5,
                 Maj9, Min9, Dom9, Add9, Six, Min6 };

    struct ChordType { const char* name; std::vector<int> intervals; };

    inline const std::vector<ChordType>& chordTypes()
    {
        static const std::vector<ChordType> t = {
            { "Major",     { 0, 4, 7 } },        { "Minor",   { 0, 3, 7 } },
            { "Dim",       { 0, 3, 6 } },        { "Aug",     { 0, 4, 8 } },
            { "Sus2",      { 0, 2, 7 } },        { "Sus4",    { 0, 5, 7 } },
            { "Power (5)", { 0, 7, 12 } },       { "Maj7",    { 0, 4, 7, 11 } },
            { "Min7",      { 0, 3, 7, 10 } },    { "Dom7",    { 0, 4, 7, 10 } },
            { "Dim7",      { 0, 3, 6, 9 } },     { "m7b5",    { 0, 3, 6, 10 } },
            { "Maj9",      { 0, 4, 7, 11, 14 } },{ "Min9",    { 0, 3, 7, 10, 14 } },
            { "Dom9",      { 0, 4, 7, 10, 14 } },{ "Add9",    { 0, 4, 7, 14 } },
            { "6",         { 0, 4, 7, 9 } },     { "Min6",    { 0, 3, 7, 9 } } };
        return t;
    }

    struct SampleData
    {
        juce::AudioBuffer<float> audio;
        double sampleRate = 44100.0;
        juce::String name;
        juce::String path;   // real path, or "builtin:N"
    };

    struct PadConfig
    {
        PadMode mode = PadMode::Off;
        int root = 60;            // MIDI note (FL Studio names: 60 = C5)
        int chordType = 0;
        float gain = 1.0f;
        float tune = 0.0f;        // semitones, for Sample mode
        std::shared_ptr<const SampleData> sample;
        juce::String samplePath;
    };

    // The MIDI note that represents a pad when recording / playing back from FL.
    inline int padNote (int layer, int pad) { return 36 + layer * 12 + pad; }

    constexpr int kSampleRootNote = 60;   // pitch at which a sample plays unshifted in chord-sample mode
}
