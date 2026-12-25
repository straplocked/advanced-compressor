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
#include <array>
#include <cmath>

/** One band of the sidechain EQ. Every band can take any shape; the defaults
    of the six bands are the fixed shapes they had in older versions. */
struct SidechainBand
{
    enum Shape { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, TiltShelf, AllPass,
                 BrickwallLowCut, BrickwallHighCut };
    enum Channel { Stereo = 0, Left, Right, Mid, Side };

    bool on = false;
    float freq = 1000.0f;
    float gain = 0.0f;      // dB
    float q = 1.0f;         // bandwidth; for cuts the resonance, where 1 is none
    int slope = 1;          // cuts only: 6, 12, 24, 48, 96 dB/oct
    int shape = Bell;
    int channel = Stereo;

    static bool usesGain (int s)  { return s == Bell || s == LowShelf || s == HighShelf || s == TiltShelf; }
    static bool usesSlope (int s) { return s == LowCut || s == HighCut; }
    static bool usesQ (int s)     { return s < BrickwallLowCut; }

    /** True when the band changes the signal. */
    bool isActive() const { return on && (! usesGain (shape) || std::abs (gain) > 0.01f); }

    bool operator== (const SidechainBand&) const = default;
};

/** The EQ in front of the detector: six bands of any shape, each on the
    stereo signal or only on the left, right, mid or side channel. The sidechain
    panel draws its curves with the same class. */
class SidechainEQ
{
public:
    static constexpr int kNumBands = 6;
    static constexpr int kMaxSections = 8;      // 96 dB/oct = 8 sections, brickwall = 7

    /** Sets the sample rate and clears the signal state. */
    void prepare (double sampleRate);
    void reset();

    void setBand (int index, const SidechainBand& settings);
    const SidechainBand& getBand (int index) const { return bands[(size_t) index].settings; }

    /** Filters one stereo sample in place. */
    void processStereo (float& left, float& right);
    float processMono (float input);

    /** Response of one band in dB (0 when it is off). */
    double getBandMagnitude (int index, double freq) const;

private:
    /** Two-pole (or one-pole) state variable filter with free output mix:
        output = n2 * highpass + n1 * bandpass + n0 * lowpass. */
    struct Section
    {
        double g = 0.0, k = 1.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
        double m0 = 1.0, m1 = 0.0, m2 = 0.0;
        double n0 = 1.0, n1 = 0.0, n2 = 1.0;
        bool onePole = false;
        std::array<double, 2> s1 {}, s2 {};     // one state per channel

        void set (double sampleRate, double hz, double damping, double lp, double bp, double hp);
        void setOnePole (double sampleRate, double hz, bool highPass);
        double process (double x, size_t channel);
        double magnitude (double sampleRate, double hz) const;
        void reset() { s1 = {}; s2 = {}; }
    };

    struct Band
    {
        SidechainBand settings;
        std::array<Section, kMaxSections> sections;
        int numSections = 0;
        double gain = 1.0;
        bool configured = false;

        double process (double x, size_t channel);
    };

    void configure (Band& band);
    void updateActive();

    std::array<Band, kNumBands> bands;
    std::array<int, kNumBands> active {};
    int numActive = 0;
    double currentSampleRate = 44100.0;
};
