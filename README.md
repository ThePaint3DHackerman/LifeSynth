# LifeSynth (Conway's Game of Life VST3)

A JUCE 8.0.8 VST3 & Standalone cellular-automaton synthesizer for FL Studio built around Conway's Game of Life (`neighbour` + `updateGrid` in `Source/LifeGrid.h`).

## Features
- **16×12 Interactive Game of Life Sequencer**: Click or drag to paint/erase cells live. Left-to-right playhead syncs to FL Studio's BPM & transport (`1/4`, `1/8`, `1/16`, `1/32`).
- **Organic Evolution**: Automatically runs `updateGrid` every step, every 4 steps, every bar, every 2 bars, or manually via the **Step** button, with optional **Auto-Reseed** on extinction.
- **12-Voice Polyphonic Synth**: Scale-quantized pitch rows (Minor/Major Pentatonic, Natural Minor, Major, Dorian, Phrygian, Chromatic), 4 waveforms (`Saw`, `Square`, `Triangle`, `Sine`), stereo detune, Attack/Decay envelope, and a 2-pole low-pass filter modulated by live cell `population`.
- **FL Studio Ready**: Piano Roll MIDI transpose + optional `MIDI Gate`, native right-click VST3 parameter automation, project state persistence (saves your painted grid), and Dark/Light theme toggle.

## Building on GitHub Actions
Push this folder to a GitHub repo (`main` branch) and the workflow in `.github/workflows/build.yml` will automatically compile `LifeSynth.vst3` and `LifeSynth.exe` on `windows-2022` and upload `LifeSynth-Windows-x64`.
