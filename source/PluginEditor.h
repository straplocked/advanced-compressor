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

#include "PluginProcessor.h"
#include "ui/components/CompressorDisplay.h"
#include "ui/components/CompactMeters.h"
#include "ui/components/BottomControlStrip.h"
#include "ui/components/HeaderToolbar.h"
#include "ui/components/PresetBrowserPanel.h"
#include "ui/help/HelpOverlay.h"
#include "ui/LookAndFeel/AdvancedCompressorLookAndFeel.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_opengl/juce_opengl.h>

class AdvancedCompressorEditor : public pfs::ScaledEditor,
                                 public pfs::PresetDropTarget
{
public:
    explicit AdvancedCompressorEditor (AdvancedCompressorProcessor&);
    ~AdvancedCompressorEditor() override;

    bool keyPressed (const juce::KeyPress& key) override;

    // Compact: controls and slim meters only
    void setCompact (bool shouldBeCompact);
    bool isCompact() const { return compact; }
    BottomControlStrip& getControlStrip() { return controlStrip; }

private:
    void paintContent (juce::Graphics&) override;
    void layoutContent() override;
    void sizePicked (int width, int height) override;
    void showViewMenu (juce::Component& button);
    void updateSizeLimits();
    int getStripHeight() const;
    int getCompactHeight() const;

    AdvancedCompressorProcessor& compressor;
    AdvancedCompressorLookAndFeel lookAndFeel;

    HeaderToolbar headerToolbar;
    CompressorDisplay compressorDisplay;
    CompactMeters compactMeters;
    BottomControlStrip controlStrip;
    PresetBrowserPanel presetBrowser;
    HelpOverlay helpOverlay;

    bool compact = false;
    juce::ParameterAttachment compactAttachment;
    int fullHeight = 0;             // to go back to from compact mode

    static constexpr int kHeaderHeight = 36;
    static constexpr int kMinWidth = 860, kMaxWidth = 1800, kMinHeight = 495, kMaxHeight = 1350;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AdvancedCompressorEditor)
};
