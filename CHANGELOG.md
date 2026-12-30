# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/), and this project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- **All** button: the Advanced plugins of every track in one window. Change, bypass, copy and load presets on any of them from here, and select several to move a control on all of them. See [All plugins in one window](https://github.com/straplocked/pfs-core/blob/main/docs/all-plugins.md)
- Presets can be switched by MIDI program change (VST3 and CLAP): turn it on in the preset menu. Presets saved in the category "Programs" make up your own numbered list
- 76 factory presets sorted by what you put them on: vocals, talk and comedy, drums, guitars, bass, keys and synths, jams, buses, mastering. Each has a hint that says what to adjust first
- User presets: save, overwrite and rename with your own categories; export one, all or the current settings to a single file; import by dragging files or folders onto the plugin
- The preset name shows when a setting has changed since loading, and is kept with the session
- Sidechain tab: trigger source (track, external, MIDI, host sync), sidechain level, listen, and an interactive EQ graph with the spectrum of the trigger
- Sidechain EQ: every band has 11 shapes (new: notch, band pass, tilt shelf, all pass, brickwall cuts), Q, slope and channel (stereo, left, right, mid, side)
- Sidechain EQ graph with the gestures of Advanced EQ: select several bands (box, Shift-click) and move them together, type values (also notes such as A4), copy and paste bands between instances, arrow keys. Moving bands is one undo step
- Host sync speed (50-200%) and length (1-100%)
- Dry Gain, Wet Pan (mid/side or left/right), M/S Amount, Character route (before or after the compression)
- Maximum lookahead: a fixed latency, so the lookahead can be automated without a gap
- Hear GR: plays only what is being compressed
- Bypass parameter and button, latency-compensated
- Mini view; the window size is kept with the session
- Knobs: double-click to type, Cmd-click to reset, Shift for fine steps, Alt-drag for the opposite knob, MIDI learn on right-click
- Presets: copy and paste settings, start settings for new instances, lock for Auto Threshold
- Controls that were missing: external sidechain, sidechain listen, host sync, input and output pan
- Input and output level behind the gain reduction history
- Shares its track's spectrum with Advanced EQ and Advanced MB, so their Clashes panel can show where tracks get in each other's way
- True Ratio (`true_ratio`, off by default): Classic, Bus and Vari-Mu reach the ratio you dial in. Without it they stop at 2:1, because they listen to their own output
- Auto Release (`auto_release`, off by default): program-dependent release, Pro-C 2 style. Transients recover fast, sustained compression slowly; the Release knob sets the centre time
- Unit tests for automation of every parameter, state round-trip, latency transitions, auto release and the loudness meter (EBU Tech 3341)

### Fixed
- Auto Threshold hardly moved, and moved by a different amount at every buffer size
- Host sync pulses drifted off the beat with the buffer size
- MIDI trigger let go when any note ended, although others were still held
- Meter Scale had no effect
- Copying A to B did the wrong thing while on B
- Sessions saved after loading a user preset did not load
- External sidechain in the Mid/Side modes was used as left/right
- Sidechain listen was early by the latency
- The ring around Threshold was never fed; it now shows the trigger level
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
- TTM works in three bands (90 Hz, 2.5 kHz). Its upward gain is capped at 30 dB and fades out below -60 dB
- M>S and S>M compress only their target. Old sessions load with M/S Amount 0, which compresses both as before. The named channel is now the only trigger; with Stereo Link the louder of the two used to be
- MIDI and host sync triggers skip the sidechain EQ
- Loading a preset resets the sidechain EQ and other sound settings it does not name, and leaves oversampling, meters and other instance settings alone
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
