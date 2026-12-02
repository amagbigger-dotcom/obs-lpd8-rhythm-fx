#pragma once

#include <obs-module.h>
#include "midi/midi_engine.hpp"
#include "midi/lpd8_controller.hpp"
#include "modulation/lfo_engine.hpp"
#include "modulation/audio_reactive.hpp"
#include <array>
#include <atomic>
#include <string>

namespace obs_rhythm_fx::filter {

struct RhythmFilterContext {
    obs_source_t *source = nullptr;

    gs_effect_t *effect = nullptr;
    gs_eparam_t *paramImage = nullptr;
    gs_eparam_t *paramEffectId = nullptr;
    gs_eparam_t *paramP1 = nullptr;
    gs_eparam_t *paramP2 = nullptr;
    gs_eparam_t *paramP3 = nullptr;
    gs_eparam_t *paramP4 = nullptr;
    gs_eparam_t *paramWetDry = nullptr;
    gs_eparam_t *paramTime = nullptr;
    gs_eparam_t *paramBeatPhase = nullptr;
    gs_eparam_t *paramAudioBass = nullptr;
    gs_eparam_t *paramAudioMid = nullptr;
    gs_eparam_t *paramAudioHigh = nullptr;
    gs_eparam_t *paramTexelSize = nullptr;

    gs_texrender_t *texRenderA = nullptr;
    gs_texrender_t *texRenderB = nullptr;

    midi::MidiEngine midiEngine;
    midi::Lpd8Controller lpd8;
    mod::LfoEngine lfoEngine;
    mod::AudioReactiveEngine audioEngine;
    std::array<mod::AudioRouting, 2> audioRoutings;

    obs_source_t *audioTapSource = nullptr;
    std::string audioSourceName;
    bool initializedFromSettings = false;

    float totalTimeSec = 0.0f;
    // Computed final parameters for the 4 active slots [slot][0..7]
    std::array<std::array<float, 8>, 4> evaluatedParams{};
    std::array<std::array<std::atomic<float>, 8>, 4> displayModParams{};
    std::array<std::atomic<float>, 4> evaluatedLfoValues{};
};

void registerRhythmFilter();
RhythmFilterContext *getActiveFilterContext();

// Thread-safe helpers called from UI Dock
void setFilterMidiDevice(RhythmFilterContext *ctx, int deviceIndex);
void setFilterClockDevice(RhythmFilterContext *ctx, int clockDeviceIndex);
void setFilterAudioSource(RhythmFilterContext *ctx, const char *sourceName);

} // namespace obs_rhythm_fx::filter
