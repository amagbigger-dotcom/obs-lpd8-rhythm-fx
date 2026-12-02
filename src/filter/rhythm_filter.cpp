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

    const float *samples = reinterpret_cast<const float *>(audioData->data[0]);
    uint32_t sampleRate = audio_output_get_sample_rate(obs_get_audio());
    ctx->audioEngine.processAudioBuffer(samples, audioData->frames, sampleRate);
}

void attachAudioSource(RhythmFilterContext *ctx, const char *sourceName)
{
    if (ctx->audioTapSource) {
        obs_source_remove_audio_capture_callback(ctx->audioTapSource, audioCaptureCallback, ctx);
        obs_source_release(ctx->audioTapSource);
        ctx->audioTapSource = nullptr;
    }
    ctx->audioSourceName = sourceName ? sourceName : "";
    if (!ctx->audioSourceName.empty()) {
        obs_source_t *src = obs_get_source_by_name(ctx->audioSourceName.c_str());
        if (src) {
            ctx->audioTapSource = src;
            obs_source_add_audio_capture_callback(ctx->audioTapSource, audioCaptureCallback, ctx);
        }
    }
}

const char *filterGetName(void *)
{
    return "LPD8 Rhythm FX Chain (MIDI Clock + 4 LFO + Audio)";
}

void filterUpdate(void *data, obs_data_t *settings)
{
    auto *ctx = static_cast<RhythmFilterContext *>(data);

    int midiDev = static_cast<int>(obs_data_get_int(settings, "midi_device"));
    if (midiDev != ctx->midiEngine.currentDeviceIndex()) {
        if (midiDev >= 0)
            ctx->midiEngine.openDevice(midiDev);
        else
            ctx->midiEngine.closeDevice();
    }

    ctx->midiEngine.setInternalBpm(obs_data_get_double(settings, "internal_bpm"));
    ctx->audioEngine.setSensitivity(static_cast<float>(obs_data_get_double(settings, "audio_sensitivity")));

    const char *audioSrc = obs_data_get_string(settings, "audio_source");
    if (ctx->audioSourceName != (audioSrc ? audioSrc : "")) {
        attachAudioSource(ctx, audioSrc);
    }

    int progIdx = static_cast<int>(obs_data_get_int(settings, "active_program"));
    ctx->lpd8.setActiveProgram(progIdx);
    ctx->lpd8.setKnobMode(static_cast<midi::KnobMode>(obs_data_get_int(settings, "knob_mode")));

    midi::ProgramState &prog = ctx->lpd8.program(ctx->lpd8.getActiveProgram());

    // Update 4 Effect Slots
    for (int s = 0; s < 4; ++s) {
        std::string prefix = "slot" + std::to_string(s) + "_";
        int effId = static_cast<int>(obs_data_get_int(settings, (prefix + "effect").c_str()));
        bool en = obs_data_get_bool(settings, (prefix + "enabled").c_str());
        prog.slotEffectId[s].store(effId, std::memory_order_release);
        prog.slotEnabled[s].store(en, std::memory_order_release);

        for (int p = 0; p < 4; ++p) {
            std::string pKey = prefix + "p" + std::to_string(p + 1);
            float val = static_cast<float>(obs_data_get_double(settings, pKey.c_str()));
            prog.slotParams[s][p].store(val, std::memory_order_release);
        }
    }

    // Update 4 LFOs
    for (int l = 0; l < 4; ++l) {
        std::string prefix = "lfo" + std::to_string(l) + "_";
        bool en = obs_data_get_bool(settings, (prefix + "enabled").c_str());
        float depth = static_cast<float>(obs_data_get_double(settings, (prefix + "depth").c_str()));
        prog.lfoEnabled[l].store(en, std::memory_order_release);
        prog.lfoDepth[l].store(depth, std::memory_order_release);

        mod::LfoConfig cfg;
        cfg.waveform = static_cast<mod::LfoWaveform>(obs_data_get_int(settings, (prefix + "wave").c_str()));
        cfg.division = static_cast<mod::ClockDivision>(obs_data_get_int(settings, (prefix + "div").c_str()));
        cfg.targetSlot = static_cast<int>(obs_data_get_int(settings, (prefix + "target_slot").c_str()));
        cfg.targetParam = static_cast<int>(obs_data_get_int(settings, (prefix + "target_param").c_str()));
        cfg.smoothing = static_cast<float>(obs_data_get_double(settings, (prefix + "smooth").c_str()));
        cfg.bipolar = obs_data_get_bool(settings, (prefix + "bipolar").c_str());
        ctx->lfoEngine.setConfig(l, cfg);
    }

    // Audio Routings
    for (int r = 0; r < 2; ++r) {
        std::string prefix = "audio_mod" + std::to_string(r) + "_";
        ctx->audioRoutings[r].source = static_cast<mod::AudioModSource>(obs_data_get_int(settings, (prefix + "src").c_str()));
        ctx->audioRoutings[r].amount = static_cast<float>(obs_data_get_double(settings, (prefix + "amt").c_str()));
        ctx->audioRoutings[r].targetSlot = static_cast<int>(obs_data_get_int(settings, (prefix + "slot").c_str()));
        ctx->audioRoutings[r].targetParam = static_cast<int>(obs_data_get_int(settings, (prefix + "param").c_str()));
    }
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

    ctx->midiEngine.updateFallbackClock(seconds);
    ctx->audioEngine.updateTick(seconds);

    double beatPos = ctx->midiEngine.getBeatPosition();
    ctx->lfoEngine.update(beatPos, seconds);

    const midi::ProgramState &prog = ctx->lpd8.program(ctx->lpd8.getActiveProgram());

    // Start with base knob values [slot][p1..p4]
    for (int s = 0; s < 4; ++s) {
        for (int p = 0; p < 4; ++p) {
            ctx->evaluatedParams[s][p] = prog.slotParams[s][p].load(std::memory_order_acquire);
        }
    }

    // Apply 4 LFO modulations
    for (int l = 0; l < 4; ++l) {
        if (!prog.lfoEnabled[l].load(std::memory_order_acquire))
            continue;
        float depth = prog.lfoDepth[l].load(std::memory_order_acquire);
        const mod::LfoConfig &cfg = ctx->lfoEngine.config(l);
        int s = cfg.targetSlot & 3;
        int p = cfg.targetParam & 3;
        ctx->evaluatedParams[s][p] += ctx->lfoEngine.getValue(l) * depth;
    }

    // Apply Audio-Reactive modulations
    for (int r = 0; r < 2; ++r) {
        const mod::AudioRouting &route = ctx->audioRoutings[r];
        float modSignal = 0.0f;
        switch (route.source) {
        case mod::AudioModSource::Bass:      modSignal = ctx->audioEngine.getBass(); break;
        case mod::AudioModSource::Mid:       modSignal = ctx->audioEngine.getMid(); break;
        case mod::AudioModSource::High:      modSignal = ctx->audioEngine.getHigh(); break;
        case mod::AudioModSource::BeatPulse: modSignal = ctx->audioEngine.getBeatPulse(); break;
        default: break;
        }
        if (route.source != mod::AudioModSource::None) {
            int s = route.targetSlot & 3;
            int p = route.targetParam & 3;
            ctx->evaluatedParams[s][p] += modSignal * route.amount;
        }
    }

    // Clamp final parameters to 0.0 .. 1.0
    for (int s = 0; s < 4; ++s) {
        for (int p = 0; p < 4; ++p) {
            ctx->evaluatedParams[s][p] = std::clamp(ctx->evaluatedParams[s][p], 0.0f, 1.0f);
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

    // Collect enabled effect slots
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

    // Render source into texRenderA first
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

        gs_effect_set_texture(ctx->paramImage, currentTex);
        gs_effect_set_int(ctx->paramEffectId, prog.slotEffectId[slotIdx].load(std::memory_order_acquire));
        gs_effect_set_float(ctx->paramP1, ctx->evaluatedParams[slotIdx][0]);
        gs_effect_set_float(ctx->paramP2, ctx->evaluatedParams[slotIdx][1]);
        gs_effect_set_float(ctx->paramP3, ctx->evaluatedParams[slotIdx][2]);
        gs_effect_set_float(ctx->paramP4, ctx->evaluatedParams[slotIdx][3]);
        gs_effect_set_float(ctx->paramTime, ctx->totalTimeSec);
        gs_effect_set_float(ctx->paramBeatPhase, beatPhase);
        gs_effect_set_float(ctx->paramAudioBass, ctx->audioEngine.getBass());
        gs_effect_set_float(ctx->paramAudioMid, ctx->audioEngine.getMid());
        gs_effect_set_float(ctx->paramAudioHigh, ctx->audioEngine.getHigh());
        gs_effect_set_vec2(ctx->paramTexelSize, &texelSize);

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

    // 1. MIDI & Clock Section
    obs_property_t *midiList = obs_properties_add_list(
        props, "midi_device", "MIDI Eszköz (Akai LPD8 mk2 / Clock)",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(midiList, "-- Nincs kiválasztva --", -1);
    auto devs = midi::MidiEngine::enumerateInputDevices();
    for (size_t i = 0; i < devs.size(); ++i) {
        obs_property_list_add_int(midiList, devs[i].c_str(), static_cast<long long>(i));
    }

    obs_properties_add_float_slider(props, "internal_bpm", "Belső Fallback BPM", 40.0, 240.0, 0.5);
    obs_properties_add_button(props, "tap_tempo", "Tap Tempo", onTapTempoClicked);

    // 2. LPD8 Program & Knob Mode
    obs_property_t *progList = obs_properties_add_list(
        props, "active_program", "Aktív LPD8 Program (PROG 1–4)",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(progList, "PROG 1 (Ch 1)", 0);
    obs_property_list_add_int(progList, "PROG 2 (Ch 2)", 1);
    obs_property_list_add_int(progList, "PROG 3 (Ch 3)", 2);
    obs_property_list_add_int(progList, "PROG 4 (Ch 4)", 3);

    obs_property_t *knobModeList = obs_properties_add_list(
        props, "knob_mode", "K5–K8 Potméter Mód",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(knobModeList, "Live Chain (K5..K8 = Slot 1..4 Fő Paraméter P1)", 0);
    obs_property_list_add_int(knobModeList, "Slot Focus (K5..K8 = Kijelölt Effekt P1..P4)", 1);

    // 3. Audio Reactive Section
    obs_property_t *audioList = obs_properties_add_list(
        props, "audio_source", "Audio Forrás (Zene Ritmuskövetés)",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(audioList, "-- Kikapcsolva --", "");
    obs_enum_sources(enumAudioSources, audioList);
    obs_properties_add_float_slider(props, "audio_sensitivity", "Audio Érzékenység", 0.1, 5.0, 0.1);

    for (int r = 0; r < 2; ++r) {
        std::string prefix = "audio_mod" + std::to_string(r) + "_";
        std::string label = "Audio Mod " + std::to_string(r + 1);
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

    // 4. 4 Effect Slots (PAD 1..4)
    const auto &effects = EffectRegistry::allEffects();
    for (int s = 0; s < 4; ++s) {
        std::string prefix = "slot" + std::to_string(s) + "_";
        std::string slotLabel = "Effekt Slot " + std::to_string(s + 1) + " [PAD " + std::to_string(s + 1) + "]";
        obs_properties_add_bool(props, (prefix + "enabled").c_str(), (slotLabel + " Bekapcsolva").c_str());

        obs_property_t *effList = obs_properties_add_list(
            props, (prefix + "effect").c_str(), (slotLabel + " Típus").c_str(),
            OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
        for (const auto &e : effects) {
            obs_property_list_add_int(effList, e.displayName, e.id);
        }

        for (int p = 0; p < 4; ++p) {
            std::string pKey = prefix + "p" + std::to_string(p + 1);
            std::string pLabel = slotLabel + " - P" + std::to_string(p + 1);
            obs_properties_add_float_slider(props, pKey.c_str(), pLabel.c_str(), 0.0, 1.0, 0.01);
        }
    }

    // 5. 4 LFOs (PAD 5..8 & K1..K4)
    for (int l = 0; l < 4; ++l) {
        std::string prefix = "lfo" + std::to_string(l) + "_";
        std::string lfoLabel = "LFO " + std::to_string(l + 1) + " [PAD " + std::to_string(l + 5) + " / K" + std::to_string(l + 1) + "]";
        obs_properties_add_bool(props, (prefix + "enabled").c_str(), (lfoLabel + " Bekapcsolva").c_str());
        obs_properties_add_float_slider(props, (prefix + "depth").c_str(), (lfoLabel + " Intenzitás (Depth)").c_str(), 0.0, 1.0, 0.01);

        obs_property_t *waveList = obs_properties_add_list(
            props, (prefix + "wave").c_str(), (lfoLabel + " Hullámforma").c_str(),
            OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
        obs_property_list_add_int(waveList, "Sine", 0);
        obs_property_list_add_int(waveList, "Triangle", 1);
        obs_property_list_add_int(waveList, "Saw Up", 2);
        obs_property_list_add_int(waveList, "Saw Down", 3);
        obs_property_list_add_int(waveList, "Square", 4);
        obs_property_list_add_int(waveList, "Random S&H", 5);

        obs_property_t *divList = obs_properties_add_list(
            props, (prefix + "div").c_str(), (lfoLabel + " MIDI Clock Osztás").c_str(),
            OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
        obs_property_list_add_int(divList, "1/1 (1 Ütem)", 0);
        obs_property_list_add_int(divList, "1/2", 1);
        obs_property_list_add_int(divList, "1/4 (Negyed / Beat)", 2);
        obs_property_list_add_int(divList, "1/8", 3);
        obs_property_list_add_int(divList, "1/16", 4);
        obs_property_list_add_int(divList, "1/32", 5);
        obs_property_list_add_int(divList, "1/4T (Triola)", 6);
        obs_property_list_add_int(divList, "1/8D (Pontozott)", 7);

        obs_properties_add_int_slider(props, (prefix + "target_slot").c_str(), (lfoLabel + " Cél Effekt Slot (0–3)").c_str(), 0, 3, 1);
        obs_properties_add_int_slider(props, (prefix + "target_param").c_str(), (lfoLabel + " Cél Paraméter P1–P4 (0–3)").c_str(), 0, 3, 1);
        obs_properties_add_float_slider(props, (prefix + "smooth").c_str(), (lfoLabel + " Simítás").c_str(), 0.0, 0.95, 0.01);
        obs_properties_add_bool(props, (prefix + "bipolar").c_str(), (lfoLabel + " Bipoláris (-1..+1)").c_str());
    }

    return props;
}

void filterDefaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, "midi_device", -1);
    obs_data_set_default_double(settings, "internal_bpm", 120.0);
    obs_data_set_default_int(settings, "active_program", 0);
    obs_data_set_default_int(settings, "knob_mode", 0);
    obs_data_set_default_double(settings, "audio_sensitivity", 1.5);

    const int defaultEffects[4] = {0, 1, 2, 9};
    for (int s = 0; s < 4; ++s) {
        std::string prefix = "slot" + std::to_string(s) + "_";
        obs_data_set_default_bool(settings, (prefix + "enabled").c_str(), s == 0);
        obs_data_set_default_int(settings, (prefix + "effect").c_str(), defaultEffects[s]);
        const auto &desc = EffectRegistry::getEffect(defaultEffects[s]);
        for (int p = 0; p < 4; ++p) {
            obs_data_set_default_double(settings, (prefix + "p" + std::to_string(p + 1)).c_str(), desc.defaultParams[p]);
        }
    }

    for (int l = 0; l < 4; ++l) {
        std::string prefix = "lfo" + std::to_string(l) + "_";
        obs_data_set_default_bool(settings, (prefix + "enabled").c_str(), l == 0);
        obs_data_set_default_double(settings, (prefix + "depth").c_str(), 0.4);
        obs_data_set_default_int(settings, (prefix + "wave").c_str(), 0);
        obs_data_set_default_int(settings, (prefix + "div").c_str(), 2);
        obs_data_set_default_int(settings, (prefix + "target_slot").c_str(), l);
        obs_data_set_default_int(settings, (prefix + "target_param").c_str(), 0);
        obs_data_set_default_double(settings, (prefix + "smooth").c_str(), 0.05);
        obs_data_set_default_bool(settings, (prefix + "bipolar").c_str(), true);
    }
}

} // namespace

RhythmFilterContext *getActiveFilterContext()
{
    return g_activeFilterContext.load(std::memory_order_acquire);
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
    info.get_properties = filterGetProperties;
    info.get_defaults   = filterDefaults;
    info.video_tick     = filterTick;
    info.video_render   = filterRender;

    obs_register_source(&info);
}

} // namespace obs_rhythm_fx::filter
