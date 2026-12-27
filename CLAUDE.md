# CLAUDE.md -- Advanced Compressor

## Project Overview

Advanced Compressor is a JUCE 8 audio plugin (VST3/AU/CLAP/Standalone) implementing a professional dynamics compressor with 14 styles (including upward and TTM), character saturation, 6-band sidechain EQ, M/S processing, oversampling up to 32x, host-synced rhythmic compression, undo/redo, A/B comparison, and delta monitoring. Sister plugin to Advanced EQ (`../advanced-eq`).

![Advanced Compressor](docs/images/plugin-screenshot.png)

## Shared code (pfs-core)

Fonts, value formatting (`pfs::ValueText`), `pfs::TripleBuffer`, the spectrum visualiser, the help overlay, the preset browser + favourites and (except the EQ) MIDI learn live in the shared JUCE module `libs/pfs-core` (submodule, repo straplocked/pfs-core), namespace `pfs`. Include `<pfs_core/pfs_core.h>`. Change shared code there, not in this repo, and keep all four Advanced plugins building.

`tests/ConformanceTests.cpp` runs the shared conformance tests from pfs-core (`libs/pfs-core/test/README.md`): buffer sizes, latency, bypass, bad input, state, allocations, clicks. When you add a mode or a control that adds latency, add it to the setups there.

## Build

```bash
cmake -B build && cmake --build build
```

Requires CMake 3.25+, C++20 compiler, JUCE 8.0.18 (submodule). Builds Standalone + VST3 + AU (macOS).

## Architecture

- **Lock-free audio thread**: Parameters read via `std::atomic<float>*` in `CompressorParameterAttachment`. Never allocate, lock, or do I/O on the audio thread.
- **Triple-buffered data transfer**: `TripleBuffer<T>` passes metering and FFT data from audio thread to UI thread without locks.
- **Per-sample processing**: Compression runs sample-by-sample in `CompressorEngine::process()` for accurate envelope tracking.
- **APVTS with Undo**: All 88 parameters managed via `juce::AudioProcessorValueTreeState` backed by `juce::UndoManager`. Parameter layout in `ParameterLayout.cpp`.
- **A/B comparison**: Two `ValueTree` snapshots swapped via `apvts.replaceState()`.

## Key Source Paths

| Path | Purpose |
|------|---------|
| `source/PluginProcessor.h/cpp` | Audio processor, APVTS, undo manager, A/B state, serialization |
| `source/PluginEditor.h/cpp` | 3-panel GUI layout |
| `source/dsp/CompressorEngine.h/cpp` | Top-level DSP chain (compression + character + auto threshold) |
| `source/dsp/CompressorCore.h/cpp` | Per-channel detector+computer+envelope |
| `source/dsp/CompressorStyle.h` | 14 styles + StyleBehavior definitions |
| `source/dsp/EnvelopeFollower.h/cpp` | Attack/release/hold with opto, program-dependent, and gain-dependent modes |
| `source/dsp/GainComputer.h` | Soft-knee gain computation with optional variable ratio (Vari-Mu) |
| `source/dsp/CharacterProcessor.h` | Tube/Diode/Bright saturation waveshapers with drive |
| `source/dsp/AutoThreshold.h` | Per-sample follower that scales the trigger to a fixed level |
| `source/dsp/SidechainEQ.h/cpp` | 6-band SC EQ, any shape, stereo/L/R/M/S; also draws the graph's curves |
| `source/dsp/ThreeBandSplitter.h` | Bands of the TTM style and the matching dry phase |
| `source/parameters/StateMigration.h` | Upgrades sessions of older versions |
| `source/parameters/ParameterIDs.h` | All parameter ID constants + name lists |
| `source/parameters/ParameterLayout.cpp` | APVTS layout factory |
| `source/parameters/CompressorParameterAttachment.h` | Lock-free atomic param bridge |
| `source/utils/Constants.h` | All ranges, defaults, UI dimensions |
| `source/ui/LookAndFeel/ColourPalette.h` | Color scheme |

## Compression Styles (14)

| Style | Detection | Topology | Character |
|-------|-----------|----------|-----------|
| Clean | Peak | Feedforward | Transparent, program-dependent release |
| Classic | RMS | Feedback | Vintage glue, program-dependent release |
| Opto | RMS | Feedforward | Two-stage release (LDR model) |
| Vocal | Peak+RMS | Feedforward | Adaptive knee/ratio |
| Mastering | RMS | Feedforward | Maximum transparency |
| Bus | RMS | Feedback | Cohesive glue |
| Punch | Peak | Feedforward | Fast, transient-preserving |
| Pumping | Peak | Feedforward | Exaggerated envelope |
| Versatile | Peak+RMS | Feedforward | Balanced general-purpose |
| Smooth | RMS | Feedforward | Super-smooth, large knee |
| Op-El | RMS | Feedforward | Gain-dependent attack (warm opto-tube) |
| Vari-Mu | RMS | Feedback | Variable ratio with signal level |
| Upward | RMS | Feedforward | Boosts signals below threshold |
| TTM | RMS | Feedforward | Downward + upward compression in three bands |

## Character Modes

- **Off**: No saturation
- **Tube**: Asymmetric tanh waveshaper (warm, soft clipping)
- **Diode**: Symmetric hard clipping with soft knee
- **Bright**: Chebyshev polynomial adding odd harmonics

Each mode has an adjustable **Drive** parameter (0-24 dB) with automatic gain compensation and DC blocking.

## Signal Flow

```
Input -> Input Gain/Pan -> [Dry copy, delayed by the latency]
  -> Trigger: internal/external x SC Level x Auto Threshold -> Sidechain EQ
     (or MIDI notes / host sync pulses, without EQ)
  -> [Character, if routed Pre] -> M/S encode -> Lookahead
  -> CompressorCore: detector, gain computer, envelope (TTM: three bands)
  -> Stereo Link or M/S Amount -> Apply GR -> M/S decode
  -> [Character, if routed Post]
  -> Wet Gain / Auto Gain / Wet Pan -> Mix + Dry Gain -> Delta (optional)
  -> Listen or Hear GR (optional) -> Output Gain/Pan -> Output
```

Stereo modes: Normal, Mid-only, Side-only, M>S (mid drives side), S>M (side drives mid).

Presets never touch the parameters in `PresetManager::isGlobal()`; add a parameter there if it belongs to the instance and not to the sound.

Docs images: `tools/capture_screenshots.sh` (Linux, Xvfb).

## Conventions

- **Code style**: Whitespace-heavy JUCE style -- spaces inside parentheses, Allman-ish braces, 4-space indent.
- **File naming**: PascalCase for classes, matching header/source names.
- **Parameters**: String IDs like `"threshold"`, `"sc_lc_freq"`, `"char_mode"`. Constants in `ParamIDs` namespace.
- **DSP classes**: `prepare(sampleRate, ...)` / `reset()` / `process(...)` pattern. Header-only for simple processors (CharacterProcessor, AutoThreshold).
- **UI components**: JUCE `Component` subclasses with `paint()` / `resized()`. Timer-driven at 30 Hz.
- **No JUCE `Slider::Listener`**: Use APVTS attachments (`SliderAttachment`, `ComboBoxAttachment`, `ButtonAttachment`).

## Adding a Parameter

1. Add ID constant in `ParameterIDs.h`
2. Add range/default in `Constants.h`
3. Add to APVTS layout in `ParameterLayout.cpp`
4. Add atomic pointer + load in `CompressorParameterAttachment.h`
5. Add field to `CompressorParameters` struct
6. Use in DSP via `CompressorEngine::updateParameters()`

## Adding a Compression Style

1. Add enum value in `CompressorStyle.h`
2. Add `StyleBehavior` case in `getStyleBehavior()`
3. Add name to `getStyleNames()` in `ParameterIDs.h`
4. Update `Constants::kNumStyles`
5. If special behavior needed, update `EnvelopeFollower` and/or `GainComputer`

## Common Tasks

- **Change compression behavior**: Modify `StyleBehavior` values in `CompressorStyle.h`
- **Add a factory preset**: Add to the list in `FactoryPresets.cpp`, with a hint (docs/presets.md)
- **Change UI colors**: Edit `ColourPalette.h`
- **Adjust parameter ranges**: Edit `Constants.h` and `ParameterLayout.cpp`
- **Add a new DSP stage**: Integrate in `CompressorEngine::process()`
- **Add a character mode**: Add waveshaper function in `CharacterProcessor.h`, add enum value
