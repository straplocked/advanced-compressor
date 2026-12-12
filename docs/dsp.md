# DSP Engine

## Signal Flow

```
Input Buffer (mono or stereo; blocks longer than the prepared size are split)
  │
  ├── Input Gain + Input Pan (balance law, unity at centre; both smoothed 20 ms)
  │
  ├── Measure input levels → LevelMeterData
  ├── Dry copy → DelayLine (delayed by the full plugin latency)
  │
  ├── M/S Encode (if a Mid/Side mode is active)
  ├── Upsample main (and external sidechain) by the oversampling factor
  │
  │   For each oversampled sample:
  │   ├── Select sidechain source (internal / external / MIDI trigger / host sync)
  │   ├── SidechainEQ (LC + LS + 2 bells + HS + HC)
  │   ├── CompressorCore L/R: detect → compute GR → envelope
  │   ├── Stereo Link (skipped in Mid-only / Side-only)
  │   ├── M/S routing of the gain change
  │   ├── Lookahead delay (if enabled)
  │   └── Apply gain change
  │
  ├── M/S Decode
  ├── Character saturation (still oversampled)
  ├── Downsample
  │
  ├── Push block-peak GR to meter data
  ├── Wet Gain × static Auto Gain, Dry/Wet Mix (0-200%) — smoothed
  ├── Delta (latency-aligned dry − wet), SC Audition
  ├── Output Gain + Output Pan (smoothed)
  ├── Measure output levels → LevelMeterData
  │
  └── Output Buffer
```

Host bypass (`processBlockBypassed`) outputs the input delayed by the reported latency.

## CompressorCore

Each stereo channel has its own `CompressorCore` instance containing three stages:

### 1. LevelDetector

Converts audio samples to dB level using peak, RMS, or combined detection.

- **Peak**: Instantaneous absolute sample value; all ballistics are in the envelope follower
- **RMS**: One-pole IIR smoothing of squared samples, configurable window via `CompressorMath::timeToCoeff()`
- **Combined**: Returns the maximum of peak and RMS values (used by Vocal style)

Output: level in dBFS.

### 2. GainComputer

Computes static gain reduction from the input level using the transfer characteristic:

```
If inputDB <= threshold - halfKnee:
    GR = 0 dB  (below knee, no compression)

If inputDB >= threshold + halfKnee:
    GR = excess * (1 - 1/ratio)  (above knee, full compression)

If in knee region:
    GR = (1 - 1/ratio) * x^2 / (2 * kneeWidth)  (quadratic transition)

GR = min(GR, range)  (range limiting)
```

Parameters: threshold (-60 to 0 dB), ratio (1:1 to 100:1), knee (0-72 dB), range (0-60 dB).

### 3. EnvelopeFollower

Smooths the instantaneous gain reduction with style-dependent ballistics:

- **Standard mode**: One-pole attack/release with hold counter
- **Opto mode**: Two-stage release where the blend between fast and slow release depends on GR depth (models LDR behavior)
- **Program-dependent release**: Release speed adapts to GR depth (deeper compression = faster release)
- **Auto Release** (`auto_release`, off by default, Pro-C 2 style): the envelope tracks a
  long-term average of its own GR (4 x release, 50 ms to 2 s). GR deeper than that average
  (a transient) releases at 0.25 x the Release setting; GR at or above it (sustained
  compression) releases at 1.5 x, blended linearly over 6 dB of excess. While on it replaces
  the style's own release shaping (Opto two-stage, program-dependent).

  The toggle sits under Auto Gain in the Basic tab:

  ![Auto Release toggle](images/auto-release-toggle.gif)

The `StyleBehavior` struct scales the user's attack/release/hold values per style.

### Feedback Topology

Classic and Bus styles use feedback topology: the previous sample's gain reduction modifies the detector input, creating the self-regulating character of vintage compressors.

```
scInput = sample * dbToGain(feedbackGR)
level = detector.processSample(scInput)
gr = gainComputer.computeGainReduction(level)
smoothedGR = envelope.processSample(gr)
feedbackGR = smoothedGR  // stored for next sample
```

## Compression Styles

Each style is defined by a `StyleBehavior` struct in `CompressorStyle.h`:

| Style | Peak | RMS | Feedback | Attack Scale | Release Scale | Knee Offset | Ratio Scale | Special |
|-------|------|-----|----------|-------------|--------------|-------------|-------------|---------|
| Clean | Yes | No | No | 1.0x | 1.0x | +0 dB | 1.0x | Prog.dep. release |
| Classic | No | Yes | Yes | 1.2x | 1.5x | +0 dB | 1.0x | Prog.dep. release |
| Opto | No | Yes | No | 2.0x | 3.0x | +3 dB | 0.8x | Two-stage release |
| Vocal | Yes | Yes | No | 0.8x | 1.0x | +4 dB | 0.9x | Prog.dep. release |
| Mastering | No | Yes | No | 1.5x | 1.2x | +6 dB | 1.0x | -- |
| Bus | No | Yes | Yes | 1.0x | 1.0x | +3 dB | 1.0x | Prog.dep. release |
| Punch | Yes | No | No | 0.3x | 0.5x | +0 dB | 1.0x | -- |
| Pumping | Yes | No | No | 0.5x | 2.5x | +0 dB | 1.2x | -- |
| Versatile | Yes | Yes | No | 1.0x | 1.0x | +2 dB | 1.0x | Prog.dep. release |
| Smooth | No | Yes | No | 2.5x | 2.0x | +12 dB | 0.7x | -- |
| Op-El | No | Yes | No | 1.5x | 2.5x | +4 dB | 0.85x | Gain-dep. attack |
| Vari-Mu | No | Yes | Yes | 1.8x | 1.5x | +8 dB | 1.0x | Variable ratio |
| Upward | No | Yes | No | 1.0x | 1.2x | +4 dB | 1.0x | Upward compression |
| TTM | No | Yes | No | 1.0x | 1.0x | +4 dB | 1.0x | Down + upward combined |

## Sidechain EQ

Six SVF filters in series on the sidechain signal:

1. **Low Cut** (High-Pass): 20 Hz - 20 kHz, toggleable, variable slope (6/12/24/48/96 dB/oct)
2. **Low Shelf**: 20 Hz - 20 kHz, gain -15 to +15 dB, toggleable
3. **Band 1** (Bell): 20 Hz - 20 kHz, gain -15 to +15 dB, Q 0.1-10
4. **Band 2** (Bell): 20 Hz - 20 kHz, gain -15 to +15 dB, Q 0.1-10
5. **High Shelf**: 20 Hz - 20 kHz, gain -15 to +15 dB, toggleable
6. **High Cut** (Low-Pass): 20 Hz - 20 kHz, toggleable, variable slope (6/12/24/48/96 dB/oct)

Uses the Cytomic TPT SVF filter implementation copied from Advanced EQ, which is unconditionally stable and zipper-free under modulation.

## Stereo Processing

### Stereo Link

Continuously variable from 0% (dual-mono) to 100% (fully linked):

```
linkedGR = min(grL, grR)         // take the greater reduction
grL = grL + link * (linkedGR - grL)
grR = grR + link * (linkedGR - grR)
```

### Mid/Side Modes

- **Normal**: Standard stereo processing
- **Mid**: M/S encode -> compress mid channel only (grR = 0) -> M/S decode
- **Side**: M/S encode -> compress side channel only (grL = 0) -> M/S decode
- **M>S**: Mid channel sidechain drives side channel compression
- **S>M**: Side channel sidechain drives mid channel compression

M/S encoding: `Mid = (L+R)/2`, `Side = (L-R)/2`
M/S decoding: `L = Mid + Side`, `R = Mid - Side`

## Lookahead

Circular delay line up to 20 ms, running at the oversampled rate. The sidechain detector sees the signal before the delay, allowing gain reduction to be applied before transients arrive. Reported as plugin latency for DAW compensation (also from `prepareToPlay`), and the dry/delta/bypass paths are delayed by the same amount.

### Changing lookahead or oversampling while playing

Both change the latency (and oversampling changes the whole wet path), so a change during
playback is not applied instantly:

1. the output fades out over 10 ms (smoothstep); the block is split where it reaches silence;
2. the new setting is applied there and the new latency is reported from that block on;
3. the output stays silent only until the new path has produced a full latency of real
   output (needed after an oversampling switch, which clears the lookahead line and starts
   new filters; a lookahead-only change needs no gap, since the line always records);
4. the output fades back in over 10 ms.

The envelope keeps its gain reduction across an oversampling switch, so the level does not
overshoot after the fade-in. Before playback (and after a reset) changes apply at once.

## Static curve

`StaticCurve.h` is the single source of truth for a style's effective ratio (clamped at 1:1) and knee, used by both the engine and the knee display. For the feedback styles (Classic, Bus, Vari-Mu) the displayed curve is the solved
steady state of `out = in + g(out)`; unit tests check that the steady-state gain of every
style matches it within 0.05 dB.

Note: with the detector on the output, the effective ratio of a feedback style is
`1 / (2 - 1/R)` in slope terms, i.e. at most 2:1 even at Ratio = 100:1. This is classic
feedback behaviour, but it differs from Pro-C, whose feedback-flavoured styles still reach
the dialled ratio. See the overnight report for the decision this needs.

## Auto Gain

Static, curve-derived makeup (as in FabFilter Pro-C): half of the gain reduction the
current curve (incl. the style's knee offset and ratio scale) applies to a 0 dBFS signal,
capped at 24 dB. It does not follow the programme, so it never undoes the compression.

```
autoGainDB = clamp (-0.5 * staticGR (0 dBFS), 0, 24)   // 0 for Upward
```

## Dry/Wet Mix

Standard mix formula with 0-200% range for parallel compression effects:

```
output = dry + mixAmount * (wet - dry)
```

At 100% = fully wet (standard). At 50% = NY-style parallel compression. At 200% = over-compressed effect.

## Oversampling

All factors are built in `prepare()` (switching never allocates on the audio thread) using
`juce::dsp::Oversampling<float>` linear-phase FIR equiripple half-bands with integer latency,
so the wet path stays phase-aligned with the delayed dry path. Detection, sidechain EQ,
envelope, gain, lookahead and character saturation all run at the oversampled rate; an
external sidechain is upsampled through an identical filter chain.

| Setting | Filter latency @ 48 kHz | CPU (10 s stereo, Clean + Tube, one core) |
|---------|------------------------|-------------------------------------------|
| 1x | 0 samples | ~0.3 % |
| 2x | 49 samples | ~1 % |
| 4x | 61 samples | ~2 % |
| 8x | 65 samples | ~3.6 % |
| 16x | 67 samples | ~7 % |
| 32x | 68 samples | ~13 % |

At 8x the oversampling filters (JUCE) are about 40 % of the remaining cost and the Tube
waveshaper's `tanh` about 12 %.

Total reported latency = lookahead samples + filter latency. Measure with
`./AdvancedCompressorTests AdvancedCompressorBench`.

## Loudness meter

`LoudnessMeter.h` implements ITU-R BS.1770-4 / EBU R128 on the audio thread in O(1) per
sample: K-weighted power is summed into 100 ms hops; Momentary is the last 4 hops,
Short-term the last 30 (both updated at 10 Hz); Integrated uses absolute (-70 LUFS) and
relative (-10 LU) gating over a fixed histogram of 0.05 LU bins with exact power sums.
Nothing allocates after `prepare()`. Tested against EBU Tech 3341 cases 1-4 (within 0.1 LU).

## Key Math Functions

All in `CompressorMath.h`:

- `timeToCoeff(timeMs, sampleRate)`: Converts attack/release time to one-pole coefficient: `exp(-1 / (time_s * sr))`
- `msToSamples(ms, sampleRate)`: Converts milliseconds to integer sample count
- `computeGainReduction(inputDB, threshold, ratio, knee, range)`: Full soft-knee gain computation
