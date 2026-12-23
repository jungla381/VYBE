#pragma once
#include "Common.h"
#include <array>

namespace vybe
{
// Máscara de 12 bits: bit 0 = Do, bit 11 = Si.
class ScaleEngine
{
public:
    static constexpr int kNumScales = 15;
    static const char* scaleName (int index);
    static uint16_t maskFor (int key, int scale);       // scale 14 = personalizada (devuelve cromática)
    // Nota permitida más cercana. current: nota actual (histéresis) o -1000.
    static float nearest (float midi, uint16_t mask, float current, float hysteresis);
    // Mueve 'note' un número de grados dentro de la escala (para armonías).
    static float shiftDegrees (float note, uint16_t mask, int degrees);
};

// Detección de tonalidad (perfiles de Krumhansl-Kessler sobre un cromagrama de la voz).
class KeyDetector
{
public:
    struct Result { int key = 0; bool minor = false; float confidence = 0.0f; };
    void reset() { chroma.fill (0.0f); total = 0.0f; }
    void add (float midi, float weight);
    Result estimate() const;
private:
    std::array<float, 12> chroma {};
    float total = 0.0f;
};
}
