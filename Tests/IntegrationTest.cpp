// Prueba de integración del procesador y el editor: modo GRAPH de extremo a extremo,
// MIDI, A/B, presets, detección de tonalidad y capturas de la interfaz (argv[1] = carpeta).
#include "../Source/PluginEditor.h"
#include "../Source/Parameters.h"
#include <cstdio>


static int failures = 0;
static void check (bool ok, const juce::String& name)
{
    std::printf ("[%s] %s\n", ok ? " OK " : "FALLO", name.toRawUTF8());
    if (! ok) ++failures;
}

struct Head : juce::AudioPlayHead
{
    double seconds = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setTimeInSeconds (seconds); p.setIsPlaying (true); return p;
    }
};

// Frase de prueba: tres notas desafinadas separadas por silencios, repetidas.
static double phrase (double t)
{
    const double u = std::fmod (t, 2.4);
    if (std::fmod (u, 0.8) > 0.65) return 0.0;
    const double base = u < 0.8 ? 222.0 : u < 1.6 ? 262.0 : 333.0;
    return base * std::pow (2.0, 0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t) / 12.0);
}

static std::vector<float> play (VybeAudioProcessor& p, Head& head, double seconds, MainView* view = nullptr)
{
    std::vector<float> output;
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    double phase = 0.0;
    p.prepareToPlay (48000.0, 512);
    head.seconds = 0.0;
    for (int block = 0; block < (int) (seconds * 48000 / 512); ++block)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double f = phrase (head.seconds + i / 48000.0);
            phase += f / 48000.0;
            float v = 0.0f;
            if (f > 0.0) for (int h = 1; h < 10; ++h) v += (float) (0.15 * std::sin (2.0 * juce::MathConstants<double>::pi * h * phase) / h);
            buffer.setSample (0, i, v); buffer.setSample (1, i, v);
        }
        p.processBlock (buffer, midi);
        for (int i = 0; i < 512; ++i) output.push_back (buffer.getSample (0, i));
        head.seconds += 512.0 / 48000.0;
        if (view != nullptr && block % 3 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
    }
    return output;
}

static float pitchAt (const std::vector<float>& x, int latency, double from, double to)
{
    vybe::PitchDetector d; d.prepare (48000.0, 70.0f, 1000.0f);
    std::vector<float> found;
    for (size_t i = 0; i < x.size() && i < (size_t) (to * 48000) + (size_t) latency; ++i)
    {
        d.push (x[i]);
        if (i > (size_t) (from * 48000) + (size_t) latency && i % 480 == 0)
        { const auto e = d.analyse (0.8f); if (e.voiced()) found.push_back (e.hz); }
    }
    if (found.empty()) return 0.0f;
    std::sort (found.begin(), found.end());
    return found[found.size() / 2];
}

static void set (VybeAudioProcessor& p, const char* id, float v)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::String());

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = dynamic_cast<VybeAudioProcessor&> (*base);
    Head head;
    p.setPlayHead (&head);
    p.setPlayConfigDetails (2, 2, 48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto& view = static_cast<VybeAudioProcessorEditor&> (*editor).getView();
    editor->setVisible (true);
    auto shot = [&] (const char* name)
    {
        if (folder == juce::File()) return;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        auto file = folder.getChildFile (name);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    };

    set (p, "scale", 0.0f);       // Do mayor
    set (p, "retune", 30.0f);
    p.startKeyDetection();
    p.capturing = true;
    play (p, head, 2.4, &view);
    p.capturing = false;
    check (p.graph.length.load() > 200, "captura de afinacion en el tiempo");
    check (p.keyConfidence > 0.0f, "deteccion de tonalidad devuelve confianza");
    shot ("auto.png");

    // Editar en GRAPH: seleccionar todo y ajustar a la escala, sin vibrato.
    view.showTab (1);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    GraphEditor* graph = nullptr;
    for (auto* child : view.getChildren())
        if (auto* g = dynamic_cast<GraphEditor*> (child)) graph = g;
    check (graph != nullptr, "editor grafico presente");
    set (p, "scale", 1.0f);
    for (int i = 0; i < 12; ++i) set (p, ("note" + juce::String (i)).toRawUTF8(), i == 2 ? 1.0f : 0.0f);   // solo Re
    set (p, "scale", (float) (vybe::ScaleEngine::kNumScales - 1));
    graph->setVibrato (0.0f);
    graph->selectAll();
    graph->correctSelection();
    set (p, "scale", 4.0f);       // cromática: a partir de aquí manda la curva editada
    auto edited = play (p, head, 2.4);
    const float first = pitchAt (edited, p.getLatencySamples(), 0.2, 0.55);
    check (std::abs (first - 293.66f) < 4.0f || std::abs (first - 146.83f) < 2.0f,
           "la edicion manual se aplica al reproducir (" + juce::String (first, 1) + " Hz)");
    shot ("graph.png");

    graph->undo();
    auto restored = play (p, head, 2.4);
    const float back = pitchAt (restored, p.getLatencySamples(), 0.2, 0.55);
    check (std::abs (back - 220.0f) < 4.0f, "deshacer restaura la correccion automatica (" + juce::String (back, 1) + " Hz)");
    graph->redo();

    juce::MemoryBlock state;
    p.getStateInformation (state);
    const float saved = p.graph.edited[30].load();
    p.graph.clear();
    p.setStateInformation (state.getData(), (int) state.getSize());
    check (saved > 0.0f && std::abs (p.graph.edited[30].load() - saved) < 0.001f, "las ediciones se guardan con el proyecto");

    // MIDI como nota objetivo
    p.graph.clear();
    set (p, "midi", 1.0f); set (p, "retune", 0.0f);
    {
        p.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buffer (2, 512); std::vector<float> out; double phase = 0;
        for (int b = 0; b < 140; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
            for (int i = 0; i < 512; ++i)
            {
                phase += 2.0 * juce::MathConstants<double>::pi * 233.0 / 48000.0;
                const float v = 0.3f * (float) std::sin (phase);
                buffer.setSample (0, i, v); buffer.setSample (1, i, v);
            }
            p.processBlock (buffer, midi);
            for (int i = 0; i < 512; ++i) out.push_back (buffer.getSample (0, i));
        }
        const float hz = pitchAt (out, p.getLatencySamples(), 0.5, 1.2);
        check (std::abs (hz - 261.63f) < 3.0f, "MIDI marca la nota objetivo (" + juce::String (hz, 1) + " Hz)");
    }
    set (p, "midi", 0.0f);

    bool presetsOk = true;
    for (int i = 0; i < p.getNumPrograms(); ++i)
    {
        p.presets.applyFactory (i);
        play (p, head, 0.3);
        presetsOk = presetsOk && p.presets.getCurrent() == i;
    }
    p.presets.applyFactory (6);
    check (presetsOk && p.apvts.getRawParameterValue ("retune")->load() < 0.001f, "los presets cambian parametros reales");
    set (p, "retune", 10.0f);
    p.selectAB (1); set (p, "retune", 200.0f); p.selectAB (0);
    check (std::abs (p.apvts.getRawParameterValue ("retune")->load() - 10.0f) < 0.2f, "comparacion A/B");

    set (p, "mode", 2.0f); p.updateLatency();
    check (p.getLatencySamples() == vybe::VybeEngine::latencyFor (48000.0, vybe::Mode::lowLatency), "latencia actualizada en baja latencia");

    if (folder != juce::File())
    {
        // Exporta los presets de fábrica como archivos.
        const auto out = folder.getChildFile ("Presets"); out.createDirectory();
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.presets.applyFactory (i);
            p.presets.saveToFile (out.getChildFile (p.getProgramName (i) + ".vybepreset"));
        }
    }
    p.presets.applyFactory (11);
    view.showTab (2); shot ("harmony.png");
    view.showTab (3); shot ("vibrato.png");
    editor->setSize (840, 540); view.showTab (0); shot ("small.png");

    editor.reset();
    std::printf ("%d fallos\n", failures);
    return failures == 0 ? 0 : 1;
}
