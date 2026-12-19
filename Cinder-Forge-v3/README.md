# Cinder Forge

A VST3 instrument for FL Studio (and any VST3 host) with two halves:

**Forge** opens first: a sound maker with two oscillators (sine, triangle, saw, square, noise), sub, noise, FM, wavefolder,
drive, unison, multimode filter, two ADSRs with live shape previews, LFO, ping-pong echo and reverb. The **Furnace**
shows your sound as spectrum bars with an afterglow oscilloscope (click it to switch views) and the header ingot and
heat gauge glow with the level. The default patch, **Raw iron**, is a plain sine wave. Your five exported patches
(Bass, Beep, Boiling sound, Heavy lead, Tube bass) are built in under Presets.

**Slide notes (FL Studio):** pitch bend is supported per channel, with a **Bend range** knob (default 2 semitones). In FL,
open the plugin's wrapper settings and set the pitch bend **Range** to the same number, then slides land on pitch.
**Glide** adds portamento that slides from the note you are still holding, which also suits overlapping slide notes.

**Match** recreates an instrument from a sample. Load a recording of one note, press *Match it*, and it first sweeps
tuning offsets until the harmonics line up exactly (the correction goes into Forge's Tune knob; the fine knobs stay at 0),
then tries thousands of Forge patches and keeps whichever gets closest. Use the Hear buttons to compare the original and the
recreation. It works best on single, clean notes.

**Auto slide:** when a note starts while another is still held (how FL slide notes overlap in the piano roll), the same
voice glides to the new pitch instead of retriggering. Chords are untouched.

**Mold** turns audio into MIDI. Load a wav / mp3 / ogg / flac, set the BPM, key and master pitch, pick the sound it
should be rebuilt with (the Forge synth, or any VST3 instrument you load), and press *Cast MIDI*. It detects notes and
chords, snaps starts and lengths to your grid, re-renders the result through your sound and compares it with the
original to fix velocities and drop ghost notes. Press Play to hear both together, then drag the .mid into FL.

## Install (Windows, no compiler or big downloads)
1. In a GitHub repo, upload the files from this zip at the top level (CMakeLists.txt must be in the main folder). Then create `.github/workflows/build.yml` using the separate build.yml file.
2. Open the **Actions** tab, click "Build Cinder Forge", wait for the green tick (about 10 minutes, runs in the cloud).
3. Download **Cinder-Forge-VST3**, unzip it, and drag `Cinder Forge.vst3` into `C:\Program Files\Common Files\VST3\`.
4. In FL Studio: Options > Manage plugins > Find plugins, then add **Cinder Forge**.

## Build locally
Needs CMake 3.22+ and a C++17 compiler (Visual Studio 2022 on Windows).
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
Output: `build/CinderForge_artefacts/Release/VST3/`. Add `-DCINDER_STANDALONE=ON` for a standalone test app,
`-DCINDER_TESTS=ON` for the analyzer test (synthesises a tune and prints what Mold recovers).

## Honest limits
Mold is strongest on clean, tonal material: leads, basses, plucks, keys, chords, arps. Dense full mixes, drums and heavily
reverbed audio will give rough results, and very low notes (below about E1) are the hardest to separate. Cleaner stems give
better MIDI. Pitch accuracy is semitone-exact on the synthetic tests; timing depends on the audio having clear attacks.
Hosting another plugin inside this one works through VST3 only.

## License note
Built on JUCE 8, which is AGPLv3 or commercial. Free distribution with source is fine; selling closed-source
needs a JUCE license.
