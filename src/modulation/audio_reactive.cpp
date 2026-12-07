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

    const uint32_t hopTarget = std::max<uint32_t>(sampleRate / 100u, 64u);

    for (size_t i = 0; i < frames; ++i) {
        float x = samples[i];
        m_lpState += alphaLow * (x - m_lpState);
        m_hpState = alphaHigh * (m_hpState + x - m_hpPrevIn);
        m_hpPrevIn = x;

        float bass = m_lpState;
        float high = m_hpState;
        float mid = x - bass - high;

        float bb = bass * bass;
        float mm = mid * mid;
        float hh = high * high;

        sumBass += bb;
        sumMid += mm;
        sumHigh += hh;

        m_accBassSq += static_cast<double>(bb);
        m_accMidSq += static_cast<double>(mm);
        m_accHighSq += static_cast<double>(hh);
        ++m_accSamples;

        if (m_accSamples >= hopTarget) {
            double invHop = 1.0 / static_cast<double>(m_accSamples);
            float hBass = std::sqrt(static_cast<float>(m_accBassSq * invHop));
            float hMid  = std::sqrt(static_cast<float>(m_accMidSq * invHop));
            float hHigh = std::sqrt(static_cast<float>(m_accHighSq * invHop));

            float lb = std::log1p(25.0f * hBass);
            float lm = std::log1p(25.0f * hMid);
            float lh = std::log1p(25.0f * hHigh);

            float flux = std::max(0.0f, lb - m_prevLogBass) * 1.50f
                       + std::max(0.0f, lm - m_prevLogMid) * 0.85f
                       + std::max(0.0f, lh - m_prevLogHigh) * 0.40f;

            m_prevLogBass = m_prevLogBass * 0.45f + lb * 0.55f;
            m_prevLogMid  = m_prevLogMid  * 0.45f + lm * 0.55f;
            m_prevLogHigh = m_prevLogHigh * 0.45f + lh * 0.55f;

            uint32_t wIdx = m_fluxWriteIdx.load(std::memory_order_relaxed);
            m_fluxRing[wIdx & (kFluxSize - 1u)] = flux;
            m_bassRing[wIdx & (kFluxSize - 1u)] = hBass;
            m_fluxWriteIdx.store(wIdx + 1u, std::memory_order_release);

            m_accBassSq = 0.0;
            m_accMidSq = 0.0;
            m_accHighSq = 0.0;
            m_accSamples = 0;
        }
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

void AudioReactiveEngine::evaluateTempoFollower(int rangeMode, double currentBpmHint,
                                                double *outBpm, float *outConfidence, double *outTargetPhase)
{
    if (!outBpm || !outConfidence || !outTargetPhase)
        return;

    uint32_t wIdx = m_fluxWriteIdx.load(std::memory_order_acquire);
    if (wIdx < kFluxSize) {
        *outBpm = currentBpmHint;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    std::array<float, kFluxSize> flux{};
    std::array<float, kFluxSize> bass{};
    float sum = 0.0f;
    for (uint32_t i = 0; i < kFluxSize; ++i) {
        uint32_t slot = (wIdx - kFluxSize + i) & (kFluxSize - 1u);
        flux[i] = m_fluxRing[slot];
        bass[i] = m_bassRing[slot];
        sum += flux[i];
    }

    float meanFlux = sum / static_cast<float>(kFluxSize);
    if (meanFlux < 0.0025f) {
        *outBpm = currentBpmHint;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    // Adaptive local threshold subtraction so sustained pads don't smear beat peaks
    float runningAvg = meanFlux;
    for (uint32_t i = 0; i < kFluxSize; ++i) {
        runningAvg = runningAvg * 0.90f + flux[i] * 0.10f;
        flux[i] = std::max(0.0f, flux[i] - runningAvg * 0.75f);
    }

    double minBpm = 70.0;
    double maxBpm = 160.0;
    if (rangeMode == 1) {
        minBpm = 115.0;
        maxBpm = 195.0;
    } else if (rangeMode == 2) {
        minBpm = 65.0;
        maxBpm = 195.0;
    }

    const int lagMin = std::clamp(static_cast<int>(std::floor(6000.0 / maxBpm)), 25, 110);
    const int lagMax = std::clamp(static_cast<int>(std::ceil(6000.0 / minBpm)), lagMin + 2, 120);

    std::array<float, 128> scores{};
    float bestScore = 0.0f;
    float sumScore = 0.0f;
    int scoreCount = 0;
    int bestLag = lagMin;

    for (int L = lagMin; L <= lagMax; ++L) {
        float acc = 0.0f;
        for (uint32_t t = 280; t < kFluxSize; ++t) {
            float comb = 0.60f * flux[t - static_cast<uint32_t>(L)]
                       + 0.30f * flux[t - static_cast<uint32_t>(L * 2)]
                       + (t >= static_cast<uint32_t>(L * 3) ? 0.10f * flux[t - static_cast<uint32_t>(L * 3)] : 0.0f);
            acc += flux[t] * comb;
        }
        // Subtle inertia bonus near current BPM to stabilize minor tempo jitter (without blocking big genre jumps)
        double candBpm = 6000.0 / static_cast<double>(L);
        double ratio = std::abs(candBpm - currentBpmHint) / std::max(currentBpmHint, 40.0);
        float weight = (ratio < 0.06) ? 1.12f : 1.0f;
        float s = acc * weight;
        scores[L] = s;
        sumScore += s;
        ++scoreCount;
        if (s > bestScore) {
            bestScore = s;
            bestLag = L;
        }
    }

    float avgScore = (scoreCount > 0) ? (sumScore / static_cast<float>(scoreCount)) : 0.0f;
    float conf = (bestScore > 1.0e-5f) ? std::clamp((bestScore - avgScore) / (bestScore + 1.0e-5f), 0.0f, 1.0f) : 0.0f;

    // Parabolic sub-frame refinement for fractional BPM precision
    double refinedLag = static_cast<double>(bestLag);
    if (bestLag > lagMin && bestLag < lagMax) {
        float sL = scores[bestLag - 1];
        float sC = scores[bestLag];
        float sR = scores[bestLag + 1];
        float denom = 2.0f * (sL - 2.0f * sC + sR);
        if (std::abs(denom) > 1.0e-6f) {
            double delta = std::clamp(static_cast<double>(sL - sR) / static_cast<double>(denom), -0.5, 0.5);
            refinedLag += delta;
        }
    }
    double bpm = std::clamp(6000.0 / refinedLag, minBpm, maxBpm);

    // Phase alignment over the most recent ~2.5s weighted toward kick/bass hits
    double period = refinedLag;
    constexpr int kPhaseBins = 32;
    float bestPhaseScore = -1.0f;
    int bestPhaseBin = 0;
    for (int b = 0; b < kPhaseBins; ++b) {
        double offsetFromEnd = (static_cast<double>(b) / static_cast<double>(kPhaseBins)) * period;
        float pScore = 0.0f;
        for (int k = 0; k < 4; ++k) {
            int idx = static_cast<int>(std::lround(static_cast<double>(kFluxSize - 1) - (offsetFromEnd + k * period)));
            if (idx >= 1 && idx < static_cast<int>(kFluxSize)) {
                pScore += flux[idx] * 0.7f + bass[idx] * 3.0f;
            }
        }
        if (pScore > bestPhaseScore) {
            bestPhaseScore = pScore;
            bestPhaseBin = b;
        }
    }

    // offsetFromEnd = fraction of a beat elapsed SINCE the most recent downbeat == current beat phase!
    double targetPhase = static_cast<double>(bestPhaseBin) / static_cast<double>(kPhaseBins);

    *outBpm = bpm;
    *outConfidence = conf;
    *outTargetPhase = targetPhase;
}

} // namespace obs_rhythm_fx::mod
