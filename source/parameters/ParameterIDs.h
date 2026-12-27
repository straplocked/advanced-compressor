/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#pragma once

#include <juce_core/juce_core.h>

namespace ParamIDs
{
    // Dynamics
    constexpr const char* kThreshold  = "threshold";
    constexpr const char* kRatio      = "ratio";
    constexpr const char* kKnee       = "knee";
    constexpr const char* kRange      = "range";
    constexpr const char* kAttack     = "attack";
    constexpr const char* kRelease    = "release";
    constexpr const char* kHold       = "hold";
    constexpr const char* kLookahead  = "lookahead";
    constexpr const char* kLookaheadMax = "lookahead_max";
    constexpr const char* kAutoRelease = "auto_release";
    constexpr const char* kTrueRatio  = "true_ratio";

    // Style
    constexpr const char* kCompStyle  = "comp_style";

    // Gain/Mix
    constexpr const char* kInputGain  = "input_gain";
    constexpr const char* kInputPan   = "input_pan";
    constexpr const char* kOutputGain = "output_gain";
    constexpr const char* kOutputPan  = "output_pan";
    constexpr const char* kWetGain    = "wet_gain";
    constexpr const char* kAutoGain   = "auto_gain";
    constexpr const char* kMix        = "mix";
    constexpr const char* kDryGain    = "dry_gain";
    constexpr const char* kWetPan     = "wet_pan";
    constexpr const char* kWetPanMode = "wet_pan_mode";

    // Sidechain
    constexpr const char* kSCExternal  = "sc_external";
    constexpr const char* kSCAudition  = "sc_audition";
    constexpr const char* kSCLevel     = "sc_level";
    constexpr const char* kSCLCFreq    = "sc_lc_freq";
    constexpr const char* kSCLCOn      = "sc_lc_on";
    constexpr const char* kSCLCSlope   = "sc_lc_slope";
    constexpr const char* kSCLSFreq    = "sc_ls_freq";
    constexpr const char* kSCLSGain    = "sc_ls_gain";
    constexpr const char* kSCLSOn      = "sc_ls_on";
    constexpr const char* kSCBandFreq  = "sc_band_freq";
    constexpr const char* kSCBandGain  = "sc_band_gain";
    constexpr const char* kSCBandQ     = "sc_band_q";
    constexpr const char* kSCBand2Freq = "sc_band2_freq";
    constexpr const char* kSCBand2Gain = "sc_band2_gain";
    constexpr const char* kSCBand2Q    = "sc_band2_q";
    constexpr const char* kSCHSFreq    = "sc_hs_freq";
    constexpr const char* kSCHSGain    = "sc_hs_gain";
    constexpr const char* kSCHSOn      = "sc_hs_on";
    constexpr const char* kSCHCFreq    = "sc_hc_freq";
    constexpr const char* kSCHCOn      = "sc_hc_on";
    constexpr const char* kSCHCSlope   = "sc_hc_slope";

    // Stereo
    constexpr const char* kStereoLink  = "stereo_link";
    constexpr const char* kStereoMode  = "stereo_mode";
    constexpr const char* kMSAmount    = "ms_amount";

    // Listening modes
    constexpr const char* kDelta       = "delta";
    constexpr const char* kTrigAudition = "trig_audition";

    // Character
    constexpr const char* kCharMode    = "char_mode";
    constexpr const char* kCharDrive   = "char_drive";
    constexpr const char* kCharRoute   = "char_route";

    // Auto Threshold
    constexpr const char* kAutoThresh  = "auto_thresh";

    // MIDI Trigger / Host Sync
    constexpr const char* kMIDITrigger = "midi_trigger";
    constexpr const char* kHostSync    = "host_sync";
    constexpr const char* kSyncDiv     = "sync_div";
    constexpr const char* kSyncShape   = "sync_shape";
    constexpr const char* kSyncSpeed   = "sync_speed";
    constexpr const char* kSyncLength  = "sync_length";

    // Display/Global
    constexpr const char* kBypass      = "bypass";
    constexpr const char* kAnalyzerOn  = "analyzer_on";
    constexpr const char* kAnalyzerPre = "analyzer_pre";
    constexpr const char* kOversample  = "oversample";
    constexpr const char* kCompactMode = "compact_mode";
    constexpr const char* kMeterScale  = "meter_scale";

    // The six sidechain EQ bands. Every band has the same seven settings; the
    // IDs differ because the older ones date from when each band had a fixed shape.
    struct SidechainBandIDs
    {
        const char *on, *freq, *gain, *q, *slope, *shape, *channel;
        const char* name;
        int defaultShape;       // SidechainBand::Shape
    };

    constexpr int kNumSidechainBands = 6;
    constexpr SidechainBandIDs kSidechainBands[kNumSidechainBands] =
    {
        { kSCLCOn, kSCLCFreq, "sc_lc_gain", "sc_lc_q", kSCLCSlope, "sc_lc_shape", "sc_lc_chan", "SC LC", 3 },
        { kSCLSOn, kSCLSFreq, kSCLSGain, "sc_ls_q", "sc_ls_slope", "sc_ls_shape", "sc_ls_chan", "SC LS", 1 },
        { "sc_band_on", kSCBandFreq, kSCBandGain, kSCBandQ, "sc_band_slope", "sc_band_shape", "sc_band_chan", "SC Band 1", 0 },
        { "sc_band2_on", kSCBand2Freq, kSCBand2Gain, kSCBand2Q, "sc_band2_slope", "sc_band2_shape", "sc_band2_chan", "SC Band 2", 0 },
        { kSCHSOn, kSCHSFreq, kSCHSGain, "sc_hs_q", "sc_hs_slope", "sc_hs_shape", "sc_hs_chan", "SC HS", 2 },
        { kSCHCOn, kSCHCFreq, "sc_hc_gain", "sc_hc_q", kSCHCSlope, "sc_hc_shape", "sc_hc_chan", "SC HC", 4 },
    };

    // Name lists
    inline juce::StringArray getStyleNames()
    {
        return { "Clean", "Classic", "Opto", "Vocal", "Mastering", "Bus",
                 "Punch", "Pumping", "Versatile", "Smooth", "Op-El", "Vari-Mu",
                 "Upward", "TTM" };
    }

    inline juce::StringArray getStereoModeNames()
    {
        return { "Normal", "Mid", "Side", "M>S", "S>M" };
    }

    inline juce::StringArray getOversamplingNames()
    {
        return { "1x", "2x", "4x", "8x", "16x", "32x" };
    }

    inline juce::StringArray getCharacterModeNames()
    {
        return { "Off", "Tube", "Diode", "Bright" };
    }

    inline juce::StringArray getMeterScaleNames()
    {
        return { "9 dB", "18 dB", "36 dB", "60 dB", "90 dB" };
    }

    inline juce::StringArray getSCSlopeNames()
    {
        return { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct", "96 dB/oct" };
    }

    inline juce::StringArray getSyncDivisionNames()
    {
        return { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                 "1/4 D", "1/8 D", "1/4 T", "1/8 T" };
    }

    // Order of SidechainBand::Shape
    inline juce::StringArray getSCShapeNames()
    {
        return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass",
                 "Tilt Shelf", "All Pass", "Brickwall Low Cut", "Brickwall High Cut" };
    }

    // Order of SidechainBand::Channel
    inline juce::StringArray getSCChannelNames()
    {
        return { "Stereo", "Left", "Right", "Mid", "Side" };
    }

    inline juce::StringArray getCharacterRouteNames()
    {
        return { "Post", "Pre" };
    }

    inline juce::StringArray getWetPanModeNames()
    {
        return { "M/S", "L/R" };
    }

    // "Auto" reports exactly the lookahead in use as latency. The others
    // reserve a fixed amount, so moving the knob never changes the latency.
    inline juce::StringArray getMaxLookaheadNames()
    {
        return { "Auto", "Off", "1 ms", "2 ms", "5 ms", "10 ms", "20 ms" };
    }

    inline float getMaxLookaheadMs (int index)
    {
        constexpr float ms[] = { -1.0f, 0.0f, 1.0f, 2.0f, 5.0f, 10.0f, 20.0f };
        return index >= 0 && index < 7 ? ms[index] : -1.0f;
    }

    inline juce::StringArray getSyncShapeNames()
    {
        return { "Square", "Triangle", "Sine", "Sawtooth" };
    }
}
