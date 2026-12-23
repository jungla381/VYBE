#pragma once
#include "PitchDetector.h"
#include "PitchCorrector.h"
#include "HarmonyEngine.h"
#include <array>

namespace vybe
{
enum class Mode { natural = 0, creative = 1, lowLatency = 2 };

struct EngineParams
{
    CorrectionParams correction;
    std::array<HarmonyVoiceParams, HarmonyEngine::kVoices> harmony;
    float tracking = 0.5f, formant = 0.0f, mix = 1.0f;
    bool preserveFormants = true, listenOriginal = false;
};

struct Frame      // un punto de análisis, para la interfaz y el modo GRAPH
{
    int64_t time = 0;    // instante de entrada (muestras desde reset) al que se refiere
    float inputMidi = -1.0f, targetMidi = -1.0f, outputMidi = -1.0f, clarity = 0.0f;
};

class VybeEngine
{
public:
    void prepare (double sampleRate, Mode mode);
    void reset();
    static int latencyFor (double sampleRate, Mode mode);
    int getLatency() const { return latency; }
    int64_t getTime() const { return now; }   // muestras de entrada recibidas desde reset()
    Mode getMode() const { return mode; }

    // Procesa en el sitio. right puede ser nullptr (mono). midiTargetAt: curva manual
    // (nota MIDI o <0) para un instante de entrada; puede ser nullptr.
    using GraphFn = float (*) (void*, int64_t);
    void process (float* left, float* right, int numSamples, const EngineParams& p,
                  GraphFn graph = nullptr, void* graphContext = nullptr);

    // Puntos de análisis generados durante la última llamada a process().
    int getNumFrames() const { return numFrames; }
    const Frame& getFrame (int i) const { return frames[(size_t) i]; }

private:
    void analyse (const EngineParams& p, GraphFn graph, void* context);
    void placeMarks();
    void controlAt (double when, float& hz, float& ratio) const;

    static constexpr int kTrack = 512, kMaxFrames = 256;
    struct TrackPoint { int64_t time; float hz, ratio; };

    double sr = 44100.0;
    Mode mode = Mode::natural;
    int latency = 0, hop = 220, hopCount = 0, numFrames = 0;
    float minHz = 70.0f;
    int64_t now = 0;
    Ring input, delayed[2];
    PitchDetector detector;
    PitchCorrector corrector;
    PitchMarks marks;
    PitchShifter lead;
    HarmonyEngine harmony;
    std::array<TrackPoint, kTrack> track {};
    int64_t trackCount = 0;
    std::array<Frame, kMaxFrames> frames {};
    float effectMix=-1;
    float voicedMix = 0.0f, voicedTarget = 0.0f, mixSmooth = 1.0f, listenSmooth = 0.0f;
};
}
