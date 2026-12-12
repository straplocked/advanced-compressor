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

#include "EnvelopeFollower.h"

void EnvelopeFollower::prepare (double sampleRate)
{
    currentSampleRate = sampleRate;
    coefficientsValid = false;
    reset();
    updateCoefficients();
}

void EnvelopeFollower::reset()
{
    currentGR = 0.0f;
    holdCounter = 0;
    prevTargetGR = 0.0f;
    autoSustainGR = 0.0f;
    // Coefficients (incl. the opto release pair) are not state: keep them.
}

void EnvelopeFollower::setStyle (CompressorStyle style)
{
    if (style == currentStyle && coefficientsValid)
        return;
    currentStyle = style;
    behavior = getStyleBehavior (style);
    updateCoefficients();
}

void EnvelopeFollower::setAttack (float attackMs)
{
    if (userAttackMs == attackMs)
        return;
    userAttackMs = attackMs;
    updateCoefficients();
}

void EnvelopeFollower::setRelease (float releaseMs)
{
    if (userReleaseMs == releaseMs)
        return;
    userReleaseMs = releaseMs;
    updateCoefficients();
}

void EnvelopeFollower::setHold (float holdMs)
{
    if (userHoldMs == holdMs)
        return;
    userHoldMs = holdMs;
    updateCoefficients();
}

void EnvelopeFollower::setAutoRelease (bool shouldBeOn)
{
    autoRelease = shouldBeOn;
}

void EnvelopeFollower::updateCoefficients()
{
    coefficientsValid = true;
    float effectiveAttack = userAttackMs * behavior.attackScale;
    float effectiveRelease = userReleaseMs * behavior.releaseScale;
    float effectiveHold = userHoldMs * behavior.holdScale;

    attackCoeff = CompressorMath::timeToCoeff (effectiveAttack, currentSampleRate);
    releaseCoeff = CompressorMath::timeToCoeff (effectiveRelease, currentSampleRate);
    holdSamples = CompressorMath::msToSamples (effectiveHold, currentSampleRate);

    // Program-dependent release: release time shrinks with GR depth
    // (T / (1 + 0.05 * depth)), tabulated per dB.
    if (behavior.programDepRelease)
    {
        for (int db = 0; db <= kProgDepTableMaxDB; ++db)
            progDepReleaseCoeffs[(size_t) db] = CompressorMath::timeToCoeff (effectiveRelease / (1.0f + (float) db * 0.05f),
                                                                             currentSampleRate);
    }

    // Auto release: fast/slow release pair and the sustain averager
    autoFastCoeff = CompressorMath::timeToCoeff (effectiveRelease * kAutoFastScale, currentSampleRate);
    autoSlowCoeff = CompressorMath::timeToCoeff (effectiveRelease * kAutoSlowScale, currentSampleRate);
    autoAverageCoeff = CompressorMath::timeToCoeff (std::clamp (effectiveRelease * kAutoAverageScale,
                                                                kAutoAverageMinMs, kAutoAverageMaxMs),
                                                    currentSampleRate);

    // Opto two-stage release coefficients
    if (currentStyle == CompressorStyle::Opto)
    {
        optoRelease1 = CompressorMath::timeToCoeff (effectiveRelease * 0.3f, currentSampleRate);
        optoRelease2 = CompressorMath::timeToCoeff (effectiveRelease * 2.0f, currentSampleRate);
    }

    // Op-El gain-dependent attack coefficients
    if (behavior.gainDepAttack)
    {
        opElFastAttack = CompressorMath::timeToCoeff (effectiveAttack * 0.2f, currentSampleRate);
        opElSlowAttack = CompressorMath::timeToCoeff (effectiveAttack * 3.0f, currentSampleRate);
    }
}

float EnvelopeFollower::processSample (float targetGR)
{
    // targetGR is negative (gain reduction)
    // More negative = more compression

    if (targetGR < currentGR)
    {
        // Attack: GR is increasing (going more negative)
        holdCounter = holdSamples;

        if (behavior.gainDepAttack)
        {
            // Op-El: attack speed depends on GR depth -- more GR = slower attack
            float grDepth = std::abs (targetGR);
            float blend = std::min (grDepth / 15.0f, 1.0f);
            float coeff = opElFastAttack * (1.0f - blend) + opElSlowAttack * blend;
            currentGR = coeff * currentGR + (1.0f - coeff) * targetGR;
        }
        else
        {
            currentGR = attackCoeff * currentGR + (1.0f - attackCoeff) * targetGR;
        }
    }
    else
    {
        // Release phase
        if (holdCounter > 0)
        {
            --holdCounter;
            // During hold, maintain current GR
        }
        else
        {
            if (autoRelease)
            {
                // Excess of the current GR over its sustained average decides
                // the speed: transient -> fast, sustained -> slow. Linear
                // blend of coefficients, no per-sample exp().
                const float excess = autoSustainGR - currentGR;   // > 0: deeper than usual
                const float blend = std::clamp (excess / kAutoSpanDB, 0.0f, 1.0f);
                const float coeff = autoSlowCoeff + blend * (autoFastCoeff - autoSlowCoeff);
                currentGR = coeff * currentGR + (1.0f - coeff) * targetGR;
            }
            else if (currentStyle == CompressorStyle::Opto)
            {
                // Opto two-stage release: fast initial, then slow
                float grDepth = std::abs (currentGR);
                float blend = std::min (grDepth / 20.0f, 1.0f);
                float coeff = optoRelease1 * (1.0f - blend) + optoRelease2 * blend;
                currentGR = coeff * currentGR + (1.0f - coeff) * targetGR;
            }
            else if (behavior.programDepRelease)
            {
                // Program-dependent: faster release for transients, slower for sustained
                float grDepth = std::min (std::abs (currentGR), (float) kProgDepTableMaxDB);
                int idx = std::min ((int) grDepth, kProgDepTableMaxDB - 1);
                float frac = grDepth - (float) idx;
                float adaptedCoeff = progDepReleaseCoeffs[(size_t) idx]
                                   + frac * (progDepReleaseCoeffs[(size_t) idx + 1] - progDepReleaseCoeffs[(size_t) idx]);
                currentGR = adaptedCoeff * currentGR + (1.0f - adaptedCoeff) * targetGR;
            }
            else
            {
                currentGR = releaseCoeff * currentGR + (1.0f - releaseCoeff) * targetGR;
            }
        }
    }

    // Tracked even when auto release is off, so toggling it on mid-stream
    // starts from a meaningful average.
    autoSustainGR = autoAverageCoeff * autoSustainGR + (1.0f - autoAverageCoeff) * currentGR;

    prevTargetGR = targetGR;
    return currentGR;
}
