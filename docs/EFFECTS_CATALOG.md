# A 16 Vizuális Effekt Katalógusa (`EFFECTS_CATALOG.md`)

Minden effekt 4 normalizált (`0.0 .. 1.0`) paraméterrel (`P1, P2, P3, P4`) rendelkezik, amelyeket a potméterek, a 4 LFO és az Audio Beat/Band modulátorok együttesen vezérelhetnek.

| ID | Kódnév | Magyar Név | P1 (Fő / K5–K8) | P2 | P3 | P4 |
|---|---|---|---|---|---|---|
| 0 | `kaleidoscope` | **Kaleidoszkóp** | Szegmensek (2–16) | Forgatási szög | Zoom / Lépték | Középpont eltolás |
| 1 | `fisheye` | **Halszemoptika** | Torzítás (Barrel/Pin) | Zoom kompenzáció | Szél kromatika | Középpont eltolás |
| 2 | `rgb_grid` | **RGB Rács & Színcsatorna** | Rács felosztás (1–16) | **Red (Piros) szint** | **Green (Zöld) szint** | **Blue (Kék) szint** |
| 3 | `wave_warp` | **Hullámtorzító** | Hullám amplitúdó | Hullámsűrűség | Fázis / Áramlás | Radiális keverés |
| 4 | `pixelate` | **Pixelate & Mozaik** | Pixelméret | Rácsvonal vastagság | Kör alakú maszk | Színkvantálás |
| 5 | `rgb_split` | **RGB Eltolás** | Eltolás távolság | Eltolás szöge | Radiális zoom split | Csatorna fázis |
| 6 | `slice_glitch` | **Cyber Slice Glitch** | Glitch intenzitás | Vízszintes elcsúszás | Blokkos zaj | Inverzió arány |
| 7 | `swirl` | **Örvény (Swirl)** | Csavarás szöge | Hatósugár | Zoom húzás | Középpont eltolás |
| 8 | `quad_mirror` | **Tükör & Szimmetria** | Tükörmód (X/Y/4/Diag) | Kép eltolás (Pan) | Forgatás | Nagyítás (Scale) |
| 9 | `beat_zoom` | **Zoom & Kamera Rázás** | Zoom pulzálás | Kamera rázás (Shake) | Forgatás (Roll) | Sugárirányú blur |
| 10 | `crt_vhs` | **CRT & VHS Szalag** | Scanline erősség | Szalag-hullámzás | Zaj / Szemcse | Színvérzés (Bleed) |
| 11 | `tunnel` | **Tunnel / Végtelen Zoom** | Mélység / Sebesség | Réteg forgatás | Perspektíva ív | Köd / Sötétítés |
| 12 | `hue_solarize` | **Színeltolás & Neon** | Hue forgatás | Szaturáció | Solarize küszöb | Kontraszt |
| 13 | `halftone` | **Halftone & Dot Matrix** | Pontrács sűrűség | Kontraszt | Rács szöge | Színes / Mono mix |
| 14 | `edge_glow` | **Edge Glow & Neon Kontúr** | Kontúr fényerő | Küszöb / Vastagság | Eredeti kép mix | Kontúr szín (Hue) |
| 15 | `strobe_shutter` | **Strobe & Shutter** | Kapu / Villogás mélység | Negatív invert arány | Lecsengés görbe | Fehér / Fekete vaku |
