#include "filter/rhythm_filter.hpp"
#include "filter/effect_registry.hpp"
#include <algorithm>
#include <cmath>
#include <mutex>

namespace obs_rhythm_fx::filter {

static std::mutex g_registryMutex;
static std::vector<RhythmFilterContext *> g_filterInstances;
static RhythmFilterContext *g_selectedFilterContext = nullptr;
static bool g_userPinnedFilter = false;
static std::atomic<RhythmFilterContext *> g_cachedActiveCtx{nullptr};

namespace {

bool isParentActive(const RhythmFilterContext *ctx)
{
    if (!ctx || !ctx->source)
        return false;
    obs_source_t *parent = obs_filter_get_parent(ctx->source);
    return parent && obs_source_active(parent);
}

bool isParentShowing(const RhythmFilterContext *ctx)
{
    if (!ctx || !ctx->source)
        return false;
    obs_source_t *parent = obs_filter_get_parent(ctx->source);
    return parent && (obs_source_active(parent) || obs_source_showing(parent));
}

std::string makeFilterLabel(const RhythmFilterContext *ctx)
{
    if (!ctx || !ctx->source)
        return "OBS LPD8 Rhythm FX";
    obs_source_t *parent = obs_filter_get_parent(ctx->source);
    const char *pName = parent ? obs_source_get_name(parent) : nullptr;
    const char *fName = obs_source_get_name(ctx->source);
    std::string out = (pName && pName[0]) ? pName : "(Forrás)";
    out += " — ";
    out += (fName && fName[0]) ? fName : "OBS LPD8 Rhythm FX";
    return out;
}

std::string clockIndexToName(int clockIdx)
{
    if (clockIdx == midi::MidiEngine::kClockAllPorts)
        return "__all__";
    if (clockIdx == midi::MidiEngine::kClockDisabled)
        return "__disabled__";
    std::string name = midi::MidiEngine::getInputDeviceName(clockIdx);
    return name.empty() ? "__disabled__" : name;
}

void audioCaptureCallback(void *param, obs_source_t *, const struct audio_data *audioData, bool muted)
{
    auto *ctx = static_cast<RhythmFilterContext *>(param);
    if (!ctx || muted || !audioData || !audioData->data[0] || audioData->frames == 0)
        return;

    uint32_t sr = ctx->audioSampleRate.load(std::memory_order_relaxed);
    uint32_t chans = ctx->audioChannels.load(std::memory_order_relaxed);
    const float *ch0 = reinterpret_cast<const float *>(audioData->data[0]);
    const float *ch1 = (chans >= 2 && audioData->data[1]) ? reinterpret_cast<const float *>(audioData->data[1]) : nullptr;
    ctx->audioEngine.processAudioBuffer(ch0, ch1, audioData->frames, sr > 0 ? sr : 48000u);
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

struct DshowFindContext {
    std::string targetDevId;
    obs_source_t *found = nullptr;
};

bool findExistingDshowCb(void *param, obs_source_t *source)
{
    auto *ctx = static_cast<DshowFindContext *>(param);
    if (!ctx || ctx->found || !source)
        return true;
    const char *id = obs_source_get_id(source);
    if (!id || std::string(id) != "dshow_input")
        return true;
    obs_data_t *s = obs_source_get_settings(source);
    if (s) {
        const char *devId = obs_data_get_string(s, "video_device_id");
        if (devId && ctx->targetDevId == devId) {
            ctx->found = obs_source_get_ref(source);
        }
        obs_data_release(s);
    }
    return ctx->found == nullptr;
}

obs_source_t *acquireCameraSource(RhythmFilterContext *ctx, const std::string &spec, bool *outIsPrivate)
{
    *outIsPrivate = false;
    if (spec.empty())
        return nullptr;

    constexpr const char *kHwPrefix = "dshow:";
    if (spec.rfind(kHwPrefix, 0) == 0) {
        std::string devId = spec.substr(6);
        if (devId.empty())
            return nullptr;

        // Reuse existing OBS dshow_input source for this camera if one already exists
        DshowFindContext finder;
        finder.targetDevId = devId;
        obs_enum_sources(findExistingDshowCb, &finder);
        if (finder.found) {
            return finder.found;
        }

        // Otherwise create a hidden private dshow_input source directly for this Windows camera
        obs_data_t *camSettings = obs_data_create();
        obs_data_set_string(camSettings, "video_device_id", devId.c_str());
        obs_data_set_bool(camSettings, "deactivate_when_not_showing", true);
        obs_source_t *priv = obs_source_create_private("dshow_input", "LPD8 Rhythm FX Camera", camSettings);
        obs_data_release(camSettings);
        if (priv) {
            *outIsPrivate = true;
        }
        return priv;
    }

    obs_source_t *src = obs_get_source_by_name(spec.c_str());
    obs_source_t *parent = (ctx && ctx->source) ? obs_filter_get_parent(ctx->source) : nullptr;
    if (src && (src == parent || src == ctx->source)) {
        obs_source_release(src);
        return nullptr;
    }
    return src;
}

void syncCameraShowing(RhythmFilterContext *ctx)
{
    if (!ctx)
        return;
    bool wantShow = ctx->camEnabled.load(std::memory_order_acquire);
    std::string spec;
    bool hasSrc = false;
    {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        spec = ctx->camSourceName;
        hasSrc = (ctx->camTapSource != nullptr);
    }

    // Lazy-open private DirectShow hardware camera only when CAM BE is turned ON,
    // and release it immediately when CAM KI is clicked so webcam LED turns off!
    if (wantShow && !hasSrc && !spec.empty()) {
        bool isPriv = false;
        obs_source_t *newSrc = acquireCameraSource(ctx, spec, &isPriv);
        if (newSrc) {
            obs_source_inc_showing(newSrc);
            obs_source_inc_active(newSrc);
            obs_source_t *raceOld = nullptr;
            bool raceShow = false;
            bool raceActive = false;
            {
                std::lock_guard<std::mutex> lock(ctx->camMutex);
                if (ctx->camSourceName == spec && ctx->camEnabled.load(std::memory_order_acquire)) {
                    raceOld = ctx->camTapSource;
                    raceShow = ctx->camShowingInc;
                    raceActive = ctx->camActiveInc;
                    ctx->camTapSource = newSrc;
                    ctx->camIsPrivate = isPriv;
                    ctx->camShowingInc = true;
                    ctx->camActiveInc = true;
                    newSrc = nullptr;
                }
            }
            if (raceOld) {
                if (raceActive) obs_source_dec_active(raceOld);
                if (raceShow) obs_source_dec_showing(raceOld);
                obs_source_release(raceOld);
            }
            if (newSrc) {
                obs_source_dec_active(newSrc);
                obs_source_dec_showing(newSrc);
                obs_source_release(newSrc);
            }
        }
        return;
    }

    obs_source_t *targetSrc = nullptr;
    bool needInc = false;
    bool needDec = false;
    bool releasePrivate = false;

    {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        if (ctx->camTapSource) {
            if (wantShow && !ctx->camShowingInc) {
                targetSrc = obs_source_get_ref(ctx->camTapSource);
                if (targetSrc) {
                    ctx->camShowingInc = true;
                    ctx->camActiveInc = true;
                    needInc = true;
                }
            } else if (!wantShow) {
                if (ctx->camIsPrivate) {
                    targetSrc = ctx->camTapSource;
                    ctx->camTapSource = nullptr;
                    needDec = ctx->camShowingInc;
                    ctx->camShowingInc = false;
                    ctx->camActiveInc = false;
                    ctx->camIsPrivate = false;
                    releasePrivate = true;
                } else if (ctx->camShowingInc) {
                    targetSrc = obs_source_get_ref(ctx->camTapSource);
                    ctx->camShowingInc = false;
                    ctx->camActiveInc = false;
                    needDec = (targetSrc != nullptr);
                }
            }
        }
    }

    if (targetSrc) {
        if (needInc) {
            obs_source_inc_showing(targetSrc);
            obs_source_inc_active(targetSrc);
        } else if (needDec) {
            obs_source_dec_active(targetSrc);
            obs_source_dec_showing(targetSrc);
        }
        obs_source_release(targetSrc);
        (void)releasePrivate;
    }
}

void attachCameraSource(RhythmFilterContext *ctx, const char *sourceName)
{
    if (!ctx)
        return;

    std::string newName = sourceName ? sourceName : "";
    bool wantShow = ctx->camEnabled.load(std::memory_order_acquire);

    obs_source_t *newSrc = nullptr;
    bool newIsPrivate = false;
    if (!newName.empty() && (wantShow || newName.rfind("dshow:", 0) != 0)) {
        newSrc = acquireCameraSource(ctx, newName, &newIsPrivate);
        if (!newSrc && newName.rfind("dshow:", 0) != 0) {
            newName.clear();
        }
    }

    if (newSrc && wantShow) {
        obs_source_inc_showing(newSrc);
        obs_source_inc_active(newSrc);
    }

    obs_source_t *oldSrc = nullptr;
    bool oldShow = false;
    bool oldActive = false;
    {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        oldSrc = ctx->camTapSource;
        oldShow = ctx->camShowingInc;
        oldActive = ctx->camActiveInc;
        ctx->camTapSource = newSrc;
        ctx->camIsPrivate = newIsPrivate;
        ctx->camShowingInc = (newSrc != nullptr && wantShow);
        ctx->camActiveInc = (newSrc != nullptr && wantShow);
        ctx->camSourceName = newName;
    }

    if (oldSrc) {
        if (oldActive) obs_source_dec_active(oldSrc);
        if (oldShow) obs_source_dec_showing(oldSrc);
        obs_source_release(oldSrc);
    }
}

void saveProgramToSettings(const RhythmFilterContext *ctx, obs_data_t *settings)
{
    obs_data_set_int(settings, "midi_device", ctx->midiEngine.currentDeviceIndex());
    obs_data_set_string(settings, "midi_device_name", ctx->midiDeviceName.c_str());
    obs_data_set_int(settings, "midi_out_device", ctx->midiEngine.requestedOutDeviceIndex());
    obs_data_set_string(settings, "midi_out_device_name", ctx->midiOutDeviceName.c_str());
    obs_data_set_int(settings, "clock_device", ctx->midiEngine.currentClockDeviceIndex());
    obs_data_set_string(settings, "clock_device_name", ctx->clockDeviceName.c_str());
    obs_data_set_double(settings, "internal_bpm", ctx->midiEngine.getInternalBpm());
    obs_data_set_bool(settings, "audio_follow", ctx->midiEngine.isAudioFollowEnabled());
    obs_data_set_int(settings, "audio_bpm_range", ctx->midiEngine.getAudioFollowRange());
    obs_data_set_int(settings, "active_program", ctx->lpd8.getActiveProgram());
    obs_data_set_int(settings, "settings_version", 10);
    obs_data_set_bool(settings, "auto_ch_switch", ctx->lpd8.isAutoChannelSwitch());
    obs_data_set_bool(settings, "pad_sync_mode", ctx->lpd8.isPadSyncMode());
    obs_data_set_bool(settings, "cc_focus_mode", ctx->lpd8.isCcFocusMode());
    obs_data_set_double(settings, "global_audio_beat", ctx->lpd8.getGlobalAudioBeat());
    obs_data_set_double(settings, "global_audio_bass", ctx->lpd8.getGlobalAudioBass());
    obs_data_set_double(settings, "global_audio_high", ctx->lpd8.getGlobalAudioHigh());
    obs_data_set_int(settings, "transition_loops", ctx->lpd8.getTransitionLoops());
    obs_data_set_string(settings, "audio_source", ctx->audioSourceName.c_str());
    {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        obs_data_set_string(settings, "cam_source", ctx->camSourceName.c_str());
    }
    obs_data_set_bool(settings, "cam_enabled", ctx->camEnabled.load(std::memory_order_acquire));
    obs_data_set_int(settings, "cam_blend", ctx->camBlendMode.load(std::memory_order_acquire));
    obs_data_set_double(settings, "cam_mix", ctx->camMix.load(std::memory_order_acquire));
    obs_data_set_bool(settings, "cam_prefx", ctx->camPreFx.load(std::memory_order_acquire));

    const auto &map = ctx->lpd8.mapping();
    obs_data_set_bool(settings, "custom_knob_map", map.customKnobMap.load(std::memory_order_acquire));
    for (int i = 0; i < midi::Lpd8Controller::kNumPrograms; ++i) {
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
    for (int i = 0; i < midi::Lpd8Controller::kNumPrograms; ++i) {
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
    if (cfgVer < 10) {
        ctx->lpd8.setAutoChannelSwitch(false);
    } else {
        ctx->lpd8.setAutoChannelSwitch(obs_data_get_bool(settings, "auto_ch_switch"));
    }
    if (cfgVer < 7) {
        ctx->lpd8.setPadSyncMode(false);
        ctx->lpd8.setCcFocusMode(false);
    } else {
        ctx->lpd8.setPadSyncMode(obs_data_get_bool(settings, "pad_sync_mode"));
        ctx->lpd8.setCcFocusMode(obs_data_get_bool(settings, "cc_focus_mode"));
    }

    if (cfgVer >= 8) {
        ctx->lpd8.setGlobalAudioBeat(static_cast<float>(obs_data_get_double(settings, "global_audio_beat")));
        ctx->lpd8.setGlobalAudioBass(static_cast<float>(obs_data_get_double(settings, "global_audio_bass")));
        ctx->lpd8.setGlobalAudioHigh(static_cast<float>(obs_data_get_double(settings, "global_audio_high")));
        ctx->lpd8.setTransitionLoops(static_cast<int>(obs_data_get_int(settings, "transition_loops")));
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
                if (cfgVer < 8 && k >= 5) {
                    // Migrate old K6-K8 audio defaults (0.5) to clean K6=0, K7=0.5, K8=0 post defaults
                    prog.slotParams[s][k].store((k == 6) ? 0.5f : 0.0f, std::memory_order_release);
                    continue;
                }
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
    int clockDev = static_cast<int>(obs_data_get_int(settings, "clock_device"));

    if (!ctx->initializedFromSettings) {
        long long cfgVer = obs_data_get_int(settings, "settings_version");
        const char *savedMidiName = obs_data_get_string(settings, "midi_device_name");
        const char *savedClockName = obs_data_get_string(settings, "clock_device_name");

        if (cfgVer >= 9 && savedMidiName && savedMidiName[0] != '\0') {
            if (std::string(savedMidiName) == "__none__") {
                midiDev = -1;
            } else {
                int byName = midi::MidiEngine::findDeviceByName(savedMidiName);
                if (byName >= 0) {
                    midiDev = byName;
                } else {
                    std::string curAtIdx = midi::MidiEngine::getInputDeviceName(midiDev);
                    if (curAtIdx.empty() || curAtIdx != savedMidiName) {
                        midiDev = -1;
                    }
                }
            }
        } else {
            // Upgrade from settings_version <= 8: auto-detect or heal shifted port index onto LPD8
            if (midiDev < 0) {
                int autoDev = midi::MidiEngine::findLpd8DeviceIndex();
                if (autoDev >= 0)
                    midiDev = autoDev;
            } else {
                std::string curName = midi::MidiEngine::getInputDeviceName(midiDev);
                if (!midi::MidiEngine::isLpd8DeviceName(curName)) {
                    int lpd8Idx = midi::MidiEngine::findLpd8DeviceIndex();
                    if (lpd8Idx >= 0) {
                        blog(LOG_INFO, "[obs-lpd8-rhythm-fx] Auto-healed shifted MIDI port (%d:'%s' -> %d:'LPD8')",
                             midiDev, curName.c_str(), lpd8Idx);
                        midiDev = lpd8Idx;
                    }
                }
            }
        }

        if (cfgVer >= 9 && savedClockName && savedClockName[0] != '\0') {
            std::string cName(savedClockName);
            if (cName == "__all__") {
                clockDev = midi::MidiEngine::kClockAllPorts;
            } else if (cName == "__disabled__") {
                clockDev = midi::MidiEngine::kClockDisabled;
            } else {
                int byName = midi::MidiEngine::findDeviceByName(cName);
                clockDev = (byName >= 0) ? byName : midi::MidiEngine::kClockDisabled;
            }
        }

        ctx->midiDeviceName = (midiDev >= 0) ? midi::MidiEngine::getInputDeviceName(midiDev) : "__none__";
        if (midiDev >= 0 && ctx->midiDeviceName.empty())
            ctx->midiDeviceName = "__none__";
        ctx->clockDeviceName = clockIndexToName(clockDev);

        int outDev = midi::MidiEngine::kOutAuto;
        if (obs_data_has_user_value(settings, "midi_out_device")) {
            outDev = static_cast<int>(obs_data_get_int(settings, "midi_out_device"));
        }
        const char *savedOutName = obs_data_get_string(settings, "midi_out_device_name");
        if (savedOutName && savedOutName[0] != '\0') {
            std::string oName(savedOutName);
            if (oName == "__auto__") {
                outDev = midi::MidiEngine::kOutAuto;
            } else if (oName == "__disabled__") {
                outDev = midi::MidiEngine::kOutDisabled;
            } else {
                int byName = midi::MidiEngine::findOutDeviceByName(oName);
                if (byName >= 0) outDev = byName;
            }
        }
        ctx->midiOutDeviceName = (outDev == midi::MidiEngine::kOutAuto) ? "__auto__"
            : (outDev == midi::MidiEngine::kOutDisabled) ? "__disabled__"
            : midi::MidiEngine::getOutputDeviceName(outDev);
        ctx->midiEngine.openOutDevice(outDev);

        obs_data_set_int(settings, "midi_device", midiDev);
        obs_data_set_string(settings, "midi_device_name", ctx->midiDeviceName.c_str());
        obs_data_set_int(settings, "midi_out_device", outDev);
        obs_data_set_string(settings, "midi_out_device_name", ctx->midiOutDeviceName.c_str());
        obs_data_set_int(settings, "clock_device", clockDev);
        obs_data_set_string(settings, "clock_device_name", ctx->clockDeviceName.c_str());
    } else {
        ctx->midiDeviceName = (midiDev >= 0) ? midi::MidiEngine::getInputDeviceName(midiDev) : "__none__";
        ctx->clockDeviceName = clockIndexToName(clockDev);
        obs_data_set_string(settings, "midi_device_name", ctx->midiDeviceName.c_str());
        obs_data_set_string(settings, "clock_device_name", ctx->clockDeviceName.c_str());
    }

    if (midiDev != ctx->midiEngine.currentDeviceIndex()) {
        if (midiDev >= 0)
            ctx->midiEngine.openDevice(midiDev);
        else
            ctx->midiEngine.closeDevice();
    }

    if (clockDev != ctx->midiEngine.currentClockDeviceIndex() || !ctx->initializedFromSettings) {
        ctx->midiEngine.openClockDevice(clockDev);
    }

    ctx->midiEngine.setInternalBpm(obs_data_get_double(settings, "internal_bpm"));
    if (obs_data_has_user_value(settings, "audio_follow")) {
        ctx->midiEngine.setAudioFollowEnabled(obs_data_get_bool(settings, "audio_follow"));
    }
    if (obs_data_has_user_value(settings, "audio_bpm_range")) {
        ctx->midiEngine.setAudioFollowRange(static_cast<int>(obs_data_get_int(settings, "audio_bpm_range")));
    }
    ctx->audioEngine.setSensitivity(static_cast<float>(obs_data_get_double(settings, "audio_sensitivity")));

    struct obs_audio_info aoi{};
    if (obs_get_audio_info(&aoi) && aoi.samples_per_sec > 0) {
        ctx->audioSampleRate.store(aoi.samples_per_sec, std::memory_order_relaxed);
        ctx->audioChannels.store((aoi.speakers == SPEAKERS_MONO) ? 1u : 2u, std::memory_order_relaxed);
    }

    const char *audioSrc = obs_data_get_string(settings, "audio_source");
    if (ctx->audioSourceName != (audioSrc ? audioSrc : "")) {
        attachAudioSource(ctx, audioSrc);
    }

    if (obs_data_has_user_value(settings, "cam_enabled")) {
        ctx->camEnabled.store(obs_data_get_bool(settings, "cam_enabled"), std::memory_order_release);
    }
    if (obs_data_has_user_value(settings, "cam_blend")) {
        ctx->camBlendMode.store(std::clamp(static_cast<int>(obs_data_get_int(settings, "cam_blend")), 0, 10), std::memory_order_release);
    }
    if (obs_data_has_user_value(settings, "cam_mix")) {
        ctx->camMix.store(std::clamp(static_cast<float>(obs_data_get_double(settings, "cam_mix")), 0.0f, 1.0f), std::memory_order_release);
    }
    if (obs_data_has_user_value(settings, "cam_prefx")) {
        ctx->camPreFx.store(obs_data_get_bool(settings, "cam_prefx"), std::memory_order_release);
    }
    const char *camSrc = obs_data_get_string(settings, "cam_source");
    std::string camStr = camSrc ? camSrc : "";
    bool camChanged = false;
    {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        camChanged = (ctx->camSourceName != camStr);
    }
    if (camChanged) {
        attachCameraSource(ctx, camStr.c_str());
    } else {
        syncCameraShowing(ctx);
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
        if (g_cachedActiveCtx.load(std::memory_order_acquire) == ctx) {
            ctx->lpd8.processMidiMessage(msg);
        }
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
        ctx->paramWetDry     = gs_effect_get_param_by_name(ctx->effect, "wet_dry");
        ctx->paramAddGlow    = gs_effect_get_param_by_name(ctx->effect, "fx_add_glow");
        ctx->paramBoost      = gs_effect_get_param_by_name(ctx->effect, "fx_boost");
        ctx->paramMask       = gs_effect_get_param_by_name(ctx->effect, "fx_mask");
        ctx->paramCrossfade    = gs_effect_get_param_by_name(ctx->effect, "crossfade");
        ctx->paramCamBlendMode = gs_effect_get_param_by_name(ctx->effect, "cam_blend_mode");
        ctx->paramBlendImage   = gs_effect_get_param_by_name(ctx->effect, "blend_image");
        ctx->paramTime       = gs_effect_get_param_by_name(ctx->effect, "time_sec");
        ctx->paramBeatPhase  = gs_effect_get_param_by_name(ctx->effect, "beat_phase");
        ctx->paramBeatTotal  = gs_effect_get_param_by_name(ctx->effect, "beat_total");
        ctx->paramAudioBass  = gs_effect_get_param_by_name(ctx->effect, "audio_bass");
        ctx->paramAudioMid   = gs_effect_get_param_by_name(ctx->effect, "audio_mid");
        ctx->paramAudioHigh  = gs_effect_get_param_by_name(ctx->effect, "audio_high");
        ctx->paramTexelSize  = gs_effect_get_param_by_name(ctx->effect, "texel_size");
    }
    ctx->texRenderA     = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderB     = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderInput = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderCam   = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderComp  = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderOld   = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    ctx->texRenderNew   = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    obs_leave_graphics();
    bfree(effectPath);

    filterUpdate(ctx, settings);
    size_t totalCount = 0;
    {
        std::lock_guard<std::mutex> lock(g_registryMutex);
        g_filterInstances.push_back(ctx);
        totalCount = g_filterInstances.size();
        if (!g_selectedFilterContext || (!g_userPinnedFilter && !isParentActive(g_selectedFilterContext) && isParentActive(ctx))) {
            g_selectedFilterContext = ctx;
            g_cachedActiveCtx.store(ctx, std::memory_order_release);
        }
    }
    blog(LOG_INFO, "[obs-lpd8-rhythm-fx] Filter created on '%s' (total instances=%zu)",
         makeFilterLabel(ctx).c_str(), totalCount);
    return ctx;
}

void filterDestroy(void *data)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    if (!ctx)
        return;

    {
        std::lock_guard<std::mutex> lock(g_registryMutex);
        auto it = std::find(g_filterInstances.begin(), g_filterInstances.end(), ctx);
        if (it != g_filterInstances.end()) {
            g_filterInstances.erase(it);
        }
        if (g_selectedFilterContext == ctx) {
            g_userPinnedFilter = false;
            g_selectedFilterContext = nullptr;
            for (auto *cand : g_filterInstances) {
                if (isParentActive(cand)) {
                    g_selectedFilterContext = cand;
                    break;
                }
            }
            if (!g_selectedFilterContext && !g_filterInstances.empty()) {
                g_selectedFilterContext = g_filterInstances.front();
            }
            g_cachedActiveCtx.store(g_selectedFilterContext, std::memory_order_release);
        }
    }

    ctx->midiEngine.closeClockDevices();
    ctx->midiEngine.closeDevice();
    attachAudioSource(ctx, "");
    ctx->camEnabled.store(false, std::memory_order_release);
    attachCameraSource(ctx, "");

    obs_enter_graphics();
    if (ctx->texRenderA)
        gs_texrender_destroy(ctx->texRenderA);
    if (ctx->texRenderB)
        gs_texrender_destroy(ctx->texRenderB);
    if (ctx->texRenderInput)
        gs_texrender_destroy(ctx->texRenderInput);
    if (ctx->texRenderCam)
        gs_texrender_destroy(ctx->texRenderCam);
    if (ctx->texRenderComp)
        gs_texrender_destroy(ctx->texRenderComp);
    if (ctx->texRenderOld)
        gs_texrender_destroy(ctx->texRenderOld);
    if (ctx->texRenderNew)
        gs_texrender_destroy(ctx->texRenderNew);
    if (ctx->effect)
        gs_effect_destroy(ctx->effect);
    obs_leave_graphics();

    delete ctx;
}

inline float smoothstep01(float x)
{
    float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void evaluateProgramParams(RhythmFilterContext *ctx,
                           const midi::ProgramState &prog,
                           mod::LfoEngine &lfoEngine,
                           double beatPos,
                           float seconds,
                           float audioBeat,
                           float audioBass,
                           float audioHigh,
                           std::array<std::array<float, 8>, 4> &outParams,
                           std::array<std::atomic<float>, 4> *outLfoVals)
{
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
        lfoEngine.setConfig(l, cfg);
    }

    lfoEngine.update(beatPos, seconds);

    for (int s = 0; s < 4; ++s) {
        for (int k = 0; k < 8; ++k) {
            outParams[s][k] = prog.slotParams[s][k].load(std::memory_order_acquire);
        }
    }

    float audioRhythmGate = std::clamp(audioBeat * 1.2f + audioBass * 0.8f, 0.0f, 1.5f);

    for (int l = 0; l < 4; ++l) {
        const auto &lfo = prog.lfos[l];
        bool enabled = lfo.enabled.load(std::memory_order_acquire);
        bool bipolar = lfo.bipolar.load(std::memory_order_acquire);
        float depth = lfo.depth.load(std::memory_order_acquire);
        float rawLfo = lfoEngine.getValue(l);
        float audioMix = lfo.audioSyncMix.load(std::memory_order_acquire);
        float gate = (1.0f - audioMix) + audioMix * audioRhythmGate;
        float finalLfo = enabled ? (rawLfo * depth * gate) : 0.0f;
        if (outLfoVals) {
            float normWave = bipolar ? (0.5f + 0.5f * rawLfo) : rawLfo;
            float meterLevel = enabled ? std::clamp(0.12f + 0.88f * normWave * depth * gate, 0.0f, 1.0f) : 0.0f;
            (*outLfoVals)[l].store(meterLevel, std::memory_order_release);
        }

        if (!enabled || depth <= 0.0001f)
            continue;

        for (int s = 0; s < 4; ++s) {
            for (int k = 0; k < 8; ++k) {
                float modAmt = prog.modMatrix[l][s][k].load(std::memory_order_acquire);
                if (std::abs(modAmt) > 0.0001f) {
                    outParams[s][k] += finalLfo * modAmt;
                }
            }
        }
    }

    // Apply 3 Global Audio Sliders (Beat/Bass -> P1, High -> P2 across active FX)
    float gBeat = ctx->lpd8.getGlobalAudioBeat();
    float gBass = ctx->lpd8.getGlobalAudioBass();
    float gHigh = ctx->lpd8.getGlobalAudioHigh();
    if (std::abs(gBeat) > 0.001f || std::abs(gBass) > 0.001f || std::abs(gHigh) > 0.001f) {
        for (int s = 0; s < 4; ++s) {
            outParams[s][0] += audioBeat * gBeat + audioBass * gBass;
            outParams[s][1] += audioHigh * gHigh;
        }
    }

    // Apply Optional Global Audio-Reactive OBS Properties routings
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
            outParams[s][p] += modSignal * route.amount;
        }
    }

    for (int s = 0; s < 4; ++s) {
        for (int k = 0; k < 8; ++k) {
            outParams[s][k] = std::clamp(outParams[s][k], 0.0f, 1.0f);
        }
    }
}

void filterTick(void *data, float seconds)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);
    ctx->totalTimeSec += seconds;

    ctx->lpd8.updateHoldTimers();
    ctx->audioEngine.updateTick(seconds);

    double tapBpm = 0.0;
    if (ctx->midiEngine.consumeTapSeed(&tapBpm)) {
        ctx->audioEngine.resetTempoFollowerSeed(tapBpm);
    }

    if (ctx->midiEngine.isAudioFollowEnabled() && !ctx->midiEngine.hasExternalClock()) {
        ctx->tempoFollowAccumSec += seconds;
        if (ctx->tempoFollowAccumSec >= 0.20f) {
            ctx->tempoFollowAccumSec = 0.0f;
            double fBpm = ctx->midiEngine.getInternalBpm();
            float fConf = 0.0f;
            double fPhase = 0.0;
            ctx->audioEngine.evaluateTempoFollower(
                ctx->midiEngine.getAudioFollowRange(),
                ctx->midiEngine.getInternalBpm(),
                &fBpm, &fConf, &fPhase);
            ctx->midiEngine.updateAudioFollowEstimate(fBpm, fConf, fPhase);
        }
    }
    ctx->midiEngine.updateFallbackClock(seconds);

    int curProg = ctx->lpd8.getActiveProgram();

    if (!ctx->morphInitialized) {
        for (int p = 0; p < midi::Lpd8Controller::kNumPrograms; ++p) {
            const auto &pr = ctx->lpd8.program(p);
            for (int s = 0; s < 4; ++s) {
                ctx->slotFade[p][s] = pr.slotEnabled[s].load(std::memory_order_acquire) ? 1.0f : 0.0f;
                ctx->lastObservedEffects[p][s] = pr.slotEffectId[s].load(std::memory_order_acquire);
            }
        }
        ctx->targetProg = curProg;
        ctx->morphInitialized = true;
    }

    const midi::ProgramState &prog = ctx->lpd8.program(curProg);
    double bpm = ctx->midiEngine.hasExternalClock() ? ctx->midiEngine.getDetectedBpm() : ctx->midiEngine.getInternalBpm();
    double deltaBeats = static_cast<double>(seconds) * (bpm / 60.0);
    int loops = ctx->lpd8.getTransitionLoops(); // 1 loop = 16 steps = 4 beats
    float step = (loops <= 0) ? 1.0f : static_cast<float>(deltaBeats / (static_cast<double>(loops) * 4.0));

    bool progChanged = (curProg != ctx->targetProg);
    bool slotEffectSwapped = false;
    if (!progChanged) {
        for (int s = 0; s < 4; ++s) {
            int curEff = prog.slotEffectId[s].load(std::memory_order_acquire);
            if (curEff != ctx->lastObservedEffects[curProg][s]) {
                slotEffectSwapped = true;
                break;
            }
        }
    }

    if (progChanged || slotEffectSwapped) {
        if (loops > 0) {
            // Capture current rendered state as outgoing morph branch
            bool keepOldBranch = (ctx->morphActive && ctx->progMorph < 0.5f);
            if (!keepOldBranch) {
                for (int s = 0; s < 4; ++s) {
                    ctx->fromFades[s] = smoothstep01(ctx->slotFade[ctx->targetProg][s]);
                    ctx->fromEffectIds[s] = ctx->lastObservedEffects[ctx->targetProg][s];
                    ctx->fromEvaluatedParams[s] = ctx->evaluatedParams[s];
                }
                ctx->fromProg = progChanged ? ctx->targetProg : -1;
            }
            ctx->progMorph = 0.0f;
            ctx->morphActive = true;
        } else {
            ctx->morphActive = false;
            ctx->progMorph = 1.0f;
        }
        ctx->targetProg = curProg;
        for (int s = 0; s < 4; ++s) {
            ctx->lastObservedEffects[curProg][s] = prog.slotEffectId[s].load(std::memory_order_acquire);
        }
    }

    // Advance slot ON/OFF fades for all slots in active program
    for (int s = 0; s < 4; ++s) {
        float target = prog.slotEnabled[s].load(std::memory_order_acquire) ? 1.0f : 0.0f;
        float cur = ctx->slotFade[curProg][s];
        if (cur < target)
            cur = std::min(target, cur + step);
        else if (cur > target)
            cur = std::max(target, cur - step);
        ctx->slotFade[curProg][s] = cur;
        ctx->renderSlotFades[s] = smoothstep01(cur);
        ctx->renderSlotEffectIds[s] = prog.slotEffectId[s].load(std::memory_order_acquire);
    }

    // Advance program/effect morph
    if (ctx->morphActive) {
        ctx->progMorph = std::min(1.0f, ctx->progMorph + step);
        ctx->morphAlpha = smoothstep01(ctx->progMorph);
        if (ctx->progMorph >= 1.0f) {
            ctx->morphActive = false;
            ctx->fromProg = -1;
        }
    } else {
        ctx->morphAlpha = 1.0f;
    }

    double beatPos = ctx->midiEngine.getBeatPosition();
    float audioBeat = ctx->audioEngine.getBeatPulse();
    float audioBass = ctx->audioEngine.getBass();
    float audioHigh = ctx->audioEngine.getHigh();

    evaluateProgramParams(ctx, prog, ctx->lfoEngine, beatPos, seconds, audioBeat, audioBass, audioHigh,
                          ctx->evaluatedParams, &ctx->evaluatedLfoValues);

    if (ctx->morphActive && ctx->fromProg >= 0) {
        evaluateProgramParams(ctx, ctx->lpd8.program(ctx->fromProg), ctx->prevLfoEngine, beatPos, seconds,
                              audioBeat, audioBass, audioHigh, ctx->fromEvaluatedParams, nullptr);
    }

    for (int s = 0; s < 4; ++s) {
        for (int k = 0; k < 8; ++k) {
            ctx->displayModParams[s][k].store(ctx->evaluatedParams[s][k], std::memory_order_release);
        }
    }
}

gs_texture_t *renderEffectChain(RhythmFilterContext *ctx,
                                gs_texrender_t *inputRt,
                                uint32_t width,
                                uint32_t height,
                                const std::array<int, 4> &effIds,
                                const std::array<float, 4> &fades,
                                const std::array<std::array<float, 8>, 4> &params,
                                float beatPhase,
                                float beatTotal,
                                const struct vec2 &texelSize,
                                gs_texrender_t *finalTarget)
{
    int activeSlots[4];
    int activeCount = 0;
    for (int s = 0; s < 4; ++s) {
        if (fades[s] > 0.001f) {
            activeSlots[activeCount++] = s;
        }
    }

    gs_texture_t *inputTex = gs_texrender_get_texture(inputRt);
    if (activeCount == 0) {
        if (!finalTarget && inputTex) {
            while (gs_effect_loop(obs_get_base_effect(OBS_EFFECT_DEFAULT), "Draw")) {
                gs_effect_set_texture(gs_effect_get_param_by_name(obs_get_base_effect(OBS_EFFECT_DEFAULT), "image"), inputTex);
                gs_draw_sprite(inputTex, 0, width, height);
            }
        }
        return inputTex;
    }

    struct vec4 clearColor;
    vec4_zero(&clearColor);

    gs_texture_t *currentTex = inputTex;
    gs_texrender_t *pingTarget = ctx->texRenderA;

    for (int i = 0; i < activeCount; ++i) {
        int slotIdx = activeSlots[i];
        bool isLastPass = (i == activeCount - 1);
        gs_texrender_t *rtTarget = isLastPass ? finalTarget : pingTarget;

        if (rtTarget) {
            gs_texrender_reset(rtTarget);
            if (!gs_texrender_begin(rtTarget, width, height))
                break;
            gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
            gs_ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height), -100.0f, 100.0f);
            gs_blend_state_push();
            gs_enable_blending(false);
        }

        float wetDry = params[slotIdx][4] * fades[slotIdx];
        if (ctx->paramImage) gs_effect_set_texture(ctx->paramImage, currentTex);
        if (ctx->paramEffectId) gs_effect_set_int(ctx->paramEffectId, effIds[slotIdx]);
        if (ctx->paramP1) gs_effect_set_float(ctx->paramP1, params[slotIdx][0]);
        if (ctx->paramP2) gs_effect_set_float(ctx->paramP2, params[slotIdx][1]);
        if (ctx->paramP3) gs_effect_set_float(ctx->paramP3, params[slotIdx][2]);
        if (ctx->paramP4) gs_effect_set_float(ctx->paramP4, params[slotIdx][3]);
        if (ctx->paramWetDry) gs_effect_set_float(ctx->paramWetDry, wetDry);
        if (ctx->paramAddGlow) gs_effect_set_float(ctx->paramAddGlow, params[slotIdx][5]);
        if (ctx->paramBoost) gs_effect_set_float(ctx->paramBoost, params[slotIdx][6]);
        if (ctx->paramMask) gs_effect_set_float(ctx->paramMask, params[slotIdx][7]);
        if (ctx->paramTime) gs_effect_set_float(ctx->paramTime, ctx->totalTimeSec);
        if (ctx->paramBeatPhase) gs_effect_set_float(ctx->paramBeatPhase, beatPhase);
        if (ctx->paramBeatTotal) gs_effect_set_float(ctx->paramBeatTotal, beatTotal);
        if (ctx->paramAudioBass) gs_effect_set_float(ctx->paramAudioBass, ctx->audioEngine.getBass());
        if (ctx->paramAudioMid) gs_effect_set_float(ctx->paramAudioMid, ctx->audioEngine.getMid());
        if (ctx->paramAudioHigh) gs_effect_set_float(ctx->paramAudioHigh, ctx->audioEngine.getHigh());
        if (ctx->paramTexelSize) gs_effect_set_vec2(ctx->paramTexelSize, &texelSize);

        while (gs_effect_loop(ctx->effect, "Draw")) {
            gs_draw_sprite(currentTex, 0, width, height);
        }

        if (rtTarget) {
            gs_blend_state_pop();
            gs_texrender_end(rtTarget);
            currentTex = gs_texrender_get_texture(rtTarget);
            if (!isLastPass) {
                pingTarget = (pingTarget == ctx->texRenderA) ? ctx->texRenderB : ctx->texRenderA;
            }
        }
    }

    return currentTex;
}

gs_texture_t *renderCameraFrame(RhythmFilterContext *ctx,
                                  obs_source_t *target,
                                  obs_source_t *parent,
                                  uint32_t width,
                                  uint32_t height)
{
    if (!ctx || ctx->camRendering || !ctx->texRenderCam)
        return nullptr;

    obs_source_t *camSrc = nullptr;
    {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        if (ctx->camTapSource) {
            camSrc = obs_source_get_ref(ctx->camTapSource);
        }
    }
    if (!camSrc)
        return nullptr;

    if (camSrc == target || camSrc == parent || camSrc == ctx->source) {
        obs_source_release(camSrc);
        return nullptr;
    }

    uint32_t camW = obs_source_get_width(camSrc);
    uint32_t camH = obs_source_get_height(camSrc);
    if (camW == 0 || camH == 0) {
        obs_source_release(camSrc);
        return nullptr;
    }

    ctx->camRendering = true;
    gs_texture_t *camTex = nullptr;
    gs_texrender_reset(ctx->texRenderCam);
    if (gs_texrender_begin(ctx->texRenderCam, width, height)) {
        struct vec4 clearColor;
        vec4_set(&clearColor, 0.0f, 0.0f, 0.0f, 1.0f);
        gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);

        float srcAspect = static_cast<float>(width) / static_cast<float>(height);
        float camAspect = static_cast<float>(camW) / static_cast<float>(camH);
        float left = 0.0f;
        float right = static_cast<float>(camW);
        float top = 0.0f;
        float bottom = static_cast<float>(camH);
        if (camAspect > srcAspect * 1.01f) {
            float cropW = static_cast<float>(camH) * srcAspect;
            left = (static_cast<float>(camW) - cropW) * 0.5f;
            right = left + cropW;
        } else if (camAspect < srcAspect * 0.99f) {
            float cropH = static_cast<float>(camW) / srcAspect;
            top = (static_cast<float>(camH) - cropH) * 0.5f;
            bottom = top + cropH;
        }
        gs_ortho(left, right, top, bottom, -100.0f, 100.0f);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);
        obs_source_video_render(camSrc);
        gs_blend_state_pop();
        gs_texrender_end(ctx->texRenderCam);
        camTex = gs_texrender_get_texture(ctx->texRenderCam);
    }
    ctx->camRendering = false;
    obs_source_release(camSrc);
    return camTex;
}

void drawCameraBlend(RhythmFilterContext *ctx,
                     gs_texture_t *baseTex,
                     gs_texture_t *camTex,
                     uint32_t width,
                     uint32_t height,
                     float camMix,
                     int blendMode,
                     gs_texrender_t *rtTarget)
{
    if (!baseTex || !camTex)
        return;

    if (rtTarget) {
        gs_texrender_reset(rtTarget);
        if (!gs_texrender_begin(rtTarget, width, height))
            return;
        struct vec4 clearColor;
        vec4_zero(&clearColor);
        gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
        gs_ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height), -100.0f, 100.0f);
        gs_blend_state_push();
        gs_enable_blending(false);
    }

    if (ctx->paramImage) gs_effect_set_texture(ctx->paramImage, baseTex);
    if (ctx->paramBlendImage) gs_effect_set_texture(ctx->paramBlendImage, camTex);
    if (ctx->paramCrossfade) gs_effect_set_float(ctx->paramCrossfade, camMix);
    if (ctx->paramCamBlendMode) gs_effect_set_int(ctx->paramCamBlendMode, blendMode);

    while (gs_effect_loop(ctx->effect, "CameraBlend")) {
        gs_draw_sprite(baseTex, 0, width, height);
    }

    if (rtTarget) {
        gs_blend_state_pop();
        gs_texrender_end(rtTarget);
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

    bool anyNew = false;
    for (int s = 0; s < 4; ++s) {
        if (ctx->renderSlotFades[s] > 0.001f) {
            anyNew = true;
            break;
        }
    }

    float camMix = ctx->camMix.load(std::memory_order_acquire);
    int camBlendMode = ctx->camBlendMode.load(std::memory_order_acquire);
    bool camPreFx = ctx->camPreFx.load(std::memory_order_acquire);
    bool camActive = ctx->camEnabled.load(std::memory_order_acquire) && camMix > 0.001f;

    if (!ctx->morphActive && !anyNew && !camActive) {
        obs_source_skip_video_filter(ctx->source);
        return;
    }

    gs_texrender_reset(ctx->texRenderInput);
    if (!gs_texrender_begin(ctx->texRenderInput, width, height)) {
        obs_source_skip_video_filter(ctx->source);
        return;
    }
    struct vec4 clearColor;
    vec4_zero(&clearColor);
    gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
    gs_ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height), -100.0f, 100.0f);
    obs_source_video_render(target);
    gs_texrender_end(ctx->texRenderInput);

    gs_texture_t *camTex = camActive ? renderCameraFrame(ctx, target, parent, width, height) : nullptr;
    bool hasCamTex = (camTex != nullptr);

    double rawBeats = ctx->midiEngine.getBeatPosition();
    float beatPhase = static_cast<float>(std::fmod(rawBeats, 1.0));
    float beatTotal = static_cast<float>(std::fmod(rawBeats, 1024.0));
    struct vec2 texelSize = {1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};

    gs_texrender_t *fxInputRt = ctx->texRenderInput;
    if (hasCamTex && camPreFx) {
        gs_texture_t *baseTex = gs_texrender_get_texture(ctx->texRenderInput);
        drawCameraBlend(ctx, baseTex, camTex, width, height, camMix, camBlendMode, ctx->texRenderComp);
        fxInputRt = ctx->texRenderComp;
    }

    if (!hasCamTex || camPreFx) {
        if (!ctx->morphActive) {
            renderEffectChain(ctx, fxInputRt, width, height,
                              ctx->renderSlotEffectIds, ctx->renderSlotFades, ctx->evaluatedParams,
                              beatPhase, beatTotal, texelSize, nullptr);
        } else {
            gs_texture_t *oldTex = renderEffectChain(ctx, fxInputRt, width, height,
                                                     ctx->fromEffectIds, ctx->fromFades, ctx->fromEvaluatedParams,
                                                     beatPhase, beatTotal, texelSize, ctx->texRenderOld);
            gs_texture_t *newTex = renderEffectChain(ctx, fxInputRt, width, height,
                                                     ctx->renderSlotEffectIds, ctx->renderSlotFades, ctx->evaluatedParams,
                                                     beatPhase, beatTotal, texelSize, ctx->texRenderNew);

            if (oldTex && newTex) {
                if (ctx->paramImage) gs_effect_set_texture(ctx->paramImage, oldTex);
                if (ctx->paramBlendImage) gs_effect_set_texture(ctx->paramBlendImage, newTex);
                if (ctx->paramCrossfade) gs_effect_set_float(ctx->paramCrossfade, ctx->morphAlpha);
                while (gs_effect_loop(ctx->effect, "Blend")) {
                    gs_draw_sprite(oldTex, 0, width, height);
                }
            }
        }
    } else {
        // Post-FX camera mix: apply FX chain to main source first, then blend clean camera on top
        gs_texture_t *fxResultTex = nullptr;
        if (!ctx->morphActive) {
            fxResultTex = renderEffectChain(ctx, ctx->texRenderInput, width, height,
                                            ctx->renderSlotEffectIds, ctx->renderSlotFades, ctx->evaluatedParams,
                                            beatPhase, beatTotal, texelSize, ctx->texRenderComp);
        } else {
            gs_texture_t *oldTex = renderEffectChain(ctx, ctx->texRenderInput, width, height,
                                                     ctx->fromEffectIds, ctx->fromFades, ctx->fromEvaluatedParams,
                                                     beatPhase, beatTotal, texelSize, ctx->texRenderOld);
            gs_texture_t *newTex = renderEffectChain(ctx, ctx->texRenderInput, width, height,
                                                     ctx->renderSlotEffectIds, ctx->renderSlotFades, ctx->evaluatedParams,
                                                     beatPhase, beatTotal, texelSize, ctx->texRenderNew);
            gs_texrender_reset(ctx->texRenderComp);
            if (oldTex && newTex && gs_texrender_begin(ctx->texRenderComp, width, height)) {
                vec4_zero(&clearColor);
                gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
                gs_ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height), -100.0f, 100.0f);
                gs_blend_state_push();
                gs_enable_blending(false);
                if (ctx->paramImage) gs_effect_set_texture(ctx->paramImage, oldTex);
                if (ctx->paramBlendImage) gs_effect_set_texture(ctx->paramBlendImage, newTex);
                if (ctx->paramCrossfade) gs_effect_set_float(ctx->paramCrossfade, ctx->morphAlpha);
                while (gs_effect_loop(ctx->effect, "Blend")) {
                    gs_draw_sprite(oldTex, 0, width, height);
                }
                gs_blend_state_pop();
                gs_texrender_end(ctx->texRenderComp);
                fxResultTex = gs_texrender_get_texture(ctx->texRenderComp);
            }
        }

        if (!fxResultTex) {
            fxResultTex = gs_texrender_get_texture(ctx->texRenderInput);
        }
        drawCameraBlend(ctx, fxResultTex, camTex, width, height, camMix, camBlendMode, nullptr);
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
    obs_data_set_default_string(settings, "midi_device_name", "");
    obs_data_set_default_int(settings, "midi_out_device", midi::MidiEngine::kOutAuto);
    obs_data_set_default_string(settings, "midi_out_device_name", "__auto__");
    obs_data_set_default_int(settings, "clock_device", midi::MidiEngine::kClockAllPorts);
    obs_data_set_default_string(settings, "clock_device_name", "__all__");
    obs_data_set_default_double(settings, "internal_bpm", 120.0);
    obs_data_set_default_bool(settings, "audio_follow", false);
    obs_data_set_default_int(settings, "audio_bpm_range", 0);
    obs_data_set_default_int(settings, "active_program", 0);
    obs_data_set_default_int(settings, "settings_version", 10);
    obs_data_set_default_bool(settings, "auto_ch_switch", false);
    obs_data_set_default_bool(settings, "pad_sync_mode", false);
    obs_data_set_default_bool(settings, "cc_focus_mode", false);
    obs_data_set_default_double(settings, "global_audio_beat", 0.0);
    obs_data_set_default_double(settings, "global_audio_bass", 0.0);
    obs_data_set_default_double(settings, "global_audio_high", 0.0);
    obs_data_set_default_int(settings, "transition_loops", 1);
    obs_data_set_default_double(settings, "audio_sensitivity", 1.5);
    obs_data_set_default_string(settings, "cam_source", "");
    obs_data_set_default_bool(settings, "cam_enabled", false);
    obs_data_set_default_int(settings, "cam_blend", 0);
    obs_data_set_default_double(settings, "cam_mix", 0.50);
    obs_data_set_default_bool(settings, "cam_prefx", false);
}

} // namespace

RhythmFilterContext *getActiveFilterContext()
{
    std::lock_guard<std::mutex> lock(g_registryMutex);
    if (g_filterInstances.empty()) {
        g_selectedFilterContext = nullptr;
        g_userPinnedFilter = false;
        g_cachedActiveCtx.store(nullptr, std::memory_order_release);
        return nullptr;
    }

    auto foundIt = std::find(g_filterInstances.begin(), g_filterInstances.end(), g_selectedFilterContext);
    if (foundIt == g_filterInstances.end()) {
        g_selectedFilterContext = nullptr;
        g_userPinnedFilter = false;
    }

    if (!g_userPinnedFilter) {
        if (!g_selectedFilterContext || !isParentActive(g_selectedFilterContext)) {
            RhythmFilterContext *bestActive = nullptr;
            RhythmFilterContext *bestShowing = nullptr;
            for (auto *cand : g_filterInstances) {
                if (isParentActive(cand)) {
                    bestActive = cand;
                    break;
                }
                if (!bestShowing && isParentShowing(cand)) {
                    bestShowing = cand;
                }
            }
            if (bestActive) {
                g_selectedFilterContext = bestActive;
            } else if (!g_selectedFilterContext) {
                g_selectedFilterContext = bestShowing ? bestShowing : g_filterInstances.front();
            }
        }
    }

    g_cachedActiveCtx.store(g_selectedFilterContext, std::memory_order_release);
    return g_selectedFilterContext;
}

std::vector<FilterInstanceInfo> listFilterInstances()
{
    std::lock_guard<std::mutex> lock(g_registryMutex);
    std::vector<FilterInstanceInfo> out;
    out.reserve(g_filterInstances.size());
    for (auto *ctx : g_filterInstances) {
        FilterInstanceInfo info;
        info.ctx = ctx;
        info.label = makeFilterLabel(ctx);
        info.parentActive = isParentActive(ctx);
        out.push_back(std::move(info));
    }
    return out;
}

void setActiveFilterContext(RhythmFilterContext *ctx, bool pinnedByUser)
{
    std::lock_guard<std::mutex> lock(g_registryMutex);
    auto it = std::find(g_filterInstances.begin(), g_filterInstances.end(), ctx);
    if (it != g_filterInstances.end()) {
        g_selectedFilterContext = ctx;
        g_userPinnedFilter = pinnedByUser;
        g_cachedActiveCtx.store(ctx, std::memory_order_release);
    }
}

void setFilterMidiDevice(RhythmFilterContext *ctx, int deviceIndex)
{
    if (!ctx)
        return;
    ctx->midiDeviceName = (deviceIndex >= 0) ? midi::MidiEngine::getInputDeviceName(deviceIndex) : "__none__";
    if (deviceIndex >= 0)
        ctx->midiEngine.openDevice(deviceIndex);
    else
        ctx->midiEngine.closeDevice();

    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "midi_device", deviceIndex);
            obs_data_set_string(settings, "midi_device_name", ctx->midiDeviceName.c_str());
            obs_data_release(settings);
        }
    }
}

void setFilterMidiOutDevice(RhythmFilterContext *ctx, int outDeviceIndex)
{
    if (!ctx)
        return;
    ctx->midiOutDeviceName = (outDeviceIndex == midi::MidiEngine::kOutAuto) ? "__auto__"
        : (outDeviceIndex == midi::MidiEngine::kOutDisabled) ? "__disabled__"
        : midi::MidiEngine::getOutputDeviceName(outDeviceIndex);
    ctx->midiEngine.openOutDevice(outDeviceIndex);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "midi_out_device", outDeviceIndex);
            obs_data_set_string(settings, "midi_out_device_name", ctx->midiOutDeviceName.c_str());
            obs_data_release(settings);
        }
    }
}

void setFilterClockDevice(RhythmFilterContext *ctx, int clockDeviceIndex)
{
    if (!ctx)
        return;
    ctx->clockDeviceName = clockIndexToName(clockDeviceIndex);
    ctx->midiEngine.openClockDevice(clockDeviceIndex);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "clock_device", clockDeviceIndex);
            obs_data_set_string(settings, "clock_device_name", ctx->clockDeviceName.c_str());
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

void setFilterAudioFollow(RhythmFilterContext *ctx, bool enabled)
{
    if (!ctx)
        return;
    ctx->midiEngine.setAudioFollowEnabled(enabled);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_bool(settings, "audio_follow", enabled);
            obs_data_release(settings);
        }
    }
}

void setFilterAudioFollowRange(RhythmFilterContext *ctx, int rangeMode)
{
    if (!ctx)
        return;
    ctx->midiEngine.setAudioFollowRange(rangeMode);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "audio_bpm_range", std::clamp(rangeMode, 0, 2));
            obs_data_release(settings);
        }
    }
}

void saveFilterSettings(RhythmFilterContext *ctx)
{
    if (!ctx || !ctx->source)
        return;
    obs_data_t *settings = obs_source_get_settings(ctx->source);
    if (settings) {
        saveProgramToSettings(ctx, settings);
        obs_data_release(settings);
    }
}

std::vector<HardwareCameraInfo> enumerateHardwareCameras()
{
    std::vector<HardwareCameraInfo> result;
    obs_properties_t *props = obs_get_source_properties("dshow_input");
    if (!props)
        return result;

    obs_property_t *devProp = obs_properties_get(props, "video_device_id");
    if (devProp && obs_property_get_type(devProp) == OBS_PROPERTY_LIST) {
        size_t count = obs_property_list_item_count(devProp);
        for (size_t i = 0; i < count; ++i) {
            const char *name = obs_property_list_item_name(devProp, i);
            const char *devId = obs_property_list_item_string(devProp, i);
            if (name && name[0] && devId && devId[0]) {
                result.push_back({name, devId});
            }
        }
    }
    obs_properties_destroy(props);
    return result;
}

void setFilterCameraSource(RhythmFilterContext *ctx, const char *sourceName)
{
    if (!ctx)
        return;
    attachCameraSource(ctx, sourceName);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            std::string savedName;
            {
                std::lock_guard<std::mutex> lock(ctx->camMutex);
                savedName = ctx->camSourceName;
            }
            obs_data_set_string(settings, "cam_source", savedName.c_str());
            obs_data_release(settings);
        }
    }
}

void setFilterCameraEnabled(RhythmFilterContext *ctx, bool enabled)
{
    if (!ctx)
        return;
    ctx->camEnabled.store(enabled, std::memory_order_release);
    syncCameraShowing(ctx);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_bool(settings, "cam_enabled", enabled);
            obs_data_release(settings);
        }
    }
}

void setFilterCameraBlendMode(RhythmFilterContext *ctx, int mode)
{
    if (!ctx)
        return;
    int clamped = std::clamp(mode, 0, 10);
    ctx->camBlendMode.store(clamped, std::memory_order_release);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_int(settings, "cam_blend", clamped);
            obs_data_release(settings);
        }
    }
}

void setFilterCameraMix(RhythmFilterContext *ctx, float mix)
{
    if (!ctx)
        return;
    float clamped = std::clamp(mix, 0.0f, 1.0f);
    ctx->camMix.store(clamped, std::memory_order_release);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_double(settings, "cam_mix", clamped);
            obs_data_release(settings);
        }
    }
}

void setFilterCameraPreFx(RhythmFilterContext *ctx, bool preFx)
{
    if (!ctx)
        return;
    ctx->camPreFx.store(preFx, std::memory_order_release);
    if (ctx->source) {
        obs_data_t *settings = obs_source_get_settings(ctx->source);
        if (settings) {
            obs_data_set_bool(settings, "cam_prefx", preFx);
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
