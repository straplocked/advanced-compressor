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

#include "CompressorStyle.h"
#include "../utils/CompressorMath.h"
#include <cmath>
#include <algorithm>
#include <array>

class EnvelopeFollower
{
public:
    EnvelopeFollower() = default;

    void prepare (double sampleRate);
    void reset();

    void setStyle (CompressorStyle style);
    void setAttack (float attackMs);
    void setRelease (float releaseMs);
    void setHold (float holdMs);

    // Auto release (Pro-C 2 style). The release time adapts between
    // kAutoFastScale x and kAutoSlowScale x the release setting: GR that sits
    // deeper than its own long-term average (a transient) recovers fast,
    // GR that has been sustained recovers slowly. Off by default.
    void setAutoRelease (bool shouldBeOn);
    bool isAutoRelease() const { return autoRelease; }

    static constexpr float kAutoFastScale = 0.25f;
    static constexpr float kAutoSlowScale = 1.5f;
    static constexpr float kAutoSpanDB = 6.0f;          // excess GR for a fully fast release
    static constexpr float kAutoAverageScale = 4.0f;    // sustain averager = 4 x release
    static constexpr float kAutoAverageMinMs = 50.0f;
    static constexpr float kAutoAverageMaxMs = 2000.0f;

    // Envelope state (dB), for carrying GR across a sample-rate change.
    float getEnvelopeDB() const { return currentGR; }
    void setEnvelopeDB (float gr) { currentGR = gr; autoSustainGR = gr; }

    // Process gain reduction value and apply envelope shaping
    // Input: target gain reduction in dB (negative)
    // Output: smoothed gain reduction in dB (negative)
    float processSample (float targetGR);

private:
    void updateCoefficients();

    double currentSampleRate = 44100.0;
    CompressorStyle currentStyle = CompressorStyle::Clean;
    StyleBehavior behavior = getStyleBehavior (CompressorStyle::Clean);

    bool coefficientsValid = false;
    float userAttackMs = 10.0f;
    float userReleaseMs = 100.0f;
    float userHoldMs = 0.0f;

    float attackCoeff = 0.0f;
    float releaseCoeff = 0.0f;
    int holdSamples = 0;

    float currentGR = 0.0f;  // current envelope state (dB, negative)
    int holdCounter = 0;

    // Opto two-stage release state
    float optoRelease1 = 0.0f;
    float optoRelease2 = 0.0f;

    // Program-dependent release state
    float prevTargetGR = 0.0f;

    // Program-dependent release: coefficient per dB of GR depth (0..kProgDepTableMaxDB),
    // precomputed so the audio loop does no exp() per sample.
    static constexpr int kProgDepTableMaxDB = 64;
    std::array<float, kProgDepTableMaxDB + 1> progDepReleaseCoeffs {};

    // Auto release
    bool autoRelease = false;
    float autoFastCoeff = 0.0f;
    float autoSlowCoeff = 0.0f;
    float autoAverageCoeff = 0.0f;
    float autoSustainGR = 0.0f;   // long-term average of the envelope (dB)

    // Op-El gain-dependent attack state
    float opElSlowAttack = 0.0f;
    float opElFastAttack = 0.0f;
};
