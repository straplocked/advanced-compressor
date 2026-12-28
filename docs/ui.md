# User Interface

## Layout

The editor is a header, the display and a bottom panel with three tabs. Default size 960x620,
resizable from 860x495 to 1800x1350 at 100 %; the size is kept with the session.

| Basic | Advanced |
|---|---|
| ![Basic tab](images/plugin-screenshot.png) | ![Advanced tab](images/advanced-tab.png) |

| Sidechain | Mini |
|---|---|
| ![Sidechain tab](images/sidechain-tab.png) | ![Mini](images/compact-mode.png) |

### Window and text size

The **View** button in the header opens the sizes of the window (Mini view, Small, Medium, Large, Fill the screen) and **Text and controls**,
which draws everything bigger, from 100 to 200 %, in the same layout.

- The window size is saved with the session. The text size is one setting for all Advanced plugins
  on this computer; windows that are already open follow when they are opened again.
- A size that would not fit on the screen is greyed out. On a smaller screen the window opens with
  the largest one that fits, and the setting stays.

![The View menu, and the window with bigger text and controls](images/text-size.png)

### Mouse and keyboard

| Action | Effect |
|--------|--------|
| Drag / wheel on a knob | change; Shift for fine steps |
| Double-click a knob | type a value |
| Cmd/Ctrl-click a knob | back to the default |
| Alt-drag Threshold, Drive, Wet or Dry | moves the partner (Drive, Threshold, Dry, Wet) the opposite way |
| Right-click a knob | menu with MIDI learn |
| `[` and `]` | previous and next preset |
| Cmd/Ctrl+Z, Shift+Cmd/Ctrl+Z | undo, redo |
| Hold the mouse on the display | freezes the analyzer and labels its peaks |

## Components

### HeaderToolbar

Top bar with plugin title and global controls.

**Source**: `ui/components/HeaderToolbar.h/cpp`

| Element | Function |
|---------|----------|
| Undo, redo | one step per edit |
| A, A>B | switch between two settings; copy what you hear to the other slot |
| Prev, name, next | step through presets, open the browser |
| Save | save a preset, copy or paste settings, choose the start settings of new instances |
| Bypass | latency-compensated bypass, also the host's switch |
| Delta | hear what the compression removes or adds |
| MIDI | MIDI learn list |
| Mini | hide the display, keep controls and slim meters |

Implements `PresetManager::Listener` for preset change notifications.

### CompressorDisplay

Main visualization area that orchestrates several sub-components.

**Source**: `ui/components/CompressorDisplay.h/cpp`

Runs a timer at 30 Hz to poll meter data from the processor's `TripleBuffer` and update all sub-components.

**Sub-components**:

#### KneeDisplay

**Source**: `ui/components/KneeDisplay.h/cpp`

Draws the compressor's transfer characteristic curve (input dB vs output dB):

- Grid lines with dB labels
- 1:1 unity reference line
- Threshold vertical marker
- Knee region shading
- Transfer curve computed via `CompressorMath::computeGainReduction()`
- Animated operating point dot showing the level that triggers the compression

#### LevelMeterComponent

**Source**: `ui/components/LevelMeterComponent.h/cpp`

Vertical stereo level meters with:

- Green-yellow-red gradient bars
- Peak hold indicators with configurable decay
- Range: Meter Scale (9 to 90 dB) up to +6 dBFS

Used for both input and output metering.

#### GainReductionDisplay

**Source**: `ui/components/GainReductionDisplay.h/cpp`

Shows gain reduction as a top-down red bar with dB text readout. Range: Meter Scale, at most 40 dB.

#### GRHistoryGraph

**Source**: `ui/components/GRHistoryGraph.h/cpp`

The last seconds of gain reduction (red) in front of the input and output level. Right-click
for the time span (3 to 30 s).

#### SpectrumAnalyzer

**Source**: `analyzer/SpectrumAnalyzer.h/cpp`

FFT-based spectrum visualization displayed as a backdrop behind the other components. Two instances: pre-compression (gray) and post-compression (blue). 4096-point FFT with Hann windowing, logarithmic frequency mapping, and asymmetric smoothing (fast attack, slow decay).

### BottomControlStrip

Bottom panel with three tabs and a utility strip (oversampling, maximum lookahead, Auto Thr,
Hear GR, meter scale, analyzer Pre).

**Source**: `ui/components/BottomControlStrip.h/cpp`

- **Basic**: Threshold, Ratio, Style, Analyzer, Auto Gain, Auto Release, True Ratio (Classic, Bus and Vari-Mu only), Attack, Release, Mix, Output
- **Advanced**: Knee, Range, Hold, Lookahead; Wet, Wet Pan, Dry, Link or M/S Amount, stereo mode;
  Input, pans, Drive, character mode and route
- **Sidechain**: see below. The panel grows for its graph.

#### SidechainPanel

**Source**: `ui/components/SidechainPanel.h/cpp`, `SidechainEQDisplay.h/cpp`

Left: the trigger (Internal, External, MIDI, Host Sync), its level, Listen, and the settings
of the pulses. Right: the EQ graph with the spectrum of the trigger signal, and the settings
of the selected band.

The gestures are those of Advanced EQ. They apply to all selected bands, and each is one
undo step. The controls below the graph show the band with the bright ring.

| In the graph | Effect |
|--------------|--------|
| Drag a dot | frequency and gain; Shift: fine, Alt: one direction only, Cmd: frequency and Q |
| Drag the background | selects the bands in the box (Shift: in addition) |
| Shift- or Cmd-click, Cmd-A, Esc | adds a band to the selection or takes it out; all; only one |
| Double-click a dot, Return | type values: `120`, `2.5k`, `A4`. Tab goes on to gain and Q |
| Double-click elsewhere | adds a band; near an edge a cut |
| Wheel | Q, or the slope of a cut; Cmd: gain |
| Arrow keys | frequency and gain; Cmd-up/down: Q; Shift: fine |
| Cmd-C, Cmd-V | copy the bands, paste them into free ones, also in another instance |
| Alt-click, Delete | switches bands off |
| Cmd-Alt-click | next shape |
| Right-click | shape, slope, channel, invert, reset, copy, paste; on the background: add, copy all |

Cmd is Ctrl on Windows and Linux.

![Several bands at once, and typed values](images/sidechain-eq-bands.gif)

#### SidechainMeterRing

**Source**: `ui/components/SidechainMeterRing.h/cpp`

Ring around the threshold knob with the trigger level on the same scale: what lights up past
the knob's dot is compressed.

## Look & Feel

### ColourPalette

**Source**: `ui/LookAndFeel/ColourPalette.h`

Centralized color scheme as inline functions:

| Category | Key Colors |
|----------|-----------|
| Background | Dark blue-gray (#121228) |
| Gain Reduction | Red (#ff4444) |
| Threshold | Yellow (#ffd93d), Orange (#ffa726) |
| Meters | Green (#4caf50), Yellow (#ffeb3b), Red (#ff5252) |
| Transfer Curve | Yellow (#ffd93d) |
| Spectrum Pre | Gray (40% opacity) |
| Spectrum Post | Light blue (60% opacity) |
| Knobs | Metallic gray with yellow indicator |

### AdvancedCompressorLookAndFeel

**Source**: `ui/LookAndFeel/AdvancedCompressorLookAndFeel.h`

Custom `LookAndFeel_V4` subclass with overrides for:

- **Rotary sliders**: Metallic knob with radial gradient, drop shadow, value arc, pointer dot, and notch marks
- **Buttons**: Gradient fill with bevel highlights and toggle state indication
- **Combo boxes**: Gradient fill with dropdown arrow

## Timer-Driven Updates

The UI does not use listeners for real-time meter updates. Instead:

1. Audio thread pushes data into `TripleBuffer` (wait-free)
2. `CompressorDisplay::timerCallback()` runs at 30 Hz
3. Reads latest `MeterFrame` from triple buffer
4. Updates meter components and repaints

This ensures zero contention between audio and UI threads.
