#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Presets de fábrica y archivos de usuario (.vybepreset, XML).
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : state (s) {}
    static juce::StringArray factoryNames();
    void applyFactory (int index);
    int getCurrent() const { return current; }
    void setCurrent (int i) { current = i; }
    bool saveToFile (const juce::File& file) const;
    bool loadFromFile (const juce::File& file);
private:
    juce::AudioProcessorValueTreeState& state;
    int current = 0;
};
