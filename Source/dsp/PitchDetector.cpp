#include "PitchDetector.h"

namespace vybe
{
void PitchDetector::prepare (double sampleRate, float minHz, float maxHz)
{
    sr = sampleRate; fMin = minHz; fMax = maxHz;
    decim = std::max (1, (int) std::floor (sr / 22000.0));
    dsr = sr / decim;
    maxLag = (int) std::ceil (dsr / fMin) + 2;
    window = (int) std::ceil (2.4 * dsr / fMin);
    frame.assign ((size_t) window, 0.0f);
    nsdf.assign ((size_t) maxLag + 1, 0.0f);
    low.prepare (window + 8);
    full.prepare (window * decim + 16);

    // Paso bajo Butterworth de 2º orden (dos etapas en cascada) antes de decimar.
    const double fc = std::min (0.4 * dsr, 4000.0);
    const double k = std::tan (kPi * fc / sr), q = std::sqrt (0.5);
    const double norm = 1.0 / (1.0 + k / q + k * k);
    b0 = (float) (k * k * norm); b1 = 2.0f * b0; b2 = b0;
    a1 = (float) (2.0 * (k * k - 1.0) * norm);
    a2 = (float) ((1.0 - k / q + k * k) * norm);
    reset();
}

void PitchDetector::reset()
{
    full.clear(); low.clear();
    nFull = nLow = 0; decimCount = 0;
    z1[0] = z1[1] = z2[0] = z2[1] = 0.0f;
    history = { 0, 0, 0 };
}

void PitchDetector::push (float x)
{
    full[nFull++] = x;
    float y = x;
    for (int s = 0; s < 2; ++s)
    {
        const float out = b0 * y + z1[s];
        z1[s] = b1 * y - a1 * out + z2[s];
        z2[s] = b2 * y - a2 * out;
        y = out;
    }
    if (++decimCount >= decim) { decimCount = 0; low[nLow++] = y; }
}

PitchEstimate PitchDetector::analyse (float tracking)
{
    PitchEstimate est;
    double energy = 0.0, mean = 0.0;
    for (int i = 0; i < window; ++i) { frame[(size_t) i] = low[nLow - window + i]; mean += frame[(size_t) i]; }
    mean /= window;
    for (auto& v : frame) { v -= (float) mean; energy += (double) v * v; }
    est.rms = (float) std::sqrt (energy / window);
    if (est.rms < 0.002f) { history = { 0, 0, 0 }; return est; }   // ~ -54 dBFS

    const int minLag = std::max (2, (int) std::floor (dsr / fMax));
    double m = 2.0 * energy;
    for (int tau = 0; tau <= maxLag; ++tau)
    {
        double acf = 0.0;
        const float* a = frame.data();
        const float* b = frame.data() + tau;
        for (int i = 0, n = window - tau; i < n; ++i) acf += (double) a[i] * b[i];
        nsdf[(size_t) tau] = m > 1.0e-12 ? (float) (2.0 * acf / m) : 0.0f;
        const double l = frame[(size_t) tau], r = frame[(size_t) (window - 1 - tau)];
        m -= l * l + r * r;
    }

    // Picos clave: el máximo de cada tramo positivo tras el primer cruce descendente.
    int tau = 1;
    while (tau < maxLag && nsdf[(size_t) tau] > 0.0f) ++tau;
    int peaks[64]; int numPeaks = 0, best = -1; float highest = 0.0f;
    for (; tau < maxLag; ++tau)
    {
        const float v = nsdf[(size_t) tau];
        if (v > 0.0f && tau >= minLag && v > nsdf[(size_t) tau - 1] && v >= nsdf[(size_t) tau + 1])
            if (best < 0 || v > nsdf[(size_t) best]) best = tau;
        if ((v <= 0.0f || tau == maxLag - 1) && best >= 0)
        {
            if (numPeaks < 64) peaks[numPeaks++] = best;
            highest = std::max (highest, nsdf[(size_t) best]);
            best = -1;
        }
    }
    int chosen = -1;
    for (int i = 0; i < numPeaks; ++i)
        if (nsdf[(size_t) peaks[i]] >= 0.9f * highest) { chosen = peaks[i]; break; }
    if (chosen < 0) { history = { 0, 0, 0 }; return est; }

    const float ym = nsdf[(size_t) chosen - 1], y0 = nsdf[(size_t) chosen], yp = nsdf[(size_t) chosen + 1];
    const float den = ym - 2.0f * y0 + yp;
    const float shift = std::abs (den) > 1.0e-9f ? std::clamp (0.5f * (ym - yp) / den, -0.5f, 0.5f) : 0.0f;
    est.clarity = std::min (1.0f, y0 - 0.25f * (ym - yp) * shift);
    const float threshold = 0.93f - 0.45f * std::clamp (tracking, 0.0f, 1.0f);
    if (est.clarity < threshold) { history = { 0, 0, 0 }; return est; }

    const float period = refineAtFullRate (((float) chosen + shift) * (float) decim);
    float hz = (float) sr / period;
    if (hz < fMin * 0.97f || hz > fMax * 1.03f) return est;

    // Mediana de 3 para eliminar saltos aislados de octava.
    history = { history[1], history[2], hz };
    if (history[0] > 0.0f && history[1] > 0.0f)
    {
        auto h = history;
        std::sort (h.begin(), h.end());
        const float median = h[1];
        if (std::abs (std::log2 (hz / median)) > 0.6f) hz = median;
    }
    est.hz = hz;
    return est;
}

float PitchDetector::refineAtFullRate (float period) const
{
    if (decim == 1) return period;
    const int centre = (int) std::lround (period);
    const int radius = decim + 1;
    const int len = std::min ((int) (2.0f * period), window * decim - centre - radius - 2);
    if (len < 16) return period;
    const int stride = std::max (1, len / 768);
    // La ventana fina se centra en el mismo instante que la ventana gruesa.
    const int start = std::max (0, getCentreDelay() - (len + centre) / 2);
    float values[40];
    int bestIdx = 0;
    const int count = std::min (2 * radius + 1, 40);
    for (int k = 0; k < count; ++k)
    {
        const int lag = centre - radius + k;
        double acf = 0.0, m = 0.0;
        for (int i = 0; i < len; i += stride)
        {
            const float a = full[nFull - 1 - start - i], b = full[nFull - 1 - start - i - lag];
            acf += (double) a * b; m += (double) a * a + (double) b * b;
        }
        values[k] = m > 0.0 ? (float) (2.0 * acf / m) : 0.0f;
        if (values[k] > values[bestIdx]) bestIdx = k;
    }
    if (bestIdx == 0 || bestIdx == count - 1) return period;
    const float ym = values[bestIdx - 1], y0 = values[bestIdx], yp = values[bestIdx + 1];
    const float den = ym - 2.0f * y0 + yp;
    const float shift = std::abs (den) > 1.0e-12f ? std::clamp (0.5f * (ym - yp) / den, -0.5f, 0.5f) : 0.0f;
    return (float) (centre - radius + bestIdx) + shift;
}
}
