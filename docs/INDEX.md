# docs/INDEX.md — AI Router & Forrásfájl Térkép

Ez a fájl segít gyorsan megtalálni a megfelelő modult anélkül, hogy a teljes kódbázist be kellene olvasni.

## Dokumentációk
- `AGENTS.md` — Tech stack, valós idejű szálbiztonság, kódolási szabályok.
- `IDE.md` — 5 alapelvű fejlesztési és kontextus-optimalizációs munkamenet.
- `STATUS.md` — Aktuális sprint állapota, kész funkciók, következő lépések.
- `docs/ARCHITECTURE.md` — Szálmodell (WinMM, Audio Tap, OBS GPU Render) és adatfolyam.
- `docs/LPD8_MAPPING.md` — Akai LPD8 mk2 4 Program × 8 Pad × 8 Potméter pontos leképezés.
- `docs/EFFECTS_CATALOG.md` — A 16 effekt részletes P1–P4 paraméter-specifikációja.
- `milestones/BUILD_HISTORY.md` — Verzió- és build-naplók.

## Forrásfájlok (`src/`)
- `src/plugin-main.cpp` — OBS modul inicializálás (`obs_module_load`), szűrő regisztrálása.
- `src/midi/midi_engine.hpp` / `.cpp` — Windows `winmm` MIDI port kezelés, `0xF8` MIDI Clock (24 PPQN) BPM detektálás, Note/CC fogadás.
- `src/midi/lpd8_controller.hpp` / `.cpp` — Akai LPD8 mk2 4 Program (`PROG 1..4`) állapotgép, `PAD 1..8` és `K1..8` feldolgozás, Live vs. Focus mód.
- `src/modulation/lfo_engine.hpp` / `.cpp` — 4 LFO (`Sine`, `Triangle`, `SawUp`, `SawDown`, `Square`, `Random S&H`), MIDI Clock osztások (`1/1` .. `1/32`).
- `src/modulation/audio_reactive.hpp` / `.cpp` — OBS audio forrás tap, Bass/Mid/High szűrők, Beat/Onset impulzus detektor.
- `src/filter/effect_registry.hpp` / `.cpp` — A 16 effekt ID-ja, neve, P1–P4 paraméter-metaadatai és alapértékei.
- `src/filter/rhythm_filter.hpp` / `.cpp` — OBS `obs_source_info` filter implementáció, OBS Properties UI, modulációs mátrix és multi-pass GPU renderelés.

## Shader & Preset Adatok (`data/`)
- `data/effects/rhythm_fx_chain.effect` — OBS HLSL/GLSL pixel shader mind a 16 effekthez.
- `data/presets/lpd8_default_programs.json` — A 4 gyári Program (`PROG 1..4`) alapértelmezett effektlánc- és LFO-beállításai.
