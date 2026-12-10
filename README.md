# OBS LPD8 Rhythm FX (`obs-lpd8-rhythm-fx`)

Valós idejű **OBS Studio Source Filter plugin** Windowsra, amely **MIDI Clock (`0xF8`)** szinkronnal, **4 független LFO-val**, **3-sávos audio-reaktivitással** és **16 GPU shader effekttel** alakítja bármely OBS forrás (kép, videó, kamera, ablakmegosztás, jelenet) képét — kifejezetten **Akai LPD8 mk2** kontrollerre optimalizálva.

## Gyors Telepítés (Windows x64)
- A repó (`<> Code → Download ZIP`) **és** a [Releases (`latest`)](https://github.com/amagbigger-dotcom/obs-lpd8-rhythm-fx/releases/tag/latest) zip is közvetlenül tartalmazza:
  1. **`OBS-LPD8-Rhythm-FX-v0.13.2-Setup.exe`** — indítsd el, válaszd ki az OBS mappát (alapból felismeri), és kattints a **Telepítés** gombra.
  2. Vagy kézi másoláshoz: másold az `obs-plugins/64bit/obs-lpd8-rhythm-fx.dll` fájlt az `C:\Program Files\obs-studio\obs-plugins\64bit\` mappába, a `data/` mappa tartalmát (`effects/`, `presets/`) pedig az `C:\Program Files\obs-studio\data\obs-plugins\obs-lpd8-rhythm-fx\` mappába.

## Főbb Funkciók
- **MIDI Clock Szinkron (24 PPQN):** Automatikus BPM számítás külső DAW/DJ szoftverből (`0xF8`, `0xFA`, `0xFC`), vagy belső BPM / Tap Tempo fallback.
- **Akai LPD8 mk2 4-Program Mátrix (`PROG 1–4`):**
  - `PAD 1–4` (alsó sor): Az aktív effektlánc **4 effektjének Ki/Be kapcsolása**.
  - `PAD 5–8` (felső sor): Az **4 LFO Ki/Be kapcsolása**.
  - `K1–K4` (felső potméterek): Az **LFO 1–4 intenzitása** (oszlopazonosan `PAD 5–8`-cal).
  - `K5–K8` (alsó potméterek): A **4 effekt fő paramétere (`P1`)** Live módban, vagy a kijelölt effekt **mind a 4 paramétere (`P1–P4`)** Focus módban.
- **16 GPU Shader Effekt:** Kaleidoszkóp, Halszemoptika, RGB Rács & Színcsatorna (dedikált R/G/B potméterekkel), Hullámtorzító, Pixelate, RGB Eltolás, Slice Glitch, Örvény, Tükör, Beat Zoom & Shake, CRT/VHS, Végtelen Tunnel, Hue/Solarize, Halftone, Edge Glow, Strobe/Shutter.
- **Bejövő Zene Ritmuskövetés:** OBS audio forrás figyelése (Bass, Mid, High sávok + Beat/Onset impulzus).

## Fordítás Windows-on (CMake + Visual Studio 2022)
1. Töltsd le vagy fordítsd le az OBS Studio fejlesztői csomagot (`libobs` headers + `obs.lib`).
2. Futtasd a CMake konfigurációt:
   ```powershell
   cmake -B build -G "Visual Studio 17 2022" -A x64 `
     -DLIBOBS_INCLUDE_DIR="C:/obs-studio/libobs" `
     -DLIBOBS_LIB="C:/obs-studio/build/libobs/Release/obs.lib"
   cmake --build build --config Release
   ```
3. Másold a lefordított `obs-lpd8-rhythm-fx.dll` fájlt az `C:\Program Files\obs-studio\obs-plugins\64bit\` mappába, a `data/` mappa tartalmát pedig az `C:\Program Files\obs-studio\data\obs-plugins\obs-lpd8-rhythm-fx\` könyvtárba.
