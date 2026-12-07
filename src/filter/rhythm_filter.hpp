#pragma once

#include <obs-module.h>
#include "midi/midi_engine.hpp"
#include "midi/lpd8_controller.hpp"
#include "modulation/lfo_engine.hpp"
#include "modulation/audio_reactive.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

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
    gs_eparam_t *paramAddGlow = nullptr;
    gs_eparam_t *paramBoost = nullptr;
    gs_eparam_t *paramMask = nullptr;
    gs_eparam_t *paramCrossfade = nullptr;
    gs_eparam_t *paramCamBlendMode = nullptr;
    gs_eparam_t *paramBlendImage = nullptr;
    gs_eparam_t *paramTime = nullptr;
    gs_eparam_t *paramBeatPhase = nullptr;
    gs_eparam_t *paramBeatTotal = nullptr;
    gs_eparam_t *paramAudioBass = nullptr;
    gs_eparam_t *paramAudioMid = nullptr;
    gs_eparam_t *paramAudioHigh = nullptr;
    gs_eparam_t *paramTexelSize = nullptr;

    gs_texrender_t *texRenderA = nullptr;
    gs_texrender_t *texRenderB = nullptr;
    gs_texrender_t *texRenderInput = nullptr;
    gs_texrender_t *texRenderCam = nullptr;
    gs_texrender_t *texRenderComp = nullptr;
    gs_texrender_t *texRenderOld = nullptr;
    gs_texrender_t *texRenderNew = nullptr;

    midi::MidiEngine midiEngine;
    midi::Lpd8Controller lpd8;
    mod::LfoEngine lfoEngine;
    mod::LfoEngine prevLfoEngine;
    mod::AudioReactiveEngine audioEngine;
    std::array<mod::AudioRouting, 2> audioRoutings;

    obs_source_t *audioTapSource = nullptr;
    std::string audioSourceName;
    std::atomic<uint32_t> audioSampleRate{48000};
    std::atomic<uint32_t> audioChannels{2};
    mutable std::mutex camMutex;
    obs_source_t *camTapSource = nullptr;
    bool camShowingInc = false;
    bool camActiveInc = false;
    bool camIsPrivate = false;
    bool camRendering = false;
    std::string camSourceName;
    std::atomic<bool> camEnabled{false};
    std::atomic<int> camBlendMode{0};
    std::atomic<float> camMix{0.50f};
    std::atomic<bool> camPreFx{false};
    std::string midiDeviceName;
    std::string midiOutDeviceName;
    std::string clockDeviceName;
    bool initializedFromSettings = false;

    float totalTimeSec = 0.0f;
    float tempoFollowAccumSec = 0.0f;
    // Computed final parameters for the 4 active slots [slot][0..7]
    std::array<std::array<float, 8>, 4> evaluatedParams{};
    std::array<float, 4> renderSlotFades{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<int, 4> renderSlotEffectIds{0, 1, 2, 9};

    // Outgoing state during beat-synced Program/Effect crossfade
    bool morphInitialized = false;
    bool morphActive = false;
    int targetProg = 0;
    int fromProg = -1;
    float progMorph = 1.0f;
    float morphAlpha = 1.0f;
    std::array<std::array<float, 4>, 8> slotFade{};
    std::array<std::array<int, 4>, 8> lastObservedEffects{};
    std::array<float, 4> fromFades{};
    std::array<int, 4> fromEffectIds{};
    std::array<std::array<float, 8>, 4> fromEvaluatedParams{};

    std::array<std::array<std::atomic<float>, 8>, 4> displayModParams{};
    std::array<std::atomic<float>, 4> evaluatedLfoValues{};
};

struct FilterInstanceInfo {
    RhythmFilterContext *ctx = nullptr;
    std::string label;
    bool parentActive = false;
};

struct HardwareCameraInfo {
    std::string friendlyName;
    std::string deviceId;
};

std::vector<HardwareCameraInfo> enumerateHardwareCameras();

void registerRhythmFilter();
RhythmFilterContext *getActiveFilterContext();
std::vector<FilterInstanceInfo> listFilterInstances();
void setActiveFilterContext(RhythmFilterContext *ctx, bool pinnedByUser = true);

// Thread-safe helpers called from UI Dock
void setFilterMidiDevice(RhythmFilterContext *ctx, int deviceIndex);
void setFilterMidiOutDevice(RhythmFilterContext *ctx, int outDeviceIndex);
void setFilterClockDevice(RhythmFilterContext *ctx, int clockDeviceIndex);
void setFilterAudioSource(RhythmFilterContext *ctx, const char *sourceName);
void setFilterAudioFollow(RhythmFilterContext *ctx, bool enabled);
void setFilterAudioFollowRange(RhythmFilterContext *ctx, int rangeMode);
void saveFilterSettings(RhythmFilterContext *ctx);
void setFilterCameraSource(RhythmFilterContext *ctx, const char *sourceName);
void setFilterCameraEnabled(RhythmFilterContext *ctx, bool enabled);
void setFilterCameraBlendMode(RhythmFilterContext *ctx, int mode);
void setFilterCameraMix(RhythmFilterContext *ctx, float mix);
void setFilterCameraPreFx(RhythmFilterContext *ctx, bool preFx);

} // namespace obs_rhythm_fx::filter
