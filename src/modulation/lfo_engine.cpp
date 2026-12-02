#include "modulation/lfo_engine.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::mod {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
}

LfoEngine::LfoEngine()
{
    m_configs[0] = {LfoWaveform::Sine, ClockDivision::Div_1_4, 0.0f, 0.05f, 0, 0, true};
    m_configs[1] = {LfoWaveform::Triangle, ClockDivision::Div_1_2, 0.0f, 0.05f, 1, 0, true};
    m_configs[2] = {LfoWaveform::SawDown, ClockDivision::Div_1_8, 0.0f, 0.02f, 2, 0, false};
    m_configs[3] = {LfoWaveform::Square, ClockDivision::Div_1_4, 0.0f, 0.05f, 3, 0, false};
}

void LfoEngine::setConfig(int index, const LfoConfig &cfg)
{
    m_configs[index & 3] = cfg;
}

double LfoEngine::divisionToBeats(ClockDivision div)
{
    switch (div) {
    case ClockDivision::Div_1_1:  return 4.0;
    case ClockDivision::Div_1_2:  return 2.0;
    case ClockDivision::Div_1_4:  return 1.0;
    case ClockDivision::Div_1_8:  return 0.5;
    case ClockDivision::Div_1_16: return 0.25;
    case ClockDivision::Div_1_32: return 0.125;
    case ClockDivision::Div_1_4T: return 2.0 / 3.0;
    case ClockDivision::Div_1_8D: return 0.75;
    default:                      return 1.0;
    }
}

float LfoEngine::nextRandom()
{
    // Xorshift32 (real-time safe)
    uint32_t x = m_rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_rngState = x;
    return static_cast<float>(x & 0xFFFFu) / 65535.0f;
}

void LfoEngine::update(double beatPosition, double deltaSeconds)
{
    for (int i = 0; i < kNumLfos; ++i) {
        const LfoConfig &cfg = m_configs[i];
        double periodBeats = divisionToBeats(cfg.division);
        double totalCycles = (beatPosition / periodBeats) + static_cast<double>(cfg.phaseOffset);
        int64_t cycleIdx = static_cast<int64_t>(std::floor(totalCycles));
        double phase = totalCycles - static_cast<double>(cycleIdx); // 0.0 .. 1.0

        float unipolar = 0.0f;
        switch (cfg.waveform) {
        case LfoWaveform::Sine:
            unipolar = 0.5f + 0.5f * static_cast<float>(std::sin(phase * kTwoPi));
            break;
        case LfoWaveform::Triangle:
            unipolar = phase < 0.5 ? static_cast<float>(phase * 2.0)
                                   : static_cast<float>(2.0 - phase * 2.0);
            break;
        case LfoWaveform::SawUp:
            unipolar = static_cast<float>(phase);
            break;
        case LfoWaveform::SawDown:
            unipolar = static_cast<float>(1.0 - phase);
            break;
        case LfoWaveform::Square:
            unipolar = phase < 0.5 ? 1.0f : 0.0f;
            break;
        case LfoWaveform::RandomSH:
            if (cycleIdx != m_lastCycle[i]) {
                m_lastCycle[i] = cycleIdx;
                m_heldRandom[i] = nextRandom();
            }
            unipolar = m_heldRandom[i];
            break;
        }

        float target = cfg.bipolar ? (unipolar * 2.0f - 1.0f) : unipolar;
        float smooth = std::clamp(cfg.smoothing, 0.0f, 0.98f);
        float alpha = 1.0f - std::pow(smooth, static_cast<float>(deltaSeconds * 60.0));
        m_values[i] += (target - m_values[i]) * std::clamp(alpha, 0.01f, 1.0f);
    }
}

} // namespace obs_rhythm_fx::mod
