#include "modulation/audio_reactive.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::mod {

namespace {

constexpr double kHistMinBpm = 65.0;
constexpr double kHistStepBpm = 0.5;

double binToBpm(int bin)
{
    return kHistMinBpm + static_cast<double>(bin) * kHistStepBpm;
}

float sampleAcfLinear(const float *acf, uint32_t maxLag, double lag)
{
    if (lag < 1.0 || lag >= static_cast<double>(maxLag))
        return 0.0f;
    uint32_t i0 = static_cast<uint32_t>(lag);
    uint32_t i1 = std::min(i0 + 1u, maxLag);
    float frac = static_cast<float>(lag - static_cast<double>(i0));
    return acf[i0] * (1.0f - frac) + acf[i1] * frac;
}

float sampleRingLinear(const float *arr, uint32_t len, double idx)
{
    if (idx < 0.0 || idx >= static_cast<double>(len - 1u))
        return 0.0f;
    uint32_t i0 = static_cast<uint32_t>(idx);
    uint32_t i1 = i0 + 1u;
    float frac = static_cast<float>(idx - static_cast<double>(i0));
    return arr[i0] * (1.0f - frac) + arr[i1] * frac;
}

} // namespace

AudioReactiveEngine::AudioReactiveEngine() = default;

void AudioReactiveEngine::processAudioBuffer(const float *ch0, const float *ch1, size_t frames, uint32_t sampleRate)
{
    if (!ch0 || frames == 0 || sampleRate == 0)
        return;

    const float dt = 1.0f / static_cast<float>(sampleRate);
    constexpr float twoPi = 2.0f * 3.14159265f;

    const float rcSub = 1.0f / (twoPi * 130.0f);
    const float alphaSub = dt / (rcSub + dt);

    const float rcMid = 1.0f / (twoPi * 1200.0f);
    const float alphaMid = dt / (rcMid + dt);

    const float rcAir = 1.0f / (twoPi * 5000.0f);
    const float alphaAir = rcAir / (rcAir + dt);

    float sumSub = 0.0f;
    float sumMid = 0.0f;
    float sumHigh = 0.0f;

    const uint32_t hopTarget = std::max<uint32_t>(sampleRate / 100u, 32u);
    m_fluxRateHz.store(static_cast<double>(sampleRate) / static_cast<double>(hopTarget), std::memory_order_relaxed);

    for (size_t i = 0; i < frames; ++i) {
        float x = ch1 ? (0.5f * (ch0[i] + ch1[i])) : ch0[i];

        m_lpSub += alphaSub * (x - m_lpSub);
        m_lpMid += alphaMid * (x - m_lpMid);
        m_hpAir = alphaAir * (m_hpAir + x - m_hpAirPrevIn);
        m_hpAirPrevIn = x;

        float sub = m_lpSub;
        float lowMid = m_lpMid - m_lpSub;
        float highMid = x - m_lpMid - m_hpAir;
        float air = m_hpAir;

        float s2 = sub * sub;
        float lm2 = lowMid * lowMid;
        float hm2 = highMid * highMid;
        float a2 = air * air;

        sumSub += s2;
        sumMid += lm2;
        sumHigh += hm2 + a2;

        m_accSubSq += static_cast<double>(s2);
        m_accLowMidSq += static_cast<double>(lm2);
        m_accHighMidSq += static_cast<double>(hm2);
        m_accAirSq += static_cast<double>(a2);
        ++m_accSamples;

        if (m_accSamples >= hopTarget) {
            double invHop = 1.0 / static_cast<double>(m_accSamples);
            float rSub = std::sqrt(static_cast<float>(m_accSubSq * invHop));
            float rLm  = std::sqrt(static_cast<float>(m_accLowMidSq * invHop));
            float rHm  = std::sqrt(static_cast<float>(m_accHighMidSq * invHop));
            float rAir = std::sqrt(static_cast<float>(m_accAirSq * invHop));

            float lSub = std::log1p(35.0f * rSub);
            float lLm  = std::log1p(35.0f * rLm);
            float lHm  = std::log1p(35.0f * rHm);
            float lAir = std::log1p(35.0f * rAir);

            // Kick & snare dominate; air hats heavily suppressed to eliminate 2x octave triggers
            float flux = std::max(0.0f, lSub - m_prevLogSub) * 2.50f
                       + std::max(0.0f, lLm  - m_prevLogLowMid) * 1.10f
                       + std::max(0.0f, lHm  - m_prevLogHighMid) * 0.55f
                       + std::max(0.0f, lAir - m_prevLogAir) * 0.15f;

            m_prevLogSub     = m_prevLogSub * 0.35f + lSub * 0.65f;
            m_prevLogLowMid  = m_prevLogLowMid * 0.35f + lLm * 0.65f;
            m_prevLogHighMid = m_prevLogHighMid * 0.35f + lHm * 0.65f;
            m_prevLogAir     = m_prevLogAir * 0.35f + lAir * 0.65f;

            uint32_t wIdx = m_fluxWriteIdx.load(std::memory_order_relaxed);
            m_fluxRing[wIdx & (kFluxSize - 1u)] = flux;
            m_bassRing[wIdx & (kFluxSize - 1u)] = std::max(0.0f, lSub - m_prevLogSub * 0.6f) + rSub * 1.5f;
            m_fluxWriteIdx.store(wIdx + 1u, std::memory_order_release);

            m_accSubSq = 0.0;
            m_accLowMidSq = 0.0;
            m_accHighMidSq = 0.0;
            m_accAirSq = 0.0;
            m_accSamples = 0;
        }
    }

    float invFrames = 1.0f / static_cast<float>(frames);
    float rmsBass = std::sqrt(sumSub * invFrames);
    float rmsMid = std::sqrt(sumMid * invFrames);
    float rmsHigh = std::sqrt(sumHigh * invFrames);

    m_bassRaw.store(rmsBass, std::memory_order_release);
    m_midRaw.store(rmsMid, std::memory_order_release);
    m_highRaw.store(rmsHigh, std::memory_order_release);

    // Onset / Kick detection on Bass band
    m_bassAvg = m_bassAvg * 0.92f + rmsBass * 0.08f;
    if (rmsBass > m_bassAvg * 1.45f && rmsBass > 0.025f) {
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

void AudioReactiveEngine::resetTempoFollowerSeed(double seedBpm)
{
    double clamped = std::clamp(seedBpm, 65.0, 195.0);
    m_isLocked = true;
    m_lockedBpm = clamped;
    m_acquireBpm = clamped;
    m_acquireCount = 0;
    m_jumpCandBpm = 0.0;
    m_jumpCandCount = 0;
    for (int b = 0; b < kNumHistBins; ++b) {
        double d = (binToBpm(b) - clamped) / 2.2;
        m_tempoHist[b] = static_cast<float>(0.65 * std::exp(-0.5 * d * d));
    }
}

void AudioReactiveEngine::evaluateTempoFollower(int rangeMode, double currentBpmHint,
                                                double *outBpm, float *outConfidence, double *outTargetPhase)
{
    if (!outBpm || !outConfidence || !outTargetPhase)
        return;

    if (rangeMode != m_lastRangeMode) {
        m_lastRangeMode = rangeMode;
        m_isLocked = false;
        m_lockedBpm = 0.0;
        m_acquireBpm = 0.0;
        m_acquireCount = 0;
        m_jumpCandBpm = 0.0;
        m_jumpCandCount = 0;
        m_tempoHist.fill(0.0f);
    }

    const double fallbackBpm = m_isLocked ? m_lockedBpm : currentBpmHint;

    uint32_t wIdx = m_fluxWriteIdx.load(std::memory_order_acquire);
    if (wIdx < 400u) { // Wait for 4.0 seconds of audio before locking
        *outBpm = fallbackBpm;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    const uint32_t evalLen = std::min<uint32_t>(wIdx, kEvalWindow);
    float rawSum = 0.0f;
    for (uint32_t i = 0; i < evalLen; ++i) {
        uint32_t slot = (wIdx - evalLen + i) & (kFluxSize - 1u);
        m_workRaw[i] = m_fluxRing[slot];
        m_workBass[i] = m_bassRing[slot];
        rawSum += m_workRaw[i];
    }

    const float rawMean = rawSum / static_cast<float>(evalLen);
    if (rawMean < 0.0020f) {
        // Silence / breakdown pause: freeze histogram and hold locked BPM
        *outBpm = fallbackBpm;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    // 1. Gentle [0.25, 0.50, 0.25] temporal smoothing + adaptive baseline subtraction
    // Smooths ~10ms micro-timing jitter into broad ~25ms beat pulses for clean ACF ridges
    float localAvg = rawMean;
    float odfSum = 0.0f;
    for (uint32_t i = 0; i < evalLen; ++i) {
        float prev = (i > 0) ? m_workRaw[i - 1] : m_workRaw[i];
        float cur = m_workRaw[i];
        float next = (i + 1u < evalLen) ? m_workRaw[i + 1] : m_workRaw[i];
        float smoothed = 0.25f * prev + 0.50f * cur + 0.25f * next;

        localAvg = localAvg * 0.92f + smoothed * 0.08f;
        m_workOdf[i] = std::max(0.0f, smoothed - localAvg * 0.85f);
        odfSum += m_workOdf[i];
    }
    const float odfMean = odfSum / static_cast<float>(evalLen);

    double varAcc = 0.0;
    for (uint32_t i = 0; i < evalLen; ++i) {
        m_workOdf[i] -= odfMean;
        varAcc += static_cast<double>(m_workOdf[i]) * static_cast<double>(m_workOdf[i]);
    }
    const double var0 = varAcc / static_cast<double>(evalLen);
    if (var0 < 1.0e-7) {
        *outBpm = fallbackBpm;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    // 2. Unbiased Pearson Autocorrelation (eliminates short-lag bias)
    const uint32_t maxLag = std::min<uint32_t>(kMaxLag, (evalLen * 55u) / 100u);
    m_workAcf[0] = 1.0f;
    for (uint32_t L = 1; L <= maxLag; ++L) {
        double dot = 0.0;
        const uint32_t count = evalLen - L;
        for (uint32_t t = L; t < evalLen; ++t) {
            dot += static_cast<double>(m_workOdf[t]) * static_cast<double>(m_workOdf[t - L]);
        }
        double normVal = dot / (static_cast<double>(count) * var0);
        m_workAcf[L] = static_cast<float>(std::max(0.0, normVal));
    }

    // 3. Harmonic Comb Filterbank + Rayleigh Prior -> Slow Unbiased Leaky Tempo Histogram
    double minBpm = 70.0;
    double maxBpm = 160.0;
    double priorCenter = 124.0;
    if (rangeMode == 1) {
        minBpm = 115.0;
        maxBpm = 195.0;
        priorCenter = 168.0;
    } else if (rangeMode == 2) {
        minBpm = 65.0;
        maxBpm = 195.0;
        priorCenter = 126.0;
    }

    const double fluxRate = m_fluxRateHz.load(std::memory_order_relaxed);
    const double samplesPerMin = fluxRate * 60.0;

    for (int b = 0; b < kNumHistBins; ++b) {
        double candBpm = binToBpm(b);
        if (candBpm < minBpm || candBpm > maxBpm) {
            m_tempoHist[b] *= 0.80f;
            continue;
        }

        double tau = samplesPerMin / candBpm;
        static constexpr float kHarmWeights[4] = {0.50f, 0.28f, 0.14f, 0.08f};
        float comb = 0.0f;
        float wSum = 0.0f;
        float acf1 = 0.0f;
        float acf2 = 0.0f;
        for (int h = 0; h < 4; ++h) {
            double hLag = tau * static_cast<double>(h + 1);
            if (hLag <= static_cast<double>(maxLag - 2u)) {
                float v = sampleAcfLinear(m_workAcf.data(), maxLag, hLag);
                comb += kHarmWeights[h] * v;
                wSum += kHarmWeights[h];
                if (h == 0) acf1 = v;
                if (h == 1) acf2 = v;
            }
        }
        if (wSum > 0.0f) {
            comb /= wSum;
        }

        // Anti-double-time guard: kill 2x harmonic peak if 1*tau lacks fundamental energy
        if (acf2 > 0.05f && acf1 < acf2 * 0.35f) {
            comb *= 0.40f;
        }
        // Anti-half-time guard: resolve 0.5x ambiguity upward if double tempo has strong ACF
        if (candBpm < 95.0 && candBpm * 2.0 <= maxBpm) {
            float halfTauAcf = sampleAcfLinear(m_workAcf.data(), maxLag, tau * 0.5);
            if (halfTauAcf >= acf1 * 0.65f) {
                comb *= 0.70f;
            }
        }

        // Log-Gaussian (Rayleigh-style) perceptual prior
        double logDiff = std::log2(candBpm / priorCenter) / 0.45;
        float prior = static_cast<float>(std::exp(-0.5 * logDiff * logDiff));

        // Slow leaky histogram (~3.3s time constant at 5Hz evaluation -> immune to fills!)
        float instantScore = comb * prior;
        m_tempoHist[b] = m_tempoHist[b] * 0.93f + instantScore * 0.07f;
    }

    // 4. Histogram Peak & Contrast Check
    int bestBin = -1;
    float bestScore = 0.0f;
    int validCount = 0;
    for (int b = 0; b < kNumHistBins; ++b) {
        double candBpm = binToBpm(b);
        if (candBpm < minBpm || candBpm > maxBpm)
            continue;
        m_sortedHist[validCount++] = m_tempoHist[b];
        if (m_tempoHist[b] > bestScore) {
            bestScore = m_tempoHist[b];
            bestBin = b;
        }
    }

    if (bestBin < 0 || validCount < 5 || bestScore < 0.02f) {
        *outBpm = fallbackBpm;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    std::nth_element(m_sortedHist.begin(), m_sortedHist.begin() + validCount / 2, m_sortedHist.begin() + validCount);
    float medianScore = m_sortedHist[validCount / 2];
    float sharpness = (bestScore - medianScore) / (bestScore + 1.0e-5f);

    if (sharpness < 0.30f) {
        *outBpm = fallbackBpm;
        *outConfidence = 0.0f;
        *outTargetPhase = 0.0;
        return;
    }

    // Parabolic sub-bin interpolation (~0.05 BPM resolution)
    auto refineBin = [&](int binIdx) -> double {
        double val = binToBpm(binIdx);
        if (binIdx > 0 && binIdx + 1 < kNumHistBins) {
            float yL = m_tempoHist[binIdx - 1];
            float yC = m_tempoHist[binIdx];
            float yR = m_tempoHist[binIdx + 1];
            float denom = 2.0f * (yL - 2.0f * yC + yR);
            if (std::abs(denom) > 1.0e-6f) {
                double delta = std::clamp(static_cast<double>(yL - yR) / static_cast<double>(denom), -0.5, 0.5);
                val = std::clamp(val + delta * kHistStepBpm, minBpm, maxBpm);
            }
        }
        return val;
    };

    double peakBpm = refineBin(bestBin);

    // 5. Strict Acquisition & Hysteresis Lock State Machine
    if (!m_isLocked) {
        if (m_acquireBpm > 0.0 && std::abs(peakBpm - m_acquireBpm) <= 2.5) {
            ++m_acquireCount;
            m_acquireBpm = m_acquireBpm * 0.5 + peakBpm * 0.5;
        } else {
            m_acquireBpm = peakBpm;
            m_acquireCount = 1;
        }
        if (m_acquireCount >= 5) { // ~1.0s consistent consensus before first lock
            m_isLocked = true;
            m_lockedBpm = m_acquireBpm;
        } else {
            *outBpm = currentBpmHint;
            *outConfidence = 0.0f; // Stay in HOLD until consensus lock acquired
            *outTargetPhase = 0.0;
            return;
        }
    } else {
        // Find strongest local histogram bin near locked anchor (+/- 3.5 BPM)
        int anchorBin = -1;
        float anchorScore = 0.0f;
        for (int b = 0; b < kNumHistBins; ++b) {
            if (std::abs(binToBpm(b) - m_lockedBpm) <= 3.5 && m_tempoHist[b] > anchorScore) {
                anchorScore = m_tempoHist[b];
                anchorBin = b;
            }
        }

        if (std::abs(peakBpm - m_lockedBpm) <= 4.0) {
            // Smooth micro-tracking within locked track (+/- 4 BPM ceiling)
            m_lockedBpm = m_lockedBpm * 0.85 + peakBpm * 0.15;
            m_jumpCandCount = 0;
        } else {
            // Micro-track if current track anchor still strongly active
            if (anchorBin >= 0 && anchorScore >= bestScore * 0.65f) {
                double localBpm = refineBin(anchorBin);
                m_lockedBpm = m_lockedBpm * 0.88 + localBpm * 0.12;
            }
            // Genuine track transition requires >= 48% stronger candidate sustained ~2.4s (12 ticks)
            if (bestScore > anchorScore * 1.48f) {
                if (std::abs(peakBpm - m_jumpCandBpm) <= 2.5) {
                    ++m_jumpCandCount;
                } else {
                    m_jumpCandBpm = peakBpm;
                    m_jumpCandCount = 1;
                }
                if (m_jumpCandCount >= 12) {
                    m_lockedBpm = peakBpm;
                    m_jumpCandBpm = 0.0;
                    m_jumpCandCount = 0;
                }
            } else {
                m_jumpCandCount = std::max(0, m_jumpCandCount - 1);
            }
        }
    }

    // 6. Downbeat Phase Extraction from Kick/Sub Energy (multi-beat impulse cross-correlation)
    double lockedPeriod = samplesPerMin / m_lockedBpm;
    constexpr int kPhaseBins = 40;
    float bestPhaseScore = -1.0f;
    int bestPhaseBin = 0;
    for (int pb = 0; pb < kPhaseBins; ++pb) {
        double offsetFromEnd = (static_cast<double>(pb) / static_cast<double>(kPhaseBins)) * lockedPeriod;
        float pScore = 0.0f;
        for (int k = 0; k < 8; ++k) {
            double idx = static_cast<double>(evalLen - 1u) - (offsetFromEnd + static_cast<double>(k) * lockedPeriod);
            if (idx >= 1.0) {
                pScore += sampleRingLinear(m_workBass.data(), evalLen, idx);
            }
        }
        if (pScore > bestPhaseScore) {
            bestPhaseScore = pScore;
            bestPhaseBin = pb;
        }
    }

    *outBpm = m_lockedBpm;
    *outConfidence = std::clamp(sharpness, 0.0f, 1.0f);
    *outTargetPhase = static_cast<double>(bestPhaseBin) / static_cast<double>(kPhaseBins);
}

} // namespace obs_rhythm_fx::mod
