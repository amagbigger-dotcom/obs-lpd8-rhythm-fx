#include "filter/effect_registry.hpp"
#include <algorithm>

namespace obs_rhythm_fx::filter {

const std::array<EffectDescriptor, EffectRegistry::kEffectCount> &EffectRegistry::allEffects()
{
    static const std::array<EffectDescriptor, kEffectCount> kEffects = {{
        {0,  "kaleidoscope",  "01. Kaleidoszkóp (Kaleidoscope)",      {"Szeletek", "Zoom", "X Eltolás", "Y Eltolás", "Wet/Dry", "Hue", "Sat", "Twist"},               {0.30f, 0.45f, 0.50f, 0.50f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {1,  "fisheye",       "02. Halszemoptika (Fisheye)",          {"Torzítás", "Zoom", "Kromatika", "Lencse Keret", "Wet/Dry", "Hue", "Sat", "Luma Cut"},         {0.72f, 0.50f, 0.30f, 0.00f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {2,  "rgb_grid",      "03. RGB Rács & Videófal",              {"Rács Sűrűség", "Csempe RGB", "Modul Keret", "Sor Futás", "Wet/Dry", "Hue", "Sat", "Oszlop Futás"},         {0.30f, 0.35f, 0.25f, 0.50f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {3,  "wave_warp",     "04. Hullámtorzító (Wave Warp)",        {"Amplitúdó", "Frekvencia", "Fázis", "Hullám Mód", "Wet/Dry", "Sebesség", "Közép ↔ Szél", "Kromatika"},   {0.40f, 0.35f, 0.00f, 0.00f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {4,  "pixelate",      "05. Pixelate & Mozaik",                {"Pixelméret", "Rácsvonal", "Kerekítés", "Színkvantálás", "Wet/Dry", "Tégla Eltolás", "Kocka Arány", "3D Csempe"}, {0.30f, 0.20f, 0.00f, 0.00f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {5,  "rgb_split",     "06. RGB Eltolás (Chromatic Split)",    {"Távolság", "Szög", "Radiális", "Hullám RGB", "Wet/Dry", "Glitch Csíkok", "RGB Forgatás", "Neon Szegély"},      {0.35f, 0.00f, 0.25f, 0.00f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {6,  "slice_glitch",  "07. Cyber Slice Glitch",               {"Sáv Sűrűség", "X Törés", "Blokk Glitch", "Inverzió", "Wet/Dry", "Ütem Lépés", "Oszlop Törés", "Digitális Zaj"},  {0.40f, 0.45f, 0.30f, 0.15f, 1.00f, 0.35f, 0.50f, 0.15f}},
        {7,  "swirl",         "08. Örvény (Swirl / Twirl)",           {"Csavarás", "Hatósugár", "Beszívás", "Spirál Karok", "Wet/Dry", "Kromatika", "Zoom", "Fekete Lyuk"},      {0.70f, 0.65f, 0.55f, 0.00f, 1.00f, 0.00f, 0.50f, 0.00f}},
        {8,  "quad_mirror",   "09. Tükör & Szimmetria",               {"Tükörmód", "Eltolás", "Forgatás", "Zoom", "Wet/Dry", "Csempe", "Kromatika", "Tükör Inverz"},          {0.68f, 0.50f, 0.50f, 0.50f, 1.00f, 0.00f, 0.00f, 0.00f}},
        {9,  "beat_zoom",     "10. Zoom & Kamera Rázás",              {"Zoom", "Rázás", "Forgatás", "Motion Blur", "Wet/Dry", "Rázás Seb.", "Kromatika", "Vignetta"},           {0.25f, 0.15f, 0.50f, 0.20f, 1.00f, 0.45f, 0.20f, 0.25f}},
        {10, "crt_vhs",       "11. CRT & VHS Szalag",                 {"Scanline", "VHS Tracking", "Szalag Zaj", "Színvérzés", "Wet/Dry", "CRT Görbület", "Szalag Kopás", "Analóg Kazetta"},   {0.45f, 0.25f, 0.20f, 0.40f, 1.00f, 0.35f, 0.20f, 0.30f}},
        {11, "tunnel",        "12. Tunnel / Végtelen Zoom",           {"Zoom Fázis", "Sűrűség", "Forgatás", "Alagút Forma", "Wet/Dry", "Auto Repülés", "Mélység Köd", "Áttetsző / RGB"},    {0.00f, 0.45f, 0.50f, 0.10f, 1.00f, 0.62f, 0.40f, 0.20f}},
        {12, "hue_solarize",  "13. Színeltolás & Neon",               {"Hue Forgatás", "Telítettség", "Solarize", "Szín Mód", "Wet/Dry", "Posterize", "Neon Bloom", "Kontraszt"},            {0.15f, 0.65f, 0.00f, 0.10f, 1.00f, 0.00f, 0.45f, 0.50f}},
        {13, "halftone",      "14. Halftone & Dot Matrix",            {"Pontméret", "Kontraszt", "Rács Szög", "Rács Mód", "Wet/Dry", "Szín / Mono", "Háttér Mix", "Papír / Inverz"},     {0.35f, 0.50f, 0.50f, 0.05f, 1.00f, 0.90f, 0.20f, 0.00f}},
        {14, "edge_glow",     "15. Edge Glow & Neon Kontúr",          {"Kontúr Fény", "Vastagság", "Eredeti Mix", "Kontúr Szín", "Wet/Dry", "Eredeti Szín", "Neon Bloom", "Zajszűrő"},      {0.70f, 0.30f, 0.40f, 0.50f, 1.00f, 0.00f, 0.35f, 0.15f}},
        {15, "strobe_shutter","16. Strobe & Shutter",                 {"Strobe Erő", "Ütem Osztás", "Pulzus", "Strobe Mód", "Wet/Dry", "Vaku Szín", "Lecsengés", "Random Skip"},              {0.85f, 0.40f, 0.22f, 0.30f, 1.00f, 0.00f, 0.55f, 0.00f}}
    }};
    return kEffects;
}

const EffectDescriptor &EffectRegistry::getEffect(int id)
{
    int clamped = std::clamp(id, 0, kEffectCount - 1);
    return allEffects()[clamped];
}

} // namespace obs_rhythm_fx::filter
