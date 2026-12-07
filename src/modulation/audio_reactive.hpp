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
    static constexpr uint32_t kFluxSize = 1024;   // ~10.24s at 100 Hz onset frames
    static constexpr uint32_t kEvalWindow = 800;  // 8.0s autocorrelation window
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

    // Lock-free SPSC onset flux ring (100 Hz hop = 10ms per frame)
    std::array<float, kFluxSize> m_fluxRing{};
    std::array<float, kFluxSize> m_bassRing{};
    std::atomic<uint32_t> m_fluxWriteIdx{0};
    std::atomic<double> m_fluxRateHz{100.0};

    // 4-band IIR splits on audio thread (<130Hz Kick, 130..1200Hz, 1200..5kHz, >5kHz)
    float m_lpSub = 0.0f;
    float m_lpMid = 0.0f;
    float m_hpAirPrevIn = 0.0f;
    float m_hpAir = 0.0f;
    float m_bassAvg = 0.01f;

    // 10ms hop accumulators on audio thread
    double m_accSubSq = 0.0;
    double m_accLowMidSq = 0.0;
    double m_accHighMidSq = 0.0;
    double m_accAirSq = 0.0;
    uint32_t m_accSamples = 0;
    float m_prevLogSub = 0.0f;
    float m_prevLogLowMid = 0.0f;
    float m_prevLogHighMid = 0.0f;
    float m_prevLogAir = 0.0f;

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
