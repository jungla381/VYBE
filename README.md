# NEXUS STUDIO — Plugin Suite v0.1
Four independent original JUCE projects: SPECTRA (EQ), KNOCK (compressor), VOX
(vocal chain), PULSE (rhythmic volume shaper).
This branch is separate from the working VYBE plugin on main.
The Actions workflow builds macOS universal VST3/AU and Windows VST3, runs DSP
tests and a minimal VST3 host smoke test, then uploads separate ZIP artifacts.
macOS packages are ad-hoc signed, not notarized. This is a test release: no
manual DAW verification, and the per-project README describes known limitations.
Install only after saving and closing FL Studio; keep a copy of existing plugins.
