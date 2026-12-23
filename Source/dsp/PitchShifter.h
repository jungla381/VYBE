#pragma once
#include "Common.h"
#include "FormantProcessor.h"

namespace vybe
{
// Marcas de periodo de la señal de entrada, compartidas por todas las voces.
class PitchMarks
{
public:
    static constexpr int kSize = 1024;
    struct Mark { double pos; float period; bool voiced; };
    void reset() { count = 0; }
    void add (const Mark& m) { marks[(size_t) (count++ % kSize)] = m; }
    bool empty() const { return count == 0; }
    const Mark& last() const { return marks[(size_t) ((count - 1) % kSize)]; }
    // Marca más cercana a 't' cuyo grano ya esté completo en el instante 'now'.
    const Mark* find (double t, double now, float formant) const;
private:
    Mark marks[kSize] {};
    int64_t count = 0;
};

// Coloca la siguiente marca buscando la máxima similitud con el periodo anterior.
PitchMarks::Mark nextMark (const Ring& in, const PitchMarks::Mark& prev, float period, bool voiced);

// Una voz TD-PSOLA: cambia el tono sin cambiar la duración.
class PitchShifter
{
public:
    void prepare (int ringSize);
    void reset();
    // outTime: instante de entrada que se va a emitir. now: última muestra recibida.
    float process (const Ring& in, const PitchMarks& marks, int64_t outTime, int64_t now,
                   float pitchRatio, float formantShift, bool preserveFormants, int lookahead)
    {
        return process (in, marks, outTime, now, [pitchRatio] (double) { return pitchRatio; },
                        formantShift, preserveFormants, lookahead);
    }

    // ratioAt(t): relación de tono deseada para el instante de entrada t. Evaluarla en la
    // propia marca hace que periodo y corrección correspondan al mismo momento.
    template <typename RatioFn>
    float process (const Ring& in, const PitchMarks& marks, int64_t outTime, int64_t now,
                   RatioFn&& ratioAt, float formantShift, bool preserve, int lookahead)
    {
        if (synth < 0.0) synth = (double) outTime;
        for (int guard = 0; guard < 16; ++guard)   // granos cuyo inicio está a punto de emitirse
        {
            const auto* m = marks.find (synth, (double) now,
                                        FormantProcessor::ratioFor (formantShift, preserve, lastRatio));
            // Schedule early enough even when the next period suddenly grows.
            if (m == nullptr || synth > (double)outTime + lookahead / 4.2) break;

            const bool voiced = m->voiced;
            const float ratio = voiced ? (float) ratioAt (m->pos - 0.5 * m->period) : 1.0f;
            lastRatio = ratio;
            const float formant = voiced ? FormantProcessor::ratioFor (formantShift, preserve, ratio) : 1.0f;
            // Keep the synthesis clock continuous through all note/voicing transitions.
            wasVoiced = voiced;
            // Sin cambio de tono, las marcas de síntesis coinciden con las de análisis.
            
            const double centre = voiced ? m->pos : synth;   // sin tono: copia exacta
            FormantProcessor::addGrain (in, out, weight, centre, synth, m->period, formant, outTime);
            synth += (double) m->period / ratio;
            if (synth < (double) outTime - lookahead) synth = (double) outTime;
        }
        const float w = weight[outTime];
        const float safe = std::clamp(w / 0.08f, 0.0f, 1.0f);
        const float y = lastRatio < 0.65f ? out[outTime]/std::max(1.0f,w) : in[outTime]*(1.0f-safe) + out[outTime]/std::max(0.08f,w);
        // Normalized overlap-add: no amplitude pumping when grain density changes.
        out[outTime] = 0.0f;
        weight[outTime] = 0.0f;
        return y;
    }
private:
    Ring out, weight;
    double synth = -1.0;
    float lastRatio = 1.0f;
    bool wasVoiced = false;
};
}
