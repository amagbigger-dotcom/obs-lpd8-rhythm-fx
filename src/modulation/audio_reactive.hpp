#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace obs_rhythm_fx::mod {

enum class AudioModSource : int {
    None = 0,
    Bass = 1,
    Mid = 2,
    High = 3,
    BeatPulse = 4
};

struct AudioRouting {
    AudioModSource source = AudioModSource::None;
    float amount = 0.0f; // -1.0 .. +1.0
    int targetSlot = 0;  // 0..3
    int targetParam = 0; // 0..3
};

class AudioReactiveEngine {
public:
    AudioReactiveEngine();

    // Called on OBS audio thread (must remain lock-free & allocation-free)
    void processAudioBuffer(const float *ch0, const float *ch1, size_t frames, uint32_t sampleRate);

    // Called on video_tick to decay beat pulse and apply sensitivity
    void updateTick(double deltaSeconds);

    // Resets & seeds the tempo histogram immediately when user taps BPM or changes BPM range
    void resetTempoFollowerSeed(double seedBpm);

    // BTrack-style unbiased ACF + Harmonic Comb + Rayleigh prior + Leaky Tempo Histogram
    // rangeMode: 0 = Normal (70..160), 1 = DnB/Fast (115..195), 2 = Wide (65..195)
    void evaluateTempoFollower(int rangeMode, double currentBpmHint,
                               double *outBpm, float *outConfidence, double *outTargetPhase);

    void setSensitivity(float sens) { m_sensitivity.store(sens, std::memory_order_release); }
    float getSensitivity() const { return m_sensitivity.load(std::memory_order_acquire); }

    float getBass() const { return m_bassOut.load(std::memory_order_acquire); }
    float getMid() const { return m_midOut.load(std::memory_order_acquire); }
    float getHigh() const { return m_highOut.load(std::memory_order_acquire); }
    float getBeatPulse() const { return m_beatPulse.load(std::memory_order_acquire); }

private:
    static constexpr uint32_t kFftSize = 512;
    static constexpr uint32_t kFftHop = 256;
    static constexpr uint32_t kFluxSize = 1024;   // ~11s at ~93.75 Hz (or 86.13 Hz) STFT onset frames
    static constexpr uint32_t kEvalWindow = 768;  // ~8.2s autocorrelation window
    static constexpr uint32_t kMaxLag = 390;      // Covers 4x harmonics down to 65 BPM
    static constexpr int kNumHistBins = 261;      // 65.0 .. 195.0 BPM in 0.5 BPM steps

    std::atomic<float> m_sensitivity{1.5f};
    std::atomic<float> m_bassRaw{0.0f};
    std::atomic<float> m_midRaw{0.0f};
    std::atomic<float> m_highRaw{0.0f};
    std::atomic<bool> m_beatTriggered{false};

    std::atomic<float> m_bassOut{0.0f};
    std::atomic<float> m_midOut{0.0f};
    std::atomic<float> m_highOut{0.0f};
    std::atomic<float> m_beatPulse{0.0f};

    // Lock-free SPSC STFT SuperFlux onset ring (~93.75 Hz at 48kHz)
    std::array<float, kFluxSize> m_fluxRing{};
    std::array<float, kFluxSize> m_bassRing{};
    std::atomic<uint32_t> m_fluxWriteIdx{0};
    std::atomic<double> m_fluxRateHz{93.75};

    // Precomputed 512-pt Radix-2 FFT tables (const after constructor)
    std::array<float, kFftSize> m_hannWindow{};
    std::array<uint16_t, kFftSize> m_bitRev{};
    std::array<float, kFftSize / 2> m_twiddleCos{};
    std::array<float, kFftSize / 2> m_twiddleSin{};

    // Audio-thread FFT & 3-band RMS state (no locks, no allocations)
    std::array<float, kFftSize> m_fftHistory{};
    std::array<float, kFftSize> m_fftRe{};
    std::array<float, kFftSize> m_fftIm{};
    std::array<float, kFftSize / 2 + 1> m_prevLogMag{};
    uint32_t m_fftHistPos = 0;
    uint32_t m_hopSamples = 0;
    uint32_t m_hopPairToggle = 0;
    float m_pendingFlux = 0.0f;
    float m_pendingKick = 0.0f;

    float m_lpSub = 0.0f;
    float m_hpAirPrevIn = 0.0f;
    float m_hpAir = 0.0f;
    float m_bassAvg = 0.01f;

    // Leaky Tempo Histogram & Lock State Machine (video_tick thread only)
    std::array<float, kEvalWindow> m_workOdf{};
    std::array<float, kEvalWindow> m_workRaw{};
    std::array<float, kEvalWindow> m_workBass{};
    std::array<float, kMaxLag + 1> m_workAcf{};
    std::array<float, kNumHistBins> m_tempoHist{};
    std::array<float, kNumHistBins> m_sortedHist{};
    bool m_isLocked = false;
    double m_lockedBpm = 0.0;
    double m_acquireBpm = 0.0;
    int m_acquireCount = 0;
    int m_lastRangeMode = -1;
    double m_jumpCandBpm = 0.0;
    int m_jumpCandCount = 0;
};

} // namespace obs_rhythm_fx::mod
