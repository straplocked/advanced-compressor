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

#include <cmath>
#include <algorithm>

enum class CharacterMode
{
    Off = 0,
    Tube,
    Diode,
    Bright
};

class CharacterProcessor
{
public:
    CharacterProcessor() = default;

    void prepare (double sampleRate)
    {
        currentSampleRate = sampleRate;
    }

    void reset()
    {
        dcBlockState = 0.0f;
        dcBlockPrev = 0.0f;
    }

    void setMode (CharacterMode mode) { currentMode = mode; }
    void setDrive (float driveDB) { driveGain = std::pow (10.0f, driveDB / 20.0f); }

    float processSample (float input)
    {
        if (currentMode == CharacterMode::Off)
            return input;

        float driven = input * driveGain;

        float shaped = driven;
        switch (currentMode)
        {
            case CharacterMode::Off:
                break;
            case CharacterMode::Tube:
                shaped = tubeWaveshaper (driven);
                break;
            case CharacterMode::Diode:
                shaped = diodeWaveshaper (driven);
                break;
            case CharacterMode::Bright:
                shaped = brightWaveshaper (driven);
                break;
        }

        // Compensate drive level
        shaped /= driveGain;

        // DC blocker
        float dcBlocked = shaped - dcBlockState + 0.9999f * dcBlockPrev;
        dcBlockState = shaped;
        dcBlockPrev = dcBlocked;

        return dcBlocked;
    }

    // tanh via one expf: glibc's tanhf goes through expm1f and costs about
    // 4x as much; this runs per sample at the oversampled rate. Absolute
    // error vs std::tanh is below 1e-6 (tested), i.e. under -120 dBFS.
    static float fastTanh (float x)
    {
        const float ax = std::abs (x);
        if (ax < 0.004f)
            return x * (1.0f - x * x * (1.0f / 3.0f));    // series; avoids 1 - 1 cancellation
        if (ax > 9.0f)
            return x > 0.0f ? 1.0f : -1.0f;                // tanh(9) = 1 - 3e-8
        const float e = std::exp (-2.0f * ax);
        const float t = (1.0f - e) / (1.0f + e);
        return x > 0.0f ? t : -t;
    }

private:
    // Soft tube saturation (tanh-like, asymmetric)
    static float tubeWaveshaper (float x)
    {
        // Warm asymmetric saturation -- positive half clips softer
        if (x >= 0.0f)
            return fastTanh (x * 0.8f) * 1.2f;
        else
            return fastTanh (x * 1.1f) * 0.9f;
    }

    // Diode clipping (harder, more aggressive)
    static float diodeWaveshaper (float x)
    {
        // Symmetric hard clipping with soft knee
        float absX = std::abs (x);
        if (absX < 0.5f)
            return x;
        float sign = x >= 0.0f ? 1.0f : -1.0f;
        return sign * (0.5f + (1.0f - std::exp (-(absX - 0.5f) * 3.0f)) / 3.0f);
    }

    // Bright character (adds high harmonics via polynomial)
    static float brightWaveshaper (float x)
    {
        // Chebyshev-like polynomial adding odd harmonics.
        // f(x) = x + 0.15x^3 - 0.05x^5 is only monotonic up to |x| = kBrightKnee,
        // beyond which it folds back and diverges (24 dB drive on a 0 dBFS
        // signal produced output around +70 dBFS). Hold the peak value past the
        // turning point: f'(kBrightKnee) = 0, so the curve stays C1-continuous.
        constexpr float kBrightKnee = 1.758741f;   // root of 1 + 0.45x^2 - 0.25x^4
        float clamped = std::clamp (x, -kBrightKnee, kBrightKnee);
        float x2 = clamped * clamped;
        return clamped * (1.0f + 0.15f * x2 - 0.05f * x2 * x2);
    }

    CharacterMode currentMode = CharacterMode::Off;
    float driveGain = 1.0f;
    double currentSampleRate = 44100.0;

    // DC blocker state
    float dcBlockState = 0.0f;
    float dcBlockPrev = 0.0f;
};
