# Build History & Milestones

## [v0.1.0-alpha] — 2026-12-02 — Initial Windows Architecture & 16-Effect Engine
- Létrehozva a teljes moduláris C++17 OBS Studio Source Filter kódbázis.
- Implementálva a natív WinMM MIDI Clock (24 PPQN) fogadó és BPM szinkronizáló alrendszer.
- Kialakítva az Akai LPD8 mk2 vezérlési mátrix (4 Program × 8 Pad × 8 Potméter).
- Implementálva a 4 LFO és a 3-sávos Audio Beat/Envelope modulációs motor.
- Elkészült a 16 GPU shader effekt (`Kaleidoscope`, `Fisheye`, `RGB Grid & Channel`, `Wave Warp`, `Pixelate`, `RGB Split`, `Slice Glitch`, `Swirl`, `Quad Mirror`, `Beat Zoom & Shake`, `CRT/VHS`, `Tunnel`, `Hue/Solarize`, `Halftone`, `Edge Glow`, `Strobe/Shutter`).

## [v0.2.0-alpha] — 2026-12-02 — Akai LPD8 mk2 Qt Dock & Multi-Port MIDI Clock
- Átépített `MidiEngine`: külön Kontroller port és univerzális/dedikált MIDI Clock figyelés (összes elérhető MIDI porton figyeli a `0xF8` órajelet).
- `Lpd8Controller`: programonként független 4 effekt slot + 4 LFO, javított programváltás, rövid vs. hosszú Pad-nyomás (`>= 350 ms` hold átváltja mind a 8 potmétert az adott LFO-ra vagy Effektre), MIDI Learn.
- `RhythmFilter`: `wet_dry` shader keverés, LFO `audioSyncMix` és effekt-szintű audio modulációk, `obs_data_t` állapotmentés (`filterSave`).
- Teljes Akai LPD8 mk2 Qt Dock (`src/ui/lpd8_dock.*`) élő LFO/Audio szintmérőkkel, effekt-választó legördülőkkel és dinamikus `K1–K8` potméter-feliratokkal.

## [v0.3.0-alpha] — 2026-12-02 — 4-Color LFO Modulation Matrix & ModDial
- `LfoEngine` és `ProgramState`: teljes `4 LFO × 4 Effekt × 8 Paraméter` bipoláris modulációs mátrix (`-100%..+100%`), `K1` master LFO Depth skálázással, valamint Shape/PWM és Drift paraméterekkel.
- Egyedi `ModDial` (`src/ui/lpd8_dock.*`): színes LFO gyűrűk (`Cián`, `Zöld`, `Lila`, `Sárga`) és élő modulált indikátor a potméterek körül, plusz dedikált `⊕ LINK` gombok az LFO-k közvetlen ráhelyezéséhez.

## [v0.3.1-alpha] — 2026-12-02 — Auto-Connect LPD8, LFO Ring & Program Trigger Fixes
- `MidiEngine::findLpd8DeviceIndex()` + automatikus LPD8 mk2 kontroller csatlakozás induláskor (`filterUpdate` és `Lpd8Dock::onSyncTimer`).
- `ModDial`: kikapcsolt LFO színes külső gyűrűjének elrejtése (csak aktív LFO vagy aktív `⊕ LINK` módban látszik), `PAD` gombok egyértelmű `● BE` / `○ KI` visszajelzéssel és Qt stylesheet cache-eléssel.
- `Lpd8Controller`: rugalmas `PROG 1..4` MIDI Learn (`ProgChg`, `Note` vagy `CC` tanítás), gyári LPD8 mk2 `CC 70–77` potméter fallback és `0.45 s` hosszú nyomás küszöb.

## [v0.3.2-alpha] — 2026-12-02 — Auto MIDI Channel Program Switching (`CH 1–4 AUTO`)
- `CH 1-4 AUTO` alapértelmezett bekapcsolása (`m_autoChannelSwitch = true` + `settings_version = 2` migráció): MIDI Channel `1..4`-en érkező Note On / CC üzenetek automatikusan az `OBS PROG 1–4` programra váltanak.

## [v0.3.3-alpha] — 2026-12-02 — Global Ch 1 Knobs & PROG 1–4 on Ch 2–5
- `MidiMapping::progChannel` (`Ch 2, Ch 3, Ch 4, Ch 5` = 0-based `1..4`) hozzáadása és mentése (`settings_version = 3` migrációval).
- A globális `Ch 1` csatornán érkező potméterek (`K1–K8`) már nem írják felül az aktív programot, míg a `Ch 2–5` padok automatikusan váltanak `PROG 1–4` között (`CH 2-5 AUTO`).

## [v0.3.4-alpha] — 2026-12-02 — Hardware Toggle LED Sync (`PAD: LED SYNC`)
- `Lpd8Controller::m_padSyncMode` (`PAD: LED SYNC` alapértelmezett `true`, `settings_version = 4` migráció): Akai LPD8 Toggle módban `Note On / CC > 0` mindig bekapcsolja (`true`), `Note Off / vel=0 / CC=0` mindig kikapcsolja (`false`) a slotot/LFO-t, követve a hardver pad LED állapotát.
- `Note Off` (`0x80`) üzenetekre is működik a `Ch 2–5` automatikus programváltás, és a jobb felső `MIDI` kijelző pontosan kiírja a `Note ON` / `Note OFF` állapotot.

## [v0.3.5-alpha] — 2026-12-02 — Non-Toggling Hardware Knob Focus (`PC: FÓKUSZ`)
- `Lpd8Controller::m_pcFocusMode` (`PC: FÓKUSZ` alapértelmezett `true`, `settings_version = 5` migráció): Akai LPD8 `PROG CHNG` módban a `PAD 1–4` (`PC 0..3`) átviszi a 8 potmétert `FX 1–4`-re, a `PAD 5–8` (`PC 4..7`) pedig `LFO 1–4`-re anélkül, hogy az effekt vagy LFO ki/be kapcsolási állapotát megváltoztatná.

## [v0.3.6-alpha] — 2026-12-02 — `PROG CHNG` for Programs 1–4, `CC: FÓKUSZ` for Knob Focus
- `PROG CHNG` (`0xC0`) visszaállítva Program 1–4 (`PROG 1–4`) váltásra (`PAD 1–4`).
- Hozzáadva a `CC: FÓKUSZ` mód (`m_ccFocusMode` alapértelmezett `true`, `settings_version = 6`): a kontroller `CC` gomb + `PAD 1–8` megnyomása átviszi a 8 potméter fókuszát (`FX 1–4` / `LFO 1–4`) a Note/Toggle LED állapotának megváltoztatása nélkül.

## [v0.4.0-alpha] — 2026-12-02 — Bidirectional Akai LPD8 mk2 RGB Pad LED Sync (`MIDI Out` SysEx `0x06`)
- `MidiEngine::findLpd8OutDeviceIndex()` és `sendPadLeds()` (`F0 47 7F 4C 06 00 30 ... F7`): hardveren hitelesített kétirányú RGB pad LED-vezérlés a `LPD8 mk2` MIDI Out porton.
- Momentary (`PAD: HOLD`) mód alapértelmezettként (`settings_version = 7`, `CC: FÓKUSZ` eltávolítva): rövid nyomás (< `0.45 s`) ki/be kapcsol és azonnal visszaszínezi a pad LED-et (Narancs = FX, Cián/Zöld/Lila/Sárga = LFO 1–4, Fehér-arany kiemelés = aktuális K1–K8 fókusz); hosszú nyomás (`>= 0.45 s`) átviszi a 8 potmétert az adott egységre kikapcsolás nélkül.

## [v0.5.0-alpha] — 2026-12-03 — 8 Programs, Beat-Synced Transitions, Global Audio Sliders & JSON Presets
- **8 független program (`PROG 1–8`):** `2×4` programgombok (`P1–P8`), `PROG CHNG + PAD 1–8` (`0xC0`) és `CH 2–9 AUTO` csatornaváltás (`Ch 1` marad globális potméter).
- **Tempóra szinkronizált akadásmentes átúszás (`Ki / 1 / 2 / 4 / 8 / 16` szekvenszer kör = `16 step` többszörösei):** GPU `A/B Blend` crossfade programváltáskor és effektcserénél, valamint `smoothstep` `Wet/Dry` fel/leúszás az egyedi effekt ki/be kapcsolásakor (`settings_version = 8`).
- **3 elfektetett globális Audio csúszka (`BEAT`, `BASS`, `HIGH`)** közvetlenül az `EDIT FX` sáv alatt (`-100%..+100%`).
- **Új effekt-paraméterek (`K6–K8` a shaderben):** `K6 Add/Glow`, `K7 Boost`, `K8 Mask/Vignette` mind a 16 effekt kimenetén.
- **Preset fájlba mentés / visszatöltés:** `MENTÉS` és `BETÖLTÉS` JSON export/import mind a 8 programhoz.

## [v0.5.1-alpha] — 2026-12-04 — Multi-Filter Registry, Active Scene Tracking & Name-Based MIDI Port Resolution
- **Több-példányos szűrő-nyilvántartó (`rhythm_filter.*`):** Megszüntetve a vak egyetlen `g_activeFilterContext` felülírás. A `getActiveFilterContext()` automatikusan az aktív jelenetben látható szűrőt választja, törléskor visszaesik a fennmaradó példányra, a `MidiEngine` callback pedig lock-free `g_cachedActiveCtx` segítségével csak az aktív/kijelölt szűrőre dolgozza fel a kontroller üzeneteket.
- **Dokk `Forrás:` választó (`lpd8_dock.*`):** A felső sávban külön legördülő mutatja az összes élő `OBS LPD8 Rhythm FX` példányt (`●`/`○` aktív státusszal), és két kompakt sorra rendezve biztosítja az egyértelmű vezérlést.
- **Név-alapú MIDI port mentés & Auto-Heal (`midi_engine.*`, `settings_version = 9`):** A `midi_device_name` és `clock_device_name` tárolása név szerint történik, hogy új USB/virtuális MIDI eszközök (`KAOSS DJ`, `loopMIDI`) miatti port-eltolódáskor is az `LPD8 mk2` nyíljon meg; régi konfigurációk betöltésekor a téves port-index automatikusan helyreáll az `LPD8 mk2`-re.
- **MIDI Clock Transport Guard & Naplózás:** Csak az aktív órajel-port Start/Stop (`0xFA`/`0xFC`) üzenetei állíthatják le az LFO szinkront, és a MIDI nyitás/hiba OBS logba íródik.
- **9 gyári JSON preset (`data/presets/01..09_*.json`):** Különböző stílusú, progresszív és techno-optimalizált 8-programos presetek.

## [v0.5.2-alpha] — 2026-12-04 — Seamless Kaleidoscope Rewrite & Periodic Inner Pan
- **Kaleidoszkóp shader újraírás (`data/effects/rhythm_fx_chain.effect`):**
  - Kijavítva a felső félkép `fmod` negatív-szög hibája, a kemény `Wrap` szélek és a `16:9` ovális torzulás (`texel_size` alapú képarány-korrekció + háromszög `Mirror` tükör-hajtogatás).
  - **`P1 Szeletek`:** Páros (`2..16`) tükörszelet sima morfolással (LFO-ra sem pattog).
  - **`P2 Forgatás`:** Folyamatos `0..360°` forgatás (mind a szeletek, mind a minta `0% == 100%` körbeéréssel).
  - **`P3 Zoom`:** Középponti nagyítás (`0.35x..2.8x`) varratmentes tükrözéssel.
  - **`P4 Kép Eltolás`:** Periodikus `Mirror`-tükrözött belső kép-eltolás (`50% = 0`, `0% = -1.0`, `100% = +1.0`), így teljesen balra vagy jobbra tekerve pontosan ugyanoda tér vissza.
- **Alapértelmezett bekötés (`effect_registry.cpp`, `lpd8_controller.cpp`):** `P4` átnevezve `Kép Eltolás`-ra (`0.50` középállással), az alap `LFO 1` pedig `P1` rángatása helyett `P2 (Forgatás)`-t modulál (`+0.35`).

## [v0.5.3-alpha] — 2026-12-04 — Symmetric XY Kaleidoscope & True VJ Post-FX (`Hue / Sat / Vignette`)
- **Kaleidoszkóp (`effect_id == 0`, `effect_registry.cpp`):** Az aszimmetriát okozó `Forgatás` eltávolítva, az `X` és `Y Eltolás` egymás mellé került (`P1 Szeletek`, `P2 Zoom`, `P3 X Eltolás`, `P4 Y Eltolás`), mindkét tengelyen `0% == 100%` körbeérő Mirror tükrözéssel. Alap `LFO 1` (`PROG 1`) a `P3 (X Eltolás)`-t mozgatja.
- **`K5–K8` kimeneti csatorna újraírás (`rhythm_fx_chain.effect`, `lpd8_dock.cpp`):**
  - `K5 Wet/Dry` (`100%`): egyetlen hely a nyers és effektezett kép keverésére.
  - `K6 Hue` (`0°..360°`, alap `0°`): teljes színskála forgatás az effekt kimenetén.
  - `K7 Sat` (`0%..200%`, alap `100%`): `0%` = Fekete-fehér Mono, `100%` = Eredeti, `200%` = Neon túlszaturált.
  - `K8 Vignette` (`0%..100%`, alap `0%`): feketébe sötétítő klub-reflektor keret a széleken.

## [v0.5.4-alpha] — 2026-12-04 — Kaleidoscope 2-Slice Minimum & Symmetric `K8 Twist`
- **Kaleidoszkóp (`effect_id == 0`):** A szeletszám-tartomány leengedve **`2` tükörszeletig** (`2..16` tükörszelet, `1..8` tükörciklus sima átmenettel).
- **`K8 Twist` (`rhythm_fx_chain.effect`, `lpd8_dock.cpp`):** A `Vignette` lecserélve körszimmetrikus `16:9` arányhelyes spirál csavarásra (`fx_mask` -> előzetes `eval_in.uv` spirál forgatás széleken sima `smoothstep` kifuttatással), így bármelyik effekten — a Kaleidoszkópon is szimmetrikusan — gyönyörű spirál húzható rá.

## [v0.5.5-alpha] — 2026-12-06 — Aspect-Corrected, Non-Inverting Fisheye Lens Rewrite
- **Halszemoptika (`effect_id == 1`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):**
  - Teljes **`16:9` körszimmetrikus képarány-korrekció** (`texel_size` alapon), így gömbölyű halszemlencsét ad lapos ovális helyett.
  - **Kifordulásmentes optikai görbe (`P1 Torzítás`):** `50%` = sík (semleges), `>50%` = domború gömb Halszem (`pow`), `<50%` = tiszta homorú Pincushion (`atan` arányos görbe) — már sosem fordul ki negatívba.
  - **`P2 Zoom` (`0.43×..2.3×`, `50% = 1.0×`)** és **`P3 Kromatika`** radiális optikai lencse-színszórással (`Mirror` szélekkel, `Clamp` csíkozódás nélkül).
  - **`P4 Lencse Keret`:** A hibás középpont-eltolás helyett `0%`-on végtelenített `Mirror` szél, feljebb húzva pedig klasszikus kerek 8 mm-es halszem-objektív fekete perem.

## [v0.5.6-alpha] — 2026-12-06 — `K8 Luma Cut` Transparency Keying
- **`K8 Luma Cut` (`rhythm_fx_chain.effect`, `lpd8_dock.cpp`):** A `Twist` helyére lágy élű fényerő-/neon-alapú átlátszósági vágás (`Luma Cut`, `0%..100%`) került. A fekete/sötét részeket fokozatosan alpha `0`-ra vágja, így az alatta lévő OBS források/jelenetek átütnek rajta.
- **Több-passos alpha megőrzés (`rhythm_filter.cpp`):** A köztes `rtTarget` render passokban kikapcsolva a double-blending (`gs_enable_blending(false)`), így a `Luma Cut` alpha csatornája sértetlenül átjut a 4 slotos effektláncon és a `Morph` átúszáson is.

## [v0.6.0-alpha] — 2026-12-06 — Independent Per-Effect 8-Knob Architecture (`EffectDescriptor[8]`)
- **Effektenként független 8 potméter (`effect_registry.hpp/.cpp`, `lpd8_controller.cpp`, `lpd8_dock.cpp`):** Az `EffectDescriptor` mostantól mind a `K1–K8` paraméter nevét és alapértékét önállóan tárolja mind a 16 effektnél, így az egyik effekt módosítása soha nem érinti a többi 15 effektet.
- **`01. Kaleidoszkóp` visszaállítva (`K8 Twist`):** `Szeletek (2..16)`, `Zoom`, `X Eltolás`, `Y Eltolás`, `Wet/Dry`, `Hue`, `Sat`, `Twist` (szimmetrikus spirál csavarás, `Luma Cut` nélkül).
- **`02. Halszemoptika` (`K8 Luma Cut`):** `Torzítás`, `Zoom`, `Kromatika`, `Lencse Keret`, `Wet/Dry`, `Hue`, `Sat`, `Luma Cut`.
- **`03–16` effektek:** Megtartották a meglévő működésüket és paramétereiket (`K1–K4` + `Wet/Dry / Hue / Sat / Luma Cut`), készen arra, hogy egyesével hangoljuk őket tovább.

## [v0.6.1-alpha] — 2026-12-06 — `03. RGB Rács & Videófal` Rewrite & Checkerboard Invert
- **`03. RGB Rács & Videófal` (`effect_id == 2`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):**
  - **`K1 Rács Sűrűség`:** Folytonos `1×1..10×10` tükör-csempe skálázás középpontból (LFO-ra sem pattog).
  - **`K2 Csempe RGB`:** Csempénként eltérő HSV színfázisú klub-videófal színezés (a korábbi `2.0×` kiégés helyett).
  - **`K3 Modul Keret`:** Anti-aliased sötét LED-panel elválasztó keret a csempék között.
  - **`K4 Sor Futás`:** Páros/páratlan sorokat ellentétesen elcsúsztató periodikus csempe-mozgatás (`50% = 0`, `0% == 100%`).
  - **`K8 Sakktábla Invert`:** A páratlan sakktábla csempéket fokozatosan negatívba fordítja (`Luma Cut` kikapcsolva ezen az effekten).

## [v0.6.2-alpha] — 2026-12-06 — `03. RGB Rács` `K8 Oszlop Futás`
- **`03. RGB Rács & Videófal` (`effect_id == 2`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):** A `Sakktábla Invert` helyére bekerült a **`K8 Oszlop Futás`** (páros/páratlan oszlopok ellentétes függőleges mozgatása `0% = 0`, `100%` körbeér), párban a `K4 Sor Futás`-sal.

## [v0.6.3-alpha] — 2026-12-06 — `04. Hullámtorzító (Wave Warp)` Rewrite with Custom `K6–K8`
- **`04. Hullámtorzító` (`effect_id == 3`, `rhythm_fx_chain.effect`, `effect_registry.cpp`, `lpd8_dock.cpp`):**
  - Eltávolítva a nem-szinkronizált `time_sec * 3.0` mozgás (`K3 Fázis` `0°–360°` tisztán ütemre/LFO-ra vezérelhető), javítva a `16:9` képarány és a középpont-szakadás.
  - **`K1 Amplitúdó` (`0.22`-ig)**, **`K2 Frekvencia`**, **`K3 Fázis` (`0°–360°`)**, **`K4 Hullám Mód`** (`0%` Vízszintes → `50%` Folyékony X+Y Kereszt → `100%` Kerek Radiális vízcsepp).
  - **`K5 Wet/Dry`**, **`K6 Turbulencia`** (másod-harmonikus fodrozódás), **`K7 Hullám Szög`** (`-180°..+180°`, `50% = 0°`), **`K8 Kromatika`** (hullám-menti RGB prizma fénytörés); a közös `Hue / Sat / Luma Cut` teljesen levéve erről az effektről.

## [v0.6.4-alpha] — 2026-12-06 — Clean Non-Folding `04. Hullámtorzító` Refinement
- **`04. Hullámtorzító` (`effect_id == 3`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):**
  - Visszahajlás-mentes tartomány (`freq = 1.5..16.0`, frekvenciafüggő `max_amp`), eltávolítva a `Hullám Szög` és `Turbulencia`.
  - Alapértelmezett tiszta Vízszintes mód (`0%`), `50%` = 2D óceán, `100%` = kerek Radiális vízcsepp.
  - Új `K6–K8`: **`K6 Sebesség`** (`0%` = áll / csak LFO, feltekerve önálló áramlás), **`K7 Közép ↔ Szél`** (középponti vs szélső hullámtömeg), **`K8 Kromatika`** (éles, finom prizma elmosódás nélkül).

## [v0.6.5-alpha] — 2026-12-06 — `05. Pixelate & Mozaik` Custom `K6–K8`
- **`05. Pixelate & Mozaik` (`effect_id == 4`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):**
  - Eredeti `K1–K5` viselkedés (`Pixelméret / Rácsvonal / Kerekítés / Színkvantálás / Wet/Dry`) változatlanul megőrizve, közös `Hue / Sat / Luma Cut` eltávolítva róla.
  - **`K6 Tégla Eltolás`:** Páratlan sorok fokozatos `0..0.5` téglafal-eltolása.
  - **`K7 Kocka Arány`:** `50%` = eredeti négyzetrács, balra függőleges oszlopok, jobbra vízszintes téglacsíkok.
  - **`K8 RGB Diódák`:** Minden mozaikkockán belüli világító `R | G | B` LED subpixel rács.

## [v0.6.6-alpha] — 2026-12-06 — `05. Pixelate` `K8 3D Csempe` Bevel
- **`05. Pixelate & Mozaik` (`effect_id == 4`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):** Az `RGB Diódák` helyére bekerült a **`K8 3D Csempe`** (domborított üvegmozaik csúcsfény + árnyékél, amely követi a négyzetes és lekerekített csempeformát is).

## [v0.6.7-alpha] — 2026-12-06 — `06. RGB Eltolás` Rewrite with Custom `K6–K8`
- **`06. RGB Eltolás` (`effect_id == 5`, `rhythm_fx_chain.effect`, `effect_registry.cpp`, `lpd8_dock.cpp`):**
  - Kijavítva a `16:9` képarány, a szélső `Clamp` csíkozás (`Mirror`), és a csatorna-kioltó `cos(phase+1.0)` hiba.
  - **`K1 Távolság`**, **`K2 Szög` (`0°..360°`)**, **`K3 Radiális Split`**, **`K4 3-Irányú`** (kétirányú `R ↔ B` vagy 120°-os R-G-B csillag).
  - **`K6 Sávos Split`** (ütemre/sávonként váltakozó irányú RGB törés), **`K7 Közép ↔ Szél`** (középponti élesség vagy fókusz), **`K8 Szivárvány Trail`** (multi-tap prizma fénycsóva); a `Hue / Sat / Luma Cut` levéve róla.

## [v0.6.8-alpha] — 2026-12-06 — Bold & Distinct `06. RGB Eltolás` Refinement
- **`06. RGB Eltolás` (`effect_id == 5`, `rhythm_fx_chain.effect`, `effect_registry.cpp`, `lpd8_dock.cpp`):**
  - Lecserélve minden alig észrevehető paraméter azonnal látványosakra: **`K4 Hullám RGB`** (kígyózó csatorna-hullám), **`K6 Glitch Csíkok`** (erős vízszintes RGB csíktörések), **`K7 RGB Forgatás`** (`-18°..+18°` ellentétes R/B elforgatás), **`K8 Neon Szegély`** (szétvált R/B kontúrok kiemelése).

## [v0.6.9-alpha] — 2026-12-06 — `07. Cyber Slice Glitch` Rewrite with Beat Step, Column Tear & Digital Noise
- **`07. Cyber Slice Glitch` (`effect_id == 6`, `rhythm_fx_chain.effect`, `effect_registry.cpp`):**
  - Eltávolítva a fix `18 Hz / 12 Hz` önálló villódzás; helyette **`K6 Ütem Lépés`** (`0%` = fagyasztott, feltekerve BPM `beat_phase` szinkron lépések).
  - **`K1 Sáv Sűrűség`**, **`K2 X Törés`**, **`K3 Blokk Glitch`** (2D MPEG X+Y blokk-korrupció), **`K4 Inverzió`** (erős negatív inverzió).
  - **`K7 Oszlop Törés`** (`50% = 0`, függőleges oszlop-tépés), **`K8 Digitális Zaj`** (statikus TV-hó, RGB hibapixelek és vonalkód-csíkok); a közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.7.0-alpha] - 2026-12-06
- **`08. Örvény (Swirl)` teljes újraírás (`effect_id == 7`):**
  - **16:9 aránykorrekció:** Az örvény most valódi körként csavarodik és nem nyúlik el ellipszissé (`16:9`), `K1 Csavarás` fokban (`-720°..+720°`), `K2 Hatósugár` (`0.15..1.45`).
  - **`K3 Beszívás` (`50% = 0`), `K4 Spirál Karok` (4 karú hullámos örvény-torzítás):** Valódi szívó/domborító örvénydinamika és szinuszos spirálkarok.
  - **`K6 Kromatika`, `K7 Zoom`, `K8 Fekete Lyuk`:** Örvényzónán belüli RGB kromatikus diszperzió, független zoom (`0.43x..2.3x`) és eseményhorizontos fekete lyuk izzó peremgyűrűvel; a közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.7.1-alpha] - 2026-12-06
- **`09. Tükör & Szimmetria` teljes újraírás (`effect_id == 8`):**
  - **6 tiszta szimmetria-mód (`K1 Tükörmód`):** Bal→Jobb, Jobb→Bal, Felső→Alsó, Alsó→Felső, Quad 4x, és `16:9` aránykorrigált 45°-os Gyémánt 8x szimmetria.
  - **Pre-mirror transzformációk:** `K2 Eltolás` (tükörtengelyekre merőleges irányított pan), `K3 Forgatás` (`-180°..+180°`, `50% = 0°`), `K4 Zoom` (`50% = 1.0x`, `0.35x..2.5x`).
  - **A variáns (`K6–K8`):** `K6 Csempe` (`1.0x..4.0x` varratmentes ping-pong tükörháló), `K7 Kromatika` (prizma RGB szórás), `K8 Tükör Inverz` (váltakozó tükrözött felek/szeletek negatív inverziója); a közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.7.2-alpha] - 2026-12-06
- **Crash hotfix (`src/ui/lpd8_dock.cpp`):**
  - A `09. Tükör & Szimmetria` kiválasztásakor fellépő `0xc0000005` hozzáférés-megsértés javítva: a `formatKnobDisplay`-ben használt `qBound(0, static_cast<int>(...), 5)` rvalue referencia-hiba (dangling reference UB MSVC `/O2` alatt) lecserélve egyszerű érték szerinti határvizsgálatra.

## [v0.7.3-alpha] - 2026-12-06
- **`10. Zoom & Kamera Rázás` teljes újraírás (`effect_id == 9`):**
  - **`16:9` aránykorrekció és alaphelyzet (`K3 = 0.50`):** A `Forgatás` (`-45°..+45°`) most egyenesen indul (`50% = 0°`), torzulás nélkül forog.
  - **`K1 Zoom` (`1.00x..2.80x`):** Fókuszált zoom, **`K2 Rázás`** + **`K6 Rázás Seb.`**: simított többhullámos kamera-rázás és mikro-dőlés (`3.5..42 Hz`).
  - **`K4 Motion Blur`:** Valódi 8-mintás radiális zoom-blur, **`K7 Kromatika`** (radiális RGB szórás), **`K8 Vignetta`** (mozi peremsötétítés); a közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.7.4-alpha] - 2026-12-06
- **`11. CRT & VHS Szalag` teljes újraírás (`effect_id == 10`):**
  - **`K1 Scanline`:** Moiré-mentes 3px CRT sorok + RGB foszforrács (*aperture grille*).
  - **`K2 VHS Tracking` & `K3 Szalag Zaj`:** Mozgó fehér havas tracking sáv, alsó head-switching törés, analóg szemcse és vízszintes tape dropout villanások.
  - **`K4 Színvérzés`:** Valódi Y/C *chroma smear* (éles luma mellett vízszintesen szétfolyó színcsatorna).
  - **A verzió (`K6–K8`):** `K6 CRT Görbület` (domború képcső + kerekített TV-keret), `K7 V-Hold Futás` (függőleges sync-gördülés fekete VBI sávval), `K8 Analóg Kazetta` (megfakult VHS feketék, meleg szín és TV-vignetta); a közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.7.5-alpha] - 2026-12-06
- **`11. CRT & VHS Szalag` analóg finomítás (`effect_id == 10`):**
  - **`K3 Szalag Zaj` és `K2 VHS Tracking` fehér csíkok:** Kockás/digitális `floor(x)` blokkok eltávolítva; helyettük simán interpolált, vízszintesen elnyújtott analóg luma/chroma szemcse és lágy szélű RF szalag-sercegés (*tapered dropout wisps*).
  - **`K7 V-Hold Futás` → `K7 Szalag Kopás` (`B verzió`):** Többgenerációs másolt VHS szalag hatás (vízszintes sávszélesség-lágyítás, finom analóg edge ringing, mikro-sorremegés és szalag-lebegés).

## [v0.8.0-alpha] - 2026-12-06
- **`12. Tunnel / Végtelen Zoom` teljes újraírás (`effect_id == 11`, `C Hibrid verzió`):**
  - **`K4 Alagút Forma` (4 tiszta mód):** `Droste` (7 rétegű végtelenül ismétlődő éles kép-folyosó), `3D Kör`, `3D Négyzet`, `3D Prizma` (varratmentes `abs(atan2)` poláris tükrözéssel és `16:9` aránykorrekcióval, nulla bal oldali csíkhiba).
  - **`K1 Zoom Fázis` & `K6 Auto Repülés` (`50% = Áll`):** Folyamatos végtelen loop LFO-val (`K1`) vagy automatikus előre/hátra repüléssel (`K6`).
  - **`K2 Sűrűség`, `K3 Forgatás` (`-180°..+180°`), `K7 Mélység Köd`, `K8 Áttetsző / RGB`:** Mélységi réteg-áttetszőség (Luma Cut Droste módban) + mélységgel erősödő RGB prizma; a közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.8.1-alpha] - 2026-12-06
- **`13. Színeltolás & Neon` teljes újraírás (`effect_id == 12`, `A variáns` + `K8 Luma Cut`):**
  - **Dupla Hue/Sat megszüntetve:** A közös `K6 Hue / K7 Sat` felülírás levéve róla (`evalNeonPalette` helper).
  - **`K4 Szín Mód` (4 mód, mind forog `K1 Hue`-val):** `Normál`, `Duotone` (cyberpunk kétszínű neon), `Thermal` (5 fokozatú hőkamera), `Acid` (pszichedelikus izofóta szivárvány-kontúrok).
  - **`K3 Solarize`, `K6 Posterize`, `K7 Neon Bloom`, `K8 Luma Cut`:** Szinuszos többfázisú *acid solarize* (`K3`), képregény/pop-art színkvantálás (`K6`), 8-mintás színes *Neon Bloom* fényudvar (`K7`), és megmaradó `K8 Luma Cut` áttetszőség.

## [v0.8.2-alpha] - 2026-12-06
- **`13. Színeltolás & Neon` finomítás (`effect_id == 12`):**
  - **`K7 Neon Bloom` felerősítve:** 3 gyűrűs 12-tap széles körkörös fényudvar (`0.005..0.062` UV sugár, `16:9` aránykorrekcióval), mintánkénti `max(R,G,B)` küszöbkiemeléssel, így vékony élek és telített színek körül is erősen izzik.
  - **`K8 Luma Cut` → `K8 Kontraszt` (`B verzió`):** `0.25x..3.20x` (`50% = 1.00x` semleges); a közös `Luma Cut` levéve róla.

## [v0.8.3-alpha] - 2026-12-06
- **`14. Halftone & Dot Matrix` teljes újraírás (`effect_id == 13`, `A variáns`):**
  - **Valódi `16:9` aránykorrekció + cellaközpontú mintavétel + anti-aliasing:** Többé nincsenek ellipszisbe nyújtott vagy recésen félbevágott pöttyök.
  - **`K4 Rács Mód` (4 mód):** `Kör` (nyomdai halftone), `LED Fal` (R-G-B alpixeles óriás LED kijelző), `Nyomda` (eltérő szögű R/G/B/CMY rozetta-pontrácsok), `Gyémánt` (45°-os rasztermátrix).
  - **`K1 Pontméret`, `K2 Kontraszt`, `K3 Rács Szög` (`-90°..+90°`), `K6 Szín / Mono`, `K7 Ragyogás`, `K8 Papír / Inverz`:** Fekete LED alap és krémszínű papíron sötét nyomdai képregény-tinta közötti átmenet; a közös `Hue / Sat / Luma Cut` teljesen levéve róla.

## [v0.8.4-alpha] - 2026-12-06
- **`14. Halftone & Dot Matrix` teljes javítás (`effect_id == 13`):**
  - **Cella-határ vágás megszüntetve:** A pöttyök sugara szigorúan `<= 0.47` marad a cellán belül (nincs levágott nyolcszögű csonkolás), az AA szélesség `pxPerCell`-hez igazítva, a világos pontok fényereje kompenzálva (`1.38x`).
  - **`K3 Rács Szög` hardveres `0°` snap:** 7-bites LPD8 (`63/64`) értékekre `50% ± 1.5%` holtsávval pontos `0°`-ra kattan shaderben és UI-n is.
  - **`K4 Rács Mód`:** `Kör` (tökéletes kerek pöttyök), `OLED Kocka` (kerekített sarkú kijelző-pixelek), `Képregény` (eltolt hex/téglafal rács), `Vonal` (teljes sorfelbontású változó vastagságú rasztervonalak). **`K7 Háttér Mix`**: átsütő alapkép a rács mögött az olvashatóságért.

## [v0.8.5-alpha] - 2026-12-06
- **`15. Edge Glow & Neon Kontúr` (`effect_id == 14`, `A variáns`):**
  - **`K1–K5` érintetlenül megtartva:** `Kontúr Fény`, `Vastagság`, `Eredeti Mix`, `Kontúr Szín`, `Wet/Dry`.
  - **`K6 Eredeti Szín` (`0%` = `K4` egyszínű neon ↔ `100%` = élénk forráskép színek), `K7 Neon Bloom` (6-tap körkörös lézeres kontúr-ragyogás), `K8 Zajszűrő` (háttérzaj-küszöbvágás):** A közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.9.0-alpha] - 2026-12-06
- **`16. Strobe & Shutter` teljes újraírás (`effect_id == 15`, `B variáns`, összes 16 effekt befejezve):**
  - **Új `beat_total` uniform (`rhythm_filter.hpp`, `rhythm_filter.cpp`):** Folyamatos BPM-szinkronizált ütemszámláló `fmod(beatPos, 1024.0)` az ütemközi hibátlan villanáshoz.
  - **`K2 Ütem Osztás` (`Kézi (LFO)`, `1/2`, `1/4`, `1/8`, `1/16`, `1/32`):** Külső LFO-vezérelt vagy MIDI/belső BPM órára szinkronizált vágás.
  - **`K4 Strobe Mód`:** `Blackout` (sötét techno kapu), `Xenon Vaku` (túlvezérelt optikai vaku fényudvarral, nem szürke fátyol), `Negatív` (ritmikus inverzió), `Redőny` (ütemre nyíló-csukódó vízszintes/függőleges mechanikus kamera-zár).
  - **`K3 Pulzus`, `K6 Vaku Szín` (ütemenként váltakozó neon klub-vaku), `K7 Lecsengés` (digitális vágás ↔ analóg xenon lefutás), `K8 Random Skip` (`B verzió` — ütemre zárt véletlen villanás-kihagyás):** A közös `Hue / Sat / Luma Cut` levéve róla.

## [v0.10.0-alpha] - 2026-12-06
- **Kibővített LFO hosszok (`1/32`-től `32` ütemig):**
  - `ClockDivision` bővítve `2`, `4`, `8`, `16`, `32` ütemes fokozatokkal (`lfo_engine.*`), monoton zenei `K3 Div` sorrenddel (`1/32 → 1/16 → 1/8 → 1/4T → 1/8D → 1/4 → 1/2 → 1/1 → 2 → 4 → 8 → 16 → 32`, `lpd8_controller.*`, `lpd8_dock.cpp`).
- **Kamera Mix + Keverési módok + Pre/Post FX útválasztás:**
  - **`rhythm_filter.hpp/.cpp`:** Automatikus OBS videóforrás/kamera (`dshow_input`) detektálás, `obs_source_inc_showing` / `dec_showing` életciklus-kezelés, középre igazított `texRenderCam` renderelés rekurzióvédelemmel, valamint `Pre-FX` (`FX: Kamera is!`) és `Post-FX` (`FX: Csak Forrás`) jelút.
  - **`rhythm_fx_chain.effect` (`CameraBlend` technika):** 11 keverési mód (*Normál, Szendvics Add, Screen, Szendvics Multiply, Negatív Különbség, Pozitív Kivonás, Inverz Kivonás, Exclusion, Overlay, Világosabb, Sötétebb*).
  - **`lpd8_dock.hpp/.cpp`:** Kompakt `Kamera:` sáv (`CAM BE/KI`, `Keverés`, `Mix %`, `FX: Csak Forrás / Kamera is!`) és mentés/betöltés OBS beállításokba + JSON presetekbe.

## [v0.10.1-alpha] - 2026-12-06
- **Kamera érzékelés & renderelés javítás:**
  - **Tiszta kameraválasztó:** Eltávolítva az összes irreleváns `Jelenet / Képvetítő / Kép / Spout` elem a `Kamera:` listából; helyette közvetlenül érzékeli a Windows kamerákat (`obs_get_source_properties("dshow_input")` → `video_device_id`) és az OBS-ben lévő `[OBS CAM]` kamerákat.
  - **Privát `dshow_input` életciklus:** `CAM BE` gombra megnyitja a kiválasztott hardver-kamerát (`obs_source_inc_showing` + `obs_source_inc_active`), `CAM KI`-re elengedi.
  - **`CameraBlend` alfa javítás:** Megszüntetve a `b.a == 0` miatti láthatatlan keverési hiba (`renderCameraFrame` átlátszatlan háttértörléssel + `PSCameraBlend` közvetlen `crossfade` keveréssel).

## [v0.10.2-alpha] - 2026-12-06
- **`Kamera:` forráslista kiegészítés (`lpd8_dock.cpp`):** A detektált `[OBS CAM]` és közvetlen Windows `[CAM]` hardver-kamerák maradnak elöl, és alattuk minden más OBS videóforrás (*Kép, Képvetítő, Spout, NDI, Jelenet*) is újra kiválasztható maradt.

## [v0.11.0-alpha] - 2026-12-07
- **Élő Audio BPM Follower (`FOLLOW`) — Ableton Tempo Follower jellegű élőzene-követés (`audio_reactive.*`, `midi_engine.*`, `rhythm_filter.*`):**
  - Lock-free 100 Hz-es multi-band log-compressed onset flux + kick/bass envelope ring buffer (`kFluxSize = 512`) az audio szálon allokáció és mutex nélkül.
  - 3-beat comb autokorreláció parabolikus csúcsinterpolációval + 32-bines ütemfázis-detektor és monoton PLL lágy fáziskorrekció (`updateFallbackClock`), ami megtartja az effektek fázisát hirtelen visszaugrás nélkül.
  - 3 sebesség-tartomány (`70–160 House`, `115–195 DnB`, `65–195 Wide`) az oktáv-tévesztések kivédésére, valamint azonnali `TAP` seed integráció nagy tempóugrásoknál (pl. 125 → 180 BPM).
- **Dedikált MIDI Beállítások & Kontroller Kiosztás Dialógus (`src/ui/midi_settings_dialog.hpp/.cpp`):**
  - Külön ablakba költöztetett `Controller (MIDI In)`, `LED Output (MIDI Out)` és `MIDI Clock Port` választók, valamint `AUTO CH`, `PAD SYNC`, `CC FOCUS` és `Custom Knob CC` opciók.
  - Élő MIDI Monitor + 3 füles szerkeszthető táblázat (`K1–K8 Potik`, `PAD 1–8`, `PROG 1–8`) soronkénti `LEARN` gombokkal, plusz egyedi `.json` kontroller profil mentés / betöltés / gyári Akai LPD8 mk2 visszaállítás.
- **Rendezett felső Studio Vezérlősáv (`lpd8_dock.hpp/.cpp`):**
  - Két átlátható, keretezett studio szekció (`topStudioBox`: Forrás/Audio/Morph/Preset + BPM/TAP/`FOLLOW`/Range/`⚙ MIDI`/`MIDI LEARN`/élő MIDI státusz; és `camStudioBox`: Kamera Mix vezérlők).

## [v0.12.0-alpha] - 2026-12-07
- **BTrack-stílusú Stabil Audio BPM Follower (`audio_reactive.*`, `midi_engine.*`, `rhythm_filter.*`):**
  - Valós OBS mintavételi frekvencia (`obs_get_audio_info`) és sztereó (`ch0+ch1`) bemenet használata (nincs 44.1kHz-es tempó eltolódás vagy féloldalas ütő-vesztés).
  - 200 Hz-es (5 ms) 4-sávos perkusszív onset detektor (`<130 Hz` Kick, `130–1200 Hz`, `1.2–5 kHz`, `>5 kHz` csillapított hi-hat) 8 másodperces (`1600` frame) ablakban.
  - Torzítatlan Pearson-autokorreláció (`N-L` normálással), 4-felharmonikusos comb szűrőbank `0.5 BPM` felbontású hisztogramban, log-Gauss (Rayleigh) tempó súlyozás és oktáv-ugrás gátló.
  - Folyamatos Leaky Tempo Histogram + **Anchor Hiszterézis Zár** (egy számon belül nem ugrálhat ki `±4.5 BPM`-nél jobban zajra, és kiállásoknál/csendben **`HOLD`** módban megtartja a zárolt BPM-et; `TAP` gombbal azonnali újra-horgonyzás).
- **Kompakt Studio Fejléc (`lpd8_dock.cpp`):**
  - A dupla keret és üres nyújtások megszüntetve: egyetlen kompakt `topStudioBox` 3 db szoros `22px`-es sorral, kitöltő `Expanding` listákkal/csúszkával és élő `MIDI` státusz-kapszulával.

## [v0.12.1-alpha] - 2026-12-07
- **Sárga LFO 4 visszajelzés javítása (`rhythm_filter.cpp`, `lpd8_dock.cpp`):** A bipoláris LFO-k (főleg az alapértelmezett `Square` LFO 4) szintmérője `std::abs(...)` miatt konstans `50%`-on állt; most valódi unipoláris kitérést (`0.5 + 0.5 * rawLfo`) mutat, így a sárga LFO 4 sáv tisztán villog ütemre.
- **BPM Follower szigorú Acquisition & Lock állapotgép (`audio_reactive.hpp/.cpp`):**
  - 100 Hz `[0.25, 0.50, 0.25]` simított onset burkoló (`8.0s` ablak) a mikroidőzítési tű-zaj megszüntetésére, torzítatlan hisztogram (`alpha = 0.07`, ~2.9s állandó), dupla/fele oktáv-őrszem és szigorú lock (`±2.5 BPM` 1 mp konszenzus az első lockhoz, max `±4 BPM` mikrokövetés, és `1.48×` fölény `2.4s`-on át zeneváltáshoz).
- **Panel arányok javítása (`lpd8_dock.cpp`):** `AdjustToMinimumContentsLengthWithIcon` a `Forrás` / `Audio` / `Kamera` listákra (hogy a hosszú nevek ne feszítsék szét az alsó panelt), szellősebb `25px`-es felső gombok, illetve tömörített pad/poti chassi (`104×48` pad, `58×58` ModDial).

## [v0.13.0-alpha] - 2026-12-07
- **Valódi 512-pontos Radix-2 STFT SuperFlux BPM Follower (`audio_reactive.hpp/.cpp`):**
  - Előre számított Hann-ablakos 512 pontos FFT (256-os átlapolással, zero heap alloc az audio szálon) + Böck-féle **SuperFlux** szomszéd-bin maximummal, ami frekvencia-tartományban leválasztja a lábdob/pergő tranzienseket a folyamatos bassline-ról és szintiszőnyegről.
- **Letisztított, lényegesen alacsonyabb Dock elrendezés (`lpd8_dock.hpp/.cpp`, `rhythm_filter.cpp`):**
  - Törölve a felesleges `AKAI LPD8 mk2 — RHYTHM FX   PROG 1 | K1–K8 FÓKUSZ...` középső sáv (a sárga pad/edit keret egyedül jelzi a fókuszt).
  - Törölve a bal alsó redundáns `CH 2-9 AUTO`, `PAD: LED SYNC` (már a `⚙ MIDI` dialógusban élnek) és a `HW: P1–P8 (Ch2–9 / PC)` felirat, így megszűnt a `BEAT/BASS/HIGH` fölötti és a potméterek közti üres magassági hézag.
  - Visszaállítva a padok szélessége (`114 px`), hogy az effektnevek ne vágódjanak le, `70–160 (House)` tartomány-lista szélesítve (`128 px`), és `LFO` szintmérőkön aktív `12%` alapjelzés (`• BE` állapotban sosem fekete teljesen).

## [v0.13.1-alpha] - 2026-12-07
- **Valódi arányos responsive hardver-chassi (`lpd8_dock.cpp`):**
  - Eltávolítva az üres jobboldali/alsó `addStretch(1)` kitöltés és a fix `ModDial` / `Pad` méretkorlátok; helyette arányos `Expanding` méretpolitikák (`leftCol=1`, `centerCol=6`, `knobGrid=5`) és középre igazított négyzet-arányos `ModDial::paintEvent` skálázás, valamint szabadon nyúló `MIDI:` státuszsáv a felső sorban. Ha nagyobbra van húzva az ablak, az egész vezérlőfelület együtt nő, nincs fölösleges üres sáv.
- **3 új v0.13 Techno Preset Sablon (`data/presets/`):**
  - `10_dark_berlin_techno.json` (*Dark Berlin Warehouse Techno*), `11_acid_strobe_peak_techno.json` (*Acid Rave & Strobe Peak-Time*), `12_hypnotic_cam_blend_techno.json` (*Kamera Mix `Screen` + 8/16 ütemes hipnotikus minimal*) — kihasználva a `16. Strobe & Shutter` effektet, a `2/4/8/16` ütemes hosszú LFO felépítéseket, a `Kamera Mix` paramétereket és az `audioFollow` (`70–160` House/Techno) beállításokat.
- **20 bővített Techno Preset (`13_`–`32_`) & Önálló Windows Setup EXE (`installer/`, `.github/workflows/build.yml`):**
  - Elkészült 20 önálló Techno preset variáns (`13_industrial_schranz_hammer.json` .. `32_live_dj_set_starter_versatile.json`) az `obs-lpd8-rhythm-fx` v0.13 funkciókra hangolva.
  - Hozzáadva a natív .NET WinForms telepítő (`installer/SetupMain.cs`, `installer/app.manifest`, `installer/build_installer.ps1`), amely beágyazza a DLL-t, a GPU shadert (`rhythm_fx_chain.effect`) és a preset csomagot (`OBS-LPD8-Rhythm-FX-v0.13.1-Setup.exe`).
  - A GitHub Actions CI (`build.yml`) lefordítja a telepítő `.exe`-t, és beleteszi az `obs-lpd8-rhythm-fx-windows-x64.zip` archívumba, valamint közvetlenül is feltölti a `latest` Release-be.

## [v0.13.2-alpha] - 2026-12-08
- **`NOTE` Pad P1-visszaugrás kritikus javítása (`lpd8_controller.hpp`, `rhythm_filter.cpp`, `midi_settings_dialog.cpp`):**
  - Alapértelmezés szerint kikapcsolva az `m_autoChannelSwitch` (`AUTO CH`, `settings_version = 10` migrációval) és a gyári visszaállításban is `false` lett. Korábban amikor a felhasználó `PROG CHNG` módban átváltott pl. `P7`-re, majd visszakapcsolt `NOTE` módba és megnyomott egy padot (Ch 2 = `progChannel[0]`), az `AUTO CH` azonnal visszaugrott `P1`-re. Most a `PROG CHNG` (`P1–P8`) és a `NOTE` / `CC` módváltás teljes egészében megtartja az aktív programot.
- **Telepítő javítása és beemelése a repó gyökerébe (`installer/SetupMain.cs`, `.gitignore`, `README.md`):**
  - Javítva az `OBS Studio fut` dialógus gombkezelése (`obs64` / `obs32` / `obs`), bővítve az OBS útvonalkeresés (Registry `Uninstall`, Steam, több meghajtó), hozzáadva a read-only fájlattribútum-kezelés és célmappa-ellenőrzés.
  - A `OBS-LPD8-Rhythm-FX-v0.13.2-Setup.exe` és `obs-plugins/64bit/obs-lpd8-rhythm-fx.dll` közvetlenül is commitolva a `main` ágba, így a GitHub `<> Code → Download ZIP` csomagból letöltve is rögtön benne van mindkettő.
