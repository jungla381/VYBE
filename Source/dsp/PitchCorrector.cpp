#include "PitchCorrector.h"

namespace vybe
{
void PitchCorrector::reset()
{
    target = -1000.0f; centre = offset = noteAge = 0.0f; silence = 1.0f;
    vibrato.reset();
}

CorrectionState PitchCorrector::process (float hz, float dt, const CorrectionParams& p)
{
    CorrectionState s;
    if (hz <= 0.0f)
    {
        silence += dt;
        if (silence > 0.08f) { target = -1000.0f; offset = 0.0f; }
        return s;
    }
    const bool onset = silence > 0.08f || target < -500.0f;
    silence = 0.0f;

    const float in = hzToMidi (hz, p.refA4);
    const uint16_t mask = p.midiMask != 0 ? p.midiMask : p.scaleMask;
    const float previous = target;

    if (p.graphTarget >= 0.0f) target = p.graphTarget;
    else target = ScaleEngine::nearest (in, mask, previous, p.hysteresis);

    const bool newNote = onset || std::abs (in - centre) > 0.8f
                         || (p.graphTarget < 0.0f && std::abs (target - previous) > 0.5f);
    if (newNote) { centre = in; noteAge = 0.0f; if (onset) vibrato.noteOn(); }
    else         { centre += onePoleCoef (dt, 0.12f) * (in - centre); noteAge += dt; }

    float out;
    if (p.graphTarget >= 0.0f)
    {
        out = p.graphTarget;               // la curva manual manda
        offset = out - in;
    }
    else
    {
        // Flex: las desviaciones amplias se consideran expresivas y se corrigen menos.
        const float dev = std::abs (target - centre);
        float weight = 1.0f;
        if (p.flex > 0.0f)
        {
            const float win = 0.08f + (1.0f - p.flex) * 1.2f;
            weight = std::clamp ((2.0f * win - dev) / win, 0.0f, 1.0f);
        }
        // Humanize: corrección más lenta en notas sostenidas.
        const float sustain = std::clamp ((noteAge - 0.15f) / 0.25f, 0.0f, 1.0f);
        const float tau = std::max(0.003f, p.retuneMs * 0.001f / 2.0f) + p.humanize * sustain * 0.6f;
        offset += onePoleCoef (dt, tau) * ((target - centre) * weight - offset);

        // Vibrato original: con retune 0 desaparece (efecto robótico).
        const float keep = p.naturalVibrato * std::clamp ((p.retuneMs + p.humanize * sustain * 400.0f) / 80.0f, 0.0f, 1.0f);
        const float wet = centre + offset + (in - centre) * keep;
        out = in + p.amount * (wet - in);
    }

    out += vibrato.process (dt, p.vibRate, p.vibDepth, p.vibDelayMs);
    s.inputMidi = in;
    s.targetMidi = target;
    s.outputMidi = out + p.transpose;
    s.ratio = std::clamp (semitonesToRatio (s.outputMidi - in), 0.2f, 4.5f);
    return s;
}
}
