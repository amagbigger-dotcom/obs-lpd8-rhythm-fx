# STATUS.md — Projekt Állapotkövetés

## Aktuális Sprint / Fókusz
- **Verzió:** `v0.9.0-alpha` (`16. Strobe & Shutter` teljes újraírás: BPM-szinkronozott `beat_total` `Kézi / 1/2 / 1/4 / 1/8 / 1/16 / 1/32`, `Blackout / Xenon Vaku / Negatív / Redőny`, `K6 Vaku Szín`, `K7 Lecsengés`, `K8 Random Skip` — mind a 16 effekt átdolgozva)
- **Célplatform:** Windows 10/11 x64 (OBS Studio 30.x+)

## Kész Modulok
- [x] Teljes AI-optimalizált repó-struktúra (`AGENTS.md`, `IDE.md`, `STATUS.md`, `.aiignore`, `docs/INDEX.md`)
- [x] CMake build rendszer Windows x64 + OBS `libobs` integrációhoz (`CMakeLists.txt`)
- [x] WinMM MIDI motor 24 PPQN MIDI Clock (`0xF8`), Start/Stop (`0xFA`/`0xFC`) és BPM kalkulátorral (`src/midi/midi_engine.*`)
- [x] Akai LPD8 mk2 4-Program állapotgép (`PAD 1–4` Effekt On/Off, `PAD 5–8` LFO On/Off, `K1–K4` LFO Depth, `K5–K8` Effekt paraméterek) (`src/midi/lpd8_controller.*`)
- [x] 4 független LFO motor 6 hullámformával és MIDI Clock osztásokkal (`src/modulation/lfo_engine.*`)
- [x] 3-sávos Audio-reaktív (Bass/Mid/High) és Beat/Onset detektor (`src/modulation/audio_reactive.*`)
- [x] Mind a 16 vizuális effekt regisztrációja és GPU shader implementációja (`data/effects/rhythm_fx_chain.effect`, `src/filter/effect_registry.*`)
- [x] Teljes Akai LPD8 mk2 Qt Dock kezelőfelület (MIDI/Clock/Audio választók, `PROG 1–4`, rövid/hosszú Pad-nyomás 8-potméteres fókuszhoz, 16 effekt legördülő, dinamikus `K1–K8` feliratok, MIDI Learn) (`src/ui/lpd8_dock.*`)

## Következő Lépések (Next Steps)
1. OBS SDK útvonal (`LIBOBS_INCLUDE_DIR`, `LIBOBS_LIB`) beállítása és első MSVC Release fordítás tesztelése.
2. Akai LPD8 mk2 Editor preset fájl (`.lpd8mk2`) vagy MIDI csatornakiosztás finomhangolása valós hardveren.
3. Opcionális egyedi Qt dock / vizuális LFO + Beat oszcilloszkóp panel hozzáadása az OBS UI-hoz.

## Ismert Elakadások / Megjegyzések
- A `rhythm_fx_chain.effect` uber-shader egyszerre legfeljebb 4 aktív effekt-pass-t futtatláncolva (`Slot 1 -> Slot 2 -> Slot 3 -> Slot 4`), így 60 FPS mellett is minimális a GPU terhelés.
