// Carga el VST3 como un DAW: parámetros, latencia, audio, estado y editor.
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const juce::String& name)
{
    std::printf ("[%s] %s\n", ok ? " OK " : "FALLO", name.toRawUTF8());
    if (! ok) ++failures;
}

static juce::AudioProcessorParameter* find (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* param : p.getParameters())
        if (param->getName (64) == name) return param;
    return nullptr;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::puts ("uso: vybe_host_test ruta/VYBE.vst3"); return 2; }

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile (types, argv[1]);
    check (types.size() == 1, "el VST3 se reconoce");
    if (types.isEmpty()) return 1;

    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        juce::String error;
        auto plugin = format.createInstanceFromDescription (*types[0], sr, 512, error);
        check (plugin != nullptr, "instancia a " + juce::String ((int) sr) + " " + error);
        if (plugin == nullptr) continue;
        plugin->setPlayConfigDetails (2, 2, sr, 512);
        plugin->prepareToPlay (sr, 512);
        if (auto* r = find (*plugin, "Retune Speed")) r->setValueNotifyingHost (0.0f);

        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        double phase = 0.0, peak = 0.0; bool finite = true;
        int crossings = 0, counted = 0; float last = 0.0f;
        for (int block = 0; block < (int) (sr * 1.5 / 512); ++block)
        {
            for (int i = 0; i < 512; ++i)
            {
                phase += 2.0 * juce::MathConstants<double>::pi * 224.0 / sr;   // La3 +31 cents
                const float v = 0.3f * (float) std::sin (phase);
                buffer.setSample (0, i, v); buffer.setSample (1, i, v);
            }
            plugin->processBlock (buffer, midi);
            for (int i = 0; i < 512; ++i)
            {
                const float v = buffer.getSample (0, i);
                finite = finite && std::isfinite (v);
                peak = std::max (peak, (double) std::abs (v));
                if (block * 512 > sr * 0.5) { ++counted; if (last <= 0.0f && v > 0.0f) ++crossings; }
                last = v;
            }
        }
        const double hz = crossings * sr / std::max (1, counted);
        check (finite && peak > 0.2 && peak < 0.5, "salida estable, pico " + juce::String (peak, 3));
        check (std::abs (hz - 220.0) < 1.5, "corrige 224 Hz -> 220 Hz (medido " + juce::String (hz, 1) + ")");
        check (plugin->getLatencySamples() > 0, "latencia informada: " + juce::String (plugin->getLatencySamples()));

        juce::MemoryBlock state;
        if (auto* m = find (*plugin, "Mix")) m->setValueNotifyingHost (0.25f);
        plugin->getStateInformation (state);
        if (auto* m = find (*plugin, "Mix")) { m->setValueNotifyingHost (0.9f); }
        plugin->setStateInformation (state.getData(), (int) state.getSize());
        auto* m = find (*plugin, "Mix");
        check (m != nullptr && std::abs (m->getValue() - 0.25f) < 0.01f, "el estado se guarda y se recupera");
        check (plugin->getNumPrograms() == 14, "14 presets de fabrica");

        // Mono
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check (plugin->checkBusesLayoutSupported (mono), "admite mono");
        plugin->releaseResources();
    }
    std::printf ("%d fallos\n", failures);
    return failures == 0 ? 0 : 1;
}
