#include "HarmonyEngine.h"

namespace vybe
{
void HarmonyEngine::prepare (double sampleRate, int ringSize)
{
    smooth = onePoleCoef (1.0f / (float) sampleRate, 0.015f);
    for (auto& v : voices) v.shifter.prepare (ringSize);
    reset();
}

void HarmonyEngine::reset()
{
    for (auto& v : voices) { v.shifter.reset(); v.ratio = 1.0f; v.level = v.targetLevel = 0.0f; }
}

void HarmonyEngine::update (const std::array<HarmonyVoiceParams, kVoices>& p, float inputMidi,
                            float targetMidi, float outputMidi, float transpose, uint16_t mask)
{
    for (int i = 0; i < kVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        const auto& s = p[(size_t) i];
        v.targetLevel = s.on ? s.gain : 0.0f;
        const float angle = (std::clamp (s.pan, -1.0f, 1.0f) + 1.0f) * (float) kPi * 0.25f;
        v.gl = std::cos (angle); v.gr = std::sin (angle);
        if (inputMidi < 0.0f) continue;
        const float note = ScaleEngine::shiftDegrees (targetMidi, mask, s.degrees);
        const float expression = outputMidi - transpose - targetMidi;
        const float wanted = note + expression + transpose + s.cents / 100.0f;
        v.ratio = std::clamp (semitonesToRatio (wanted - inputMidi), 0.25f, 4.0f);
    }
}

void HarmonyEngine::process (const Ring& in, const PitchMarks& marks, int64_t outTime, int64_t now,
                             float formantShift, bool preserve, int lookahead, float voicedMix,
                             float& left, float& right)
{
    for (auto& v : voices)
    {
        v.level += smooth * (v.targetLevel - v.level);
        if (v.level < 1.0e-4f && v.targetLevel <= 0.0f) continue;
        const float y = v.shifter.process (in, marks, outTime, now, v.ratio, formantShift, preserve, lookahead)
                        * v.level * voicedMix;     // las consonantes no se duplican
        left += y * v.gl;
        right += y * v.gr;
    }
}
}
