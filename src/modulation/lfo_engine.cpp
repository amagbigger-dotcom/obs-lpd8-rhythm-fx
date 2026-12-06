#include "modulation/lfo_engine.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::mod {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
}

LfoEngine::LfoEngine()
{
    m_configs[0] = {LfoWaveform::Sine, ClockDivision::Div_1_4, 0.0f, 0.5f, 0.05f, 0.0f, true};
    m_configs[1] = {LfoWaveform::Triangle, ClockDivision::Div_1_2, 0.0f, 0.5f, 0.05f, 0.0f, true};
    m_configs[2] = {LfoWaveform::SawDown, ClockDivision::Div_1_8, 0.0f, 0.5f, 0.02f, 0.0f, false};
    m_configs[3] = {LfoWaveform::Square, ClockDivision::Div_1_4, 0.0f, 0.5f, 0.05f, 0.0f, false};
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
    case ClockDivision::Div_2_1:  return 8.0;
    case ClockDivision::Div_4_1:  return 16.0;
    case ClockDivision::Div_8_1:  return 32.0;
    case ClockDivision::Div_16_1: return 64.0;
    case ClockDivision::Div_32_1: return 128.0;
    default:                      return 1.0;
    }
}

float LfoEngine::nextRandom()
{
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
        double shape = std::clamp(static_cast<double>(cfg.shape), 0.05, 0.95);

        float unipolar = 0.0f;
        switch (cfg.waveform) {
        case LfoWaveform::Sine: {
            double curveExp = std::pow(2.0, (0.5 - shape) * 2.5);
            double warped = std::pow(phase, curveExp);
            unipolar = 0.5f + 0.5f * static_cast<float>(std::sin(warped * kTwoPi));
            break;
        }
        case LfoWaveform::Triangle:
            unipolar = phase < shape
                ? static_cast<float>(phase / shape)
                : static_cast<float>(1.0 - (phase - shape) / (1.0 - shape));
            break;
        case LfoWaveform::SawUp: {
            double curveExp = std::pow(2.0, (0.5 - shape) * 3.0);
            unipolar = static_cast<float>(std::pow(phase, curveExp));
            break;
        }
        case LfoWaveform::SawDown: {
            double curveExp = std::pow(2.0, (0.5 - shape) * 3.0);
            unipolar = static_cast<float>(1.0 - std::pow(phase, curveExp));
            break;
        }
        case LfoWaveform::Square:
            unipolar = phase < shape ? 1.0f : 0.0f;
            break;
        case LfoWaveform::RandomSH:
            if (cycleIdx != m_lastCycle[i]) {
                m_lastCycle[i] = cycleIdx;
                m_heldRandom[i] = nextRandom();
            }
            unipolar = m_heldRandom[i];
            break;
        }

        if (cfg.drift > 0.001f) {
            float rnd = (nextRandom() - 0.5f) * 2.0f;
            m_driftState[i] = m_driftState[i] * 0.95f + rnd * 0.05f;
            unipolar = std::clamp(unipolar + m_driftState[i] * cfg.drift * 0.5f, 0.0f, 1.0f);
        }

        float target = cfg.bipolar ? (unipolar * 2.0f - 1.0f) : unipolar;
        float smooth = std::clamp(cfg.smoothing, 0.0f, 0.98f);
        float alpha = 1.0f - std::pow(smooth, static_cast<float>(deltaSeconds * 60.0));
        m_values[i] += (target - m_values[i]) * std::clamp(alpha, 0.01f, 1.0f);
    }
}

} // namespace obs_rhythm_fx::mod
