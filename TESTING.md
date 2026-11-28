# Testing GOD ATOM

## Engine tests (no JUCE window)

```
cmake -S . -B build-engine -G Ninja -DGODATOM_ENGINE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-engine
./build-engine/godatom_engine_tests
```

These cover bypass/Amount-0 bit-exact null, NaNs, latency vs a measured impulse at 1×/2×/4×/8×, EQ vs the RBJ cookbook, the documented Atom curve, the textbook soft-knee compressor, mid-only detection, the −0.1 dBFS ceiling and a true-peak check, oversampling aliasing, LUFS vs ITU-R BS.1770-4, every control changing the sound, distinct presets, a CPU realtime ratio, and (v1.1) the bass-weight catch-up, sub-band behaviour, burst recovery, saturator THD and unity small-signal gain, the soft safety knee, a true-peak check against an independent 4× reference, the Loud preset, and the before/after analyzer (peak location, level match, difference sign, ring buffer).

## Plugin tests (JUCE processor + editor)

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target godatom_plugin_tests GodAtom_VST3
./build/godatom_plugin_tests_artefacts/Release/godatom_plugin_tests
```

These take screenshots (the default layout at 75%, 100%, 125%, 150% and 200% UI scale, the analyzer with MATCH on and off and with the analyzer disabled, Amount 0, the Loud preset and the settings panel) and write level-matched WAV demos into `diag/`. They also save, list and reload a named user preset under `~/Library/Audio/Presets/GOD ATOM`, then delete the test file. They also check that the analyzer and MATCH never change the audio (bit-identical output), that the display settings round-trip through the plugin state and that a v1.0 state loads with both on.

## Offline song analysis (optional)

```
g++ -O2 -std=c++20 -Isrc/engine scripts/measure_render.cpp -o /tmp/measure_render
/tmp/measure_render input.wav outdir
python3 scripts/analyze_song.py outdir my-prefix
```

The analysis level-matches each render to the dry file before comparing bands, and prints a pass/fail table against the v1.1 targets.


## pluginval

On the Mac CI zip (public repo only), pluginval runs at strictness 10 and must pass.
