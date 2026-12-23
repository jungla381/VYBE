#include "PitchShifter.h"

namespace vybe
{
const PitchMarks::Mark* PitchMarks::find (double t, double now, float formant) const
{
    const Mark* best = nullptr;
    double bestDist = 1.0e18;
    const int64_t n = std::min<int64_t> (count, kSize);
    for (int64_t i = 0; i < n; ++i)
    {
        const Mark& m = marks[(size_t) ((count - 1 - i) % kSize)];
        // El grano lee hasta pos + periodo (la ventana se estrecha si formant > 1).
        const double reach = (double) m.period * (formant < 1.0f ? formant : 1.0f);
        if (m.pos + reach + 3.0 > now)
            continue;
        const double d = std::abs (m.pos - t);
        if (d < bestDist) { bestDist = d; best = &m; }
        else if (m.pos < t) break;
    }
    return best;
}

PitchMarks::Mark nextMark (const Ring& in, const PitchMarks::Mark& prev, float period, bool voiced)
{
    PitchMarks::Mark m { prev.pos + period, period, voiced };
    if (! voiced || ! prev.voiced) return m;

    const int radius = std::max (1, (int) (period * 0.12f));
    const int half = std::max (8, (int) (period * 0.5f));
    const int stride = std::max (1, half / 160);
    int bestD = 0;
    float bestC = -2.0f, c[3] {};
    auto corr = [&] (int d)
    {
        double num = 0, ea = 0, eb = 0;
        for (int k = -half; k < half; k += stride)
        {
            const float a = in.read (prev.pos + k);
            const float b = in[(int64_t) std::llround (m.pos) + d + k];
            num += (double) a * b; ea += (double) a * a; eb += (double) b * b;
        }
        return (float) (num / std::sqrt (ea * eb + 1.0e-20));
    };
    const double rounded = (double) std::llround (m.pos);
    for (int d = -radius; d <= radius; ++d)
    {
        const float v = corr (d);
        if (v > bestC) { bestC = v; bestD = d; }
    }
    c[0] = corr (bestD - 1); c[1] = bestC; c[2] = corr (bestD + 1);
    const float den = c[0] - 2.0f * c[1] + c[2];
    const float frac = std::abs (den) > 1.0e-9f ? std::clamp (0.5f * (c[0] - c[2]) / den, -0.5f, 0.5f) : 0.0f;
    if (bestC > 0.3f) m.pos = rounded + bestD + frac;
    m.period = (float) (m.pos - prev.pos);       // separación real entre marcas
    return m;
}

void PitchShifter::prepare (int ringSize) { out.prepare (ringSize); weight.prepare (ringSize); reset(); }
void PitchShifter::reset() { out.clear(); weight.clear(); synth = -1.0; lastRatio = 1.0f; wasVoiced = false; }
}
