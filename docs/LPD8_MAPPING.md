# Akai LPD8 mk2 Vezérlési Specifikáció (`LPD8_MAPPING.md`)

## 1. Fizikai Kiosztás (Programonként: `PROG 1` – `PROG 4`)

### Bal oldal: 2×4 Pad Mátrix
- **Felső sor (`PAD 5` – `PAD 8`) — LFO Ki/Be (Toggle):**
  - `PAD 5`: LFO 1 On/Off
  - `PAD 6`: LFO 2 On/Off
  - `PAD 7`: LFO 3 On/Off
  - `PAD 8`: LFO 4 On/Off
- **Alsó sor (`PAD 1` – `PAD 4`) — Effekt Slot Ki/Be (Bypass Toggle):**
  - `PAD 1`: Effekt Slot 1 On/Off
  - `PAD 2`: Effekt Slot 2 On/Off
  - `PAD 3`: Effekt Slot 3 On/Off
  - `PAD 4`: Effekt Slot 4 On/Off

### Jobb oldal: 2×4 Potméter Mátrix
- **Felső sor (`K1` – `K4`) — LFO Intenzitás (Depth 0%–100%):**
  - `K1`: LFO 1 Depth (oszlopazonos `PAD 5`-tel)
  - `K2`: LFO 2 Depth (oszlopazonos `PAD 6`-tal)
  - `K3`: LFO 3 Depth (oszlopazonos `PAD 7`-tel)
  - `K4`: LFO 4 Depth (oszlopazonos `PAD 8`-cal)
- **Alsó sor (`K5` – `K8`) — Effekt Paraméterek:**
  - **Live Chain Módban (alapértelmezett):**
    - `K5`: Effekt Slot 1 fő paramétere (`P1`)
    - `K6`: Effekt Slot 2 fő paramétere (`P1`)
    - `K7`: Effekt Slot 3 fő paramétere (`P1`)
    - `K8`: Effekt Slot 4 fő paramétere (`P1`)
  - **Slot Focus Módban (OBS UI-ban vagy MIDI CC módosítóval választható):**
    - `K5`, `K6`, `K7`, `K8` a kiválasztott Effekt Slot összes (`P1`, `P2`, `P3`, `P4`) paraméterét vezérli egyszerre!

## 2. 4 Program Elkülönítése (`PROG 1..4`)
Az Akai LPD8 mk2 Editor szoftverben állítsd be a 4 programot az alábbi ajánlott kiosztásra (vagy használd a plugin MIDI Learn funkcióját):
- **Program 1 (`PROG 1`):** MIDI Channel 1 — *Optika & Geometria* (Kaleidoszkóp, Halszemoptika, RGB Rács, Beat Zoom)
- **Program 2 (`PROG 2`):** MIDI Channel 2 — *Glitch & Torzítás* (Slice Glitch, RGB Eltolás, Hullámtorzító, Pixelate)
- **Program 3 (`PROG 3`):** MIDI Channel 3 — *Psychedelic & Tükör* (Örvény, Tükör & Szimmetria, Végtelen Tunnel, Hue & Solarize)
- **Program 4 (`PROG 4`):** MIDI Channel 4 — *Retro & Klub* (CRT/VHS, Halftone Rács, Edge Glow, Strobe & Shutter)

**Ajánlott Pad Note / CC számok minden programban:**
- `PAD 1..4`: MIDI Note `36, 37, 38, 39` (vagy CC `20, 21, 22, 23`)
- `PAD 5..8`: MIDI Note `40, 41, 42, 43` (vagy CC `24, 25, 26, 27`)
- `K1..K4`: MIDI CC `1, 2, 3, 4`
- `K5..K8`: MIDI CC `5, 6, 7, 8`
- A plugin automatikusan felismeri a MIDI Channel 1–4 üzeneteket, és átváltja az aktív `PROG 1..4` effektláncot!
