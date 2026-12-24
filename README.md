# Brave New Worlds

Sound Aquarium Recording. Drop in a chord and it hears the notes, then grows risers and sustained textures
from it: the clip itself reversed, frozen, smeared and scanned, with vintage Juno-style synths, tuned noise, harp,
wooden marimba drones and reverb around it, all in the chord's own harmony and tuning.

AU and VST3 for Mac (Apple Silicon and Intel, macOS 11 or later).

## Install

1. Quit your DAW and unzip the download.
2. In Finder press Cmd-Shift-G and open `~/Library/Audio/Plug-Ins/Components`. Copy **Brave New Worlds.component** in.
3. Do the same with `~/Library/Audio/Plug-Ins/VST3` and **Brave New Worlds.vst3**.
4. The plugins aren't signed with an Apple developer certificate, so macOS will refuse them until you run this in
   Terminal (one line each):

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Brave New Worlds.component"
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Brave New Worlds.vst3"
   ```
5. Open your DAW. If it isn't listed (Sound Aquarium > Brave New Worlds), rescan plugins. MENU shows the version.

Put it on an audio track as an insert.

## Use

- **Get a chord in.** Drop an audio file on the panel, click the box to choose one, or press CAPTURE, play the track,
  and press again. Up to 8 seconds is used. The wheel shows the notes it heard; click a note to add or remove it.
- **RISER or TEXTURE.** Twelve sounds each, on two pages. They appear by themselves once there's a chord.
- **Add moves.** Drop up to six more chords. A riser travels through them and lands on the last; a texture moves
  through all of them. Drag the dividers to change how long each lasts. Dropping on a chord replaces it.
- **BARS** is the finished length, at the host's tempo, so a one-beat chord can become 2 bars. **END** is CUT or RING OUT
  for risers, LOOP or FADE OUT for textures.
- **Listen.** Play on a card. MIX sets how much of your own clip you hear against it while auditioning (for a riser,
  that is the chord it lands on). MIX never changes the saved file.
- **Stack.** The layers button joins cards so they play and save as one. Drag up or down on a stacked waveform to set
  its level.
- **REGENERATE** makes new takes of the six showing, except any you've locked. The knobs reshape the takes you have.
- **DRAG** onto the timeline, or click it to save. Files are 24-bit WAVs in `Music/Sound Aquarium/Brave New Worlds`
  (change it in MENU).

INTENSITY / DENSITY: how far a riser climbs, how thick a texture is. CLIP, SYNTH, NOISE: the balance of ingredients.
SPACE: reverb. MOTION: chorus, phaser and drift. TONE: dark to bright. AG matches the result to your clip's loudness.
Double-click a knob to type a value; Option-click resets it.

Everything, including the chords, is saved in your session. Presets (MENU and SAVE) hold the knobs only.

## How it works

- **Hearing:** spectral peaks, tuning in cents, then the whole spectrum explained at once as a sum of harmonic series, so
  an overtone is only called a note if the lower notes can't account for it.
- **Synth:** a Juno-60 voice: one oscillator with saw, pulse and sub, a four-pole OTA filter that saturates, and the
  BBD chorus at the original rates. Oscillators, filter and every saturating stage run at 8x.
- **Rendering** is offline on background threads, at your session's sample rate. The track itself passes through
  untouched, with no latency.

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBNW_BUILD_TOOLS=ON
cmake --build build
```

`Tests/Snapshot.cpp` works the faceplate and saves pictures of it, `Tests/Stress.cpp` changes everything at random while
audio runs, `Tests/engine_checks.cpp` measures aliasing, clicks, pitch and level, and `Tools/bnw_render.cpp` renders any sound
from the command line. Made with [JUCE](https://juce.com). DM Sans is under the SIL Open Font License (`Resources`).
