# VOX — Nexus Studio
All-in-one vocal processing VST3/AU. Original interface, editable 40 factory presets,
eight macros plus intensity, manual controls on seven pages, parameter locks and A/B.
Auto Mix measures a ten-second vocal passage and adapts EQ, dynamics, gate, de-essing
and color to its measured spectral balance, level and crest factor. Select key/scale
manually (do not infer the musical key reliably from isolated vocals).
The pitch DSP is reused from the studio's VYBE project. Effects are original DSP.
Noise attenuation is envelope-based, not neural denoising; the limiter is sample-peak,
not true-peak; the reverb is a lightweight delay network. Auto Mix is heuristic,
not a trained ML model. No guarantee of professional results on every recording.
The EQ panel shows the input spectrum; use the parameter knobs to edit each band.
Build with CMake and JUCE 8.0.4. No native FL Studio validation yet.
