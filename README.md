# The Grand Marquee

A granular acoustic piano without a single sample. It plays as a piano first: five of them, each with its own strings, hammers, dampers and three
working pedals. Turn up **Dazzle** and the sound breaks into lights, short grains thrown to other moments, pitches and places, and a bulb on the
marquee flares for every one. By Umberfield Audio. VST3 and standalone for Windows, Mac and Linux, and AU for the Mac.
The standalone app plays from any MIDI keyboard, and the Windows one offers ASIO: both are under Options > Audio/MIDI Settings.

![The Grand Marquee](docs/GrandMarquee.png)

- **Dazzle** at 0 is the piano itself. **Lights**, **Size**, **Scatter**, **Wander**, **Spread**, **Snap** and **Linger** shape the grains.
- **Pattern** says how the lights go, **Notes** where they land, and **Timing** locks them to the song's tempo.
- **Blend** goes from the first piano to the second. Lights then come from both: gold from the first, red from the second.
- **Touch**, **Hammer**, **Knock**, **Strings**, **Age** and **Dampers** are the piano technician's knobs.
- **Transpose**, over the keys, moves what you play by up to an octave either way, a semitone a click. A double-click on the number goes back to 0.
  The song on the MIDI page plays as written, Record writes the notes you hear, and presets leave the setting alone.
- The sustain pedal works halfway too, the middle pedal holds only the notes that were down, and the left one softens.
- **Player Piano**: Play starts and stops the song. MIDI opens its paper roll, where you can open, edit and save a MIDI file, or drop one on the window.
- **Record**, in the paper roll, counts one bar and then writes down what you play, pedals too, on top of what is there and at the song's own tempo.
  **Tidy** puts it on the grid. A small rhythm box keeps you company, from a steady kick, snare and hi-hat to a rhumba, with a **Swing** control.
  The beat is for playing along and is not written into the MIDI file. The song is saved with your session.
- The **space bar** plays and stops the song, whatever page is showing. In a DAW with DAW Sync on it is left to the DAW.
- **DAW Sync**, on the MIDI page, plays the song with your DAW: at its tempo, in its place, starting and stopping with it, and round its loops. The song begins at
  the start of the project. With Sync on and the DAW running, Record goes straight in at the DAW's place. Sessions saved before this version open with it off.
- **Drag to DAW** carries the song onto a track as MIDI. DAW Sync goes off then, so that the track and the song don't play at once.
- **Score**, in the paper roll, shows the song as sheet music for two hands: any MIDI file, and whatever you record. The page follows the playing, a click
  on a note plays from there, and - and + make it smaller or larger. Scores open too (MusicXML: .musicxml, .xml and .mxl), shown as written and played with
  their repeats. A PDF or a photo of a score has to be turned into MusicXML by a score scanning program first.

## The pianos

| Name | What it is |
|---|---|
| Hamamatsu Grand | The bright studio grand that cuts through any band |
| Astoria Grand | The New York concert grand: singing, dark and powerful |
| Vienna Grand | Ninety-seven keys, deep and round, with the extra low notes |
| Scottsdale Grand | Strings that end on titanium: brilliant, and rings forever |
| Parlor Upright '27 | A tall old upright: tubby low end, warm middle, a little growl |

The strings were measured from free recordings of real pianos: how each partial is tuned, how strong it is and how fast it dies. The plugin holds
only those numbers and works out the sound from them. No recording is in it. None of the five is a measurement of the famous piano it nods to:

- Hamamatsu: a Yamaha C5, with its bass strings lengthened by formula towards a bigger grand.
- Astoria: a Steinway B, lengthened by formula towards a concert grand.
- Vienna: a Kawai grand, reshaped by ear and formula, with the keys below the 88 worked out.
- Scottsdale: the same Steinway B, reshaped towards what is written about pianos with titanium parts.
- Parlor Upright: a Knight upright, standing in until we can measure a real 1927 Chicago one.

## Credits

- Yamaha C5: measured from the [Salamander Grand Piano V3](https://github.com/sfzinstruments/SalamanderGrandPiano) by Alexander Holm,
  licensed [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Changed: analyzed into partials, no audio is used.
- Steinway B, Kawai and Knight: measured from the [Versilian Community Sample Library](https://github.com/sgossner/VCSL), CC0.
- Fonts: see `FONTS-LICENSE.txt`. Piano makers' names belong to their owners, who have nothing to do with this plugin.

`tools/measure.py` and `tools/pack.py` are how the numbers in `Source/dsp/Measured.h` were made.

## Building

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release --parallel 4
    ctest --test-dir build -C Release

Every push builds the installers on GitHub. Download them from the run under **Actions**: `GrandMarquee-Setup.exe`, `GrandMarquee-Mac.pkg`,
`GrandMarquee-Linux.tar.gz`. They are not signed, so Windows and macOS warn the first time.

## Bookends

The strip along the bottom puts the two amplifiers of Umberto's hand-built pedal around the whole plugin: a MOSFET booster with a
fixed 5k resistor and a Fetzer Valve JFET stage after the instrument, with a volume knob ahead of the JFET. It is off by default and then a plain wire, so songs
saved before it sound the same. **Volume** at 0 dB is as loud as without Bookends; higher is louder and warmer. Switched on, the
two stages add about one sample of delay (0.02 ms), which is not reported to the host. Factory presets leave the strip as it is.
