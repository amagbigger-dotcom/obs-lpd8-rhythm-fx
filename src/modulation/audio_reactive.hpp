#pragma once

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

    void setSensitivity(float sens) { m_sensitivity.store(sens, std::memory_order_release); }
    float getSensitivity() const { return m_sensitivity.load(std::memory_order_acquire); }

    float getBass() const { return m_bassOut.load(std::memory_order_acquire); }
    float getMid() const { return m_midOut.load(std::memory_order_acquire); }
    float getHigh() const { return m_highOut.load(std::memory_order_acquire); }
    float getBeatPulse() const { return m_beatPulse.load(std::memory_order_acquire); }

private:
    std::atomic<float> m_sensitivity{1.5f};
    std::atomic<float> m_bassRaw{0.0f};
    std::atomic<float> m_midRaw{0.0f};
    std::atomic<float> m_highRaw{0.0f};
    std::atomic<bool> m_beatTriggered{false};

    std::atomic<float> m_bassOut{0.0f};
    std::atomic<float> m_midOut{0.0f};
    std::atomic<float> m_highOut{0.0f};
    std::atomic<float> m_beatPulse{0.0f};

    // Simple 1-pole state variables for Bass (<180Hz) and High (>2.5kHz) split
    float m_lpState = 0.0f;
    float m_hpPrevIn = 0.0f;
    float m_hpState = 0.0f;
    float m_bassAvg = 0.01f;
};

} // namespace obs_rhythm_fx::mod
