# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/), and this project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- Shares its track's spectrum with Advanced EQ and Advanced MB, so their Clashes panel can show where tracks get in each other's way
- Auto Release (`auto_release`, off by default): program-dependent release, Pro-C 2 style. Transients recover fast, sustained compression slowly; the Release knob sets the centre time
- Unit tests for automation of every parameter, state round-trip, latency transitions, auto release and the loudness meter (EBU Tech 3341)

### Fixed
- Changing lookahead or oversampling while playing no longer clicks (fade out, switch, prime, fade in; GR is kept)
- Loudness meter: no allocation on the audio thread, O(1) per sample instead of re-summing 3 s every block, integrated gating now updates every 100 ms, and readings are no longer 0.25 LU low
- CPU: about 7x less at 1x and about half at 4x/8x (loudness meter, cheaper dB conversions)
- Host automation and MIDI CC no longer fill the undo history; a preset load is one undo step
- A/B slots are saved with the session
- Oversampling is now actually applied (it only added reported latency before) and never allocates on the audio thread
- Dry/wet mix and Delta are latency-aligned with lookahead/oversampling (no comb filtering)
- Host bypass is latency-compensated; latency is reported from `prepareToPlay`
- Blocks larger than the prepared size no longer corrupt memory
- Bright character mode no longer explodes at high drive
- Peak-detecting styles now release at the set release time (hidden ~38 dB/s detector decay removed)
- Style ratio scaling can no longer turn a low ratio into expansion
- Knee display draws the style's real curve (knee offset, ratio scale, range, Vari-Mu)
- Undo steps back one gesture instead of reverting everything since load
- Gain, pan, wet and mix changes are smoothed; pan no longer jumps -3 dB off centre
- MIDI learn no longer locks or allocates on the audio thread
- GR meter shows the block's deepest gain change

### Changed
- Auto Gain is now static (curve-derived, Pro-C style) instead of a slow GR follower
- Input/Output Pan use a balance law (unity at centre)
- Added a headless unit-test target (`-DADVANCED_COMPRESSOR_BUILD_TESTS=ON`)
- Open source release under GPL-3.0-or-later

## [0.1.0] - 2026-02-11

### Added
- 14 compression styles: Clean, Classic, Opto, Vocal, Mastering, Bus, Punch, Pumping, Versatile, Smooth, Op-El, Vari-Mu, Upward, TTM
- Character saturation modes: Off, Tube, Diode, Bright with Drive (0-24 dB)
- 6-band sidechain EQ (low cut, low shelf, 2 bells, high shelf, high cut)
- External sidechain input with audition
- 5 stereo modes: Normal, Mid, Side, M>S, S>M
- Stereo link (0-100%)
- Soft-knee compression with adjustable knee width (0-72 dB) and range limiting
- Lookahead up to 20 ms with automatic latency compensation
- Oversampling up to 32x (1x, 2x, 4x, 8x, 16x, 32x)
- Auto threshold with slow RMS follower
- Auto gain makeup compensation
- Dry/wet mix (0-200%) for parallel compression
- Undo/redo with full parameter history
- A/B comparison with instant parameter snapshot switching
- Delta listen mode
- MIDI trigger for external compression triggering
- Real-time spectrum analyzer with pre/post display
- Animated knee display with trail history
- Customizable meter scale (9/18/36/60/90 dB)
- 19 factory presets across Vocal, Drums, Bus, Mastering, and Creative categories
- Input/output gain and pan controls
- 51 automatable parameters
- VST3, AU, and Standalone formats (CLAP and AAX optional)

[Unreleased]: https://github.com/straplocked/advanced-compressor/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/straplocked/advanced-compressor/releases/tag/v0.1.0
