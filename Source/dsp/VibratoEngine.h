#pragma once
#include "Common.h"

namespace vybe
{
// Vibrato sintético con retardo desde el inicio de la nota.
class VibratoEngine
{
public:
    void reset() { phase = 0.0; age = 0.0f; }
    void noteOn() { age = 0.0f; phase = 0.0; }
    // Devuelve la desviación en semitonos.
    float process (float dt, float rateHz, float depthCents, float delayMs)
    {
        age += dt;
        const float ramp = std::clamp ((age - delayMs * 0.001f) / 0.25f, 0.0f, 1.0f);
        phase = std::fmod (phase + 2.0 * kPi * rateHz * dt, 2.0 * kPi);
        return ramp * (depthCents / 100.0f) * (float) std::sin (phase);
    }
private:
    double phase = 0.0;
    float age = 0.0f;
};
}
