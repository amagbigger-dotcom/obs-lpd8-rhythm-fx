# AGENTS.md — OBS LPD8 Rhythm FX Plugin

## 1. Tech Stack & Célplatform
- **Célplatform:** Windows 10/11 (x64), OBS Studio 30.x+ (`libobs`, `obs-frontend-api`).
- **Nyelv & Build:** C++17, CMake 3.22+, MSVC (Visual Studio 2022).
- **MIDI Backend:** Natív Windows Multimedia API (`winmm.lib` / `mmsystem.h` — külső függőség nélkül).
- **Grafika & Shaderek:** OBS Effect HLSL/GLSL (`.effect` fájlok `gs_effect_t` alapon).
- **Konfiguráció:** `obs_data_t` (OBS natív JSON szerializáció) + `data/presets/lpd8_default_programs.json`.

## 2. Szálbiztonsági Alapszabályok (CRITICAL)
A plugin 3 valós idejű végrehajtási kontextusban fut:
1. **WinMM MIDI Callback Szál (`MidiInProc`):**
   - Tilos a heap-allokáció, fájl I/O, logolás vagy UI-hívás.
   - A beérkező MIDI Clock (`0xF8`) időbélyegeit nagy felbontású `QueryPerformanceCounter` órával méri, és lock-free atomi változókba (`std::atomic`) vagy SPSC ring bufferbe írja.
2. **OBS Audio Capture Szál (`audio_capture_callback`):**
   - Tilos a mutex lock és allokáció.
   - Csak előre lefoglalt biquad szűrőkkel (Bass / Mid / High) és envelope követővel számol, eredményét `std::atomic<float>` értékekbe publikálja.
3. **OBS GPU Render Szál (`video_render` / `video_tick`):**
   - A `video_tick` frissíti a 4 LFO fázisát, kiolvassa az atomi MIDI/Audio/LPD8 állapotokat, és kiszámítja a 4 aktív effekt végső `P1..P4` paramétereit.
   - A `video_render` kizárólag GPU shader uniformokat állít be és `gs_effect_loop`-ot futtat.

## 3. Hardver Architektúra (Akai LPD8 mk2)
- **4 Program (`PROG 1..4`):** Mindegyik program egy független **4-slot-os effektláncot** + **4 LFO-t** + **modulációs mátrixot** tárol.
- **Alsó pad sor (`PAD 1..4`):** Effekt Slot 1..4 Ki/Be kapcsolása (Bypass toggle).
- **Felső pad sor (`PAD 5..8`):** LFO 1..4 Ki/Be kapcsolása (Enable toggle).
- **Felső potméter sor (`K1..K4`):** LFO 1..4 modulációs intenzitás (Depth `0.0..1.0`), oszlopazonosan `PAD 5..8`-cal.
- **Alsó potméter sor (`K5..K8`):** Effekt Slot 1..4 fő paramétere (`P1`) Live módban, vagy az aktív effekt `P1..P4` paraméterei Focus módban.

## 4. Kódolási Konvenciók
- **Névterek:** `obs_rhythm_fx::midi`, `obs_rhythm_fx::mod`, `obs_rhythm_fx::filter`.
- **Fájlnevek:** `snake_case.hpp` / `snake_case.cpp`.
- **Osztályok / Structok:** `PascalCase`; metódusok: `camelCase`; tagváltozók: `m_camelCase`.
- **Null-ellenőrzés:** Minden OBS `gs_effect_get_param_by_name` visszatérési értéket ellenőrizni kell betöltéskor.

## 5. Munkamenet-Direktívák
- **Check-in:** Feladat kezdésekor olvasd el a `STATUS.md` és `docs/INDEX.md` fájlokat.
- **Történeti naplók:** Verzióváltozásokat és build jegyzeteket kizárólag a `milestones/BUILD_HISTORY.md` fájlba írj, soha ne az `AGENTS.md`-be.
- **Check-out:** Módosítások után frissítsd a `STATUS.md` fájlt.
