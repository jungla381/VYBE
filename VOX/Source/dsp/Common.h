#pragma once
// VYBE - NEXUS STUDIO. Utilidades comunes del motor DSP (sin dependencias).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vybe
{
constexpr double kPi = 3.14159265358979323846;

inline float hzToMidi (float hz, float refA4) { return 69.0f + 12.0f * std::log2 (hz / refA4); }
inline float midiToHz (float m, float refA4)  { return refA4 * std::pow (2.0f, (m - 69.0f) / 12.0f); }
inline float semitonesToRatio (float st)      { return std::pow (2.0f, st / 12.0f); }
inline float onePoleCoef (float dt, float tau){ return tau <= 1.0e-5f ? 1.0f : 1.0f - std::exp (-dt / tau); }

// Buffer circular direccionado por tiempo absoluto en muestras.
class Ring
{
public:
    void prepare (int minSize)
    {
        int n = 1;
        while (n < minSize) n <<= 1;
        data.assign ((size_t) n, 0.0f);
        mask = n - 1;
    }
    void clear()                               { std::fill (data.begin(), data.end(), 0.0f); }
    float& operator[] (int64_t i)              { return data[(size_t) (i & mask)]; }
    float  operator[] (int64_t i) const        { return data[(size_t) (i & mask)]; }
    // Lectura fraccionaria con interpolación cúbica (Catmull-Rom).
    float read (double pos) const
    {
        const auto i = (int64_t) std::floor (pos);
        const float t = (float) (pos - (double) i);
        const float a = (*this)[i - 1], b = (*this)[i], c = (*this)[i + 1], d = (*this)[i + 2];
        return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
    }
private:
    std::vector<float> data;
    int64_t mask = 0;
};
}
