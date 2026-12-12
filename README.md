# Vocal Realm

**Automatic vocal delays, stutters and reverse reverb swells.** VST3 and AU for Mac (Apple Silicon and Intel). By Chasey Ent.

## Install

1. Double-click **Install Vocal Realm.command**. If macOS blocks it the first time, right-click it, choose **Open**, then **Open** again.
2. Restart your DAW. Vocal Realm shows up under **Chasey Ent** (VST3 and Audio Unit).

## How to use it (about a minute per song)

1. Put **Vocal Realm last** on your vocal track.
2. **Press play and let the song run once.** The plugin listens. Press stop when the vocal is done.
3. It finds every word. **Nothing is added to your vocal yet: you're in control.**
4. Highlight a word or section and press **+ DELAY / + STUTTER / + REVERB** (or D / S / R). Play it back and you'll hear exactly what you placed.

Want suggestions? Set **Auto effects** (bottom left) to **Light**, **Normal** or **Busy** and Vocal Realm will also place effects on line endings for you. Anything you add or change yourself is never replaced or removed by the suggestions, and **Manual** removes the suggestions you haven't touched.

You can also **drag a vocal file** (WAV, AIFF, FLAC, MP3) onto the window instead of playing the song.

### Play any part from inside the plugin
* **Click or drag in the ruler** (the bar numbers along the top of the timeline) to choose where playback starts.
* Press the **play button** or **Space** to hear your vocal with its effects from there. Press again to stop.
* Turn on **LOOP** to loop the highlighted section while you tweak it.
* While Ableton is playing, Vocal Realm follows Ableton instead. (Plugins can't move Ableton's own playhead, so the preview plays your vocal and effects without the beat.)

### No starting over
After the first play-through, playing **any part of the song Vocal Realm hasn't heard yet** just adds it when you stop. Your sections stay exactly where they are. Hit **CAPTURE** only if you re-recorded the vocal and want it to listen to everything again.

### Automate it like any plugin
These follow Ableton automation in real time, anywhere in the song: **Delay / Stutter / Reverb Mix**, **Tone**, **Delay Width**, **Ducking**, **Vocal**, **FX** level, **FX Solo** and each effect's **On** switch. In Ableton, click **Configure** on the device (or pick the parameter in the track's automation lane) and draw automation as usual.

Timing, feedback, style, reverb length and size and stutter rate and repeats are built from your vocal ahead of time, so set those **per section** with the gear on each section (that's word-by-word automation).

Drag exports use the current knob settings. To print your automation, freeze or bounce the track in Ableton.

### Highlight any section, word by word
Every word is detected and shown as a little bar under the effect lanes.

| Do this | What happens |
|---|---|
| **Drag across the vocal** | Highlights a section (snaps to words; hold Option to drag freely) |
| **Click a word** | Highlights just that word |
| **+ DELAY / + STUTTER / + REVERB** (or keys D / S / R) | Puts that effect on the highlighted section. Stack all three if you want |
| Click a section's tag | Turns it on or off |
| Drag a tag's left or right edge | Resizes the section |
| **Gear** (hover a tag) or right-click a tag | That section's own settings: on/off, effect type, level, timing / rate / mode, feedback / repeats / length, delete, drag just this section out as WAV |
| Option-click or Cmd-click a tag | Cycles Delay > Stutter > Reverb |
| Esc | Clears the highlight |
| Scroll / pinch, double-click the ruler | Zoom in and out |
| Cmd+Z / Cmd+Shift+Z | Undo / Redo |
| ALL ON / ALL OFF | Every section of that effect at once |

A small dot on a tag means that section has its own settings. Section settings set to **Main** follow the knobs in the panels below, so you can change every delay at once and still give one word its own timing.

**Auto effects** is **Manual** by default (you place everything). Light / Normal / Busy add suggestions on top of your own sections.

### Effects
* **Delays:** echoes on the last word of a line (or any section you pick). Timing (1/16 to 1/2 dotted), Style (Clean, Phone, Tape, Dark, Lo-Fi), Feedback, Tone, Width (up to ping-pong), Mix.
* **Stutters:** chops the word and repeats it locked to your song's grid. Rate, Position (after or before the word), Repeats, Tone, Mix.
* **Reverb:** reverse swell into the word, or a tail after it. Length, Size, Tone, Mix.
* **Ducking:** pushes the delays and reverbs down while you're rapping so the words stay clear.
* **FX Solo:** hear only the effects.

### Use your own delay and reverb plugins
1. Click **MY PLUGINS** and press **SCAN VST3** (and **SCAN AUDIOUNIT**). You only do this once.
2. In the Delays or Reverb section, click **ENGINE** and choose a plugin (H-Delay, EchoBoy, ValhallaRoom, ValhallaVintageVerb, and others).
3. Its own window opens. Tweak it like normal and Vocal Realm updates the effects within about a second.
4. **Set the plugin's mix to 100% wet.** Vocal Realm already plays your dry vocal.

Reverse swells work through your reverb plugin too. Your plugin and its settings are saved with the project.

### Take it off the track (save CPU)
Drag **DRAG DELAYS / STUTTERS / REVERBS / ALL FX** straight into your DAW's timeline. Every file starts at **bar 1**, so drop it at the very start of the song and it lines up. **DRAG VOCAL + FX** gives you the full printed vocal. Click a tile instead of dragging to see the file in Finder (saved in *Music > Vocal Realm > Exports*).

### Updates
Click **UPDATES** at the top of the plugin. If there's a new version, press **Install**: Vocal Realm downloads it and replaces itself (VST3 and AU) in a few seconds. Restart Ableton to use it. Your projects and settings stay as they are.

Vocal Realm also checks once a day on its own; when a new version is out, a green bar appears at the top with an **INSTALL** button.

### Good to know
* Settings, spots and your chosen plugins are saved in the project, with undo and redo.
* The captured vocal is kept in *Music > Vocal Realm > Sessions* so the project reopens instantly. Don't delete that folder for songs you're still working on.
* The tempo follows your DAW. Double-click the BPM box to type a different one, or type 0 to follow the DAW again.
* Changing **Sensitivity** or **Line gap** (or pressing **FIND WORDS**) finds the words again. Your own sections are kept.
* Re-record the vocal? Hit **CAPTURE** and play the song once more.

## Build it yourself
The `.github/workflows/build-mac.yml` workflow builds, tests and validates it automatically on GitHub (push the folder to a GitHub repo, then download **VocalRealm-Mac** from the Actions tab). On your own Mac: install Xcode Command Line Tools (`xcode-select --install`) and CMake (`brew install cmake`), then run `mac/build-on-this-mac.sh`.
