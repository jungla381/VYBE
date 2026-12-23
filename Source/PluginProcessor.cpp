#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

VybeAudioProcessor::VybeAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VYBE", createLayout()),
      presets (apvts)
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    raw.retune = get ("retune");     raw.humanize = get ("humanize"); raw.flex = get ("flex");
    raw.amount = get ("amount");     raw.tracking = get ("tracking"); raw.formant = get ("formant");
    raw.preserve = get ("preserve"); raw.transpose = get ("transpose"); raw.mix = get ("mix");
    raw.detune = get ("detune");     raw.natvib = get ("natvib");     raw.mode = get ("mode");
    raw.key = get ("key");           raw.scale = get ("scale");       raw.midi = get ("midi");
    raw.listen = get ("listen");     raw.graph = get ("graph");       raw.vibRate = get ("vibRate");
    raw.vibDepth = get ("vibDepth"); raw.vibDelay = get ("vibDelay");
    for (int i = 0; i < 12; ++i) raw.note[i] = get (ids::note (i));
    const char* suffix[] = { "on", "int", "cents", "gain", "pan" };
    for (int v = 0; v < 4; ++v)
        for (int k = 0; k < 5; ++k) raw.harmony[v][k] = get (ids::harmony (v, suffix[k]));
    otherSlot = apvts.copyState();
    startTimerHz (10);
}

bool VybeAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || in == juce::AudioChannelSet::mono();
}

void VybeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateHz = sampleRate;
    for (int m = 0; m < 3; ++m) engines[(size_t) m].prepare (sampleRate, (vybe::Mode) m);
    activeMode = (int) raw.mode->load();
    heldNotes.fill (0);
    keyDetector.reset();
    updateLatency();
}

void VybeAudioProcessor::updateLatency()
{
    const int latency = vybe::VybeEngine::latencyFor (sampleRateHz, (vybe::Mode) (int) raw.mode->load());
    if (latency != getLatencySamples()) setLatencySamples (latency);
}

uint16_t VybeAudioProcessor::currentScaleMask() const
{
    const int scale = (int) raw.scale->load();
    if (scale != vybe::ScaleEngine::kNumScales - 1)
        return vybe::ScaleEngine::maskFor ((int) raw.key->load(), scale);
    uint16_t mask = 0;
    for (int i = 0; i < 12; ++i)
        if (raw.note[i]->load() > 0.5f) mask = (uint16_t) (mask | (1u << i));
    return mask;
}

void VybeAudioProcessor::toggleNote (int pc)
{
    auto set = [this] (const juce::String& id, float normalised)
    {
        auto* p = apvts.getParameter (id);
        p->beginChangeGesture(); p->setValueNotifyingHost (normalised); p->endChangeGesture();
    };
    const uint16_t mask = (uint16_t) (currentScaleMask() ^ (1u << pc));
    for (int i = 0; i < 12; ++i) set (ids::note (i), (mask >> i) & 1 ? 1.0f : 0.0f);
    set ("scale", 1.0f);   // "Personalizada" es la última opción
}

vybe::EngineParams VybeAudioProcessor::readParams() const
{
    vybe::EngineParams p;
    auto& c = p.correction;
    c.retuneMs = raw.retune->load();
    c.humanize = raw.humanize->load() / 100.0f;
    c.flex = raw.flex->load() / 100.0f;
    c.amount = raw.amount->load() / 100.0f;
    c.naturalVibrato = raw.natvib->load() / 100.0f;
    c.transpose = raw.transpose->load();
    c.refA4 = 440.0f * std::pow (2.0f, raw.detune->load() / 1200.0f);
    c.vibRate = raw.vibRate->load();
    c.vibDepth = raw.vibDepth->load();
    c.vibDelayMs = raw.vibDelay->load();
    c.scaleMask = currentScaleMask();
    if (raw.midi->load() > 0.5f)
        for (int n = 0; n < 128; ++n)
            if (heldNotes[(size_t) n] > 0) c.midiMask = (uint16_t) (c.midiMask | (1u << (n % 12)));
    p.tracking = raw.tracking->load() / 100.0f;
    p.formant = raw.formant->load();
    p.preserveFormants = raw.preserve->load() > 0.5f;
    p.mix = raw.mix->load() / 100.0f;
    p.listenOriginal = raw.listen->load() > 0.5f;
    for (int v = 0; v < 4; ++v)
    {
        auto& h = p.harmony[(size_t) v];
        h.on = raw.harmony[v][0]->load() > 0.5f;
        h.degrees = (int) std::lround (raw.harmony[v][1]->load());
        h.cents = raw.harmony[v][2]->load();
        h.gain = juce::Decibels::decibelsToGain (raw.harmony[v][3]->load());
        h.pan = raw.harmony[v][4]->load() / 100.0f;
    }
    return p;
}

float VybeAudioProcessor::graphLookup (void* context, int64_t time)
{
    auto& self = *static_cast<VybeAudioProcessor*> (context);
    const double seconds = self.blockStartSeconds + (double) (time - self.blockStartSample) / self.sampleRateHz;
    const int slot = GraphData::slotFor (seconds);
    if (slot < 0 || slot >= GraphData::kSlots) return -1.0f;
    return self.graph.edited[(size_t) slot].load (std::memory_order_relaxed);
}

void VybeAudioProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)         { render (b, m, false); }
void VybeAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) { render (b, m, true); }

void VybeAudioProcessor::render (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() == 0 || numSamples == 0) return;
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())       ++heldNotes[(size_t) msg.getNoteNumber()];
        else if (msg.isNoteOff()) heldNotes[(size_t) msg.getNoteNumber()] = 0;
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) heldNotes.fill (0);
    }

    const int mode = juce::jlimit (0, 2, (int) raw.mode->load());
    if (mode != activeMode) { activeMode = mode; engines[(size_t) mode].reset(); }
    auto& engine = engines[(size_t) mode];

    bool playing = false;
    double seconds = freeRunSeconds;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto t = pos->getTimeInSeconds()) { seconds = *t; playing = pos->getIsPlaying(); }
    freeRunSeconds += numSamples / sampleRateHz;
    blockStartSeconds = seconds;
    blockStartSample = engine.getTime();
    playheadSeconds = seconds;

    auto params = readParams();
    if (bypassed) params.listenOriginal = true;
    inPeak = juce::jmax (inPeak.load(), buffer.getMagnitude (0, numSamples));
    if (keyReset.exchange (false)) keyDetector.reset();

    const bool useGraph = playing && raw.graph->load() > 0.5f && ! bypassed;
    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    // Trozos cortos para no perder puntos de análisis con búferes grandes.
    for (int start = 0; start < numSamples; start += 512)
    {
        const int n = juce::jmin (512, numSamples - start);
        engine.process (left + start, right != nullptr ? right + start : nullptr, n, params,
                        useGraph ? &graphLookup : nullptr, this);
        for (int i = 0; i < engine.getNumFrames(); ++i)
        {
            const auto& f = engine.getFrame (i);
            const auto scope = fifo.write (1);
            if (scope.blockSize1 > 0) fifoData[(size_t) scope.startIndex1] = f;

            if (detectingKey && f.inputMidi >= 0.0f) keyDetector.add (f.inputMidi, 0.005f);
            if (capturing && playing)
            {
                const double at = blockStartSeconds + (double) (f.time - blockStartSample) / sampleRateHz;
                const int slot = GraphData::slotFor (at);
                if (slot >= 0 && slot < GraphData::kSlots)
                {
                    graph.detected[(size_t) slot].store (f.inputMidi, std::memory_order_relaxed);
                    if (slot >= graph.length.load()) graph.length = slot + 1;
                }
            }
        }
    }
    if (detectingKey)
    {
        const auto r = keyDetector.estimate();
        detectedKey = r.key; detectedMinor = r.minor; keyConfidence = r.confidence;
    }
    outPeak = juce::jmax (outPeak.load(), buffer.getMagnitude (0, numSamples));
}

void VybeAudioProcessor::applyDetectedKey()
{
    detectingKey = false;
    auto set = [this] (const char* id, float v)
    {
        auto* p = apvts.getParameter (id);
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
    };
    set ("key", (float) detectedKey.load());
    set ("scale", detectedMinor ? 1.0f : 0.0f);
}

void VybeAudioProcessor::selectAB (int slot)
{
    if (slot == abSlot) return;
    auto incoming = otherSlot.createCopy();
    otherSlot = apvts.copyState();
    apvts.replaceState (incoming);
    abSlot = slot;
}

void VybeAudioProcessor::copyToOtherSlot() { otherSlot = apvts.copyState(); }

void VybeAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::MemoryOutputStream out (dest, false);
    juce::ValueTree root ("VYBESTATE");
    root.setProperty ("program", presets.getCurrent(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);

    juce::MemoryOutputStream data;
    {
        juce::GZIPCompressorOutputStream zip (data);
        const int n = graph.length.load();
        zip.writeInt (n);
        for (int i = 0; i < n; ++i)
        {
            zip.writeFloat (graph.detected[(size_t) i].load());
            zip.writeFloat (graph.edited[(size_t) i].load());
        }
    }
    root.setProperty ("graph", data.getMemoryBlock().toBase64Encoding(), nullptr);
    root.writeToStream (out);
}

void VybeAudioProcessor::setStateInformation (const void* data, int size)
{
    const auto root = juce::ValueTree::readFromData (data, (size_t) size);
    if (! root.hasType ("VYBESTATE")) return;
    presets.setCurrent (root.getProperty ("program", 0));
    if (auto params = root.getChildWithName (apvts.state.getType()); params.isValid())
        apvts.replaceState (params.createCopy());

    juce::MemoryBlock block;
    graph.clear();
    if (block.fromBase64Encoding (root.getProperty ("graph").toString()))
    {
        juce::MemoryInputStream in (block, false);
        juce::GZIPDecompressorInputStream zip (in);
        const int n = juce::jlimit (0, GraphData::kSlots, zip.readInt());
        for (int i = 0; i < n; ++i)
        {
            graph.detected[(size_t) i] = zip.readFloat();
            graph.edited[(size_t) i] = zip.readFloat();
        }
        graph.length = n;
    }
}

juce::AudioProcessorEditor* VybeAudioProcessor::createEditor() { return new VybeAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VybeAudioProcessor(); }
