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
    void processAudioBuffer(const float *samples, size_t frames, uint32_t sampleRate);

    // Called on video_tick to decay beat pulse and apply sensitivity
    void updateTick(double deltaSeconds);

    // Evaluates multi-band onset autocorrelation BPM & beat phase from lock-free flux ring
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
    static constexpr uint32_t kFluxSize = 512; // ~5.12s at 100 Hz onset frames

    std::atomic<float> m_sensitivity{1.5f};
    std::atomic<float> m_bassRaw{0.0f};
    std::atomic<float> m_midRaw{0.0f};
    std::atomic<float> m_highRaw{0.0f};
    std::atomic<bool> m_beatTriggered{false};

    std::atomic<float> m_bassOut{0.0f};
    std::atomic<float> m_midOut{0.0f};
    std::atomic<float> m_highOut{0.0f};
    std::atomic<float> m_beatPulse{0.0f};

    // Lock-free SPSC onset flux ring (100 Hz hop = 10ms per sample)
    std::array<float, kFluxSize> m_fluxRing{};
    std::array<float, kFluxSize> m_bassRing{};
    std::atomic<uint32_t> m_fluxWriteIdx{0};

    // Simple 1-pole state variables for Bass (<180Hz) and High (>2.5kHz) split
    float m_lpState = 0.0f;
    float m_hpPrevIn = 0.0f;
    float m_hpState = 0.0f;
    float m_bassAvg = 0.01f;

    // 10ms hop accumulators on audio thread
    double m_accBassSq = 0.0;
    double m_accMidSq = 0.0;
    double m_accHighSq = 0.0;
    uint32_t m_accSamples = 0;
    float m_prevLogBass = 0.0f;
    float m_prevLogMid = 0.0f;
    float m_prevLogHigh = 0.0f;
};

} // namespace obs_rhythm_fx::mod
