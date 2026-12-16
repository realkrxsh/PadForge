// Headless test of the PadForge engine: pads, layers, chords, MIDI in/out,
// MIDI take export, audio take recording and state save/restore.
#include "../Source/PluginProcessor.h"
#include <cstdio>

static int failures = 0;
#define CHECK(c) do { if (c) std::printf ("ok    %s\n", #c); else { std::printf ("FAIL  %s  (line %d)\n", #c, __LINE__); ++failures; } } while (0)

static const int kBlock = 512;

static float run (PadForgeProcessor& p, int blocks, juce::MidiBuffer* midiIn = nullptr, juce::MidiBuffer* midiOut = nullptr)
{
    float peak = 0.0f;
    for (int i = 0; i < blocks; ++i)
    {
        juce::AudioBuffer<float> buf (2, kBlock);
        juce::MidiBuffer m;
        if (midiIn != nullptr && i == 0) m = *midiIn;
        p.processBlock (buf, m);
        if (midiOut != nullptr && i == 0) *midiOut = m;
        peak = juce::jmax (peak, buf.getMagnitude (0, kBlock));
    }
    return peak;
}

static void send (PadForgeProcessor& p, int type, int idx, float v, double t = -1.0)
{
    auto e = Gamepad::make (type, idx, v);
    if (t >= 0.0) e.timeMs = t;
    p.gamepad.push (e);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    PadForgeProcessor p;
    p.setPlayConfigDetails (0, 2, 44100.0, kBlock);
    p.prepareToPlay (44100.0, kBlock);

    // 1. nothing pressed -> silence
    CHECK (run (p, 4) < 1.0e-6f);

    // 2. base layer: UP = built-in kick
    send (p, Gamepad::Button, 4, 1.0f);
    CHECK (run (p, 4) > 0.05f);
    send (p, Gamepad::Button, 4, 0.0f);
    run (p, 200);

    // 3. every base pad makes sound
    bool allSound = true;
    for (int pad = 0; pad < 10; ++pad)
    {
        send (p, Gamepad::Button, pad, 1.0f);
        if (run (p, 3) < 0.02f) allSound = false;
        send (p, Gamepad::Button, pad, 0.0f);
        run (p, 300);
    }
    CHECK (allSound);

    // 4. hold LT -> chord layer, chord keeps sounding while held, fades after release
    send (p, Gamepad::Axis, 4, 1.0f);
    send (p, Gamepad::Button, 4, 1.0f);   // UP = Cm7 (synth)
    CHECK (run (p, 10) > 0.02f);
    CHECK (p.liveLayer.load() == 1);
    CHECK (run (p, 40) > 0.02f);          // still sustained
    send (p, Gamepad::Axis, 4, 0.0f);     // let go of LT while the pad is still held
    send (p, Gamepad::Button, 4, 0.0f);   // release must still end the chord
    run (p, 600);                          // let release + reverb tail die away
    CHECK (run (p, 10) < 1.0e-3f);         // nothing is stuck on
    CHECK (p.liveLayer.load() == 0);

    // 5. LT + RT layer exists
    send (p, Gamepad::Axis, 4, 1.0f);
    send (p, Gamepad::Axis, 5, 1.0f);
    run (p, 1);
    CHECK (p.liveLayer.load() == 3);
    send (p, Gamepad::Axis, 4, 0.0f);
    send (p, Gamepad::Axis, 5, 0.0f);
    run (p, 1);

    // 6. MIDI out sends pad notes
    p.apvts.getParameter ("midiout")->setValueNotifyingHost (1.0f);
    send (p, Gamepad::Axis, 4, 1.0f);
    send (p, Gamepad::Button, 0, 1.0f);   // layer 1, pad A -> note 48
    juce::MidiBuffer out;
    run (p, 1, nullptr, &out);
    bool gotNote48 = false;
    for (const auto m : out) if (m.getMessage().isNoteOn() && m.getMessage().getNoteNumber() == 48) gotNote48 = true;
    CHECK (gotNote48);
    send (p, Gamepad::Button, 0, 0.0f);
    send (p, Gamepad::Axis, 4, 0.0f);
    run (p, 300);
    p.apvts.getParameter ("midiout")->setValueNotifyingHost (0.0f);

    // 7. notes arriving from FL play the pads (note 36 = kick)
    juce::MidiBuffer in;
    in.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 110), 0);
    CHECK (run (p, 4, &in) > 0.05f);
    run (p, 300);

    // 8. MIDI take -> .mid file
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    p.startMidiRecord();
    send (p, Gamepad::Button, 4, 1.0f, t0 + 100.0);
    send (p, Gamepad::Button, 4, 0.0f, t0 + 350.0);
    send (p, Gamepad::Button, 5, 1.0f, t0 + 500.0);
    send (p, Gamepad::Button, 5, 0.0f, t0 + 700.0);
    run (p, 3);
    auto midiFile = p.stopMidiRecord();
    CHECK (midiFile.existsAsFile());
    {
        juce::MidiFile mf;
        juce::FileInputStream stream (midiFile);
        CHECK (mf.readFrom (stream));
        const auto* tr = mf.getTrack (0);
        int ons = 0, offs = 0; double firstOn = -1, firstOff = -1;
        for (int i = 0; i < tr->getNumEvents(); ++i)
        {
            auto& m = tr->getEventPointer (i)->message;
            if (m.isNoteOn())  { ++ons;  if (firstOn < 0)  firstOn = m.getTimeStamp(); }
            if (m.isNoteOff()) { ++offs; if (firstOff < 0) firstOff = m.getTimeStamp(); }
        }
        std::printf ("      take: %d on, %d off, first on tick %.0f (expect ~96), first off tick %.0f (expect ~336)\n", ons, offs, firstOn, firstOff);
        CHECK (ons == 2 && offs == 2);
        CHECK (std::abs (firstOn - 96.0) < 24.0);
        CHECK (std::abs (firstOff - 336.0) < 24.0);
    }

    // 9. audio take -> .wav file
    p.startAudioRecord();
    send (p, Gamepad::Button, 4, 1.0f);
    run (p, 60);
    send (p, Gamepad::Button, 4, 0.0f);
    auto wavFile = p.stopAudioRecord();
    CHECK (wavFile.existsAsFile());
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (wavFile));
        CHECK (r != nullptr);
        if (r != nullptr)
        {
            std::printf ("      wav: %lld samples, %u channels\n", (long long) r->lengthInSamples, r->numChannels);
            CHECK (r->lengthInSamples > 50 * kBlock);
            juce::AudioBuffer<float> b (2, (int) std::min<juce::int64> (r->lengthInSamples, 20000));
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            CHECK (b.getMagnitude (0, b.getNumSamples()) > 0.05f);
        }
    }

    // 10. custom sample via file + chord-sample mode
    {
        const auto testWav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pf_test_tone.wav");
        testWav.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (testWav.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (16));
        juce::AudioBuffer<float> tone (1, 22050);
        for (int i = 0; i < tone.getNumSamples(); ++i) tone.setSample (0, i, 0.5f * std::sin (i * 0.06f));
        w->writeFromAudioSampleBuffer (tone, 0, tone.getNumSamples());
        w.reset();

        auto s = p.loadSampleFile (testWav);
        CHECK (s != nullptr);
        auto c = p.getPad (0, 0);
        c.sample = s; c.samplePath = s->path; c.mode = pf::PadMode::ChordSample; c.root = 60; c.chordType = pf::Min7;
        p.setPad (0, 0, c);
        send (p, Gamepad::Button, 0, 1.0f);
        CHECK (run (p, 10) > 0.02f);
        send (p, Gamepad::Button, 0, 0.0f);
        run (p, 400);

        // 11. state round-trip keeps the custom sample and mode
        juce::MemoryBlock state;
        p.getStateInformation (state);
        PadForgeProcessor p2;
        p2.setPlayConfigDetails (0, 2, 44100.0, kBlock);
        p2.prepareToPlay (44100.0, kBlock);
        p2.setStateInformation (state.getData(), (int) state.getSize());
        auto c2 = p2.getPad (0, 0);
        CHECK (c2.mode == pf::PadMode::ChordSample);
        CHECK (c2.sample != nullptr && c2.sample->name == "pf_test_tone");
        CHECK (p2.getPad (0, 4).sample != nullptr && p2.getPad (0, 4).sample->name == "Kick");
        CHECK (p2.getPad (1, 4).mode == pf::PadMode::ChordSynth);
        testWav.deleteFile();
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
