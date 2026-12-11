# Tuneforge: pitch correction for Mac (Audio Unit + VST3)

Works in Logic Pro, GarageBand, Ableton Live, FL Studio, Reaper, Studio One and more.
Runs natively on Apple Silicon and Intel Macs (macOS 11+).

## Get it onto your Mac (pick one)

### Option A: let GitHub build it for you (no developer tools needed)
1. Make a free account at github.com and click **New repository** (public builds are free).
2. On the new repo page click **uploading an existing file**. In Finder, open the Tuneforge
   folder and press **Command-Shift-Period** so the hidden `.github` folder shows. Select
   everything in the folder, including `.github`, and drag it onto the page. Click **Commit**.
3. Open the **Actions** tab. A "Build Mac plugin" run starts automatically (~10 minutes).
4. When it shows a green check, click the run and download **Tuneforge-mac** at the bottom.
5. Unzip it, then unzip **Tuneforge-mac.zip** inside, and double-click **Install Tuneforge.command**.

### Option B: build it on your Mac
Double-click **Build and Install (Mac).command**. It walks you through installing Apple's free
Command Line Tools and CMake if needed, then builds and installs.

**If macOS blocks a .command file:** open Terminal, type `bash ` (with a space), drag the file
into the Terminal window, and press Return.

## Using it
In Logic: on a vocal track, click an Audio FX slot and choose Audio Units > Tuneforge.

| Control | What it does |
|---|---|
| Key / Scale | Notes the voice snaps to. |
| Key Detector | Play or sing the vocal. After ~6 seconds it names the key; click **Use key**. |
| Retune | 0 ms = hard robotic effect. 20-60 ms = natural. 100+ ms = gentle. |
| Amount | How much correction to apply (100% = all the way to the note). |
| Flex Tune | Only fixes notes that are already close, so slides and bends stay expressive. |
| Humanize | Long notes get softer correction, subtle natural drift, and varied vibrato. |
| Vibrato / Vib Rate | Adds vibrato that fades in on held notes. Works even with hard tune. |
| Formant | Voice character without changing pitch: minus = deeper/bigger, plus = brighter/younger. |
| Transpose | Shifts pitch in semitones while keeping the voice natural (formants preserved). |
| MIDI sets notes | Target notes come from MIDI (in Logic, pick the MIDI source from the side-chain menu at the top of the plug-in window). |

Starting points:
- Hard "T-Pain" tune: Retune 0, Humanize 0, Flex 0.
- Natural pop vocal: Retune 30-50, Humanize 40, Flex 30.
- Hard tune that still breathes: Retune 0, Vibrato 20-30 ct, Humanize 50.

Latency is ~38 ms. Your DAW compensates automatically on playback, so it's best on recorded
vocals rather than live monitoring.

## Code layout
`Source/DSP` holds the audio engine in plain C++ (YIN pitch detection, TD-PSOLA shifting
with formant control, key detection). `Source/PluginProcessor` and `Source/PluginEditor`
are the JUCE plug-in wrapper and UI.
