#pragma once
#include "Common.h"
#include <array>

namespace vybe
{
struct PitchEstimate
{
    float hz = 0.0f;       // 0 = sin tono (consonante, respiración, ruido, silencio)
    float clarity = 0.0f;  // 0..1, periodicidad de la señal
    float rms = 0.0f;
    bool voiced() const { return hz > 0.0f; }
};

// McLeod Pitch Method (NSDF) sobre una señal decimada, refinado a frecuencia completa.
class PitchDetector
{
public:
    void prepare (double sampleRate, float minHz, float maxHz);
    void reset();
    // Llamar con cada muestra de entrada.
    void push (float x);
    // Analiza la ventana más reciente. tracking 0..1: más alto = acepta señales menos periódicas.
    PitchEstimate analyse (float tracking);
    // Antigüedad (en muestras) del centro de la ventana de análisis.
    int getCentreDelay() const { return (window * decim) / 2; }

private:
    float refineAtFullRate (float period) const;

    double sr = 44100.0, dsr = 22050.0;
    float fMin = 70.0f, fMax = 1100.0f;
    int decim = 2, decimCount = 0, window = 1024, maxLag = 320;
    Ring full, low;
    int64_t nFull = 0, nLow = 0;
    float z1[2] {}, z2[2] {}, b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::vector<float> frame, nsdf;
    std::array<float, 3> history { 0, 0, 0 };
};
}
