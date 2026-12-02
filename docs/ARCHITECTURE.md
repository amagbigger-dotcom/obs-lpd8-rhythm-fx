# Rendszerarchitektúra (`ARCHITECTURE.md`)

## 1. Szálmodell és Adatfolyam
A plugin lock-free módon köti össze a külső hardveres MIDI-t és az OBS audio/video motorját:

```text
[Akai LPD8 mk2 + DAW MIDI Clock]
       │ (USB MIDI -> WinMM MidiInProc)
       ▼
[MidiEngine] ──(atomic BPM, BeatPhase, Pad/Knob events)──┐
                                                         ├──► [RhythmFilter::video_tick]
[OBS Audio Source] ──(Audio Capture Callback)            │           │
       ▼                                                 │           ▼
[AudioReactiveEngine] ──(atomic Bass/Mid/High/Beat) ─────┘   [4x LFO + Mod Matrix]
                                                                     │
                                                                     ▼
                                                      [RhythmFilter::video_render]
                                                      (Slot1 -> Slot2 -> Slot3 -> Slot4)
                                                                     │
                                                                     ▼
                                                        [Kimeneti OBS Képkocka]
```

## 2. Multi-Pass Render Pipeline
Mivel bármelyik 4 effekt tetszőleges sorrendben kombinálható egy programon belül, a `RhythmFilter` két ping-pong `gs_texrender_t` render-célpontot használ:
1. Bemeneti OBS forrás textúra (`tex_a`).
2. `Slot 1` aktív? -> Shader render `tex_a` -> `tex_b`, különben pass-through.
3. `Slot 2` aktív? -> Shader render `tex_b` -> `tex_a`, különben pass-through.
4. `Slot 3` aktív? -> Shader render `tex_a` -> `tex_b`, különben pass-through.
5. `Slot 4` aktív? -> Shader render `tex_b` -> végső kimenet.
