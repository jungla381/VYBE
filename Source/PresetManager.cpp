#include "PresetManager.h"
#include "Parameters.h"

namespace
{
struct Value { const char* id; float v; };
struct Preset { const char* name; std::initializer_list<Value> values; };

// Lo que no aparece en la lista vuelve a su valor por defecto. Tonalidad y escala se respetan.
const Preset kPresets[] = {
    { "Studio Natural",    { { "retune", 45 }, { "humanize", 35 }, { "flex", 25 }, { "amount", 90 } } },
    { "Transparent Vocal", { { "retune", 90 }, { "humanize", 55 }, { "flex", 45 }, { "amount", 75 }, { "tracking", 55 } } },
    { "Modern Trap",       { { "retune", 4 }, { "natvib", 30 }, { "tracking", 60 } } },
    { "UK Drill",          { { "retune", 8 }, { "natvib", 40 }, { "formant", -1 }, { "tracking", 60 } } },
    { "Reggaeton Lead",    { { "retune", 6 }, { "natvib", 45 }, { "formant", 0.7f }, { "tracking", 65 } } },
    { "Melodic Rap",       { { "retune", 14 }, { "humanize", 10 }, { "natvib", 60 }, { "h1on", 1 }, { "h1int", -7 }, { "h1gain", -18 }, { "h1pan", 0 } } },
    { "Hard Tune",         { { "retune", 0 }, { "natvib", 0 }, { "tracking", 70 }, { "mode", 1 } } },
    { "Pop Lead",          { { "retune", 20 }, { "humanize", 20 }, { "flex", 10 }, { "natvib", 85 } } },
    { "Smooth R&B",        { { "retune", 55 }, { "humanize", 45 }, { "flex", 30 }, { "vibDepth", 8 }, { "vibDelay", 600 } } },
    { "Rock Vocals",       { { "retune", 70 }, { "humanize", 30 }, { "flex", 55 }, { "amount", 70 }, { "tracking", 60 } } },
    { "Live Performance",  { { "retune", 25 }, { "humanize", 20 }, { "mode", 2 }, { "tracking", 40 } } },
    { "Vocal Harmony",     { { "retune", 20 }, { "h1on", 1 }, { "h1int", 2 }, { "h1gain", -8 }, { "h1cents", 6 },
                             { "h2on", 1 }, { "h2int", 4 }, { "h2gain", -10 }, { "h2cents", -7 },
                             { "h3on", 1 }, { "h3int", -7 }, { "h3gain", -14 }, { "h3pan", 0 } } },
    { "Robotic Voice",     { { "retune", 0 }, { "natvib", 0 }, { "preserve", 0 }, { "formant", -2 }, { "mode", 1 },
                             { "h1on", 1 }, { "h1int", -7 }, { "h1gain", -10 }, { "h1cents", 12 } } },
    { "Soft Correction",   { { "retune", 160 }, { "humanize", 60 }, { "flex", 60 }, { "amount", 55 } } },
};

bool isSoundParameter (const juce::String& id)
{
    return id != "key" && id != "scale" && ! id.startsWith ("note")
        && id != "midi" && id != "listen" && id != "graph";
}
}

juce::StringArray PresetManager::factoryNames()
{
    juce::StringArray names;
    for (auto& p : kPresets) names.add (p.name);
    return names;
}

void PresetManager::applyFactory (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) std::size (kPresets))) return;
    current = index;
    for (auto* base : state.processor.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
        {
            if (! isSoundParameter (p->paramID)) continue;
            float normalised = p->getDefaultValue();
            for (auto& v : kPresets[index].values)
                if (p->paramID == v.id) normalised = p->convertTo0to1 (v.v);
            p->setValueNotifyingHost (normalised);
        }
}

bool PresetManager::saveToFile (const juce::File& file) const
{
    if (auto xml = state.copyState().createXml()) return xml->writeTo (file);
    return false;
}

bool PresetManager::loadFromFile (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return false;
    state.replaceState (juce::ValueTree::fromXml (*xml));
    return true;
}
