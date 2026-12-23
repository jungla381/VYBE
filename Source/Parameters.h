#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ScaleEngine.h"

namespace ids
{
inline juce::String note (int i)                         { return "note" + juce::String (i); }
inline juce::String harmony (int v, const char* suffix)  { return "h" + juce::String (v + 1) + suffix; }
}

inline const juce::StringArray& noteNames()
{
    static const juce::StringArray n { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto number = [&] (const String& id, const String& name, float lo, float hi, float def,
                       const String& unit, float step = 0.1f, float skew = 1.0f)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step, skew), def,
            AudioParameterFloatAttributes().withLabel (unit)));
    };
    auto toggle = [&] (const String& id, const String& name, bool def)
    { layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto choice = [&] (const String& id, const String& name, const StringArray& items, int def)
    { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto integer = [&] (const String& id, const String& name, int lo, int hi, int def)
    { layout.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };

    number ("retune", "Retune Speed", 0.0f, 400.0f, 35.0f, "ms", 0.1f, 0.45f);
    number ("humanize", "Humanize", 0.0f, 100.0f, 20.0f, "%");
    number ("flex", "Flex", 0.0f, 100.0f, 0.0f, "%");
    number ("amount", "Correction Amount", 0.0f, 100.0f, 100.0f, "%");
    number ("tracking", "Tracking", 0.0f, 100.0f, 50.0f, "%");
    number ("formant", "Formant", -12.0f, 12.0f, 0.0f, "st");
    toggle ("preserve", "Preserve Formants", true);
    integer ("transpose", "Transpose", -24, 24, 0);
    number ("mix", "Mix", 0.0f, 100.0f, 100.0f, "%");
    number ("detune", "Detune", -100.0f, 100.0f, 0.0f, "cents");
    number ("natvib", "Natural Vibrato", 0.0f, 100.0f, 100.0f, "%");
    choice ("mode", "Mode", { "Natural", "Creativo", "Baja latencia" }, 0);
    choice ("key", "Key", noteNames(), 0);

    StringArray scales;
    for (int i = 0; i < vybe::ScaleEngine::kNumScales; ++i) scales.add (vybe::ScaleEngine::scaleName (i));
    choice ("scale", "Scale", scales, 4);
    for (int i = 0; i < 12; ++i) toggle (ids::note (i), "Note " + noteNames()[i], true);

    toggle ("midi", "MIDI Target", false);
    toggle ("listen", "Listen Original", false);
    toggle ("graph", "Graph Corrections", true);
    number ("vibRate", "Vibrato Rate", 0.5f, 10.0f, 5.5f, "Hz");
    number ("vibDepth", "Vibrato Depth", 0.0f, 100.0f, 0.0f, "cents");
    number ("vibDelay", "Vibrato Delay", 0.0f, 2000.0f, 300.0f, "ms", 1.0f);

    const int degrees[] = { 2, 4, -3, 7 };
    const float pans[] = { -40.0f, 40.0f, -70.0f, 70.0f };
    for (int v = 0; v < 4; ++v)
    {
        const auto n = "Harmony " + String (v + 1) + " ";
        toggle (ids::harmony (v, "on"), n + "On", false);
        integer (ids::harmony (v, "int"), n + "Degrees", -14, 14, degrees[v]);
        number (ids::harmony (v, "cents"), n + "Fine", -50.0f, 50.0f, 0.0f, "cents");
        number (ids::harmony (v, "gain"), n + "Level", -36.0f, 6.0f, -9.0f, "dB");
        number (ids::harmony (v, "pan"), n + "Pan", -100.0f, 100.0f, pans[v], "");
    }
    return layout;
}
