#include "modulation/audio_reactive.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::mod {

AudioReactiveEngine::AudioReactiveEngine() = default;

void AudioReactiveEngine::processAudioBuffer(const float *samples, size_t frames, uint32_t sampleRate)
{
    if (!samples || frames == 0 || sampleRate == 0)
        return;

    const float dt = 1.0f / static_cast<float>(sampleRate);
    const float rcLow = 1.0f / (2.0f * 3.14159265f * 180.0f);
    const float alphaLow = dt / (rcLow + dt);

    const float rcHigh = 1.0f / (2.0f * 3.14159265f * 2500.0f);
    const float alphaHigh = rcHigh / (rcHigh + dt);

    float sumBass = 0.0f;
    float sumMid = 0.0f;
    float sumHigh = 0.0f;

    for (size_t i = 0; i < frames; ++i) {
        float x = samples[i];
        m_lpState += alphaLow * (x - m_lpState);
        m_hpState = alphaHigh * (m_hpState + x - m_hpPrevIn);
        m_hpPrevIn = x;

        float bass = m_lpState;
        float high = m_hpState;
        float mid = x - bass - high;

        sumBass += bass * bass;
        sumMid += mid * mid;
        sumHigh += high * high;
    }

    float invFrames = 1.0f / static_cast<float>(frames);
    float rmsBass = std::sqrt(sumBass * invFrames);
    float rmsMid = std::sqrt(sumMid * invFrames);
    float rmsHigh = std::sqrt(sumHigh * invFrames);

    m_bassRaw.store(rmsBass, std::memory_order_release);
    m_midRaw.store(rmsMid, std::memory_order_release);
    m_highRaw.store(rmsHigh, std::memory_order_release);

    // Onset / Kick detection on Bass band
    m_bassAvg = m_bassAvg * 0.92f + rmsBass * 0.08f;
    if (rmsBass > m_bassAvg * 1.45f && rmsBass > 0.03f) {
        m_beatTriggered.store(true, std::memory_order_release);
    }
}

void AudioReactiveEngine::updateTick(double deltaSeconds)
{
    float sens = m_sensitivity.load(std::memory_order_acquire);
    float b = std::clamp(m_bassRaw.load(std::memory_order_acquire) * sens * 2.5f, 0.0f, 1.0f);
    float m = std::clamp(m_midRaw.load(std::memory_order_acquire) * sens * 3.0f, 0.0f, 1.0f);
    float h = std::clamp(m_highRaw.load(std::memory_order_acquire) * sens * 3.5f, 0.0f, 1.0f);

    m_bassOut.store(b, std::memory_order_release);
    m_midOut.store(m, std::memory_order_release);
    m_highOut.store(h, std::memory_order_release);

    float pulse = m_beatPulse.load(std::memory_order_acquire);
    if (m_beatTriggered.exchange(false, std::memory_order_acq_rel)) {
        pulse = 1.0f;
    } else {
        pulse = std::max(0.0f, pulse - static_cast<float>(deltaSeconds * 5.5));
    }
    m_beatPulse.store(pulse, std::memory_order_release);
}

} // namespace obs_rhythm_fx::mod
