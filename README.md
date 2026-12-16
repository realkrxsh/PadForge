# PadForge - gamepad drum pads, chords and effects inside FL Studio

A VST3 instrument. Load it on a channel in FL Studio, plug in an Xbox controller,
and the controller plays the plugin directly (no loopMIDI, no scripts). It has its own
sampler and chord synth, so you can map your own sounds to every button.

## 1. Get the plugin (no coding needed)
1. Make a free account at github.com and create a new empty repository.
2. Upload everything in this folder (including the hidden `.github` folder) to it.
   If `.github` does not upload, click **Add file > Create new file**, type
   `.github/workflows/build.yml` as the name, and paste the contents of that file.
3. Open the **Actions** tab. The "Build PadForge (Windows)" run starts by itself
   (or press **Run workflow**). It takes about 5-10 minutes.
4. Open the finished run, download **PadForge-Windows** under Artifacts, and unzip it.

## 2. Install
Copy the `PadForge.vst3` folder to `C:\Program Files\Common Files\VST3\`.
In FL Studio: **Options > Manage plugins > Find installed plugins** (or "Start scan").
Then add PadForge from the plugin database as an instrument.
(`PadForge.exe` in the Standalone folder runs it outside FL, handy for testing sound.)

## 3. Play
- Plug in the controller BEFORE you open FL. Status shows at the top left of the plugin.
- Nothing held: drums. Hold **LT**, **RT** or **LT+RT**: the same 10 buttons play chords.
- Start / Back: chord octave up / down.
- Left stick: filter (left-right) and resonance (up). Right stick: reverb (right) and pitch bend (up-down).
- Edit tabs choose which layer you are editing. For every pad choose:
  Off / Sample / Chord - synth / Chord - sample.
  Drop any .wav/.mp3/.flac onto a pad, or click the sample button to pick one.
  "Chord - sample" plays your sample pitched into a chord (60 = C5 plays it unshifted).
- Click a pad's title strip to test it with the mouse.

## 4. Recording
- **REC MIDI**: records which pads you hit and when. Press again to stop. A .mid file is saved
  to `Documents\PadForge\Recordings`. Drag the tile into FL's piano roll or playlist
  (or use Open folder and drag it in from Explorer). On a PadForge channel it plays the same sounds back.
  Notes: 36-45 BASE, 48-57 LT, 60-69 RT, 72-81 LT+RT.
- **REC AUDIO**: records the plugin's sound to a 24-bit .wav, drag it into FL the same way.
- **MIDI out** (off by default): sends each pad as a MIDI note out of the plugin. Only turn on if you route it
  to another channel; if it feeds back into PadForge itself, sounds will double.
- You can also record the plugin audio the normal FL way (arm a mixer track).

## Developers
Needs CMake 3.22+ and a C++17 compiler. `cmake -B build && cmake --build build --config Release`.
Engine test: `cmake -B build -DPADFORGE_BUILD_TESTS=ON && cmake --build build --target PadTest && ./build/PadTest_artefacts/*/PadTest`.
Built on JUCE (fetched automatically), used under its free license. If you ever sell the plugin you need a JUCE license.
