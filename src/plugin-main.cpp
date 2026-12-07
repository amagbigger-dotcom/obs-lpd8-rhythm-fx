#include <obs-module.h>
#include "filter/rhythm_filter.hpp"
#include "ui/lpd8_dock.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-lpd8-rhythm-fx", "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
    return "OBS MIDI Clock + 4 LFO + Audio-Reactive Source FX Plugin (Akai LPD8 mk2 Optimized)";
}

bool obs_module_load(void)
{
    obs_rhythm_fx::filter::registerRhythmFilter();
    obs_rhythm_fx::ui::registerLpd8Dock();
    blog(LOG_INFO, "[obs-lpd8-rhythm-fx] Plugin loaded successfully (v0.13.1).");
    return true;
}

void obs_module_unload(void)
{
    obs_rhythm_fx::ui::unregisterLpd8Dock();
    blog(LOG_INFO, "[obs-lpd8-rhythm-fx] Plugin unloaded.");
}
