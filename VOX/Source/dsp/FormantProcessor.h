#pragma once
#include "Common.h"

namespace vybe
{
// El timbre vive en la forma de cada grano: copiarlo tal cual conserva los formantes;
// remuestrearlo los desplaza sin cambiar la frecuencia fundamental.
class FormantProcessor
{
public:
    static float ratioFor (float shiftSemitones, bool preserve, float pitchRatio)
    {
        const float r = semitonesToRatio (shiftSemitones) * (preserve ? 1.0f : pitchRatio);
        return std::clamp (r, 0.5f, 2.0f);
    }

    // Suma un grano Hann centrado en 'outCentre', leído alrededor de 'inCentre'.
    static void addGrain (const Ring& in, Ring& out, Ring& weight,
                          double inCentre, double outCentre, float period, float formant, int64_t firstWritable)
    {
        const double half = (double) period / std::max (1.0f, formant);
        const auto first = std::max ((int64_t) std::ceil (outCentre - half), firstWritable);
        const auto last  = (int64_t) std::floor (outCentre + half);
        if (last < first) return;
        // Coseno generado por recurrencia para no llamar a cos() en cada muestra.
        const double step = kPi / half;
        const double c0 = std::cos (step * ((double) first - outCentre));
        double cPrev = std::cos (step * ((double) first - 1.0 - outCentre)), c = c0;
        const double k = 2.0 * std::cos (step);
        for (int64_t n = first; n <= last; ++n)
        {
            const float w = 0.5f + 0.5f * (float) c;
            out[n] += w * in.read (inCentre + ((double) n - outCentre) * formant);
            weight[n] += w;
            const double next = k * c - cPrev;
            cPrev = c; c = next;
        }
    }
};
}
