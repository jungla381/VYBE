#pragma once
#include "Common.h"
#include "ScaleEngine.h"
#include "VibratoEngine.h"

namespace vybe
{
struct CorrectionParams
{
    float retuneMs = 20.0f, humanize = 0.0f, flex = 0.0f, amount = 1.0f, naturalVibrato = 1.0f;
    float transpose = 0.0f, refA4 = 440.0f, hysteresis = 0.15f;
    float vibRate = 5.5f, vibDepth = 0.0f, vibDelayMs = 300.0f;
    uint16_t scaleMask = 0x0fff, midiMask = 0;   // midiMask != 0 manda sobre la escala
    float graphTarget = -1.0f;                   // nota MIDI dibujada en el editor, <0 = ninguna
};

struct CorrectionState
{
    float inputMidi = -1.0f, targetMidi = -1.0f, outputMidi = -1.0f;
    float ratio = 1.0f;        // relación de tono a aplicar
};

class PitchCorrector
{
public:
    void reset();
    CorrectionState process (float hz, float dt, const CorrectionParams& p);
private:
    float target = -1000.0f, centre = 0.0f, offset = 0.0f, noteAge = 0.0f, silence = 1.0f;
    VibratoEngine vibrato;
};
}
