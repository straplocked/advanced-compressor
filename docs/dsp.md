# DSP Engine

## Signal Flow

```
Input Buffer (mono or stereo; blocks longer than the prepared size are split)
  │
  ├── Input Gain + Input Pan (balance law, unity at centre; both smoothed 20 ms)
  ├── Measure input levels → LevelMeterData
  ├── Dry copy → DelayLine (full plugin latency; with TTM also the phase of its crossovers)
  ├── Trigger gain per sample: Sidechain Level x Auto Threshold
  ├── Upsample main (and external sidechain) by the oversampling factor
  ├── Character saturation, if its route is Pre
  │
  │   For each oversampled sample:
  │   ├── Trigger: internal / external x trigger gain → SidechainEQ,
  │   │            or MIDI notes / host sync pulses (no EQ)
  │   ├── M/S encode trigger and audio (if a Mid/Side mode is active)
  │   ├── Delay the audio by the lookahead
  │   ├── CompressorCore L/R (with TTM: one pair for each of three bands)
  │   ├── Route: stereo link, or M/S mode and M/S Amount
  │   └── Apply gain change, sum the bands, M/S decode
  │
  ├── Character saturation, if its route is Post
  ├── Downsample
  ├── Wet Gain x static Auto Gain, Wet Pan, Dry/Wet Mix (0-200%), Dry Gain — smoothed
  ├── Delta (latency-aligned dry − wet)
  ├── Listen (trigger signal) or Hear GR (dry x applied gain change), both latency-aligned
  ├── Output Gain + Output Pan (smoothed)
  ├── Measure output levels → LevelMeterData
  │
  └── Output Buffer
```

Bypass (the `bypass` parameter, which hosts use for their own switch, or `processBlockBypassed`) outputs the input delayed by the reported latency.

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

Classic, Bus and Vari-Mu use feedback topology: the previous sample's gain reduction modifies the detector input, creating the self-regulating character of vintage compressors.

```
scInput = sample * dbToGain(feedbackGR)
level = detector.processSample(scInput)
gr = gainComputer.computeGainReduction(level)
smoothedGR = envelope.processSample(gr)
feedbackGR = smoothedGR  // stored for next sample
```

A detector that hears the already compressed signal asks for less compression, so these
styles never get past 2:1. **True Ratio** (`true_ratio`, off by default so saved sessions
sound the same) makes Classic, Bus and Vari-Mu listen to the input instead. They keep their
RMS detector, knee and timing. Measured with a steady 1 kHz
tone, 20 to 40 dB above the threshold:

| Ratio knob | Classic, Bus: off | Classic, Bus: on |
|------------|-------------------|------------------|
| 2:1 | 1.5:1 | 2:1 |
| 4:1 | 1.75:1 | 4:1 |
| 10:1 | 1.9:1 | 10:1 |
| 100:1 | 1.99:1 | 98:1 |

Vari-Mu starts at 1.5:1 and gets to the dialled ratio 20 dB above the threshold. The
compression is deeper with True Ratio on, so raise the threshold when you switch it on for
an existing setting. The curve in the display shows which one is active; the other styles
always reach their ratio and the button is dimmed there.

![True Ratio on the Bus style](images/true-ratio.gif)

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

## Sidechain

### Sidechain EQ

Six bands in series in front of the detector (`SidechainEQ.h`). Every band has an on
switch, frequency (20 Hz - 20 kHz), gain (-15 to +15 dB), Q (0.1 - 10), slope, shape and
channel:

- **Shapes**: Bell, Low Shelf, High Shelf, Low Cut, High Cut, Notch, Band Pass, Tilt Shelf,
  All Pass, Brickwall Low Cut, Brickwall High Cut
- **Slopes** of the cuts: 6, 12, 24, 48, 96 dB/oct
- **Channels**: Stereo, Left, Right, Mid, Side

The defaults of the six bands are the fixed shapes of older versions (low cut, low shelf,
two bells, high shelf, high cut), so old sessions sound the same. Uses the TPT SVF filter of
pfs-core, stable under modulation. The graph in the Sidechain tab draws its curves with the
same class.

![Sidechain tab](images/sidechain-tab.png)

### Triggers

| Trigger | What it does |
|---------|--------------|
| Internal | the track itself |
| External | the sidechain input |
| MIDI | full level while any note is held, scaled by velocity |
| Host Sync | pulses computed from the host's song position at every sample: division, shape, speed (50-200%) and length (1-100%) |

MIDI and Host Sync are levels, not sounds: they skip the EQ and Auto Threshold.
**Sidechain Level** (-36 to +36 dB) scales any trigger.

### Auto Threshold

`AutoThreshold.h` follows the long-term level of the trigger (3 s, settling at once on the
first notes, hardly counting pauses) and scales the trigger to -20 dB, by at most 40 dB.
That is the same as moving the threshold along with the music. It runs per sample, so it
does not depend on the buffer size.

### TTM: three bands

The TTM style splits audio and trigger at 90 Hz and 2.5 kHz (Linkwitz-Riley 4th order,
`ThreeBandSplitter.h`) and compresses each band down and up on its own. The bands sum flat;
the dry signal passes the same all-pass, so mixing does not comb. The upward gain is capped
at 30 dB and fades out between -60 and -80 dB, so noise and silence are not pulled up.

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
- **Mid**: mid triggers, mid is compressed
- **Side**: side triggers, side is compressed
- **M>S**: mid triggers, side is compressed
- **S>M**: side triggers, mid is compressed

**M/S Amount** says how much of the gain change stays away from the other channel: at 100%
only the target is compressed, at 0% mid and side alike. Older versions always compressed
both in M>S and S>M; `StateMigration.h` sets such sessions to 0%. Stereo Link only applies to
left and right.

M/S encoding: `Mid = (L+R)/2`, `Side = (L-R)/2`
M/S decoding: `L = Mid + Side`, `R = Mid - Side`

## Lookahead

Circular delay line up to 20 ms, running at the oversampled rate. The sidechain detector sees the signal before the delay, allowing gain reduction to be applied before transients arrive. Reported as plugin latency for DAW compensation (also from `prepareToPlay`), and the dry/delta/bypass paths are delayed by the same amount.

### Fixed maximum lookahead

**Max LA** (`lookahead_max`) on Auto reports the lookahead in use. A fixed value (1 to 20 ms)
always delays the audio by that maximum and delays the trigger by the difference, so the
Lookahead knob can move or be automated without a latency change.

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
`1 / (2 - 1/R)` in slope terms, i.e. at most 2:1 even at Ratio = 100:1. True Ratio (above)
lifts that limit.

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

**Dry Gain** adds the untouched signal on top (off by default). **Wet Pan** moves only the
compressed signal between mid and side or left and right.

At 100% = fully wet (standard). At 50% = NY-style parallel compression. At 200% = over-compressed effect.

## Oversampling

All factors are built in `prepare()` (switching never allocates on the audio thread) using
`juce::dsp::Oversampling<float>` linear-phase FIR equiripple half-bands with integer latency,
so the wet path stays phase-aligned with the delayed dry path. Detection, sidechain EQ,
envelope, gain, lookahead and character saturation all run at the oversampled rate; an
external sidechain is upsampled through an identical filter chain.

| Setting | Filter latency @ 48 kHz | CPU (10 s stereo, Clean + Tube, one core) |
|---------|------------------------|-------------------------------------------|
| 1x | 0 samples | ~0.25 % |
| 2x | 49 samples | ~0.9 % |
| 4x | 61 samples | ~1.7 % |
| 8x | 65 samples | ~3.2 % |
| 16x | 67 samples | ~6 % |
| 32x | 68 samples | ~11 % |

At 8x the JUCE half-band FIR filters are about 43 % of what remains (callgrind).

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
