# Parameters

Advanced Compressor has 88 automatable parameters organized into 9 groups. All parameters are managed via JUCE's `AudioProcessorValueTreeState` (APVTS).

## Parameter Reference

### Dynamics

| ID | Name | Type | Range | Default | Skew | Unit |
|----|------|------|-------|---------|------|------|
| `threshold` | Threshold | Float | -60 to 0 | -20.0 | 1.0 | dB |
| `ratio` | Ratio | Float | 1.0 to 100.0 | 4.0 | 0.3 | :1 |
| `knee` | Knee | Float | 0 to 72 | 6.0 | 0.5 | dB |
| `range` | Range | Float | 0 to 60 | 60.0 | 0.5 | dB |
| `attack` | Attack | Float | 0.005 to 250 | 10.0 | 0.3 | ms |
| `release` | Release | Float | 5 to 2500 | 100.0 | 0.3 | ms |
| `hold` | Hold | Float | 0 to 500 | 0.0 | 0.4 | ms |
| `lookahead` | Lookahead | Float | 0 to 20 | 0.0 | 0.5 | ms |
| `auto_release` | Auto Release | Bool | | false | | |
| `true_ratio` | True Ratio | Bool | | false | | |
| `lookahead_max` | Max Lookahead | Choice | Auto, Off, 1, 2, 5, 10, 20 ms | Auto | | |

### Style

| ID | Name | Type | Values | Default |
|----|------|------|--------|---------|
| `comp_style` | Style | Choice | Clean, Classic, Opto, Vocal, Mastering, Bus, Punch, Pumping, Versatile, Smooth, Op-El, Vari-Mu, Upward, TTM | Clean |

### Character

| ID | Name | Type | Range/Values | Default |
|----|------|------|--------------|---------|
| `char_mode` | Character | Choice | Off, Tube, Diode, Bright | Off |
| `char_drive` | Drive | Float | 0 to 24 | 0.0 dB |
| `char_route` | Character Route | Choice | Post, Pre | Post |

### Auto

| ID | Name | Type | Default |
|----|------|------|---------|
| `auto_thresh` | Auto Threshold | Bool | false |

### Gain / Mix

| ID | Name | Type | Range | Default | Unit |
|----|------|------|-------|---------|------|
| `input_gain` | Input Gain | Float | -30 to 30 | 0.0 | dB |
| `input_pan` | Input Pan | Float | -1.0 to 1.0 | 0.0 | |
| `output_gain` | Output Gain | Float | -30 to 30 | 0.0 | dB |
| `output_pan` | Output Pan | Float | -1.0 to 1.0 | 0.0 | |
| `wet_gain` | Wet Gain | Float | -30 to 30 | 0.0 | dB |
| `auto_gain` | Auto Gain | Bool | | false | |
| `mix` | Mix | Float | 0 to 200 | 100.0 | % |
| `dry_gain` | Dry Gain | Float | -60 (off) to 30 | off | dB |
| `wet_pan` | Wet Pan | Float | -1.0 to 1.0 | 0.0 | |
| `wet_pan_mode` | Wet Pan Mode | Choice | M/S, L/R | M/S | |

### Sidechain

| ID | Name | Type | Range | Default | Unit |
|----|------|------|-------|---------|------|
| `sc_external` | SC External | Bool | | false | |
| `sc_audition` | SC Audition | Bool | | false | |
| `delta` | Delta | Bool | | false | |
| `sc_level` | SC Level | Float | -36 to 36 | 0.0 | dB |
| `trig_audition` | Hear GR | Bool | | false | |

Each of the six EQ bands has seven parameters. The prefixes are `sc_lc`, `sc_ls`, `sc_band`,
`sc_band2`, `sc_hs` and `sc_hc`:

| Suffix | Type | Range | Default |
|--------|------|-------|---------|
| `_on` | Bool | | bells on, the rest off |
| `_freq` | Float | 20 to 20000 Hz | 20, 200, 1000, 3000, 8000, 20000 |
| `_gain` | Float | -15 to 15 dB | 0 |
| `_q` | Float | 0.1 to 10 | 1 (shelves 0.71) |
| `_slope` | Choice | 6, 12, 24, 48, 96 dB/oct | 12 dB/oct |
| `_shape` | Choice | Bell, Low Shelf, High Shelf, Low Cut, High Cut, Notch, Band Pass, Tilt Shelf, All Pass, Brickwall Low Cut, Brickwall High Cut | the band's old fixed shape |
| `_chan` | Choice | Stereo, Left, Right, Mid, Side | Stereo |

Sidechain frequency parameters use logarithmic skew (0.25) for natural frequency distribution.

### Stereo

| ID | Name | Type | Range/Values | Default |
|----|------|------|--------------|---------|
| `stereo_link` | Stereo Link | Float | 0 to 100 | 100.0 % |
| `stereo_mode` | Stereo Mode | Choice | Normal, Mid, Side, M>S, S>M | Normal |
| `ms_amount` | M/S Amount | Float | 0 to 100 | 100.0 % |

### MIDI / Sync

| ID | Name | Type | Values | Default |
|----|------|------|--------|---------|
| `midi_trigger` | MIDI Trigger | Bool | | false |
| `host_sync` | Host Sync | Bool | | false |
| `sync_div` | Sync Division | Choice | 1/1, 1/2, 1/4, 1/8, 1/16, 1/32, 1/4 D, 1/8 D, 1/4 T, 1/8 T | 1/4 |
| `sync_shape` | Sync Shape | Choice | Square, Triangle, Sine, Sawtooth | Square |
| `sync_speed` | Sync Speed | Float | 50 to 200 % | 100 |
| `sync_length` | Sync Length | Float | 1 to 100 % | 50 |

### Display / Global

| ID | Name | Type | Default |
|----|------|------|---------|
| `bypass` | Bypass | Bool | false |
| `analyzer_on` | Analyzer | Bool | true |
| `analyzer_pre` | Analyzer Pre | Bool | false |
| `oversample` | Oversampling | Choice (1x, 2x, 4x, 8x, 16x, 32x) | 1x |
| `compact_mode` | Compact Mode | Bool | false |
| `meter_scale` | Meter Scale | Choice (9, 18, 36, 60, 90 dB) | 60 dB |

## Parameter Architecture

### Source Files

| File | Purpose |
|------|---------|
| `parameters/ParameterIDs.h` | String ID constants (`ParamIDs::kThreshold`, etc.) |
| `parameters/ParameterLayout.h/cpp` | APVTS layout factory with ranges and defaults |
| `parameters/CompressorParameterAttachment.h` | Lock-free audio-thread parameter bridge |
| `utils/Constants.h` | Numeric range constants (`kMinThreshold`, `kMaxThreshold`, etc.) |

### Lock-Free Parameter Access

The `CompressorParameterAttachment` class caches `std::atomic<float>*` pointers from the APVTS. On the audio thread, `getCurrentParameters()` loads them into a `CompressorParameters` struct with zero allocation:

```cpp
CompressorParameters p;
p.threshold = rawThreshold->load();
p.ratio     = rawRatio->load();
// ... etc
```

This struct is then passed to `CompressorEngine::updateParameters()`.

### Adding a New Parameter

1. Add a string ID constant in `ParameterIDs.h`
2. Add min/max/default constants in `Constants.h`
3. Add the parameter to the APVTS layout in `ParameterLayout.cpp`
4. Add an `std::atomic<float>*` member to `CompressorParameterAttachment`
5. Wire it in `init()` and `getCurrentParameters()`
6. Add the corresponding field to `CompressorParameters`
7. Use the value in `CompressorEngine::updateParameters()`
