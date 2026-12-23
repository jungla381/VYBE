# KNOCK — Nexus Studio
Original compressor 0.1.0. Native JUCE editor, mono/stereo, four compressor flavours, peak/RMS, external sidechain input, adjustable detector high pass, stereo linked/independent gain reduction, user-controlled parallel mix, soft knee, drive, lookahead and 25 factory presets.

## Build
CMake 3.22+, Xcode 15+ or Visual Studio with C++17, JUCE 8.0.4 auto-fetched or pass -DJUCE_PATH=/path/to/JUCE. Configure Release, run build and ctest. Targets KNOCK_VST3 and KNOCK_AU (Mac). Universal Intel/ARM64 Mac, Windows x64 when configured -A x64. No global dependencies are changed.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Install .vst3 in the host's standard VST3 folder and scan effects in FL Studio. For external sidechain, create a mixer track sidechain send to KNOCK's track and map the external input in the FL wrapper; enable EXT SC. When no external sidechain bus is routed, detection falls back to the main input. Use a copy of the session for initial testing.

## Implementation and limits
- Feed-forward downward compression, continuous quadratic knee; FET/optical/bus are distinct original attack/release/knee/colour models, not hardware emulations.
- Auto Gain is a heuristic based on the transfer curve at -12 dBFS, not a measured loudness-matching guarantee. Auto Release adapts to gain reduction.
- Fixed 10 ms latency is reported to host and maintained through bypass. Lookahead varies detector alignment 0–10 ms (not the plugin's reported latency).
- Peak or RMS detection; optical mode also uses RMS; drive and subtle mode colour use a soft saturator. No oversampling/true-peak guarantee in this version. Ratio up to 100:1 is strong limiting, not a true brickwall limiter.
- A/B is per editor session. Plugin parameter and selected preset number state are persisted by the DAW. No dedicated user-preset filesystem or undo manager.
- Meter values are measured from actual processing; the curve shows the static compressor transfer (not auto makeup or saturation).
- Tests of the independent DSP were executed locally via GCC, passed (23 assertions across four sample rates). macOS and Windows plugin build and FL Studio host interaction require separate CI and device testing; not claimed as done.
