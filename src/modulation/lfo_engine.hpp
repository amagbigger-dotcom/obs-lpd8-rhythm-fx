#pragma once

#include <array>
#include <cstdint>

namespace obs_rhythm_fx::mod {

enum class LfoWaveform : int {
    Sine = 0,
    Triangle = 1,
    SawUp = 2,
    SawDown = 3,
    Square = 4,
    RandomSH = 5
};

enum class ClockDivision : int {
    Div_1_1 = 0,   // 4 beats (1 bar)
    Div_1_2 = 1,   // 2 beats
    Div_1_4 = 2,   // 1 beat (quarter note)
    Div_1_8 = 3,   // 0.5 beat
    Div_1_16 = 4,  // 0.25 beat
    Div_1_32 = 5,  // 0.125 beat
    Div_1_4T = 6,  // Triplet quarter
    Div_1_8D = 7,  // Dotted eighth
    Div_2_1 = 8,   // 8 beats (2 bars)
    Div_4_1 = 9,   // 16 beats (4 bars)
    Div_8_1 = 10,  // 32 beats (8 bars)
    Div_16_1 = 11, // 64 beats (16 bars)
    Div_32_1 = 12  // 128 beats (32 bars)
};

struct LfoConfig {
    LfoWaveform waveform = LfoWaveform::Sine;
    ClockDivision division = ClockDivision::Div_1_4;
    float phaseOffset = 0.0f; // 0..1
    float shape = 0.5f;       // 0.05..0.95 (PWM / skew / curve)
    float smoothing = 0.05f;  // 0..0.95
    float drift = 0.0f;       // 0..1 (organic variation)
    bool bipolar = true;      // true: -1..+1, false: 0..+1
};

class LfoEngine {
public:
    static constexpr int kNumLfos = 4;

    LfoEngine();

    void setConfig(int index, const LfoConfig &cfg);
    LfoConfig &config(int index) { return m_configs[index & 3]; }
    const LfoConfig &config(int index) const { return m_configs[index & 3]; }

    // Evaluates all 4 LFOs given current musical beatPosition
    void update(double beatPosition, double deltaSeconds);

    // Returns raw value (-1..1 or 0..1) before depth & matrix scaling
    float getValue(int index) const { return m_values[index & 3]; }

    static double divisionToBeats(ClockDivision div);

private:
    std::array<LfoConfig, kNumLfos> m_configs;
    std::array<float, kNumLfos> m_values{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<int64_t, kNumLfos> m_lastCycle{-1, -1, -1, -1};
    std::array<float, kNumLfos> m_heldRandom{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, kNumLfos> m_driftState{0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t m_rngState = 0x12345678u;

    float nextRandom();
};

} // namespace obs_rhythm_fx::mod
