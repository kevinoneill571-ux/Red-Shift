# Red-Shift 1.3.0

Red-Shift is a mono/stereo pitch-shifting audio effect for Ableton Live. Its automatable Pitch control moves in whole semitones from −24 to +24. Drag the dial vertically, or click the readout to type a value. Double-click the dial to return to 0.

**Low Cut** adjusts from **0 Hz to 1 kHz**. **High Cut** adjusts from **1 kHz to 25 kHz**. Each filter starts off and has its own on/off button. The initial cutoff settings are 80 Hz and 12 kHz respectively. You can set either knob before engaging its filter. Click a frequency readout to type a value in Hz or kHz.

## Ableton Live on Apple silicon

Copy `Red-Shift.vst3` to `~/Library/Audio/Plug-Ins/VST3/`. In Live, enable **Use VST3 Plug-In System Folders** in **Settings → Plug-Ins**, then click **Rescan** if needed. Search for **Red-Shift** under **Plug-Ins** and drag it onto an audio track.

The VST3 release is an arm64 macOS bundle with an ad-hoc signature. A source build can produce VST3 and, on macOS, AU.

## Audio behavior

Red-Shift processes equal numbers of input and output frames, preserving the track's tempo and duration. At 0 semitones with both filters off it outputs the original samples with the processing delay so the host can keep the track aligned when pitch is automated. The engine reports about 112.5 ms of latency to the host. Large shifts can change the character of transients and vocals.

The DSP uses Signalsmith Stretch with stereo-linked spectral processing and an overlapping analysis window. The plugin smooths automation and uses a short crossfade around unity and when the host bypasses processing. It adds no output limiter or saturation.

The filters are 12 dB/octave Butterworth stages applied after pitch shifting, from the shared [KobDSP](https://github.com/kevinoneill571-ux/KobDSP) library. Cutoff moves glide and switching a filter on or off crossfades, so neither clicks. An engaged Low Cut at 0 Hz passes the signal through; the High Cut fades itself out between 20 and 25 kHz and passes the signal through at 25 kHz. Filter controls and toggles can be automated and are saved with the Live Set.

## Build

Install CMake 3.24 or newer, Git, and the compiler for your platform. On macOS, install Xcode Command Line Tools. CMake fetches pinned revisions of JUCE, Signalsmith Stretch, and Signalsmith Linear.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The plug-in bundles appear under `build/RedShift_artefacts/Release/`. The tests check pitch, beat spacing, dry-path alignment, automation bounds, filter response and reset behavior at 44.1, 48 and 96 kHz.

Red-Shift source is provided under the GNU AGPLv3. See LICENSE and the notices in the Licenses directory.
