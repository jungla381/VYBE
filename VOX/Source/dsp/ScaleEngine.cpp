#include "ScaleEngine.h"

namespace vybe
{
namespace
{
    struct Def { const char* name; uint16_t mask; };
    constexpr uint16_t bits (std::initializer_list<int> l)
    {
        uint16_t m = 0;
        for (int i : l) m = (uint16_t) (m | (1u << i));
        return m;
    }
    const Def kScales[ScaleEngine::kNumScales] = {
        { "Mayor",             bits ({ 0, 2, 4, 5, 7, 9, 11 }) },
        { "Menor natural",     bits ({ 0, 2, 3, 5, 7, 8, 10 }) },
        { "Menor armonica",    bits ({ 0, 2, 3, 5, 7, 8, 11 }) },
        { "Menor melodica",    bits ({ 0, 2, 3, 5, 7, 9, 11 }) },
        { "Cromatica",         0x0fff },
        { "Pentatonica mayor", bits ({ 0, 2, 4, 7, 9 }) },
        { "Pentatonica menor", bits ({ 0, 3, 5, 7, 10 }) },
        { "Blues",             bits ({ 0, 3, 5, 6, 7, 10 }) },
        { "Jonico",            bits ({ 0, 2, 4, 5, 7, 9, 11 }) },
        { "Dorico",            bits ({ 0, 2, 3, 5, 7, 9, 10 }) },
        { "Frigio",            bits ({ 0, 1, 3, 5, 7, 8, 10 }) },
        { "Lidio",             bits ({ 0, 2, 4, 6, 7, 9, 11 }) },
        { "Mixolidio",         bits ({ 0, 2, 4, 5, 7, 9, 10 }) },
        { "Locrio",            bits ({ 0, 1, 3, 5, 6, 8, 10 }) },
        { "Personalizada",     0x0fff }
    };
    inline bool allowed (int note, uint16_t mask) { return (mask >> (((note % 12) + 12) % 12)) & 1; }
}

const char* ScaleEngine::scaleName (int i) { return kScales[std::clamp (i, 0, kNumScales - 1)].name; }

uint16_t ScaleEngine::maskFor (int key, int scale)
{
    const uint16_t m = kScales[std::clamp (scale, 0, kNumScales - 1)].mask;
    const int k = ((key % 12) + 12) % 12;
    return (uint16_t) (((m << k) | (m >> (12 - k))) & 0x0fff);
}

float ScaleEngine::nearest (float midi, uint16_t mask, float current, float hysteresis)
{
    if ((mask & 0x0fff) == 0) return midi;
    const int base = (int) std::floor (midi);
    float best = midi, bestDist = 1000.0f;
    for (int n = base - 12; n <= base + 13; ++n)
        if (allowed (n, mask) && std::abs ((float) n - midi) < bestDist)
        {
            bestDist = std::abs ((float) n - midi);
            best = (float) n;
        }
    if (current > -500.0f && allowed ((int) std::lround (current), mask)
        && std::abs (current - midi) < bestDist + hysteresis)
        return current;
    return best;
}

float ScaleEngine::shiftDegrees (float note, uint16_t mask, int degrees)
{
    if ((mask & 0x0fff) == 0) return note;
    int n = (int) std::lround (note);
    const int dir = degrees > 0 ? 1 : -1;
    for (int left = std::abs (degrees); left > 0; --left)
        do { n += dir; } while (! allowed (n, mask));
    return (float) n;
}

void KeyDetector::add (float midi, float weight)
{
    const int pc = (((int) std::lround (midi)) % 12 + 12) % 12;
    chroma[(size_t) pc] += weight;
    total += weight;
}

KeyDetector::Result KeyDetector::estimate() const
{
    static const float major[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float minor[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    Result r;
    if (total <= 0.0f) return r;
    float best = -2.0f, second = -2.0f;
    for (int mode = 0; mode < 2; ++mode)
        for (int key = 0; key < 12; ++key)
        {
            const float* p = mode == 0 ? major : minor;
            float mx = total / 12.0f, mp = 0.0f;
            for (int i = 0; i < 12; ++i) mp += p[i] / 12.0f;
            float num = 0, dx = 0, dp = 0;
            for (int i = 0; i < 12; ++i)
            {
                const float x = chroma[(size_t) ((key + i) % 12)] - mx, y = p[i] - mp;
                num += x * y; dx += x * x; dp += y * y;
            }
            const float c = dx > 0.0f ? num / std::sqrt (dx * dp) : 0.0f;
            if (c > best) { second = best; best = c; r.key = key; r.minor = mode == 1; }
            else if (c > second) second = c;
        }
    // Confianza: ajuste al perfil, separación con la 2ª opción y cantidad de audio (~8 s).
    const float fit = std::clamp (best, 0.0f, 1.0f);
    const float margin = std::clamp ((best - second) / 0.15f, 0.0f, 1.0f);
    const float amount = std::clamp (total / 8.0f, 0.0f, 1.0f);
    r.confidence = fit * (0.5f + 0.5f * margin) * amount;
    return r;
}
}
