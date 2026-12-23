#pragma once
#include "PitchShifter.h"
#include "ScaleEngine.h"
#include <array>

namespace vybe
{
struct HarmonyVoiceParams
{
    bool on = false;
    int degrees = 2;            // grados de la escala (2 = tercera superior)
    float cents = 0.0f, gain = 0.5f, pan = 0.0f;
};

// Hasta cuatro voces armónicas diatónicas, cada una con tono, volumen y panorama.
class HarmonyEngine
{
public:
    static constexpr int kVoices = 4;
    void prepare (double sampleRate, int ringSize);
    void reset();
    void update (const std::array<HarmonyVoiceParams, kVoices>& p, float inputMidi,
                 float targetMidi, float outputMidi, float transpose, uint16_t mask);
    void process (const Ring& in, const PitchMarks& marks, int64_t outTime, int64_t now,
                  float formantShift, bool preserve, int lookahead, float voicedMix,
                  float& left, float& right);
private:
    struct Voice
    {
        PitchShifter shifter;
        float ratio = 1.0f, level = 0.0f, targetLevel = 0.0f, gl = 0.7f, gr = 0.7f;
    };
    std::array<Voice, kVoices> voices;
    float smooth = 0.01f;
};
}
