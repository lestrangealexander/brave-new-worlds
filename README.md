# Texture Lab

Sound Aquarium Recording. Drop in a chord and it hears the notes, then grows risers and sustained textures
from it: the clip itself reversed, frozen, smeared and scanned, with vintage Juno-style synths, tuned noise, harp,
wooden marimba drones and reverb around it, all in the chord's own harmony and tuning.

AU and VST3 for Mac (Apple Silicon and Intel, macOS 11 or later).

## Install

1. Quit your DAW and unzip the download. If you have **Brave New Worlds** (this plugin's old name), delete
   `Brave New Worlds.component` and `Brave New Worlds.vst3` from the two folders below: they share an ID, so only one
   can be installed. Sessions made with it open in Texture Lab, and its presets are copied over.
2. In Finder press Cmd-Shift-G and open `~/Library/Audio/Plug-Ins/Components`. Copy **Texture Lab.component** in.
3. Do the same with `~/Library/Audio/Plug-Ins/VST3` and **Texture Lab.vst3**.
4. The plugins aren't signed with an Apple developer certificate, so macOS will refuse them until you run this in
   Terminal (one line each):

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Texture Lab.component"
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Texture Lab.vst3"
   ```
5. Open your DAW. If it isn't listed (Sound Aquarium > Texture Lab), rescan plugins. MENU shows the version.

Put it on an audio track as an insert.

## Use

- **Get a chord in.** Drop an audio file on the panel, click the box to choose one, or press CAPTURE, play the track,
  and press again. Up to 8 seconds is used. The wheel shows the notes it heard; click a note to add or remove it.
- **RISER or TEXTURE.** Eighteen sounds each, on three pages. They appear by themselves once there's a chord.
- **SCAN** is a page of six that play your clip itself, each a different way: GRAINS (a cloud of tiny pieces), SYNC (the
  clip as a wavetable with oscillator sync), GLASS (the clip bending its own phase, soft FM), VOCODE (its changing tone
  spoken by Juno saws), STRINGS (it sets off strings tuned to the chord), SKIP (short loops drifting in and out of
  step). REGENERATE changes where, how fast and which way each one reads the clip.
- **Add moves.** Drop up to six more chords and the sound moves through all of them. Drag the dividers to change how
  long each lasts. Dropping on a chord replaces it. To take one out, use the cross that appears over it, or REMOVE.
- **BARS** is the finished length, at the host's tempo, so a one-beat chord can become 2 bars. **END** is CUT or RING OUT
  for risers, LOOP or FADE OUT for textures.
- **Listen.** Play on a card. It loops until you press stop, and it is only the card: your clip isn't mixed in.
- **Effects.** The knobs on the right work live on whatever is playing, for every card. At zero they do nothing at all.
- **Stack.** The layers button joins cards so they play and save as one. Drag up or down on a stacked waveform to set
  its level.
- **REGENERATE** makes new takes of the six showing, except any you've locked. INTENSITY / DENSITY reshapes the takes you
  have.
- **DRAG** onto the timeline, or click it to save, with the effects as they stand. Files are 24-bit WAVs in `Music/Sound Aquarium/Texture Lab`
  (change it in MENU).

| Knob | What it does |
|---|---|
| INTENSITY / DENSITY | how far a riser climbs, how thick a texture is (re-makes the cards) |
| OUTPUT | level |
| DRIVE | warm saturation, level matched |
| FILTER | left darkens (low-pass), right thins out (high-pass), off in the middle |
| PHASER | slow stereo phaser |
| CHORUS | Juno chorus: I at halfway, on to the faster II |
| REVERB | louder and longer as you turn |
| DELAY | side-to-side echoes, each a little darker; more and longer as you turn |
| TIME | the gap between echoes, in time with your session: 1/16 to 1/2, dotted (D) and triplet (T) |

The signal runs drive, filter, phaser, chorus, delay, reverb. With CUT a saved riser stops dead on the bar; with RING OUT
the echoes and reverb carry on after it. LOOP textures still join up with effects on. AG matches the cards' loudness to
your clip.
Double-click a knob to type a value; Option-click resets it.

Everything, including the chords, is saved in your session. Presets (MENU and SAVE) hold the knobs only.

## How it works

- **Hearing:** spectral peaks, tuning in cents, then the whole spectrum explained at once as a sum of harmonic series, so
  an overtone is only called a note if the lower notes can't account for it.
- **Synth:** a Juno-60 voice: one oscillator with saw, pulse and sub, a four-pole OTA filter that saturates, and the
  BBD chorus at the original rates. Oscillators, filter and every saturating stage run at 8x.
- **Effects** run live on the card and again offline when it's saved, from the same code. DRIVE runs at 8x; the rest is
  linear, so there is nothing to alias.
- **Rendering** is offline on background threads, at your session's sample rate. The track itself passes through
  untouched, with no latency.

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBNW_BUILD_TOOLS=ON
cmake --build build
```

`Tests/Snapshot.cpp` works the faceplate and saves pictures of it, `Tests/Stress.cpp` changes everything at random while
audio runs, `Tests/engine_checks.cpp` and
`Tests/fx_checks.cpp` measure aliasing, clicks, pitch and level, and `Tools/bnw_render.cpp` renders any sound
from the command line. Made with [JUCE](https://juce.com). DM Sans is under the SIL Open Font License (`Resources`).
