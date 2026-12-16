#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "DefaultSounds.h"

using namespace pf;

namespace
{
    float applyDeadzone (float v)
    {
        const float d = 0.12f;
        if (std::abs (v) < d) return 0.0f;
        return (v - (v < 0 ? -d : d)) / (1.0f - d);
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout PadForgeProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<F> (juce::ParameterID { "cutoff", 1 },    "Cutoff",
                                juce::NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 0.3f), 18000.0f));
    l.add (std::make_unique<F> (juce::ParameterID { "resonance", 1 }, "Resonance",
                                juce::NormalisableRange<float> (0.0f, 1.0f), 0.1f));
    l.add (std::make_unique<F> (juce::ParameterID { "reverb", 1 },    "Reverb",
                                juce::NormalisableRange<float> (0.0f, 1.0f), 0.15f));
    l.add (std::make_unique<F> (juce::ParameterID { "release", 1 },   "Release",
                                juce::NormalisableRange<float> (0.02f, 3.0f, 0.0f, 0.4f), 0.4f));
    l.add (std::make_unique<F> (juce::ParameterID { "volume", 1 },    "Volume",
                                juce::NormalisableRange<float> (0.0f, 1.5f), 0.8f));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "midiout", 1 }, "MIDI Out", false));
    return l;
}

PadForgeProcessor::PadForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout()),
      writerThread ("PadForge writer")
{
    formatManager.registerBasicFormats();
    for (int i = 0; i < 10; ++i)
        builtins[(size_t) i] = DefaultSounds::make (i);

    loadDefaultPads();
    midiTake.reserve (200000);
    writerThread.startThread();
}

PadForgeProcessor::~PadForgeProcessor()
{
    stopAudioRecord();
    writerThread.stopThread (2000);
}

void PadForgeProcessor::loadDefaultPads()
{
    // pad order: A, B, X, Y, UP, DOWN, LEFT, RIGHT, LB, RB
    const int baseSounds[10] = { 2, 3, 6, 7, 0, 1, 5, 4, 8, 9 };
    for (int p = 0; p < kNumPads; ++p)
    {
        PadConfig c;
        c.mode = PadMode::Sample;
        c.sample = builtins[(size_t) baseSounds[p]];
        c.samplePath = "builtin:" + juce::String (baseSounds[p]);
        pads[0][(size_t) p] = c;
    }

    struct RC { int root; int type; };
    const RC lt[10]   = { { 58, Dom7 }, { 55, Dom7 }, { 56, Maj7 }, { 55, Min7 }, { 48, Min7 },
                          { 51, Maj7 }, { 50, M7b5 }, { 53, Min7 }, { 48, Min9 }, { 53, Min9 } };
    const RC rt[10]   = { { 59, M7b5 }, { 48, Add9 }, { 57, Min7 }, { 55, Dom7 }, { 48, Maj7 },
                          { 52, Min7 }, { 50, Min7 }, { 53, Maj7 }, { 48, Maj9 }, { 53, Add9 } };
    const RC both[10] = { { 59, Dim }, { 55, Sus4 }, { 57, Min }, { 55, Maj }, { 48, Maj },
                          { 52, Min }, { 50, Min }, { 53, Maj }, { 48, Sus2 }, { 53, Sus2 } };
    const RC* sets[3] = { lt, rt, both };

    for (int layer = 1; layer < kNumLayers; ++layer)
        for (int p = 0; p < kNumPads; ++p)
        {
            PadConfig c;
            c.mode = PadMode::ChordSynth;
            c.root = sets[layer - 1][p].root;
            c.chordType = sets[layer - 1][p].type;
            pads[(size_t) layer][(size_t) p] = c;
        }
}

//==============================================================================
void PadForgeProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, samplesPerBlock), 2 };
    filter.prepare (spec);
    filter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    reverb.setSampleRate (sr);
    reverb.reset();
    for (auto& v : voices) { v.active = false; v.sample.reset(); }
}

bool PadForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet().isDisabled();
}

//==============================================================================
PadForgeProcessor::Voice* PadForgeProcessor::allocVoice()
{
    for (auto& v : voices)
        if (! v.active) return &v;

    Voice* oldest = &voices[0];
    for (auto& v : voices)
        if (v.age < oldest->age) oldest = &v;
    return oldest;
}

void PadForgeProcessor::startSampleVoice (int key, const std::shared_ptr<const SampleData>& s,
                                          double pitchRatio, float gain, bool gated)
{
    if (s == nullptr || s->audio.getNumSamples() < 2) return;
    auto* v = allocVoice();
    v->active = true; v->releasing = false; v->isSample = true; v->gated = gated;
    v->key = key; v->age = ++voiceCounter;
    v->env = 0.0f; v->gain = gain;
    v->sample = s; v->pos = 0.0;
    v->ratio = (s->sampleRate / sampleRate) * pitchRatio;
}

void PadForgeProcessor::startSynthVoice (int key, int note, float gain)
{
    auto* v = allocVoice();
    v->sample.reset();
    v->active = true; v->releasing = false; v->isSample = false; v->gated = true;
    v->key = key; v->age = ++voiceCounter;
    v->env = 0.0f; v->gain = gain;
    v->freq = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    v->phase1 = 0.0f; v->phase2 = 0.37f;
}

void PadForgeProcessor::triggerPad (int layer, int pad, int velocity, bool fromController, double timeMs)
{
    PadConfig cfg;
    {
        const juce::SpinLock::ScopedTryLockType l (configLock);
        if (! l.isLocked()) return;
        cfg = pads[(size_t) layer][(size_t) pad];
    }
    if (cfg.mode == PadMode::Off) return;

    const int key = layer * kNumPads + pad;
    const int note = padNote (layer, pad);
    padLit.fetch_or (1ull << key);

    if (fromController)
    {
        recordMidiEvent (note, true, velocity, timeMs);
        if (midiOutOn)
            outMidi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity), 0);
    }

    const float vel = (float) velocity / 127.0f;
    const float gain = cfg.gain * (0.35f + 0.65f * vel);
    const int octave = octaveShift.load() * 12;
    const auto& intervals = chordTypes()[(size_t) juce::jlimit (0, (int) chordTypes().size() - 1, cfg.chordType)].intervals;

    switch (cfg.mode)
    {
        case PadMode::Sample:
            startSampleVoice (key, cfg.sample, std::pow (2.0, cfg.tune / 12.0), gain, false);
            break;
        case PadMode::ChordSynth:
            for (int iv : intervals)
                startSynthVoice (key, cfg.root + iv + octave, gain * 0.55f);
            break;
        case PadMode::ChordSample:
            for (int iv : intervals)
                startSampleVoice (key, cfg.sample, std::pow (2.0, (cfg.root + iv + octave - kSampleRootNote) / 12.0), gain * 0.7f, true);
            break;
        case PadMode::Off: break;
    }
}

void PadForgeProcessor::releasePad (int layer, int pad, bool fromController, double timeMs)
{
    const int key = layer * kNumPads + pad;
    padLit.fetch_and (~(1ull << key));

    if (fromController)
    {
        const int note = padNote (layer, pad);
        recordMidiEvent (note, false, 0, timeMs);
        if (midiOutOn)
            outMidi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
    }

    for (auto& v : voices)
        if (v.active && v.key == key && v.gated)
            v.releasing = true;
}

void PadForgeProcessor::handleEvent (const Gamepad::Event& e)
{
    switch (e.type)
    {
        case Gamepad::Button:
            if (e.index >= 0 && e.index < kNumPads)
            {
                if (e.value > 0.5f)
                {
                    padLayerAtPress[(size_t) e.index] = currentLayer;
                    triggerPad (currentLayer, e.index, 100, true, e.timeMs);
                }
                else
                {
                    releasePad (padLayerAtPress[(size_t) e.index], e.index, true, e.timeMs);
                }
            }
            else if (e.index == 10 && e.value > 0.5f) octaveShift = juce::jmin (3, octaveShift.load() + 1);
            else if (e.index == 11 && e.value > 0.5f) octaveShift = juce::jmax (-3, octaveShift.load() - 1);
            break;

        case Gamepad::Axis:
            if (e.index >= 0 && e.index < 4)
            {
                stick[(size_t) e.index] = applyDeadzone (e.value);
            }
            else if (e.index == 4 || e.index == 5)
            {
                bool& held = (e.index == 4) ? ltHeld : rtHeld;
                if (e.value > 0.55f) held = true;
                else if (e.value < 0.35f) held = false;
                currentLayer = (ltHeld ? 1 : 0) + (rtHeld ? 2 : 0);
                liveLayer = currentLayer;
            }
            break;

        case Gamepad::Direct:
        {
            const int layer = juce::jlimit (0, kNumLayers - 1, e.index / kNumPads);
            const int pad = e.index % kNumPads;
            if (e.value > 0.5f) triggerPad (layer, pad, 100, true, e.timeMs);
            else                releasePad (layer, pad, true, e.timeMs);
            break;
        }
        default: break;
    }
}

//==============================================================================
void PadForgeProcessor::renderVoices (juce::AudioBuffer<float>& buf, float bend)
{
    auto* L = buf.getWritePointer (0);
    auto* R = buf.getWritePointer (1);
    const int n = buf.getNumSamples();

    const float relSec = apvts.getRawParameterValue ("release")->load();
    const float relDec = 1.0f / (float) (juce::jmax (0.005f, relSec) * sampleRate);
    const float atkInc = 1.0f / (float) (0.003 * sampleRate);
    const float twoPi = juce::MathConstants<float>::twoPi;

    for (auto& v : voices)
    {
        if (! v.active) continue;

        for (int i = 0; i < n; ++i)
        {
            if (v.releasing)
            {
                v.env -= relDec;
                if (v.env <= 0.0f) { v.active = false; v.sample.reset(); break; }
            }
            else if (v.env < 1.0f)
            {
                v.env = juce::jmin (1.0f, v.env + atkInc);
            }

            float l, r;
            if (v.isSample)
            {
                const auto& a = v.sample->audio;
                const int len = a.getNumSamples();
                const int idx = (int) v.pos;
                if (idx >= len - 1) { v.active = false; v.sample.reset(); break; }

                const float f = (float) (v.pos - idx);
                const float* c0 = a.getReadPointer (0);
                const float* c1 = a.getNumChannels() > 1 ? a.getReadPointer (1) : c0;
                l = c0[idx] + f * (c0[idx + 1] - c0[idx]);
                r = c1[idx] + f * (c1[idx + 1] - c1[idx]);
                v.pos += v.ratio * bend;
            }
            else
            {
                const float inc = (float) (v.freq * bend / sampleRate);
                v.phase1 += inc;          if (v.phase1 >= 1.0f) v.phase1 -= 1.0f;
                v.phase2 += inc * 1.006f; if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;
                const float saw = (2.0f * v.phase1 - 1.0f) + (2.0f * v.phase2 - 1.0f);
                const float s = 0.5f * (0.22f * saw + 0.35f * std::sin (twoPi * v.phase1));
                l = r = s;
            }

            const float g = v.env * v.gain;
            L[i] += l * g;
            R[i] += r * g;
        }
    }
}

void PadForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    outMidi.clear();
    midiOutOn = apvts.getRawParameterValue ("midiout")->load() > 0.5f;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                hostBpm = *bpm;

    // Notes coming from FL (e.g. a recorded take) play the matching pad.
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! (m.isNoteOn() || m.isNoteOff())) continue;
        const int rel = m.getNoteNumber() - 36;
        if (rel < 0 || rel >= kNumLayers * 12 || (rel % 12) >= kNumPads) continue;
        const int layer = rel / 12, pad = rel % 12;
        if (m.isNoteOn()) triggerPad (layer, pad, m.getVelocity(), false, 0.0);
        else              releasePad (layer, pad, false, 0.0);
    }

    Gamepad::Event e;
    while (gamepad.pop (e))
        handleEvent (e);

    const float bendTarget = std::pow (2.0f, stick[3] * 2.0f / 12.0f);   // right stick Y: +-2 semitones
    bendRatio += (bendTarget - bendRatio) * 0.2f;
    renderVoices (buffer, bendRatio);

    // Master effects, steered by the sticks
    const float maxCut = (float) juce::jmin (20000.0, sampleRate * 0.45);
    const float cutoffKnob = apvts.getRawParameterValue ("cutoff")->load();
    const float cutoffTarget = juce::jlimit (20.0f, maxCut, cutoffKnob * std::pow (2.0f, stick[0] * 3.0f));
    cutoffNow += (cutoffTarget - cutoffNow) * 0.35f;
    const float res = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("resonance")->load() + juce::jmax (0.0f, stick[1]) * 0.7f);
    filter.setCutoffFrequency (cutoffNow);
    filter.setResonance (0.707f + res * 11.0f);
    {
        juce::dsp::AudioBlock<float> block (buffer);
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        filter.process (ctx);
    }

    const float rev = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("reverb")->load() + juce::jmax (0.0f, stick[2]) * 0.6f);
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.65f; rp.damping = 0.45f; rp.wetLevel = rev * 0.45f; rp.dryLevel = 1.0f - rev * 0.25f;
    rp.width = 1.0f; rp.freezeMode = 0.0f;
    reverb.setParameters (rp);
    reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), n);

    const float vol = apvts.getRawParameterValue ("volume")->load();
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            d[i] = std::tanh (d[i] * vol);
    }

    if (audioRecording.load())
    {
        const juce::SpinLock::ScopedTryLockType l (writerLock);
        if (l.isLocked() && activeWriter != nullptr)
            activeWriter->write (buffer.getArrayOfReadPointers(), n);
    }

    midi.clear();
    if (midiOutOn)
        midi.addEvents (outMidi, 0, n, 0);
}

//==============================================================================
PadConfig PadForgeProcessor::getPad (int layer, int pad)
{
    const juce::SpinLock::ScopedLockType l (configLock);
    return pads[(size_t) layer][(size_t) pad];
}

void PadForgeProcessor::setPad (int layer, int pad, const PadConfig& cfg)
{
    const juce::SpinLock::ScopedLockType l (configLock);
    pads[(size_t) layer][(size_t) pad] = cfg;
}

std::shared_ptr<const SampleData> PadForgeProcessor::loadSampleFile (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr) return nullptr;

    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
    if (len < 2) return nullptr;

    auto d = std::make_shared<SampleData>();
    d->audio.setSize ((int) juce::jmin (2u, reader->numChannels), len);
    reader->read (&d->audio, 0, len, 0, true, true);
    d->sampleRate = reader->sampleRate;
    d->name = file.getFileNameWithoutExtension();
    d->path = file.getFullPathName();
    return d;
}

//==============================================================================
juce::File PadForgeProcessor::getRecordingsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("PadForge").getChildFile ("Recordings");
}

void PadForgeProcessor::recordMidiEvent (int note, bool on, int vel, double timeMs)
{
    if (! midiRecording.load()) return;
    const juce::SpinLock::ScopedTryLockType l (midiRecLock);
    if (l.isLocked() && midiTake.size() < midiTake.capacity())
        midiTake.push_back ({ (timeMs - midiRecStartMs) / 1000.0, note, on, vel });
}

void PadForgeProcessor::startMidiRecord()
{
    const juce::SpinLock::ScopedLockType l (midiRecLock);
    midiTake.clear();
    midiRecStartMs = juce::Time::getMillisecondCounterHiRes();
    midiRecording = true;
}

juce::File PadForgeProcessor::stopMidiRecord()
{
    std::vector<RecEvent> take;
    {
        const juce::SpinLock::ScopedLockType l (midiRecLock);
        midiRecording = false;
        take = midiTake;
    }
    if (take.empty()) return {};

    const double bpm = juce::jmax (20.0, hostBpm.load());
    const int tpq = 480;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm)), 0.0);

    double endTick = 0.0;
    std::array<bool, 128> held {};
    for (auto& e : take)
    {
        const double tick = juce::jmax (0.0, e.t) * bpm / 60.0 * tpq;
        endTick = juce::jmax (endTick, tick);
        const int note = juce::jlimit (0, 127, e.note);
        if (e.on) { seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, e.vel)), tick); held[(size_t) note] = true; }
        else      { seq.addEvent (juce::MidiMessage::noteOff (1, note), tick); held[(size_t) note] = false; }
    }
    for (int note = 0; note < 128; ++note)   // close notes still held when recording stopped
        if (held[(size_t) note]) seq.addEvent (juce::MidiMessage::noteOff (1, note), endTick + tpq / 2.0);

    seq.sort();
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (seq);

    auto folder = getRecordingsFolder();
    folder.createDirectory();
    auto file = folder.getNonexistentChildFile ("PadForge_midi_" + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S"), ".mid");
    juce::FileOutputStream out (file);
    if (! out.openedOk()) return {};
    mf.writeTo (out);
    out.flush();
    lastMidiFile = file;
    return file;
}

void PadForgeProcessor::startAudioRecord()
{
    if (audioRecording.load()) return;

    auto folder = getRecordingsFolder();
    folder.createDirectory();
    auto file = folder.getNonexistentChildFile ("PadForge_audio_" + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S"), ".wav");

    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    if (stream == nullptr) return;

    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                                              .withNumChannels (2)
                                                                              .withBitsPerSample (24));
    if (writer == nullptr) return;   // on success the writer has taken over the stream

    lastAudioFile = file;
    {
        const juce::SpinLock::ScopedLockType l (writerLock);
        threadedWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 32768);
        activeWriter = threadedWriter.get();
    }
    audioRecording = true;
}

juce::File PadForgeProcessor::stopAudioRecord()
{
    if (! audioRecording.exchange (false)) return {};

    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> w;
    {
        const juce::SpinLock::ScopedLockType l (writerLock);
        activeWriter = nullptr;
        w = std::move (threadedWriter);
    }
    w.reset();   // flushes and closes the file
    return lastAudioFile;
}

//==============================================================================
void PadForgeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("PadForgeState");
    xml.setAttribute ("octave", octaveShift.load());
    if (auto params = apvts.copyState().createXml())
        xml.addChildElement (params.release());

    {
        const juce::SpinLock::ScopedLockType l (configLock);
        for (int layer = 0; layer < kNumLayers; ++layer)
            for (int p = 0; p < kNumPads; ++p)
            {
                const auto& c = pads[(size_t) layer][(size_t) p];
                auto* e = xml.createNewChildElement ("PAD");
                e->setAttribute ("layer", layer);
                e->setAttribute ("pad", p);
                e->setAttribute ("mode", (int) c.mode);
                e->setAttribute ("root", c.root);
                e->setAttribute ("chord", c.chordType);
                e->setAttribute ("gain", (double) c.gain);
                e->setAttribute ("tune", (double) c.tune);
                e->setAttribute ("sample", c.samplePath);
            }
    }
    copyXmlToBinary (xml, dest);
}

void PadForgeProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("PadForgeState")) return;

    octaveShift = xml->getIntAttribute ("octave", 0);

    for (auto* child : xml->getChildIterator())
    {
        if (child->hasTagName ("PARAMS"))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*child));
        }
        else if (child->hasTagName ("PAD"))
        {
            const int layer = child->getIntAttribute ("layer", -1);
            const int p = child->getIntAttribute ("pad", -1);
            if (layer < 0 || layer >= kNumLayers || p < 0 || p >= kNumPads) continue;

            PadConfig c;
            c.mode = (PadMode) juce::jlimit (0, 3, child->getIntAttribute ("mode", 0));
            c.root = child->getIntAttribute ("root", 60);
            c.chordType = child->getIntAttribute ("chord", 0);
            c.gain = (float) child->getDoubleAttribute ("gain", 1.0);
            c.tune = (float) child->getDoubleAttribute ("tune", 0.0);
            c.samplePath = child->getStringAttribute ("sample");

            if (c.samplePath.startsWith ("builtin:"))
                c.sample = builtins[(size_t) juce::jlimit (0, 9, c.samplePath.fromFirstOccurrenceOf (":", false, false).getIntValue())];
            else if (c.samplePath.isNotEmpty())
                c.sample = loadSampleFile (juce::File (c.samplePath));   // missing file -> pad stays silent

            setPad (layer, p, c);
        }
    }
}

juce::AudioProcessorEditor* PadForgeProcessor::createEditor()
{
    return new PadForgeEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PadForgeProcessor();
}
