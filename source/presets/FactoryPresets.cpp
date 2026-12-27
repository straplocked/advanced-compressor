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

#include "FactoryPresets.h"
#include "../dsp/CompressorStyle.h"
#include "../parameters/ParameterIDs.h"

namespace
{

using Style = CompressorStyle;
using Setting = std::pair<const char*, float>;

/** What most presets set. Anything else goes into `more`, or keeps its default. */
struct Settings
{
    float threshold = -20, ratio = 4, knee = 6, range = 60;
    float attack = 10, release = 100, hold = 0, lookahead = 0;
    Style style = Style::Clean;
    float inputGain = 0, outputGain = 0, wetGain = 0, mix = 100;
    /** The threshold follows how loud the track is, so the preset fits at once. */
    bool autoThreshold = false;
    std::vector<Setting> more {};
};

/** The trigger hears only what is above or below a frequency. */
std::vector<Setting> hearAbove (float frequency) { return { { ParamIDs::kSCLCOn, 1 }, { ParamIDs::kSCLCFreq, frequency }, { ParamIDs::kSCLCSlope, 2 } }; }
std::vector<Setting> hearBelow (float frequency) { return { { ParamIDs::kSCHCOn, 1 }, { ParamIDs::kSCHCFreq, frequency }, { ParamIDs::kSCHCSlope, 2 } }; }

enum Division { whole, half, quarter, eighth, sixteenth };
enum Shape { square, triangle, sine, sawtooth };
std::vector<Setting> pulses (Division division, Shape shape, float length)
{
    return { { ParamIDs::kHostSync, 1 }, { ParamIDs::kSyncDiv, (float) division }, { ParamIDs::kSyncShape, (float) shape }, { ParamIDs::kSyncLength, length } };
}

enum StereoMode { normal, midOnly, sideOnly };
std::vector<Setting> only (StereoMode mode) { return { { ParamIDs::kStereoMode, (float) mode } }; }

enum Character { off, tube, diode, bright };
std::vector<Setting> colour (Character mode, float driveDb) { return { { ParamIDs::kCharMode, (float) mode }, { ParamIDs::kCharDrive, driveDb } }; }

std::vector<Setting> operator+ (std::vector<Setting> a, const std::vector<Setting>& b)
{
    a.insert (a.end(), b.begin(), b.end());
    return a;
}

} // namespace

std::vector<pfs::Preset> FactoryPresets::getAll()
{
    std::vector<pfs::Preset> presets;
    auto add = [&presets] (const char* name, const char* category, const char* hint, const Settings& s)
    {
        pfs::Preset preset { name, category, hint, true, {},
            { { ParamIDs::kThreshold, s.threshold }, { ParamIDs::kRatio, s.ratio }, { ParamIDs::kKnee, s.knee }, { ParamIDs::kRange, s.range },
              { ParamIDs::kAttack, s.attack }, { ParamIDs::kRelease, s.release }, { ParamIDs::kHold, s.hold }, { ParamIDs::kLookahead, s.lookahead },
              { ParamIDs::kCompStyle, (float) (int) s.style }, { ParamIDs::kInputGain, s.inputGain }, { ParamIDs::kOutputGain, s.outputGain },
              { ParamIDs::kWetGain, s.wetGain }, { ParamIDs::kMix, s.mix }, { ParamIDs::kAutoThresh, s.autoThreshold ? 1.0f : 0.0f } } };
        for (const auto& [id, value] : s.more)
            preset.values.emplace_back (id, value);
        presets.push_back (std::move (preset));
    };

    add ("Vocal Smooth", "Vocals", "Lead vocal, gently. Lower the threshold until the loud words lose 3 to 6 dB.",
         { .threshold = -24, .ratio = 3, .knee = 8, .attack = 15, .release = 150, .style = Style::Vocal });
    add ("Vocal Aggressive", "Vocals", "Up front and urgent, for rock and rap.",
         { .threshold = -18, .ratio = 6, .knee = 4, .attack = 5, .release = 80, .style = Style::Vocal, .outputGain = 2 });
    add ("Vocal Parallel", "Vocals", "A squashed copy under the natural voice. Mix sets how much.",
         { .threshold = -30, .ratio = 8, .attack = 8, .release = 120, .mix = 50 });
    add ("Vocal De-Esser", "Vocals", "A fast catch for sharp consonants. \"Vocal De-Ess Only S\" listens to the S sounds alone.",
         { .threshold = -28, .knee = 3, .range = 30, .attack = 0.5f, .release = 40 });
    add ("Drum Snap", "Drums", "Tightens each hit and keeps the crack.",
         { .attack = 0.1f, .release = 80, .hold = 5, .style = Style::Punch, .outputGain = 1 });
    add ("Drum Smash", "Drums", "Heavy and short. Good on snare and toms.",
         { .threshold = -25, .ratio = 10, .knee = 3, .attack = 1, .release = 50, .outputGain = 3 });
    add ("Drum Room Crush", "Drums", "For room mics or a reverb return: long and pumping.",
         { .threshold = -35, .ratio = 20, .knee = 0, .attack = 0.5f, .release = 200, .style = Style::Pumping, .mix = 40 });
    add ("Kick Tighten", "Drums", "Shorter, more even kick.",
         { .threshold = -16, .ratio = 3, .attack = 5, .release = 60 });
    add ("Bus Glue", "Buses", "Holds a group together. 2 to 3 dB of reduction is plenty.",
         { .threshold = -22, .ratio = 2.5f, .knee = 10, .attack = 20, .release = 200, .style = Style::Bus });
    add ("Mix Bus Gentle", "Buses", "On the whole mix from the start. 1 to 2 dB.",
         { .threshold = -18, .ratio = 2, .knee = 12, .attack = 30, .release = 300, .style = Style::Bus });
    add ("Drum Bus Punch", "Buses", "All drums together: more hit, less tail.",
         { .knee = 8, .hold = 5, .style = Style::Punch, .outputGain = 1 });
    add ("Guitar Bus", "Buses", "Evens out several guitars.",
         { .threshold = -24, .ratio = 3, .knee = 8, .attack = 15, .release = 150, .style = Style::Classic });
    add ("Mastering Transparent", "Mastering", "Low ratio, wide knee. You should hardly hear it work.",
         { .threshold = -16, .ratio = 1.5f, .knee = 15, .attack = 30, .release = 400, .style = Style::Mastering });
    add ("Mastering Warm", "Mastering", "Vintage style with a slow release.",
         { .threshold = -18, .ratio = 2, .knee = 12, .attack = 25, .release = 300, .style = Style::Classic, .outputGain = 0.5f });
    add ("Mastering Loud", "Mastering", "Denser before the limiter.",
         { .threshold = -12, .ratio = 3, .knee = 8, .attack = 20, .release = 200, .style = Style::Mastering, .outputGain = 2 });
    add ("Pumping EDM", "Creative", "The whole track breathes with the kick.",
         { .ratio = 8, .knee = 0, .attack = 0.5f, .release = 250, .style = Style::Pumping });
    add ("Sidechain Duck", "Creative", "Set the sidechain to External and send it the kick or the voice that should win.",
         { .threshold = -30, .ratio = 100, .knee = 0, .attack = 0.1f, .release = 200 });
    add ("NY Compression", "Creative", "Crushed copy under the dry sound. Raise Mix for more.",
         { .threshold = -35, .ratio = 10, .attack = 5, .release = 80, .mix = 40 });
    add ("Opto Leveler", "Creative", "Slow and round, for vocals and bass.",
         { .threshold = -22, .ratio = 3, .knee = 10, .attack = 20, .release = 500, .style = Style::Opto });

    //==========================================================================
    // Vocals
    add ("Vocal Lead Even", "Vocals", "Every word at the same distance, without a squeeze you can hear.",
         { .threshold = -24, .ratio = 3, .knee = 10, .attack = 8, .release = 120, .style = Style::Opto, .wetGain = 2, .autoThreshold = true });
    add ("Vocal In Your Face", "Vocals", "Dense and close, for a loud mix. Lower the threshold for more.",
         { .threshold = -28, .ratio = 6, .knee = 4, .attack = 3, .release = 60, .style = Style::Vocal, .wetGain = 5, .autoThreshold = true, .more = colour (tube, 4) });
    add ("Vocal Rap Tight", "Vocals", "Quick and firm, keeps fast syllables level.",
         { .threshold = -25, .ratio = 5, .knee = 3, .attack = 2, .release = 45, .style = Style::Versatile, .wetGain = 4, .autoThreshold = true });
    add ("Vocal Backing Stack", "Vocals", "Pins harmonies behind the lead.",
         { .threshold = -28, .ratio = 6, .knee = 8, .attack = 5, .release = 150, .style = Style::Smooth, .wetGain = 4, .autoThreshold = true });
    add ("Vocal Quiet Singer Up", "Vocals", "Lifts soft words instead of pushing loud ones down.",
         { .threshold = -26, .ratio = 2.5f, .knee = 8, .range = 9, .attack = 20, .release = 200, .style = Style::Upward, .outputGain = -2, .autoThreshold = true });
    add ("Vocal De-Ess Only S", "Vocals", "Listens above 5 kHz only. Lower the threshold until the S sounds sit back.",
         { .threshold = -36, .ratio = 4, .knee = 4, .range = 9, .attack = 0.5f, .release = 45, .autoThreshold = true, .more = hearAbove (5000) });
    add ("Vocal Live PA", "Vocals", "Safe on stage: mild, with little gain added, so it does not invite feedback.",
         { .threshold = -20, .ratio = 3, .knee = 8, .range = 12, .attack = 8, .release = 150, .style = Style::Vocal, .autoThreshold = true });

    //==========================================================================
    // Drums
    add ("E-Drums Punch", "Drums", "The stereo output of an electronic kit: lets the stick through, then grips.",
         { .threshold = -16, .ratio = 4, .knee = 4, .attack = 25, .release = 80, .style = Style::Punch, .wetGain = 2, .autoThreshold = true, .more = hearAbove (90) });
    add ("E-Drums Glue", "Drums", "Makes separate samples sound like one kit.",
         { .threshold = -20, .ratio = 3, .knee = 8, .attack = 20, .release = 160, .style = Style::Bus, .wetGain = 2, .autoThreshold = true, .more = colour (tube, 3) });
    add ("E-Drums Loud Room", "Drums", "Crushes a copy and blends it in, like room mics. Mix sets the size.",
         { .threshold = -34, .ratio = 12, .knee = 0, .attack = 1, .release = 180, .style = Style::Pumping, .wetGain = 10, .mix = 30, .autoThreshold = true });
    add ("Kick Thump", "Drums", "Slow attack for a harder front, quick release for a short tail.",
         { .threshold = -18, .ratio = 5, .knee = 3, .attack = 30, .release = 60, .style = Style::Punch, .wetGain = 3, .autoThreshold = true });
    add ("Snare Crack", "Drums", "Brings the stick forward.",
         { .threshold = -18, .ratio = 5, .knee = 2, .attack = 15, .release = 90, .style = Style::Punch, .wetGain = 3, .autoThreshold = true });
    add ("Snare Fat", "Drums", "Catches the stick and pulls up the shell.",
         { .threshold = -24, .ratio = 6, .knee = 3, .attack = 0.5f, .release = 70, .wetGain = 6, .autoThreshold = true, .more = colour (tube, 5) });
    add ("Toms Big", "Drums", "Longer, rounder toms.",
         { .threshold = -24, .ratio = 4, .knee = 6, .attack = 12, .release = 140, .style = Style::Classic, .wetGain = 4, .autoThreshold = true });
    add ("Cymbals Hold Back", "Drums", "Softens crashes with a short look ahead.",
         { .threshold = -22, .ratio = 4, .knee = 8, .range = 10, .attack = 0.5f, .release = 200, .lookahead = 2, .style = Style::Smooth, .autoThreshold = true, .more = hearAbove (3000) });
    add ("Percussion Level", "Drums", "Keeps shakers and congas steady behind the kit.",
         { .threshold = -22, .ratio = 3, .knee = 6, .attack = 6, .release = 70, .style = Style::Versatile, .wetGain = 2, .autoThreshold = true });

    //==========================================================================
    // Guitars
    add ("Acoustic Strum", "Guitars", "Calms hard strums and keeps the sparkle.",
         { .threshold = -22, .ratio = 3, .knee = 8, .attack = 12, .release = 120, .style = Style::Opto, .wetGain = 2, .autoThreshold = true });
    add ("Acoustic Fingerpicking", "Guitars", "Brings up the quiet notes between the thumb hits.",
         { .threshold = -26, .ratio = 2.5f, .knee = 10, .attack = 18, .release = 180, .style = Style::Smooth, .wetGain = 3, .autoThreshold = true });
    add ("Guitar Funk Squash", "Guitars", "Short, popping chords.",
         { .threshold = -26, .ratio = 6, .knee = 2, .attack = 8, .release = 60, .wetGain = 5, .autoThreshold = true });
    add ("Guitar Solo Sustain", "Guitars", "Notes ring longer and stay in front.",
         { .threshold = -32, .ratio = 6, .knee = 6, .attack = 10, .release = 250, .style = Style::OpEl, .wetGain = 7, .autoThreshold = true });
    add ("Guitar Crunch Tighten", "Guitars", "Evens rhythm parts that jump between clean and distorted.",
         { .threshold = -20, .ratio = 3, .knee = 6, .attack = 20, .release = 100, .style = Style::Classic, .wetGain = 1, .autoThreshold = true, .more = hearAbove (120) });
    add ("Guitar Ducks For Vocals", "Guitars", "Set the sidechain to External and send it the vocal: 3 dB down while someone sings.",
         { .threshold = -40, .ratio = 6, .knee = 8, .range = 3, .attack = 15, .release = 250, .hold = 50 });

    //==========================================================================
    // Bass
    add ("Bass Even", "Bass", "Every note the same size.",
         { .threshold = -24, .ratio = 4, .knee = 8, .attack = 20, .release = 150, .style = Style::Opto, .wetGain = 3, .autoThreshold = true });
    add ("Bass Pick Grip", "Bass", "Holds the string noise and leaves the pick.",
         { .threshold = -22, .ratio = 5, .knee = 4, .attack = 12, .release = 80, .style = Style::Versatile, .wetGain = 3, .autoThreshold = true });
    add ("Bass Slap Control", "Bass", "Stops the pops from jumping out.",
         { .threshold = -20, .ratio = 8, .knee = 3, .attack = 2, .release = 90, .lookahead = 1, .wetGain = 2, .autoThreshold = true });
    add ("Bass Growl", "Bass", "Tube colour with a firm hand on it.",
         { .threshold = -24, .ratio = 4, .knee = 4, .attack = 15, .release = 100, .style = Style::Classic, .wetGain = 2, .autoThreshold = true, .more = colour (tube, 10) });
    add ("Bass Ducks For Kick", "Bass", "Set the sidechain to External and send it the kick.",
         { .threshold = -36, .ratio = 10, .knee = 2, .range = 6, .attack = 0.5f, .release = 90 });

    //==========================================================================
    // Keys and synths
    add ("Synth Pad Smooth", "Keys & Synths", "A calm bed, however many notes are held.",
         { .threshold = -26, .ratio = 3, .knee = 12, .attack = 40, .release = 400, .style = Style::Smooth, .wetGain = 3, .autoThreshold = true });
    add ("Synth Lead Hold", "Keys & Synths", "Keeps a filter sweep from running away.",
         { .threshold = -22, .ratio = 5, .knee = 6, .attack = 3, .release = 120, .style = Style::Versatile, .wetGain = 3, .autoThreshold = true });
    add ("Synth Pluck Snap", "Keys & Synths", "More click at the front of short notes.",
         { .threshold = -22, .ratio = 6, .knee = 2, .attack = 20, .release = 50, .style = Style::Punch, .wetGain = 4, .autoThreshold = true });
    add ("Synth Bass Solid", "Keys & Synths", "Flat and strong, with a bit of edge.",
         { .threshold = -26, .ratio = 6, .knee = 4, .attack = 10, .release = 100, .wetGain = 4, .autoThreshold = true, .more = colour (diode, 4) });
    add ("Synth Pad Pumps In Time", "Keys & Synths", "Dips on every beat of the song, without a kick. Range sets the depth.",
         { .threshold = -30, .ratio = 20, .knee = 0, .range = 10, .attack = 1, .release = 60, .more = pulses (quarter, sawtooth, 50) });
    add ("Synth Sides Only", "Keys & Synths", "Evens out the width of a big stereo patch and leaves the centre alone.",
         { .threshold = -26, .ratio = 3, .knee = 8, .attack = 15, .release = 200, .style = Style::Smooth, .wetGain = 2, .autoThreshold = true, .more = only (sideOnly) });
    add ("Piano Natural", "Keys & Synths", "Brings soft and loud playing closer together.",
         { .threshold = -22, .ratio = 2, .knee = 12, .attack = 25, .release = 250, .style = Style::Mastering, .wetGain = 2, .autoThreshold = true });

    //==========================================================================
    // Buses
    add ("Vocal Bus Together", "Buses", "All voices as one. 2 to 4 dB of reduction.",
         { .threshold = -22, .ratio = 2.5f, .knee = 10, .attack = 12, .release = 180, .style = Style::Bus, .wetGain = 1, .autoThreshold = true });
    add ("Synth Bus Three Synths", "Buses", "Keeps several synths from piling up.",
         { .threshold = -22, .ratio = 3, .knee = 10, .attack = 20, .release = 250, .style = Style::Smooth, .wetGain = 1, .autoThreshold = true, .more = hearAbove (100) });
    add ("Drum Bus Parallel", "Buses", "Full drums plus a crushed copy underneath.",
         { .threshold = -34, .ratio = 10, .knee = 3, .attack = 4, .release = 90, .style = Style::Punch, .wetGain = 10, .mix = 35, .autoThreshold = true });
    add ("Mix Bus Vari-Mu", "Buses", "Old and round. Good on a finished band mix.",
         { .threshold = -20, .ratio = 3, .knee = 10, .attack = 25, .release = 300, .style = Style::VariMu, .autoThreshold = true, .more = hearAbove (80) });

    //==========================================================================
    // Jams: a whole recording at once
    add ("Jam Rough Mix Level", "Jams", "Brings quiet noodling and full blast closer together, for listening back.",
         { .threshold = -26, .ratio = 3, .knee = 12, .attack = 25, .release = 350, .style = Style::Versatile, .wetGain = 2, .autoThreshold = true, .more = hearAbove (90) });
    add ("Jam Hear The Details", "Jams", "Lifts everything quiet: talking, tuning, soft riffs. For finding ideas.",
         { .threshold = -18, .ratio = 4, .knee = 8, .range = 15, .attack = 15, .release = 250, .style = Style::Upward, .outputGain = -5, .autoThreshold = true });
    add ("Jam Loud Room", "Jams", "Holds cymbals and shouts in a one-room recording.",
         { .threshold = -20, .ratio = 4, .knee = 8, .attack = 5, .release = 180, .style = Style::Mastering, .wetGain = 1, .autoThreshold = true, .more = hearAbove (200) });
    add ("Jam Phone Recording", "Jams", "Fills out a thin recording in three bands. Lower Mix if it breathes.",
         { .threshold = -28, .ratio = 3, .knee = 10, .range = 12, .attack = 15, .release = 200, .style = Style::TTM, .mix = 50, .autoThreshold = true });

    //==========================================================================
    // Talk and comedy
    add ("Talk Between Songs", "Talk & Comedy", "Speech at one level, near or far from the mic.",
         { .threshold = -26, .ratio = 4, .knee = 8, .attack = 5, .release = 180, .style = Style::Vocal, .wetGain = 3, .autoThreshold = true, .more = hearAbove (120) });
    add ("Comedy Whisper To Shout", "Talk & Comedy", "Catches the shout and keeps the whisper audible.",
         { .threshold = -30, .ratio = 8, .knee = 10, .attack = 1, .release = 200, .lookahead = 3, .style = Style::Versatile, .wetGain = 6, .autoThreshold = true });
    add ("Podcast Voice", "Talk & Comedy", "Close, steady, easy to listen to for an hour.",
         { .threshold = -26, .ratio = 3, .knee = 10, .attack = 8, .release = 200, .style = Style::Opto, .wetGain = 3, .autoThreshold = true, .more = hearAbove (100) });
    add ("Two People One Mic", "Talk & Comedy", "Brings the quieter person up.",
         { .threshold = -24, .ratio = 3, .knee = 8, .range = 12, .attack = 20, .release = 300, .style = Style::Upward, .outputGain = -3, .autoThreshold = true });
    add ("Music Under Talk", "Talk & Comedy", "On the music. Set the sidechain to External and send it the voice.",
         { .threshold = -40, .ratio = 10, .knee = 6, .range = 12, .attack = 30, .release = 700, .hold = 300 });

    //==========================================================================
    // Mastering
    add ("Mastering One dB Glue", "Mastering", "Just enough. The reduction should barely move.",
         { .threshold = -14, .ratio = 1.5f, .knee = 12, .attack = 30, .release = 200, .style = Style::Bus, .autoThreshold = true, .more = hearAbove (80) });
    add ("Mastering Bass Stays Free", "Mastering", "The kick no longer pulls the whole mix down.",
         { .threshold = -18, .ratio = 2, .knee = 12, .attack = 25, .release = 250, .style = Style::Mastering, .wetGain = 1, .autoThreshold = true, .more = hearAbove (150) });
    add ("Mastering Steady Centre", "Mastering", "Works on voice, kick and bass; the sides keep their width.",
         { .threshold = -18, .ratio = 2, .knee = 10, .attack = 25, .release = 250, .style = Style::Mastering, .wetGain = 0.5f, .autoThreshold = true, .more = only (midOnly) });
    add ("Mastering Jam Release", "Mastering", "A live-sounding jam, denser and still alive. Follow it with the limiter.",
         { .threshold = -22, .ratio = 2, .knee = 12, .attack = 30, .release = 300, .style = Style::VariMu, .wetGain = 1, .autoThreshold = true, .more = hearAbove (100) + colour (tube, 2) });

    //==========================================================================
    // Creative
    add ("Pump On The Beat", "Creative", "Quarter notes in the tempo of the song.",
         { .threshold = -30, .ratio = 20, .knee = 0, .range = 18, .attack = 0.5f, .release = 80, .more = pulses (quarter, sawtooth, 50) });
    add ("Pump Fast Chops", "Creative", "Sixteenths, on and off. For pads and long guitar chords.",
         { .threshold = -30, .ratio = 100, .knee = 0, .range = 30, .attack = 0.5f, .release = 5, .more = pulses (sixteenth, square, 50) });
    add ("Swell Every Bar", "Creative", "Fades in over a whole bar, again and again.",
         { .threshold = -36, .ratio = 10, .knee = 6, .range = 24, .attack = 1, .release = 50, .more = pulses (whole, sawtooth, 50) });
    add ("Duck From MIDI Notes", "Creative", "Send it the MIDI of the kick or pad you play: every note ducks this track.",
         { .threshold = -36, .ratio = 20, .knee = 0, .range = 12, .attack = 0.5f, .release = 150, .more = { { ParamIDs::kMIDITrigger, 1 } } });
    add ("To The Max", "Creative", "Everything loud at once, in three bands. Mix brings it back to earth.",
         { .threshold = -30, .ratio = 6, .knee = 4, .range = 24, .attack = 5, .release = 80, .style = Style::TTM, .outputGain = -2, .autoThreshold = true });
    add ("Destroyed", "Creative", "Diode distortion and no mercy.",
         { .threshold = -40, .ratio = 50, .knee = 0, .attack = 0.05f, .release = 40, .wetGain = 10, .autoThreshold = true, .more = colour (diode, 18) });

    return presets;
}
