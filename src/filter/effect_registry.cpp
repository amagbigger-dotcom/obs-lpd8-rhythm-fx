#include "filter/effect_registry.hpp"
#include <algorithm>

namespace obs_rhythm_fx::filter {

const std::array<EffectDescriptor, EffectRegistry::kEffectCount> &EffectRegistry::allEffects()
{
    static const std::array<EffectDescriptor, kEffectCount> kEffects = {{
        {0,  "kaleidoscope",  "01. Kaleidoszkóp (Kaleidoscope)",      {"Szegmensek", "Forgatás", "Zoom", "Középpont"},             {0.35f, 0.00f, 0.50f, 0.50f}},
        {1,  "fisheye",       "02. Halszemoptika (Fisheye)",          {"Torzítás", "Zoom Komp.", "Kromatika", "Középpont"},         {0.65f, 0.50f, 0.30f, 0.50f}},
        {2,  "rgb_grid",      "03. RGB Rács & Színcsatorna",          {"Rács Sűrűség", "Red (Piros)", "Green (Zöld)", "Blue (Kék)"},{0.25f, 1.00f, 0.85f, 1.00f}},
        {3,  "wave_warp",     "04. Hullámtorzító (Wave Warp)",        {"Amplitúdó", "Frekvencia", "Fázis", "Radiális Mix"},         {0.40f, 0.50f, 0.30f, 0.20f}},
        {4,  "pixelate",      "05. Pixelate & Mozaik",                {"Pixelméret", "Rácsvonal", "Kerekítés", "Színkvantálás"},    {0.30f, 0.20f, 0.00f, 0.00f}},
        {5,  "rgb_split",     "06. RGB Eltolás (Chromatic Split)",    {"Távolság", "Szög", "Radiális Split", "Csatorna Fázis"},     {0.35f, 0.00f, 0.40f, 0.00f}},
        {6,  "slice_glitch",  "07. Cyber Slice Glitch",               {"Intenzitás", "Elcsúszás", "Blokk Zaj", "Inverzió"},         {0.45f, 0.50f, 0.30f, 0.10f}},
        {7,  "swirl",         "08. Örvény (Swirl / Twirl)",           {"Csavarás", "Hatósugár", "Zoom Húzás", "Középpont"},         {0.40f, 0.60f, 0.20f, 0.50f}},
        {8,  "quad_mirror",   "09. Tükör & Szimmetria",               {"Tükörmód", "Eltolás (Pan)", "Forgatás", "Nagyítás"},        {0.60f, 0.50f, 0.00f, 0.50f}},
        {9,  "beat_zoom",     "10. Zoom & Kamera Rázás",              {"Zoom Pulzus", "Rázás (Shake)", "Forgatás", "Motion Blur"},  {0.40f, 0.15f, 0.00f, 0.20f}},
        {10, "crt_vhs",       "11. CRT & VHS Szalag",                 {"Scanline", "Szalag Tracking", "Zaj (Noise)", "Színvérzés"}, {0.45f, 0.30f, 0.25f, 0.40f}},
        {11, "tunnel",        "12. Tunnel / Végtelen Zoom",           {"Mélység", "Forgatás", "Perspektíva", "Köd / Sötétítés"},    {0.40f, 0.20f, 0.30f, 0.20f}},
        {12, "hue_solarize",  "13. Színeltolás & Neon",               {"Hue Forgatás", "Szaturáció", "Solarize", "Kontraszt"},      {0.20f, 0.70f, 0.00f, 0.50f}},
        {13, "halftone",      "14. Halftone & Dot Matrix",            {"Pontrács", "Kontraszt", "Rács Szög", "Színes/Mono Mix"},    {0.50f, 0.60f, 0.25f, 0.80f}},
        {14, "edge_glow",     "15. Edge Glow & Neon Kontúr",          {"Kontúr Fény", "Vastagság", "Eredeti Mix", "Kontúr Szín"},   {0.70f, 0.30f, 0.40f, 0.50f}},
        {15, "strobe_shutter","16. Strobe & Shutter",                 {"Villogás Mélység", "Invert Arány", "Lecsengés", "Fehér/Fekete"}, {0.50f, 0.20f, 0.40f, 0.50f}}
    }};
    return kEffects;
}

const EffectDescriptor &EffectRegistry::getEffect(int id)
{
    int clamped = std::clamp(id, 0, kEffectCount - 1);
    return allEffects()[clamped];
}

} // namespace obs_rhythm_fx::filter
