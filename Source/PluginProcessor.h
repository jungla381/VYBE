#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/VybeEngine.h"
#include "GraphData.h"
#include "PresetManager.h"

class VybeAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    VybeAudioProcessor();
    ~VybeAudioProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VYBE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return PresetManager::factoryNames().size(); }
    int getCurrentProgram() override { return presets.getCurrent(); }
    void setCurrentProgram (int i) override { if (i != presets.getCurrent()) presets.applyFactory (i); }
    const juce::String getProgramName (int i) override { return PresetManager::factoryNames()[i]; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    uint16_t currentScaleMask() const;
    void toggleNote (int pitchClass);
    void selectAB (int slot);
    void copyToOtherSlot();
    int getABSlot() const { return abSlot; }
    void startKeyDetection() { keyReset = true; detectingKey = true; }
    void applyDetectedKey();
    void updateLatency();

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets;
    GraphData graph;

    // Datos para la interfaz
    juce::AbstractFifo fifo { 1024 };
    std::array<vybe::Frame, 1024> fifoData {};
    std::atomic<float> inPeak { 0 }, outPeak { 0 };
    std::atomic<double> playheadSeconds { 0.0 };
    std::atomic<bool> capturing { false }, detectingKey { false }, keyReset { false };
    std::atomic<int> detectedKey { 0 };
    std::atomic<bool> detectedMinor { false };
    std::atomic<float> keyConfidence { 0 };

private:
    void timerCallback() override { updateLatency(); }
    void render (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
    vybe::EngineParams readParams() const;
    static float graphLookup (void*, int64_t);

    std::array<vybe::VybeEngine, 3> engines;     // uno por modo: cambiar no reserva memoria
    int activeMode = 0, abSlot = 0;
    juce::ValueTree otherSlot;
    vybe::KeyDetector keyDetector;
    std::array<int, 128> heldNotes {};
    double sampleRateHz = 44100.0, freeRunSeconds = 0.0, blockStartSeconds = 0.0;
    int64_t blockStartSample = 0;

    struct Raw
    {
        std::atomic<float>* retune, *humanize, *flex, *amount, *tracking, *formant, *preserve, *transpose,
            *mix, *detune, *natvib, *mode, *key, *scale, *midi, *listen, *graph, *vibRate, *vibDepth, *vibDelay;
        std::atomic<float>* note[12];
        std::atomic<float>* harmony[4][5];
    } raw {};
};
