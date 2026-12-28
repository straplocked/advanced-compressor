# Presets

Advanced Compressor comes with 76 factory presets in 10 categories, and keeps your own next to them.
Click the preset name for the browser: search, categories, favourites, and a hint per preset
that says what to adjust first. `[` and `]` step through the list.

## Your own presets

Everything is in the menu of the save button, and most of it also on a right-click in the browser.

| To | Do this |
|---|---|
| Save | **Save as...**, type a name, pick or type a category |
| Keep a change | **Save "name"**. Saving under a name you already used replaces that preset |
| Rename, delete | right-click the preset in the browser. A deleted preset goes to the trash |
| Share one | right-click, **Export "name"...**. **Export the current settings...** needs no saving first |
| Share or back up all | **Export all my presets...** puts them in one file |
| Import | drag files or folders onto the plugin window, or **Import presets...** |

Importing and exporting never change the sound that is playing. An imported preset never
overwrites one of yours: if the name is taken by a different sound it gets a number, and if
you already have the same sound it is skipped.

The same menu copies all settings to the clipboard, pastes them into another instance, and
makes them the start settings of new instances.

### Files

| Platform | Folder |
|---|---|
| macOS | `~/Library/Application Support/Advanced Compressor/User Presets/` |
| Windows | `%APPDATA%/Advanced Compressor/User Presets/` |
| Linux | `~/.config/Advanced Compressor/User Presets/` |

Each preset is one XML file in the format of the plugin's state. Exported files are JSON and
hold one or many presets with their names and categories. Both can be imported, and so can
older files.

## What a preset changes

A preset sets everything about the sound; what it does not name goes back to its default.
It leaves the settings of the instance alone: bypass, delta, listening modes, external
sidechain, oversampling, maximum lookahead, analyzer, meters and compact mode. Right-click
**Auto Thr** to keep that switch as well.


## Factory presets

### Vocals (11)

| Preset | What it is for |
|---|---|
| Vocal Smooth | Lead vocal, gently. Lower the threshold until the loud words lose 3 to 6 dB. |
| Vocal Aggressive | Up front and urgent, for rock and rap. |
| Vocal Parallel | A squashed copy under the natural voice. Mix sets how much. |
| Vocal De-Esser | A fast catch for sharp consonants. "Vocal De-Ess Only S" listens to the S sounds alone. |
| Vocal Lead Even | Every word at the same distance, without a squeeze you can hear. |
| Vocal In Your Face | Dense and close, for a loud mix. Lower the threshold for more. |
| Vocal Rap Tight | Quick and firm, keeps fast syllables level. |
| Vocal Backing Stack | Pins harmonies behind the lead. |
| Vocal Quiet Singer Up | Lifts soft words instead of pushing loud ones down. |
| Vocal De-Ess Only S | Listens above 5 kHz only. Lower the threshold until the S sounds sit back. |
| Vocal Live PA | Safe on stage: mild, with little gain added, so it does not invite feedback. |

### Drums (13)

| Preset | What it is for |
|---|---|
| Drum Snap | Tightens each hit and keeps the crack. |
| Drum Smash | Heavy and short. Good on snare and toms. |
| Drum Room Crush | For room mics or a reverb return: long and pumping. |
| Kick Tighten | Shorter, more even kick. |
| E-Drums Punch | The stereo output of an electronic kit: lets the stick through, then grips. |
| E-Drums Glue | Makes separate samples sound like one kit. |
| E-Drums Loud Room | Crushes a copy and blends it in, like room mics. Mix sets the size. |
| Kick Thump | Slow attack for a harder front, quick release for a short tail. |
| Snare Crack | Brings the stick forward. |
| Snare Fat | Catches the stick and pulls up the shell. |
| Toms Big | Longer, rounder toms. |
| Cymbals Hold Back | Softens crashes with a short look ahead. |
| Percussion Level | Keeps shakers and congas steady behind the kit. |

### Buses (8)

| Preset | What it is for |
|---|---|
| Bus Glue | Holds a group together. 2 to 3 dB of reduction is plenty. |
| Mix Bus Gentle | On the whole mix from the start. 1 to 2 dB. |
| Drum Bus Punch | All drums together: more hit, less tail. |
| Guitar Bus | Evens out several guitars. |
| Vocal Bus Together | All voices as one. 2 to 4 dB of reduction. |
| Synth Bus Three Synths | Keeps several synths from piling up. |
| Drum Bus Parallel | Full drums plus a crushed copy underneath. |
| Mix Bus Vari-Mu | Old and round. Good on a finished band mix. |

### Mastering (7)

| Preset | What it is for |
|---|---|
| Mastering Transparent | Low ratio, wide knee. You should hardly hear it work. |
| Mastering Warm | Vintage style with a slow release. |
| Mastering Loud | Denser before the limiter. |
| Mastering One dB Glue | Just enough. The reduction should barely move. |
| Mastering Bass Stays Free | The kick no longer pulls the whole mix down. |
| Mastering Steady Centre | Works on voice, kick and bass; the sides keep their width. |
| Mastering Jam Release | A live-sounding jam, denser and still alive. Follow it with the limiter. |

### Creative (10)

| Preset | What it is for |
|---|---|
| Pumping EDM | The whole track breathes with the kick. |
| Sidechain Duck | Set the sidechain to External and send it the kick or the voice that should win. |
| NY Compression | Crushed copy under the dry sound. Raise Mix for more. |
| Opto Leveler | Slow and round, for vocals and bass. |
| Pump On The Beat | Quarter notes in the tempo of the song. |
| Pump Fast Chops | Sixteenths, on and off. For pads and long guitar chords. |
| Swell Every Bar | Fades in over a whole bar, again and again. |
| Duck From MIDI Notes | Send it the MIDI of the kick or pad you play: every note ducks this track. |
| To The Max | Everything loud at once, in three bands. Mix brings it back to earth. |
| Destroyed | Diode distortion and no mercy. |

### Guitars (6)

| Preset | What it is for |
|---|---|
| Acoustic Strum | Calms hard strums and keeps the sparkle. |
| Acoustic Fingerpicking | Brings up the quiet notes between the thumb hits. |
| Guitar Funk Squash | Short, popping chords. |
| Guitar Solo Sustain | Notes ring longer and stay in front. |
| Guitar Crunch Tighten | Evens rhythm parts that jump between clean and distorted. |
| Guitar Ducks For Vocals | Set the sidechain to External and send it the vocal: 3 dB down while someone sings. |

### Bass (5)

| Preset | What it is for |
|---|---|
| Bass Even | Every note the same size. |
| Bass Pick Grip | Holds the string noise and leaves the pick. |
| Bass Slap Control | Stops the pops from jumping out. |
| Bass Growl | Tube colour with a firm hand on it. |
| Bass Ducks For Kick | Set the sidechain to External and send it the kick. |

### Keys & Synths (7)

| Preset | What it is for |
|---|---|
| Synth Pad Smooth | A calm bed, however many notes are held. |
| Synth Lead Hold | Keeps a filter sweep from running away. |
| Synth Pluck Snap | More click at the front of short notes. |
| Synth Bass Solid | Flat and strong, with a bit of edge. |
| Synth Pad Pumps In Time | Dips on every beat of the song, without a kick. Range sets the depth. |
| Synth Sides Only | Evens out the width of a big stereo patch and leaves the centre alone. |
| Piano Natural | Brings soft and loud playing closer together. |

### Jams (4)

| Preset | What it is for |
|---|---|
| Jam Rough Mix Level | Brings quiet noodling and full blast closer together, for listening back. |
| Jam Hear The Details | Lifts everything quiet: talking, tuning, soft riffs. For finding ideas. |
| Jam Loud Room | Holds cymbals and shouts in a one-room recording. |
| Jam Phone Recording | Fills out a thin recording in three bands. Lower Mix if it breathes. |

### Talk & Comedy (5)

| Preset | What it is for |
|---|---|
| Talk Between Songs | Speech at one level, near or far from the mic. |
| Comedy Whisper To Shout | Catches the shout and keeps the whisper audible. |
| Podcast Voice | Close, steady, easy to listen to for an hour. |
| Two People One Mic | Brings the quieter person up. |
| Music Under Talk | On the music. Set the sidechain to External and send it the voice. |

## Switching presets by MIDI

Choose *Load presets by MIDI program change* in the preset menu. The preset browser then shows a number next to each preset that has one, and a MIDI program
change loads it. In Live, that is **Pgm** in a MIDI clip.

![Program numbers in the preset browser](images/preset-programs.png)

- Without your own list, programs 1 to 128 are the first 128 presets, factory presets first.
- To choose what is where, save presets in a category called `Programs`. Program 1 is then the
  first of them by name, so names such as `1 Intro` and `2 Verse` fix the order.
- The change comes a few milliseconds after the message, not on the exact sample, and it is one
  undo step. Bank select is not used.
- It works in VST3 and CLAP. Hosts do not send MIDI to the AU version, because it is registered as
  a plain audio effect. In VST3 the program is a parameter, so sending the same program twice in a
  row does nothing the second time.

## Adding a factory preset

Add it to `source/presets/FactoryPresets.cpp` with a name, a category and a hint, and only the
settings that differ from the defaults:

```cpp
add ("Kick Tighten", "Drums", "Shorter, more even kick.",
     { .threshold = -16, .ratio = 3, .attack = 5, .release = 60 });
```

MIDI program changes pick a preset by its position, so add new ones at the end.

The tests load every factory preset, check that its values are in range and that it survives
saving and loading, and measure how much louder or quieter it makes a signal.
`PFS_LIST_PRESETS=1` prints those level changes.

## Code

`PresetManager` derives from `pfs::PresetLibrary` in `libs/pfs-core`, which does the files,
lists, import and export for all plugins. The plugin only says which parameters belong to the
instance (`isGlobal`) and how old states are upgraded. The menu is `pfs::PresetActions`, the
browser `pfs::PresetBrowserPanel`.
