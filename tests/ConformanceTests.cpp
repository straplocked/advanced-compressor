/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Runs the shared conformance tests (pfs-core/test) on this plugin.
 */

#define PFS_TEST_IMPLEMENTATION 1
#include <pfs_test/pfs_test.h>
#include <pfs_test/Presets.h>
#include <pfs_test/TrackLink.h>
#include <pfs_test/Window.h>
#include <pfs_test/AllPlugins.h>
#include "PluginProcessor.h"
#include "parameters/ParameterIDs.h"

namespace
{
    using juce::AudioProcessor;
    using pfs::test::setParam;

    pfs::test::Config makeConfig()
    {
        pfs::test::Config c;
        c.category = "AdvancedCompressor";
        c.create = [] { return std::make_unique<AdvancedCompressorProcessor>(); };

        // Ratio 1:1 never changes the gain.
        auto neutral = [] (float lookaheadMs, int oversampling)
        {
            return [=] (AudioProcessor& p)
            {
                setParam (p, ParamIDs::kRatio, 1.0f);
                setParam (p, ParamIDs::kLookahead, lookaheadMs);
                setParam (p, ParamIDs::kOversample, (float) oversampling);
            };
        };
        c.neutral = { { "no latency", neutral (0.0f, 0) },
                      { "lookahead 5 ms", neutral (5.0f, 0) },
                      { "oversampling 4x", neutral (0.0f, 2) },
                      { "lookahead 5 ms + 32x", neutral (5.0f, 5) },
                      { "lookahead 1 ms of a fixed 10 ms", [=] (AudioProcessor& p)
                      {
                          neutral (1.0f, 0) (p);
                          setParam (p, ParamIDs::kLookaheadMax, 5.0f);
                      } } };

        auto working = [] (int style, float mix)
        {
            return [=] (AudioProcessor& p)
            {
                setParam (p, ParamIDs::kThreshold, -30.0f);
                setParam (p, ParamIDs::kRatio, 6.0f);
                setParam (p, ParamIDs::kCompStyle, (float) style);
                setParam (p, ParamIDs::kMix, mix);
            };
        };
        c.busy = { { "clean", working (0, 100.0f) },
                   { "classic (feedback), mix 50%", working (1, 50.0f) },
                   { "bus, true ratio", [=] (AudioProcessor& p)
                   {
                       working (5, 100.0f) (p);
                       setParam (p, ParamIDs::kTrueRatio, 1.0f);
                   } },
                   { "opto", working (2, 100.0f) },
                   { "TTM", working (13, 100.0f) },
                   { "tube + sidechain EQ + 4x", [=] (AudioProcessor& p)
                   {
                       working (0, 100.0f) (p);
                       setParam (p, ParamIDs::kCharMode, 1.0f);
                       setParam (p, ParamIDs::kCharDrive, 12.0f);
                       setParam (p, ParamIDs::kSCLCOn, 1.0f);
                       setParam (p, ParamIDs::kOversample, 2.0f);
                       setParam (p, ParamIDs::kLookahead, 2.0f);
                   } },
                   { "auto threshold + dry gain + wet pan + character first", [=] (AudioProcessor& p)
                   {
                       working (0, 100.0f) (p);
                       setParam (p, ParamIDs::kAutoThresh, 1.0f);
                       setParam (p, ParamIDs::kDryGain, -12.0f);
                       setParam (p, ParamIDs::kWetPan, 0.4f);
                       setParam (p, ParamIDs::kCharMode, 2.0f);
                       setParam (p, ParamIDs::kCharDrive, 9.0f);
                       setParam (p, ParamIDs::kCharRoute, 1.0f);
                   } },
                   { "TTM, M>S, every sidechain band, fixed lookahead, 2x", [=] (AudioProcessor& p)
                   {
                       working (13, 70.0f) (p);
                       setParam (p, ParamIDs::kStereoMode, 3.0f);
                       setParam (p, ParamIDs::kMSAmount, 60.0f);
                       setParam (p, ParamIDs::kOversample, 1.0f);
                       setParam (p, ParamIDs::kLookaheadMax, 4.0f);
                       int shape = 5;                      // notch, band pass, tilt, all pass, brickwalls
                       for (const auto& band : ParamIDs::kSidechainBands)
                       {
                           setParam (p, band.on, 1.0f);
                           setParam (p, band.gain, 4.0f);
                           setParam (p, band.shape, (float) shape);
                           setParam (p, band.channel, (float) (shape % 5));
                           ++shape;
                       }
                   } } };

        c.sweepBase = working (0, 100.0f);
        // Attack jumps to its 5 microsecond minimum here: gain reduction then
        // lands within a sample, as asked. The rest are switches that change
        // what you hear at once, like in Pro-C.
        c.mayClick = { ParamIDs::kAttack, ParamIDs::kCompStyle, ParamIDs::kDelta, ParamIDs::kSCAudition, ParamIDs::kSCExternal,
                       ParamIDs::kMIDITrigger, ParamIDs::kHostSync, ParamIDs::kSyncDiv, ParamIDs::kSyncShape,
                       ParamIDs::kCharMode, ParamIDs::kStereoMode, ParamIDs::kAutoGain, ParamIDs::kAutoThresh,
                       ParamIDs::kTrigAudition, ParamIDs::kWetPanMode, ParamIDs::kCharRoute };
        for (const auto& band : ParamIDs::kSidechainBands)
            for (auto* id : { band.on, band.slope, band.shape, band.channel })
                c.mayClick.add (id);
        pfs::test::addFactoryPresets<AdvancedCompressorProcessor> (c);
        return c;
    }
}

static pfs::test::ConformanceTests conformanceTests (makeConfig());
static pfs::test::TrackLinkTests<AdvancedCompressorProcessor> trackLinkTests ("AdvancedCompressor");
static pfs::test::PresetTests<AdvancedCompressorProcessor> presetTests ("AdvancedCompressor", "ratio");
static pfs::test::WindowTests<AdvancedCompressorProcessor> windowTests ("AdvancedCompressor");
static pfs::test::AllPluginsTests<AdvancedCompressorProcessor> allPluginsTests ("AdvancedCompressor");
