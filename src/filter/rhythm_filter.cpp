#include "filter/rhythm_filter.hpp"
#include "filter/effect_registry.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::filter {

static std::atomic<RhythmFilterContext *> g_activeFilterContext{nullptr};

namespace {

void audioCaptureCallback(void *param, obs_source_t *, const struct audio_data *audioData, bool muted)
{
    auto *ctx = static_cast<RhythmFilterContext *>(param);
    if (!ctx || muted || !audioData || !audioData->data[0] || audioData->frames == 0)
        return;

    const float *ch0 = reinterpret_cast<const float *>(audioData->data[0]);
    ctx->audioEngine.processAudioBuffer(ch0, audioData->frames, 48000);
}

void attachAudioSource(RhythmFilterContext *ctx, const char *sourceName)
{
    if (ctx->audioTapSource) {
        obs_source_remove_audio_capture_callback(ctx->audioTapSource, audioCaptureCallback, ctx);
        obs_source_release(ctx->audioTapSource);
        ctx->audioTapSource = nullptr;
    }

    ctx->audioSourceName = sourceName ? sourceName : "";
    if (ctx->audioSourceName.empty())
        return;

    obs_source_t *src = obs_get_source_by_name(ctx->audioSourceName.c_str());
    if (src) {
        obs_source_add_audio_capture_callback(src, audioCaptureCallback, ctx);
        ctx->audioTapSource = src;
    }
}

void saveProgramToSettings(const RhythmFilterContext *ctx, obs_data_t *settings)
{
    obs_data_set_int(settings, "midi_device", ctx->midiEngine.currentDeviceIndex());
    obs_data_set_int(settings, "clock_device", ctx->midiEngine.currentClockDeviceIndex());
    obs_data_set_double(settings, "internal_bpm", ctx->midiEngine.getInternalBpm());
    obs_data_set_int(settings, "active_program", ctx->lpd8.getActiveProgram());
    obs_data_set_int(settings, "settings_version", 5);
    obs_data_set_bool(settings, "auto_ch_switch", ctx->lpd8.isAutoChannelSwitch());
    obs_data_set_bool(settings, "pad_sync_mode", ctx->lpd8.isPadSyncMode());
    obs_data_set_bool(settings, "pc_focus_mode", ctx->lpd8.isPcFocusMode());
    obs_data_set_string(settings, "audio_source", ctx->audioSourceName.c_str());

    const auto &map = ctx->lpd8.mapping();
    obs_data_set_bool(settings, "custom_knob_map", map.customKnobMap.load(std::memory_order_acquire));
    for (int i = 0; i < 4; ++i) {
        std::string idx = std::to_string(i);
        obs_data_set_int(settings, ("map_prog_" + idx).c_str(), map.progChangeVal[i].load(std::memory_order_acquire));
        obs_data_set_int(settings, ("map_prog_type_" + idx).c_str(), map.progTriggerType[i].load(std::memory_order_acquire));
        obs_data_set_bool(settings, ("map_prog_learned_" + idx).c_str(), map.progLearned[i].load(std::memory_order_acquire));
        obs_data_set_int(settings, ("map_prog_ch_" + idx).c_str(), map.progChannel[i].load(std::memory_order_acquire));
    }
    for (int i = 0; i < 8; ++i) {
        std::string idx = std::to_string(i);
        obs_data_set_int(settings, ("map_pad_note_" + idx).c_str(), map.padNote[i].load(std::memory_order_acquire));
        obs_data_set_int(settings, ("map_pad_cc_" + idx).c_str(), map.padCc[i].load(std::memory_order_acquire));
        obs_data_set_int(settings, ("map_knob_cc_" + idx).c_str(), map.knobCc[i].load(std::memory_order_acquire));
    }

    for (int p = 0; p < midi::Lpd8Controller::kNumPrograms; ++p) {
        const auto &prog = ctx->lpd8.program(p);
        std::string pPrefix = "prog" + std::to_string(p) + "_";

        for (int s = 0; s < 4; ++s) {
            std::string sPrefix = pPrefix + "slot" + std::to_string(s) + "_";
            obs_data_set_int(settings, (sPrefix + "effect").c_str(), prog.slotEffectId[s].load(std::memory_order_acquire));
            obs_data_set_bool(settings, (sPrefix + "enabled").c_str(), prog.slotEnabled[s].load(std::memory_order_acquire));
            for (int k = 0; k < 8; ++k) {
                obs_data_set_double(settings, (sPrefix + "p" + std::to_string(k)).c_str(),
                                    prog.slotParams[s][k].load(std::memory_order_acquire));
            }
        }

        for (int l = 0; l < 4; ++l) {
            std::string lPrefix = pPrefix + "lfo" + std::to_string(l) + "_";
            const auto &lfo = prog.lfos[l];
            obs_data_set_bool(settings, (lPrefix + "enabled").c_str(), lfo.enabled.load(std::memory_order_acquire));
            obs_data_set_double(settings, (lPrefix + "depth").c_str(), lfo.depth.load(std::memory_order_acquire));
            obs_data_set_int(settings, (lPrefix + "wave").c_str(), lfo.waveform.load(std::memory_order_acquire));
            obs_data_set_int(settings, (lPrefix + "div").c_str(), lfo.division.load(std::memory_order_acquire));
            obs_data_set_double(settings, (lPrefix + "phase").c_str(), lfo.phaseOffset.load(std::memory_order_acquire));
            obs_data_set_double(settings, (lPrefix + "shape").c_str(), lfo.shape.load(std::memory_order_acquire));
            obs_data_set_double(settings, (lPrefix + "smooth").c_str(), lfo.smoothing.load(std::memory_order_acquire));
            obs_data_set_double(settings, (lPrefix + "drift").c_str(), lfo.drift.load(std::memory_order_acquire));
            obs_data_set_double(settings, (lPrefix + "audiomix").c_str(), lfo.audioSyncMix.load(std::memory_order_acquire));
            obs_data_set_bool(settings, (lPrefix + "bipolar").c_str(), lfo.bipolar.load(std::memory_order_acquire));

            for (int s = 0; s < 4; ++s) {
                for (int k = 0; k < 8; ++k) {
                    float m = prog.modMatrix[l][s][k].load(std::memory_order_acquire);
                    std::string mKey = lPrefix + "mod_" + std::to_string(s) + "_" + std::to_string(k);
                    obs_data_set_double(settings, mKey.c_str(), m);
                }
            }
        }
    }
}

void loadProgramsFromSettings(RhythmFilterContext *ctx, obs_data_t *settings)
{
    auto &map = ctx->lpd8.mapping();
    if (obs_data_has_user_value(settings, "custom_knob_map"))
        map.customKnobMap.store(obs_data_get_bool(settings, "custom_knob_map"), std::memory_order_release);
    long long cfgVer = obs_data_get_int(settings, "settings_version");
    for (int i = 0; i < 4; ++i) {
        std::string idx = std::to_string(i);
        if (obs_data_has_user_value(settings, ("map_prog_" + idx).c_str()))
            map.progChangeVal[i].store(static_cast<int>(obs_data_get_int(settings, ("map_prog_" + idx).c_str())), std::memory_order_release);
        if (obs_data_has_user_value(settings, ("map_prog_type_" + idx).c_str()))
            map.progTriggerType[i].store(static_cast<int>(obs_data_get_int(settings, ("map_prog_type_" + idx).c_str())), std::memory_order_release);
        if (obs_data_has_user_value(settings, ("map_prog_learned_" + idx).c_str()))
            map.progLearned[i].store(obs_data_get_bool(settings, ("map_prog_learned_" + idx).c_str()), std::memory_order_release);
        if (cfgVer >= 3 && obs_data_has_user_value(settings, ("map_prog_ch_" + idx).c_str()))
            map.progChannel[i].store(static_cast<int>(obs_data_get_int(settings, ("map_prog_ch_" + idx).c_str())), std::memory_order_release);
        else
            map.progChannel[i].store(1 + i, std::memory_order_release);
    }
    for (int i = 0; i < 8; ++i) {
        std::string idx = std::to_string(i);
        if (obs_data_has_user_value(settings, ("map_pad_note_" + idx).c_str()))
            map.padNote[i].store(static_cast<int>(obs_data_get_int(settings, ("map_pad_note_" + idx).c_str())), std::memory_order_release);
        if (obs_data_has_user_value(settings, ("map_pad_cc_" + idx).c_str()))
            map.padCc[i].store(static_cast<int>(obs_data_get_int(settings, ("map_pad_cc_" + idx).c_str())), std::memory_order_release);
        if (obs_data_has_user_value(settings, ("map_knob_cc_" + idx).c_str()))
            map.knobCc[i].store(static_cast<int>(obs_data_get_int(settings, ("map_knob_cc_" + idx).c_str())), std::memory_order_release);
    }

    ctx->lpd8.setActiveProgram(static_cast<int>(obs_data_get_int(settings, "active_program")));
    if (cfgVer < 3) {
        ctx->lpd8.setAutoChannelSwitch(true);
    } else {
        ctx->lpd8.setAutoChannelSwitch(obs_data_get_bool(settings, "auto_ch_switch"));
    }
    if (cfgVer < 4) {
        ctx->lpd8.setPadSyncMode(true);
    } else {
        ctx->lpd8.setPadSyncMode(obs_data_get_bool(settings, "pad_sync_mode"));
    }
    if (cfgVer < 5) {
        ctx->lpd8.setPcFocusMode(true);
    } else {
        ctx->lpd8.setPcFocusMode(obs_data_get_bool(settings, "pc_focus_mode"));
    }

    for (int p = 0; p < midi::Lpd8Controller::kNumPrograms; ++p) {
        auto &prog = ctx->lpd8.program(p);
        std::string pPrefix = "prog" + std::to_string(p) + "_";

        for (int s = 0; s < 4; ++s) {
            std::string sPrefix = pPrefix + "slot" + std::to_string(s) + "_";
            if (obs_data_has_user_value(settings, (sPrefix + "effect").c_str()))
                prog.slotEffectId[s].store(static_cast<int>(obs_data_get_int(settings, (sPrefix + "effect").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (sPrefix + "enabled").c_str()))
                prog.slotEnabled[s].store(obs_data_get_bool(settings, (sPrefix + "enabled").c_str()), std::memory_order_release);
            for (int k = 0; k < 8; ++k) {
                std::string key = sPrefix + "p" + std::to_string(k);
                if (obs_data_has_user_value(settings, key.c_str())) {
                    prog.slotParams[s][k].store(static_cast<float>(obs_data_get_double(settings, key.c_str())), std::memory_order_release);
                }
            }
        }

        for (int l = 0; l < 4; ++l) {
            std::string lPrefix = pPrefix + "lfo" + std::to_string(l) + "_";
            auto &lfo = prog.lfos[l];
            if (obs_data_has_user_value(settings, (lPrefix + "enabled").c_str()))
                lfo.enabled.store(obs_data_get_bool(settings, (lPrefix + "enabled").c_str()), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "depth").c_str()))
                lfo.depth.store(static_cast<float>(obs_data_get_double(settings, (lPrefix + "depth").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "wave").c_str()))
                lfo.waveform.store(static_cast<int>(obs_data_get_int(settings, (lPrefix + "wave").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "div").c_str()))
                lfo.division.store(static_cast<int>(obs_data_get_int(settings, (lPrefix + "div").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "phase").c_str()))
                lfo.phaseOffset.store(static_cast<float>(obs_data_get_double(settings, (lPrefix + "phase").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "shape").c_str()))
                lfo.shape.store(static_cast<float>(obs_data_get_double(settings, (lPrefix + "shape").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "smooth").c_str()))
                lfo.smoothing.store(static_cast<float>(obs_data_get_double(settings, (lPrefix + "smooth").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "drift").c_str()))
                lfo.drift.store(static_cast<float>(obs_data_get_double(settings, (lPrefix + "drift").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "audiomix").c_str()))
                lfo.audioSyncMix.store(static_cast<float>(obs_data_get_double(settings, (lPrefix + "audiomix").c_str())), std::memory_order_release);
            if (obs_data_has_user_value(settings, (lPrefix + "bipolar").c_str()))
                lfo.bipolar.store(obs_data_get_bool(settings, (lPrefix + "bipolar").c_str()), std::memory_order_release);

            for (int s = 0; s < 4; ++s) {
                for (int k = 0; k < 8; ++k) {
                    std::string mKey = lPrefix + "mod_" + std::to_string(s) + "_" + std::to_string(k);
                    if (obs_data_has_user_value(settings, mKey.c_str())) {
                        prog.modMatrix[l][s][k].store(static_cast<float>(obs_data_get_double(settings, mKey.c_str())), std::memory_order_release);
                    }
                }
            }
        }
    }
}

const char *filterGetName(void *)
{
    return "OBS LPD8 Rhythm FX";
}

void filterUpdate(void *data, obs_data_t *settings)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    if (!ctx)
        return;

    int midiDev = static_cast<int>(obs_data_get_int(settings, "midi_device"));
    if (!ctx->initializedFromSettings && midiDev < 0) {
        int autoDev = midi::MidiEngine::findLpd8DeviceIndex();
        if (autoDev >= 0) {
            midiDev = autoDev;
            obs_data_set_int(settings, "midi_device", autoDev);
        }
    }
    if (midiDev != ctx->midiEngine.currentDeviceIndex()) {
        if (midiDev >= 0)
            ctx->midiEngine.openDevice(midiDev);
        else
            ctx->midiEngine.closeDevice();
    }

    int clockDev = static_cast<int>(obs_data_get_int(settings, "clock_device"));
    if (clockDev != ctx->midiEngine.currentClockDeviceIndex() || !ctx->initializedFromSettings) {
        ctx->midiEngine.openClockDevice(clockDev);
    }

    ctx->midiEngine.setInternalBpm(obs_data_get_double(settings, "internal_bpm"));
    ctx->audioEngine.setSensitivity(static_cast<float>(obs_data_get_double(settings, "audio_sensitivity")));

    const char *audioSrc = obs_data_get_string(settings, "audio_source");
    if (ctx->audioSourceName != (audioSrc ? audioSrc : "")) {
        attachAudioSource(ctx, audioSrc);
    }

    if (!ctx->initializedFromSettings) {
        loadProgramsFromSettings(ctx, settings);
        ctx->initializedFromSettings = true;
    }

    // Global Audio Routings
    for (int r = 0; r < 2; ++r) {
        std::string prefix = "audio_mod" + std::to_string(r) + "_";
        ctx->audioRoutings[r].source = static_cast<mod::AudioModSource>(obs_data_get_int(settings, (prefix + "src").c_str()));
        ctx->audioRoutings[r].amount = static_cast<float>(obs_data_get_double(settings, (prefix + "amt").c_str()));
        ctx->audioRoutings[r].targetSlot = static_cast<int>(obs_data_get_int(settings, (prefix + "slot").c_str()));
        ctx->audioRoutings[r].targetParam = static_cast<int>(obs_data_get_int(settings, (prefix + "param").c_str()));
    }
}

void filterSave(void *data, obs_data_t *settings)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    if (!ctx)
        return;
    saveProgramToSettings(ctx, settings);
}

void *filterCreate(obs_data_t *settings, obs_source_t *source)
{
    auto *ctx = new RhythmFilterContext();
    ctx->source = source;

    ctx->midiEngine.setEventCallback([ctx](const midi::MidiMessage &msg) {
        ctx->lpd8.processMidiMessage(msg);
    });

    char *effectPath = obs_module_file("effects/rhythm_fx_chain.effect");
    obs_enter_graphics();
    ctx->effect = gs_effect_create_from_file(effectPath, nullptr);
    if (ctx->effect) {
        ctx->paramImage     = gs_effect_get_param_by_name(ctx->effect, "image");
        ctx->paramEffectId  = gs_effect_get_param_by_name(ctx->effect, "effect_id");
        ctx->paramP1        = gs_effect_get_param_by_name(ctx->effect, "p1");
        ctx->paramP2        = gs_effect_get_param_by_name(ctx->effect, "p2");
        ctx->paramP3        = gs_effect_get_param_by_name(ctx->effect, "p3");
        ctx->paramP4        = gs_effect_get_param_by_name(ctx->effect, "p4");
        ctx->paramWetDry    = gs_effect_get_param_by_name(ctx->effect, "wet_dry");
        ctx->paramTime      = gs_effect_get_param_by_name(ctx->effect, "time_sec");
        ctx->paramBeatPhase = gs_effect_get_param_by_name(ctx->effect, "beat_phase");
        ctx->paramAudioBass = gs_effect_get_param_by_name(ctx->effect, "audio_bass");
        ctx->paramAudioMid  = gs_effect_get_param_by_name(ctx->effect, "audio_mid");
        ctx->paramAudioHigh = gs_effect_get_param_by_name(ctx->effect, "audio_high");
        ctx->paramTexelSize = gs_effect_get_param_by_name(ctx->effect, "texel_size");
    }
    ctx->texRenderA = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderB = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    obs_leave_graphics();
    bfree(effectPath);

    filterUpdate(ctx, settings);
    g_activeFilterContext.store(ctx, std::memory_order_release);
    return ctx;
}

void filterDestroy(void *data)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    if (!ctx)
        return;

    RhythmFilterContext *expected = ctx;
    g_activeFilterContext.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel);

    ctx->midiEngine.closeClockDevices();
    ctx->midiEngine.closeDevice();
    attachAudioSource(ctx, "");

    obs_enter_graphics();
    if (ctx->texRenderA)
        gs_texrender_destroy(ctx->texRenderA);
    if (ctx->texRenderB)
        gs_texrender_destroy(ctx->texRenderB);
    if (ctx->effect)
        gs_effect_destroy(ctx->effect);
    obs_leave_graphics();

    delete ctx;
}

void filterTick(void *data, float seconds)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    ctx->totalTimeSec += seconds;

    ctx->lpd8.updateHoldTimers();
    ctx->midiEngine.updateFallbackClock(seconds);
    ctx->audioEngine.updateTick(seconds);

    const midi::ProgramState &prog = ctx->lpd8.program(ctx->lpd8.getActiveProgram());

    // Sync active program's LFO configs to LfoEngine
    for (int l = 0; l < 4; ++l) {
        const auto &lfo = prog.lfos[l];
        mod::LfoConfig cfg;
        cfg.waveform = static_cast<mod::LfoWaveform>(lfo.waveform.load(std::memory_order_acquire));
        cfg.division = static_cast<mod::ClockDivision>(lfo.division.load(std::memory_order_acquire));
        cfg.phaseOffset = lfo.phaseOffset.load(std::memory_order_acquire);
        cfg.shape = lfo.shape.load(std::memory_order_acquire);
        cfg.smoothing = lfo.smoothing.load(std::memory_order_acquire);
        cfg.drift = lfo.drift.load(std::memory_order_acquire);
        cfg.bipolar = lfo.bipolar.load(std::memory_order_acquire);
        ctx->lfoEngine.setConfig(l, cfg);
    }

    double beatPos = ctx->midiEngine.getBeatPosition();
    ctx->lfoEngine.update(beatPos, seconds);

    // Start with base knob values [slot][0..7]
    for (int s = 0; s < 4; ++s) {
        for (int k = 0; k < 8; ++k) {
            ctx->evaluatedParams[s][k] = prog.slotParams[s][k].load(std::memory_order_acquire);
        }
    }

    // Apply 4x4x8 LFO Modulation Matrix (master depth * per-target bipolar modAmount)
    float audioBeat = ctx->audioEngine.getBeatPulse();
    float audioBass = ctx->audioEngine.getBass();
    float audioHigh = ctx->audioEngine.getHigh();
    float audioRhythmGate = std::clamp(audioBeat * 1.2f + audioBass * 0.8f, 0.0f, 1.5f);

    for (int l = 0; l < 4; ++l) {
        const auto &lfo = prog.lfos[l];
        bool enabled = lfo.enabled.load(std::memory_order_acquire);
        float depth = lfo.depth.load(std::memory_order_acquire);
        float rawLfo = ctx->lfoEngine.getValue(l);
        float audioMix = lfo.audioSyncMix.load(std::memory_order_acquire);
        float gate = (1.0f - audioMix) + audioMix * audioRhythmGate;
        float finalLfo = enabled ? (rawLfo * depth * gate) : 0.0f;
        ctx->evaluatedLfoValues[l].store(finalLfo, std::memory_order_release);

        if (!enabled || depth <= 0.0001f)
            continue;

        for (int s = 0; s < 4; ++s) {
            for (int k = 0; k < 8; ++k) {
                float modAmt = prog.modMatrix[l][s][k].load(std::memory_order_acquire);
                if (std::abs(modAmt) > 0.0001f) {
                    ctx->evaluatedParams[s][k] += finalLfo * modAmt;
                }
            }
        }
    }

    // Apply per-slot Audio mod (K6..K8 -> P1, P1, P2)
    for (int s = 0; s < 4; ++s) {
        float beatAmt = (std::clamp(ctx->evaluatedParams[s][5], 0.0f, 1.0f) - 0.5f) * 2.0f;
        float bassAmt = (std::clamp(ctx->evaluatedParams[s][6], 0.0f, 1.0f) - 0.5f) * 2.0f;
        float highAmt = (std::clamp(ctx->evaluatedParams[s][7], 0.0f, 1.0f) - 0.5f) * 2.0f;
        ctx->evaluatedParams[s][0] += audioBeat * beatAmt + audioBass * bassAmt;
        ctx->evaluatedParams[s][1] += audioHigh * highAmt;
    }

    // Apply Global Audio-Reactive modulations
    for (int r = 0; r < 2; ++r) {
        const mod::AudioRouting &route = ctx->audioRoutings[r];
        float modSignal = 0.0f;
        switch (route.source) {
        case mod::AudioModSource::Bass:      modSignal = audioBass; break;
        case mod::AudioModSource::Mid:       modSignal = ctx->audioEngine.getMid(); break;
        case mod::AudioModSource::High:      modSignal = audioHigh; break;
        case mod::AudioModSource::BeatPulse: modSignal = audioBeat; break;
        default: break;
        }
        if (route.source != mod::AudioModSource::None) {
            int s = route.targetSlot & 3;
            int p = route.targetParam & 3;
            ctx->evaluatedParams[s][p] += modSignal * route.amount;
        }
    }

    // Clamp final parameters to 0.0 .. 1.0 and publish for UI ModDial live dot
    for (int s = 0; s < 4; ++s) {
        for (int k = 0; k < 8; ++k) {
            ctx->evaluatedParams[s][k] = std::clamp(ctx->evaluatedParams[s][k], 0.0f, 1.0f);
            ctx->displayModParams[s][k].store(ctx->evaluatedParams[s][k], std::memory_order_release);
        }
    }
}

void filterRender(void *data, gs_effect_t *)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    obs_source_t *target = obs_filter_get_target(ctx->source);
    obs_source_t *parent = obs_filter_get_parent(ctx->source);

    if (!target || !parent || !ctx->effect) {
        obs_source_skip_video_filter(ctx->source);
        return;
    }

    uint32_t width = obs_source_get_base_width(target);
    uint32_t height = obs_source_get_base_height(target);
    if (width == 0 || height == 0) {
        obs_source_skip_video_filter(ctx->source);
        return;
    }

    const midi::ProgramState &prog = ctx->lpd8.program(ctx->lpd8.getActiveProgram());

    int activeSlots[4];
    int activeCount = 0;
    for (int s = 0; s < 4; ++s) {
        if (prog.slotEnabled[s].load(std::memory_order_acquire)) {
            activeSlots[activeCount++] = s;
        }
    }

    if (activeCount == 0) {
        obs_source_skip_video_filter(ctx->source);
        return;
    }

    gs_texrender_reset(ctx->texRenderA);
    if (!gs_texrender_begin(ctx->texRenderA, width, height)) {
        obs_source_skip_video_filter(ctx->source);
        return;
    }
    struct vec4 clearColor;
    vec4_zero(&clearColor);
    gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
    gs_ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height), -100.0f, 100.0f);
    obs_source_video_render(target);
    gs_texrender_end(ctx->texRenderA);

    gs_texture_t *currentTex = gs_texrender_get_texture(ctx->texRenderA);
    gs_texrender_t *nextRenderTarget = ctx->texRenderB;

    float beatPhase = static_cast<float>(std::fmod(ctx->midiEngine.getBeatPosition(), 1.0));
    struct vec2 texelSize = {1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};

    for (int i = 0; i < activeCount; ++i) {
        int slotIdx = activeSlots[i];
        bool isLastPass = (i == activeCount - 1);

        if (!isLastPass) {
            gs_texrender_reset(nextRenderTarget);
            if (!gs_texrender_begin(nextRenderTarget, width, height))
                break;
            gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
            gs_ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height), -100.0f, 100.0f);
        }

        float wetDry = ctx->evaluatedParams[slotIdx][4];
        if (ctx->paramImage) gs_effect_set_texture(ctx->paramImage, currentTex);
        if (ctx->paramEffectId) gs_effect_set_int(ctx->paramEffectId, prog.slotEffectId[slotIdx].load(std::memory_order_acquire));
        if (ctx->paramP1) gs_effect_set_float(ctx->paramP1, ctx->evaluatedParams[slotIdx][0]);
        if (ctx->paramP2) gs_effect_set_float(ctx->paramP2, ctx->evaluatedParams[slotIdx][1]);
        if (ctx->paramP3) gs_effect_set_float(ctx->paramP3, ctx->evaluatedParams[slotIdx][2]);
        if (ctx->paramP4) gs_effect_set_float(ctx->paramP4, ctx->evaluatedParams[slotIdx][3]);
        if (ctx->paramWetDry) gs_effect_set_float(ctx->paramWetDry, wetDry);
        if (ctx->paramTime) gs_effect_set_float(ctx->paramTime, ctx->totalTimeSec);
        if (ctx->paramBeatPhase) gs_effect_set_float(ctx->paramBeatPhase, beatPhase);
        if (ctx->paramAudioBass) gs_effect_set_float(ctx->paramAudioBass, ctx->audioEngine.getBass());
        if (ctx->paramAudioMid) gs_effect_set_float(ctx->paramAudioMid, ctx->audioEngine.getMid());
        if (ctx->paramAudioHigh) gs_effect_set_float(ctx->paramAudioHigh, ctx->audioEngine.getHigh());
        if (ctx->paramTexelSize) gs_effect_set_vec2(ctx->paramTexelSize, &texelSize);

        while (gs_effect_loop(ctx->effect, "Draw")) {
            gs_draw_sprite(currentTex, 0, width, height);
        }

        if (!isLastPass) {
            gs_texrender_end(nextRenderTarget);
            currentTex = gs_texrender_get_texture(nextRenderTarget);
            nextRenderTarget = (nextRenderTarget == ctx->texRenderB) ? ctx->texRenderA : ctx->texRenderB;
        }
    }
}

bool onTapTempoClicked(obs_properties_t *, obs_property_t *, void *data)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    if (ctx) {
        ctx->midiEngine.tapTempo();
    }
    return true;
}

bool enumAudioSources(void *param, obs_source_t *source)
{
    uint32_t caps = obs_source_get_output_flags(source);
    if ((caps & OBS_SOURCE_AUDIO) != 0) {
        auto *prop = static_cast<obs_property_t *>(param);
        const char *name = obs_source_get_name(source);
        obs_property_list_add_string(prop, name, name);
    }
    return true;
}

obs_properties_t *filterGetProperties(void *)
{
    obs_properties_t *props = obs_properties_create();

    obs_property_t *midiList = obs_properties_add_list(
        props, "midi_device", "Kontroller MIDI Eszköz (Akai LPD8 mk2)",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(midiList, "-- Nincs kiválasztva --", -1);
    auto devs = midi::MidiEngine::enumerateInputDevices();
    for (size_t i = 0; i < devs.size(); ++i) {
        obs_property_list_add_int(midiList, devs[i].c_str(), static_cast<long long>(i));
    }

    obs_property_t *clockList = obs_properties_add_list(
        props, "clock_device", "MIDI Clock Forrás",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(clockList, "Bármely elérhető port (Auto)", midi::MidiEngine::kClockAllPorts);
    obs_property_list_add_int(clockList, "Csak a kontroller port", midi::MidiEngine::kClockDisabled);
    for (size_t i = 0; i < devs.size(); ++i) {
        obs_property_list_add_int(clockList, devs[i].c_str(), static_cast<long long>(i));
    }

    obs_properties_add_float_slider(props, "internal_bpm", "Belső Fallback BPM", 40.0, 240.0, 0.5);
    obs_properties_add_button(props, "tap_tempo", "Tap Tempo", onTapTempoClicked);

    obs_property_t *audioList = obs_properties_add_list(
        props, "audio_source", "Audio Forrás (Zene Ritmuskövetés)",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(audioList, "-- Kikapcsolva --", "");
    obs_enum_sources(enumAudioSources, audioList);
    obs_properties_add_float_slider(props, "audio_sensitivity", "Audio Érzékenység", 0.1, 5.0, 0.1);

    for (int r = 0; r < 2; ++r) {
        std::string prefix = "audio_mod" + std::to_string(r) + "_";
        std::string label = "Globális Audio Mod " + std::to_string(r + 1);
        obs_property_t *srcList = obs_properties_add_list(
            props, (prefix + "src").c_str(), (label + " Sáv").c_str(),
            OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
        obs_property_list_add_int(srcList, "Ki", 0);
        obs_property_list_add_int(srcList, "Bass (Mély / Kick)", 1);
        obs_property_list_add_int(srcList, "Mid (Közép)", 2);
        obs_property_list_add_int(srcList, "High (Magas)", 3);
        obs_property_list_add_int(srcList, "Beat Pulse (Tranziens)", 4);

        obs_properties_add_float_slider(props, (prefix + "amt").c_str(), (label + " Mélység").c_str(), -1.0, 1.0, 0.05);
        obs_properties_add_int_slider(props, (prefix + "slot").c_str(), (label + " Cél Slot (0–3)").c_str(), 0, 3, 1);
        obs_properties_add_int_slider(props, (prefix + "param").c_str(), (label + " Cél Param (0–3)").c_str(), 0, 3, 1);
    }

    return props;
}

void filterDefaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, "midi_device", -1);
    obs_data_set_default_int(settings, "clock_device", midi::MidiEngine::kClockAllPorts);
    obs_data_set_default_double(settings, "internal_bpm", 120.0);
    obs_data_set_default_int(settings, "active_program", 0);
    obs_data_set_default_int(settings, "settings_version", 5);
    obs_data_set_default_bool(settings, "auto_ch_switch", true);
    obs_data_set_default_bool(settings, "pad_sync_mode", true);
    obs_data_set_default_bool(settings, "pc_focus_mode", true);
    obs_data_set_default_double(settings, "audio_sensitivity", 1.5);
}

} // namespace

RhythmFilterContext *getActiveFilterContext()
{
    return g_activeFilterContext.load(std::memory_order_acquire);
}

void setFilterMidiDevice(RhythmFilterContext *ctx, int deviceIndex)
{
    if (!ctx)
        return;
    if (deviceIndex >= 0)
        ctx->midiEngine.openDevice(deviceIndex);
    else
        ctx->midiEngine.closeDevice();

    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "midi_device", deviceIndex);
            obs_data_release(settings);
        }
    }
}

void setFilterClockDevice(RhythmFilterContext *ctx, int clockDeviceIndex)
{
    if (!ctx)
        return;
    ctx->midiEngine.openClockDevice(clockDeviceIndex);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "clock_device", clockDeviceIndex);
            obs_data_release(settings);
        }
    }
}

void setFilterAudioSource(RhythmFilterContext *ctx, const char *sourceName)
{
    if (!ctx)
        return;
    attachAudioSource(ctx, sourceName);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_string(settings, "audio_source", sourceName ? sourceName : "");
            obs_data_release(settings);
        }
    }
}

void registerRhythmFilter()
{
    struct obs_source_info info = {};
    info.id             = "obs_lpd8_rhythm_fx_filter";
    info.type           = OBS_SOURCE_TYPE_FILTER;
    info.output_flags   = OBS_SOURCE_VIDEO;
    info.get_name       = filterGetName;
    info.create         = filterCreate;
    info.destroy        = filterDestroy;
    info.update         = filterUpdate;
    info.save           = filterSave;
    info.get_properties = filterGetProperties;
    info.get_defaults   = filterDefaults;
    info.video_tick     = filterTick;
    info.video_render   = filterRender;

    obs_register_source(&info);
}

} // namespace obs_rhythm_fx::filter
