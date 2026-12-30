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
#include <unordered_map>

namespace HelpText
{

inline juce::String getHelpText (const juce::String& componentID)
{
    static const std::unordered_map<std::string, const char*> database = {
        // ==================== Header ====================
        { "header.prevPreset",   "Previous Preset \xe2\x80\x94 cycles backward through the preset list." },
        { "header.nextPreset",   "Next Preset \xe2\x80\x94 cycles forward through the preset list." },
        { "header.presetName",   "Current Preset \xe2\x80\x94 click to browse and select factory or user presets." },
        { "header.savePreset",      "Presets \xe2\x80\x94 save, rename, import and export presets, copy and paste settings, or choose what new instances start with. It can also let MIDI program changes load presets. You can also drop preset files on the window." },
        { "header.undo",         "Undo \xe2\x80\x94 reverses the last parameter change (Cmd+Z)." },
        { "header.redo",         "Redo \xe2\x80\x94 re-applies the last undone change (Cmd+Shift+Z)." },
        { "header.abToggle",     "A/B Compare \xe2\x80\x94 toggles between two independent compressor states for quick comparison." },
        { "header.copyAB",          "Copy to the other slot \xe2\x80\x94 puts the settings you hear into the other A/B slot." },
        { "header.delta",        "Delta Listen \xe2\x80\x94 monitors only the difference between dry and wet signal. Useful for hearing exactly what the compressor is removing." },
        { "header.midiLearn",       "MIDI Learn \xe2\x80\x94 ties a hardware control to a parameter. Quicker: right-click any knob." },

        { "header.bypass",          "Bypass \xe2\x80\x94 passes the untouched signal, still in time with the other tracks." },
        { "header.view",            "View \xe2\x80\x94 mini view, window sizes, and bigger text and controls." },
        { "header.all", "All plugins \xe2\x80\x94 the Advanced plugins of every track in one window. Change, bypass and copy any of them from here." },
        { "all.track", "Track \xe2\x80\x94 click to keep it at the top." },
        { "all.card", "Plugin \xe2\x80\x94 drag or click a value to change it, double-click for its default. Click the name to select it, with Shift or Cmd for several: the same control then moves on all of them. Double-click the name for a large view. The arrow has presets, copy, paste and undo." },
        { "all.filter", "Filter \xe2\x80\x94 only shows the tracks with this in their name." },
        { "all.kind", "Type \xe2\x80\x94 only shows one kind of plugin." },
        { "all.size", "Size \xe2\x80\x94 larger cards with more controls, or more of them at once. Pinching does the same." },
        { "all.close", "Close \xe2\x80\x94 back to this plugin. Esc does the same." },

        // ==================== Display ====================
        { "display.compactMeters",  "Meters \xe2\x80\x94 input, gain reduction and output. The range follows Meter Scale." },

        // ==================== Tabs ====================
        { "tab.basic",              "Basic \xe2\x80\x94 threshold, ratio, timing, mix and output." },
        { "tab.advanced",           "Advanced \xe2\x80\x94 knee, range, wet and dry, stereo, input and character." },
        { "tab.sidechain",          "Sidechain \xe2\x80\x94 what triggers the compressor, and the EQ in front of the detector." },

        // ==================== Bottom Panel: Row 1 (Primary) ====================
        { "bottom.threshold",       "Threshold \xe2\x80\x94 the level above which compression begins (-60 to 0 dB). The ring shows the level that triggers it: what lights up past the knob is compressed." },
        { "bottom.ratio",        "Ratio \xe2\x80\x94 how much the signal is reduced above threshold. 2:1 halves the excess, \xe2\x88\x9e:1 is hard limiting (1:1 to 100:1)." },
        { "bottom.attack",       "Attack \xe2\x80\x94 how quickly compression engages after the signal exceeds threshold (0.005 to 250 ms)." },
        { "bottom.release",      "Release \xe2\x80\x94 how quickly compression recovers after the signal drops below threshold (5 to 2500 ms)." },
        { "bottom.outputGain",   "Output Gain \xe2\x80\x94 adjusts overall output level after compression (-30 to +30 dB)." },
        { "bottom.style",        "Compression Style \xe2\x80\x94 selects the detection, topology, and envelope character. 14 styles from transparent Clean to colored Vari-Mu." },
        { "bottom.analyzer",     "Spectrum Analyzer \xe2\x80\x94 toggles real-time FFT spectrum display (pre/post compression)." },
        { "bottom.autoGain",     "Auto Gain \xe2\x80\x94 automatically compensates output level to match perceived loudness before compression." },

        // ==================== Bottom Panel: Row 2 (Secondary) ====================
        { "bottom.knee",         "Knee \xe2\x80\x94 how gradually compression transitions around the threshold. 0 dB = hard knee, higher = softer (0 to 72 dB)." },
        { "bottom.range",        "Range \xe2\x80\x94 limits the maximum gain reduction. 60 dB = full range, lower values cap the GR (0 to 60 dB)." },
        { "bottom.hold",         "Hold \xe2\x80\x94 time the compressor stays in gain reduction before release begins (0 to 500 ms). Useful for avoiding pumping." },
        { "bottom.lookahead",    "Lookahead \xe2\x80\x94 delays the audio so the compressor reacts before transients arrive (0 to 20 ms). Adds latency." },
        { "bottom.mix",             "Mix \xe2\x80\x94 blends dry and compressed signal for parallel compression (0 to 200%). Above 100% exaggerates the effect of the compression." },
        { "bottom.wetGain",         "Wet Gain \xe2\x80\x94 level of only the compressed signal (-30 to +30 dB). Alt-drag moves the dry gain the opposite way." },
        { "bottom.stereoLink",   "Stereo Link \xe2\x80\x94 how much L/R channels share gain reduction. 100% = fully linked, 0% = dual mono (0 to 100%)." },
        { "bottom.stereoMode",      "Stereo Mode \xe2\x80\x94 Normal (L/R), Mid, Side, M>S (mid triggers, side is compressed) or S>M (side triggers, mid is compressed)." },
        { "bottom.inputGain",    "Input Gain \xe2\x80\x94 adjusts level before compression (-30 to +30 dB). Drives the signal harder into the threshold." },
        { "bottom.charDrive",    "Character Drive \xe2\x80\x94 amount of saturation applied by the character processor (0 to 24 dB)." },
        { "bottom.charMode",     "Character Mode \xe2\x80\x94 Off, Tube (warm asymmetric), Diode (hard symmetric), or Bright (odd harmonics)." },
        { "bottom.oversample",   "Oversampling \xe2\x80\x94 processes at higher sample rates for cleaner saturation. Higher = better quality but more CPU (1x to 32x)." },
        { "bottom.autoThresh",      "Auto Threshold \xe2\x80\x94 moves the threshold with the loudness of the track, so quiet and loud takes are compressed alike. Right-click to keep the setting when loading presets." },
        { "bottom.meterScale",      "Meter Scale \xe2\x80\x94 the range of the level meters and the gain reduction history: 9 to 90 dB." },
        { "bottom.analyzerPre",  "Analyzer Pre/Post \xe2\x80\x94 toggles whether the spectrum analyzer shows the signal before or after compression." },

        { "bottom.autoRelease",     "Auto Release \xe2\x80\x94 adapts the release to the music: fast after short peaks, slow in dense passages." },
        { "bottom.trueRatio",       "True Ratio \xe2\x80\x94 Classic, Bus and Vari-Mu stay below 2:1 whatever the ratio knob says, like the vintage units. On, they compress as much as you dial in." },
        { "bottom.dryGain",         "Dry Gain \xe2\x80\x94 adds the untouched signal at this level (off to +30 dB). Alt-drag moves the wet gain the opposite way." },
        { "bottom.wetPan",          "Wet Pan \xe2\x80\x94 moves only the compressed signal between mid and side, or left and right." },
        { "bottom.wetPanMode",      "Wet Pan Mode \xe2\x80\x94 whether Wet Pan goes between mid and side or left and right." },
        { "bottom.msAmount",        "M/S Amount \xe2\x80\x94 100% compresses only the target of the stereo mode, 0% mid and side alike." },
        { "bottom.inputPan",        "Input Pan \xe2\x80\x94 balance of the signal before compression." },
        { "bottom.outputPan",       "Output Pan \xe2\x80\x94 balance of the output." },
        { "bottom.charRoute",       "Character Route \xe2\x80\x94 saturate after the compression (even drive) or before it (peaks drive harder)." },
        { "bottom.maxLookahead",    "Maximum Lookahead \xe2\x80\x94 Auto delays the track by the lookahead in use. A fixed value keeps the delay constant, so the lookahead can be moved or automated without a gap." },
        { "bottom.hearTrigger",     "Hear Gain Reduction \xe2\x80\x94 plays only the moments that are being compressed, as loud as they are compressed. Helps to set threshold, attack and release." },

        // ==================== Sidechain ====================
        { "sc.internal",            "Internal \xe2\x80\x94 the track triggers its own compression." },
        { "sc.external",            "External \xe2\x80\x94 the sidechain input of the plugin triggers the compression." },
        { "sc.midi",                "MIDI \xe2\x80\x94 notes sent to the plugin trigger the compression for as long as they are held." },
        { "sc.hostSync",            "Host Sync \xe2\x80\x94 pulses in the tempo of the song trigger the compression." },
        { "sc.listen",              "Listen \xe2\x80\x94 plays the signal the detector hears, after level and EQ." },
        { "sc.level",               "Sidechain Level \xe2\x80\x94 level of the trigger signal (-36 to +36 dB). Does not change what you hear." },
        { "sc.syncDivision",        "Division \xe2\x80\x94 length of one pulse period." },
        { "sc.syncShape",           "Shape \xe2\x80\x94 course of each pulse." },
        { "sc.syncSpeed",           "Speed \xe2\x80\x94 speeds the pulses up or down: 67% gives dotted notes, 150% triplets." },
        { "sc.syncLength",          "Length \xe2\x80\x94 how much of each period the pulse fills." },
        { "sc.graph",                 "Sidechain EQ \xe2\x80\x94 shapes what the detector hears, not the sound. Drag dots, double-click to add a band or type values, drag a box to select several, scroll for Q, right-click for more." },
        { "sc.bandOn",              "Band On \xe2\x80\x94 switches the selected band on or off." },
        { "sc.bandShape",           "Shape \xe2\x80\x94 bell, shelves, cuts, notch, band pass, tilt, all pass or brickwall." },
        { "sc.bandSlope",           "Slope \xe2\x80\x94 steepness of a cut (6 to 96 dB/oct)." },
        { "sc.bandChannel",         "Channel \xe2\x80\x94 apply the band to stereo, or only to left, right, mid or side." },
        { "sc.bandFreq",            "Frequency \xe2\x80\x94 of the selected band. Double-click to type." },
        { "sc.bandGain",            "Gain \xe2\x80\x94 of the selected band. Double-click to type." },
        { "sc.bandQ",               "Q \xe2\x80\x94 bandwidth of the selected band. Higher is narrower." },
    };

    auto it = database.find (componentID.toStdString());
    if (it != database.end())
        return juce::String::fromUTF8 (it->second);

    return {};
}

} // namespace HelpText
