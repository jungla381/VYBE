# PULSE — Nexus Studio, version 0.1
Original JUCE volume shaper with a sample-clock/host-PPQ tempo sync, MIDI and audio-sidechain triggers, 17 editable amplitude nodes, 20 factory curves, dry/wet and depth controls, complementary low/full/custom band modulation, detector controls, native resizeable UI, input/output/sidechain waveforms, and parameter recall through APVTS. Curves are editable by drawing/dragging fixed horizontal points; reset and invert operate on real curve parameters. A/B compares in-memory parameter state.

## Build
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```
JUCE 8.0.4 is fetched when needed. Use `-DJUCE_PATH=/path/to/JUCE` for an existing checkout. Pure DSP testing without JUCE: `cmake -S . -B testbuild -DBUILD_PLUGIN=OFF && cmake --build testbuild && ctest --test-dir testbuild`. A direct C++17 build is also possible; see Tests/PulseTests.cpp.

## Usage
Choose SYNC for the host tempo. MIDI triggers a one-shot or gated curve; select any note/channel or a specific target. AUDIO SIDECHAIN requires routing a kick to PULSE's secondary audio input in the DAW; it does not silently use the main signal. Filter/sensitivity/threshold and retrigger hold tune the trigger. Full band applies the curve to the whole signal. Low band leaves the complementary upper portion unaffected. Custom exposes low/mid/high depths.

Fixed-point interpolation and first-order complementary splits are intentionally lightweight. No free X-node positioning, custom saved curve *files* (host preset/state recall works), variable slope/linear-phase crossover, waveform overlays share chronological snapshot windows and are not sample-aligned to the rhythmic graph, and no DAW-specific transport validation performed locally. Meter/curve visualization reads atomics and does not drive the DSP. Real-world listening tests and DAW validation remain necessary. Factory presets are starting points, not a guarantee of matching another commercial plugin. The local pure C++17 unit tests cover gain ranges, curves, complementary recombination and gain smoothing; plugin compilation/load checks belong to the CI.
