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

#include "CompressorDisplay.h"
#include "../../PluginProcessor.h"
#include <pfs_core/pfs_core.h>

CompressorDisplay::CompressorDisplay (AdvancedCompressorProcessor& p)
    : processor (p)
{
    addAndMakeVisible (kneeDisplay);

    inputMeter.setLabel ("IN");
    addAndMakeVisible (inputMeter);

    outputMeter.setLabel ("OUT");
    addAndMakeVisible (outputMeter);

    addAndMakeVisible (grDisplay);
    addAndMakeVisible (grHistory);

    spectrumPre.prepare (Constants::kCurveResolution);
    spectrumPost.prepare (Constants::kCurveResolution);
    visualiserPre.prepare (Constants::kCurveResolution, Constants::kAnalyzerMinDB, Constants::kAnalyzerMaxDB);
    visualiserPost.prepare (Constants::kCurveResolution, Constants::kAnalyzerMinDB, Constants::kAnalyzerMaxDB);

    for (auto* peak : { &inputPeakL, &inputPeakR, &outputPeakL, &outputPeakR })
        peak->prepare ((double) Constants::kUITimerHz);

    // The knee display sits on top of the spectrum: let clicks through to us
    // (for hold-to-capture). It is drawn transparent so the spectrum shows.
    kneeDisplay.setInterceptsMouseClicks (false, false);

    loudnessLabel.setFont (pfs::Fonts::getBody (11.0f));
    loudnessLabel.setColour (juce::Label::textColourId, ColourPalette::axisText());
    loudnessLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (loudnessLabel);

    startTimerHz (Constants::kUITimerHz);
}

CompressorDisplay::~CompressorDisplay()
{
    stopTimer();
}

void CompressorDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Background
    g.setColour (ColourPalette::curveArea());
    g.fillRect (bounds);

    // Spectrum backdrop (within knee display area, excluding right meter cluster)
    auto specBounds = getSpectrumArea().toFloat();
    visualiserPre.paint (g, specBounds, preStyle());
    visualiserPost.paint (g, specBounds, postStyle());

    // Border
    g.setColour (ColourPalette::gridLine());
    g.drawRect (bounds, 1.0f);
}

void CompressorDisplay::resized()
{
    auto bounds = getLocalBounds();

    // Right-side meter cluster (Pro-C 3 style): GR | IN | OUT
    auto meterArea = bounds.removeFromRight (80);

    // Loudness readout at the top of the meter area
    loudnessLabel.setBounds (meterArea.removeFromTop (40).reduced (2, 2));

    // Meter bars fill the remaining height
    auto grArea = meterArea.removeFromLeft (24);
    grDisplay.setBounds (grArea.reduced (2));

    auto inArea = meterArea.removeFromLeft (26);
    inputMeter.setBounds (inArea.reduced (2));

    outputMeter.setBounds (meterArea.reduced (2));

    // Knee display fills the entire main area
    kneeDisplay.setBounds (bounds.reduced (4));

    // GR history graph: bottom 30% of the main display area (overlaid on knee/spectrum)
    auto histBounds = bounds.reduced (4);
    histBounds = histBounds.removeFromBottom (histBounds.getHeight() * 3 / 10);
    grHistory.setBounds (histBounds);
    grHistory.toFront (false);
}

void CompressorDisplay::updateSpectrum()
{
    // Update spectrum (same area as paint)
    auto specBounds = getSpectrumArea();
    float specW = (float) specBounds.getWidth();
    float specH = (float) specBounds.getHeight();

    const auto displayParams = processor.getParameterAttachment().getCurrentParameters();
    if (! displayParams.analyzerOn)
    {
        visualiserPre.clear();
        visualiserPost.clear();
    }
    else if (! displayParams.analyzerPre)
    {
        visualiserPre.clear();
    }

    if (displayParams.analyzerOn && displayParams.analyzerPre
        && spectrumPre.update (processor.getFFTProcessorPre(), specW, specH))
        visualiserPre.pushFrame (spectrumPre.getSmoothedMagnitudes().data(), spectrumPre.getNumPoints());
    if (displayParams.analyzerOn
        && spectrumPost.update (processor.getFFTProcessorPost(), specW, specH))
    {
        auto& fft = processor.getFFTProcessorPost();
        visualiserPost.pushFrame (spectrumPost.getSmoothedMagnitudes().data(), spectrumPost.getNumPoints());
        visualiserPost.pushRawBins (fft.getMagnitudeBuffer().getReadPointer(), fft.getNumBins(),
                                    (float) (fft.getSampleRate() / (double) Constants::kFFTSize));
    }

    const float dt = 1.0f / (float) Constants::kUITimerHz;
    visualiserPre.tick (dt);
    visualiserPost.tick (dt);
}

void CompressorDisplay::timerCallback()
{
    const bool visible = isVisible();
    if (visible)
        updateSpectrum();

    auto& meterBuf = processor.getCompressorEngine().getMeterData().getBuffer();
    if (meterBuf.swapRead())
    {
        const auto& frame = *meterBuf.getReadPointer();
        const auto params = processor.getParameterAttachment().getCurrentParameters();
        const float scale = Constants::kMeterScaleRanges[juce::jlimit (0, (int) std::size (Constants::kMeterScaleRanges) - 1, params.meterScale)];
        if (onMeterFrame)
            onMeterFrame (frame, scale);
        if (! visible)
            return;

        const float reduction = std::min (frame.grL, frame.grR);
        const float reductionScale = std::min (scale, 40.0f);
        for (auto* meter : { &inputMeter, &outputMeter })
            meter->setScale (scale);
        inputMeter.setPeakHold (inputPeakL.process (frame.inputL), inputPeakR.process (frame.inputR));
        outputMeter.setPeakHold (outputPeakL.process (frame.outputL), outputPeakR.process (frame.outputR));
        inputMeter.setLevels (frame.inputL, frame.inputR);
        outputMeter.setLevels (frame.outputL, frame.outputR);
        grDisplay.setScale (reductionScale);
        grDisplay.setGainReduction (reduction);
        grHistory.setScale (reductionScale);
        grHistory.push (reduction, std::max (frame.inputL, frame.inputR), std::max (frame.outputL, frame.outputR));

        // The dot follows what the detector hears: with a sidechain that is
        // not the input
        kneeDisplay.setStyle (params.style, params.trueRatio);
        kneeDisplay.updateParameters (params.threshold, params.ratio, params.knee, params.range,
                                      processor.getCompressorEngine().getTriggerLevelDB());

        auto formatLUFS = [] (float lufs)
        {
            return (lufs <= -99.0f ? juce::String ("-inf") : pfs::ValueText::fixed (lufs, 1)) + " LUFS";
        };
        loudnessLabel.setText ("M: " + formatLUFS (frame.momentaryLUFS)
                                 + "\nS: " + formatLUFS (frame.shortTermLUFS)
                                 + "\nI: " + formatLUFS (frame.integratedLUFS), juce::dontSendNotification);
    }

    if (visible)
        repaint();
}

juce::Rectangle<int> CompressorDisplay::getSpectrumArea() const
{
    return getLocalBounds().withTrimmedRight (80).reduced (4, 0);
}

pfs::SpectrumVisualiser::Style CompressorDisplay::preStyle() const
{
    pfs::SpectrumVisualiser::Style st;
    st.accent = ColourPalette::spectrumPre().withAlpha (1.0f);
    st.fillTopAlpha = 0.22f;
    st.strokeAlpha = 0.35f;
    st.strokeWidth = 1.0f;
    st.trails = false;
    st.peakHold = false;
    return st;
}

pfs::SpectrumVisualiser::Style CompressorDisplay::postStyle() const
{
    pfs::SpectrumVisualiser::Style st;
    st.accent = ColourPalette::spectrumPost().withAlpha (1.0f);
    st.fillTopAlpha = 0.22f;   // a little quieter than the EQ: the knee curve leads here
    return st;
}

void CompressorDisplay::mouseDown (const juce::MouseEvent&)
{
    visualiserPre.setFrozen (true);
    visualiserPost.setFrozen (true);
    repaint();
}

void CompressorDisplay::mouseUp (const juce::MouseEvent&)
{
    visualiserPre.setFrozen (false);
    visualiserPost.setFrozen (false);
    repaint();
}

void CompressorDisplay::paintOverChildren (juce::Graphics& g)
{
    // Peak labels go above the knee curve and GR history while frozen
    const auto area = getSpectrumArea().toFloat();
    const int n = visualiserPost.getNumPoints();
    visualiserPost.paintFrozenOverlay (g, area, postStyle(), [n] (int i)
    {
        return MathUtils::normalizedToFrequency ((float) i / (float) juce::jmax (1, n - 1));
    });
}
