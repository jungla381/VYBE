#include "VybeEngine.h"

namespace vybe
{
static float minHzFor (Mode m) { return m == Mode::lowLatency ? 140.0f : 70.0f; }

int VybeEngine::latencyFor (double sampleRate, Mode m)
{
    return (int) std::ceil (sampleRate * 4.2 / minHzFor (m));
}

void VybeEngine::prepare (double sampleRate, Mode m)
{
    sr = sampleRate; mode = m;
    minHz = minHzFor (m);
    latency = latencyFor (sr, m);
    hop = std::max (32, (int) (sr * (m == Mode::creative ? 0.003 : 0.005)));
    // Se dimensiona para el peor caso: así cambiar de modo no reserva memoria.
    const int size = (int) (sr * 0.25);
    input.prepare (size);
    delayed[0].prepare (size); delayed[1].prepare (size);
    detector.prepare (sr, minHz, 1100.0f);
    lead.prepare (size);
    harmony.prepare (sr, size);
    reset();
}

void VybeEngine::reset()
{
    input.clear(); delayed[0].clear(); delayed[1].clear();
    detector.reset(); corrector.reset(); marks.reset(); lead.reset(); harmony.reset();
    now = 0; hopCount = 0; numFrames = 0; trackCount = 0;
    voicedMix = voicedTarget = 0.0f;
    mixSmooth = -1.0f; listenSmooth = 0.0f;
    effectMix=-1;
}

void VybeEngine::analyse (const EngineParams& p, GraphFn graph, void* context)
{
    const PitchEstimate est = detector.analyse (p.tracking);
    const int64_t centre = now - detector.getCentreDelay();
    CorrectionParams cp = p.correction;
    cp.hysteresis = mode == Mode::creative ? 0.0f : cp.hysteresis;
    cp.graphTarget = graph != nullptr ? graph (context, centre) : -1.0f;
    const CorrectionState s = corrector.process (est.hz, (float) hop / (float) sr, cp);

    track[(size_t) (trackCount++ % kTrack)] = { centre, est.hz, s.ratio };
    harmony.update (p.harmony, s.inputMidi, s.targetMidi, s.outputMidi, cp.transpose,
                    cp.midiMask != 0 ? cp.midiMask : cp.scaleMask);
    if (numFrames < kMaxFrames)
        frames[(size_t) numFrames++] = { centre, s.inputMidi, s.targetMidi, s.outputMidi, est.clarity };
}

void VybeEngine::placeMarks()
{
    for (int guard = 0; guard < 8; ++guard)
    {
        if (trackCount == 0) return;
        const double prevPos = marks.empty() ? 0.0 : marks.last().pos;
        const auto& newest = track[(size_t)((trackCount-1)%kTrack)];
        // Never extrapolate pitch across a note transition: wait for centred analysis
        // and for a complete waveform segment before placing the next mark.
        float hz = 0.0f, ratio = 1.0f;
        controlAt(prevPos, hz, ratio);
        float period = hz > 0 ? (float)(sr/hz) : (float)(sr*0.005);
        controlAt(prevPos+period, hz, ratio);
        const bool voiced = hz > 0.0f;
        period = voiced ? (float)(sr/hz) : (float)(sr*0.005);
        if (prevPos + period > newest.time || prevPos + period*2.0 + 4 > now) return;
        if (marks.empty()) marks.add({(double)period,period,false});
        else marks.add(nextMark(input,marks.last(),period,voiced));
    }
}

// Tono y relación de corrección interpolados para un instante de entrada.
void VybeEngine::controlAt (double when, float& hz, float& ratio) const
{
    const int64_t n = std::min<int64_t> (trackCount, kTrack);
    TrackPoint newer {};
    bool haveNewer = false;
    for (int64_t k = 0; k < n; ++k)
    {
        const auto& c = track[(size_t) ((trackCount - 1 - k) % kTrack)];
        hz = c.hz;
        ratio = c.hz > 0.0f ? c.ratio : 1.0f;
        if ((double) c.time <= when)
        {
            if (haveNewer && c.hz > 0.0f && newer.hz > 0.0f)
            {
                const float a = (float) ((when - (double) c.time) / (double) (newer.time - c.time));
                const float alpha = std::clamp(a,0.0f,1.0f);
                ratio = c.ratio + alpha*(newer.ratio-c.ratio);
                hz = c.hz + alpha*(newer.hz-c.hz);
            }
            return;
        }
        newer = c; haveNewer = true;
    }
}

void VybeEngine::process (float* left, float* right, int numSamples, const EngineParams& p,
                          GraphFn graph, void* context)
{
    numFrames = 0;
    const float dt = 1.0f / (float) sr;
    const float voicedCoef = onePoleCoef (dt, mode == Mode::creative ? 0.004f : 0.009f);
    const float gainCoef = onePoleCoef (dt, 0.01f);

    if (mixSmooth < 0.0f) mixSmooth = p.mix;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;
        const float mono = 0.5f * (l + r);
        input[now] = mono;
        delayed[0][now] = l;
        delayed[1][now] = r;
        detector.push (mono);

        if (++hopCount >= hop) { hopCount = 0; analyse (p, graph, context); }
        placeMarks();

        const int64_t outTime = now - latency;
        float outL = 0.0f, outR = 0.0f, hl = 0.0f, hr = 0.0f;
        if (outTime >= 0)
        {
            float hz = 0.0f, unused = 1.0f;
            controlAt ((double) outTime, hz, unused);
            voicedTarget = hz > 0.0f ? 1.0f : 0.0f;
            voicedMix += voicedCoef * (voicedTarget - voicedMix);

            const auto ratioAt = [this] (double t)
            {
                float f = 0.0f, r = 1.0f;
                controlAt (t, f, r);
                return r;
            };
            const float shifted = lead.process (input, marks, outTime, now, ratioAt,
                                                p.formant, p.preserveFormants, latency);
            const float dryMono = input[outTime];
            // Consonantes, respiraciones y ruido pasan sin procesar.
            const bool neutral = p.correction.amount <= 0.0001f && std::abs(p.correction.transpose)<0.0001f && std::abs(p.formant)<0.0001f && p.correction.vibDepth<=0.0001f && graph==nullptr;
            if(effectMix < 0) effectMix=neutral?0.0f:1.0f;
            effectMix += gainCoef*((neutral?0.0f:1.0f)-effectMix);
            const float wet = dryMono + voicedMix * effectMix * (shifted - dryMono);
            hl = 0.0f; hr = 0.0f;
            harmony.process (input, marks, outTime, now, p.formant, p.preserveFormants,
                             latency, voicedMix, hl, hr);

            mixSmooth += gainCoef * (p.mix - mixSmooth);
            listenSmooth += gainCoef * ((p.listenOriginal ? 1.0f : 0.0f) - listenSmooth);
            const float m = mixSmooth * (1.0f - listenSmooth);
            const float dl = delayed[0][outTime], dr = delayed[1][outTime];
            const float side = 0.5f * (dl - dr);       // conserva la imagen estéreo original
            outL = dl * (1.0f - m) + (wet + side + hl) * m;
            outR = dr * (1.0f - m) + (wet - side + hr) * m;
        }
        if (right == nullptr && outTime >= 0)    // mono: las voces suman sin importar el panorama
        {
            const float m = mixSmooth * (1.0f - listenSmooth);
            outL += (hr - hl * 0.2929f - hr * 0.2929f) * m;
        }
        left[i] = outL;
        if (right != nullptr) right[i] = outR;
        ++now;
    }
}
}
