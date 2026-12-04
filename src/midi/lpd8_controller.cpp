#include "midi/lpd8_controller.hpp"
#include "filter/effect_registry.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::midi {

Lpd8Controller::Lpd8Controller()
{
#ifdef _WIN32
    QueryPerformanceFrequency(&m_qpcFreq);
#endif

    for (int i = 0; i < kNumPrograms; ++i) {
        m_mapping.progChangeVal[i].store(i, std::memory_order_relaxed);
        m_mapping.progTriggerType[i].store(0xC0, std::memory_order_relaxed);
        m_mapping.progLearned[i].store(false, std::memory_order_relaxed);
        m_mapping.progChannel[i].store(1 + i, std::memory_order_relaxed); // Ch 2..9 (Ch 1 = global knobs)
    }
    for (int i = 0; i < 8; ++i) {
        m_mapping.padNote[i].store(36 + i, std::memory_order_relaxed);
        m_mapping.padCc[i].store(20 + i, std::memory_order_relaxed);
        m_mapping.knobCc[i].store(1 + i, std::memory_order_relaxed);
        m_padHeld[i].store(false, std::memory_order_relaxed);
        m_padLongFired[i].store(false, std::memory_order_relaxed);
        m_padPressQpc[i].store(0, std::memory_order_relaxed);
    }

    const int defaultEffects[kNumPrograms][4] = {
        {0, 1, 2, 9},    // PROG 1: Kaleidoscope, Fisheye, RGB Grid, Beat Zoom
        {6, 5, 3, 4},    // PROG 2: Slice Glitch, RGB Split, Wave Warp, Pixelate
        {7, 8, 11, 12},  // PROG 3: Swirl, Quad Mirror, Tunnel, Hue/Solarize
        {10, 13, 14, 15},// PROG 4: CRT/VHS, Halftone, Edge Glow, Strobe
        {11, 0, 5, 14},  // PROG 5: Tunnel, Kaleidoscope, RGB Split, Edge Glow
        {9, 7, 12, 15},  // PROG 6: Beat Zoom, Swirl, Hue/Solarize, Strobe
        {4, 13, 2, 10},  // PROG 7: Pixelate, Halftone, RGB Grid, CRT/VHS
        {3, 6, 8, 1}     // PROG 8: Wave Warp, Slice Glitch, Quad Mirror, Fisheye
    };

    const int defaultWaves[4] = {0, 1, 3, 4}; // Sine, Tri, SawDown, Square
    const int defaultDivs[4]  = {2, 1, 3, 2}; // 1/4, 1/2, 1/8, 1/4

    for (int p = 0; p < kNumPrograms; ++p) {
        for (int s = 0; s < kNumSlots; ++s) {
            int effId = defaultEffects[p][s];
            const auto &desc = filter::EffectRegistry::getEffect(effId);
            m_programs[p].slotEffectId[s].store(effId, std::memory_order_relaxed);
            m_programs[p].slotEnabled[s].store(s == 0, std::memory_order_relaxed);
            m_programs[p].slotParams[s][0].store(desc.defaultParams[0], std::memory_order_relaxed);
            m_programs[p].slotParams[s][1].store(desc.defaultParams[1], std::memory_order_relaxed);
            m_programs[p].slotParams[s][2].store(desc.defaultParams[2], std::memory_order_relaxed);
            m_programs[p].slotParams[s][3].store(desc.defaultParams[3], std::memory_order_relaxed);
            m_programs[p].slotParams[s][4].store(1.0f, std::memory_order_relaxed); // Wet/Dry Mix = 100%
            m_programs[p].slotParams[s][5].store(0.0f, std::memory_order_relaxed); // Add/Glow = 0%
            m_programs[p].slotParams[s][6].store(0.5f, std::memory_order_relaxed); // Boost/Gamma = 100% (neutral)
            m_programs[p].slotParams[s][7].store(0.0f, std::memory_order_relaxed); // Mask/Vignette = 0% (full frame)
        }
        for (int l = 0; l < kNumLfos; ++l) {
            auto &lfo = m_programs[p].lfos[l];
            lfo.enabled.store(l == 0, std::memory_order_relaxed);
            lfo.depth.store(0.50f, std::memory_order_relaxed);
            lfo.waveform.store(defaultWaves[l], std::memory_order_relaxed);
            lfo.division.store(defaultDivs[l], std::memory_order_relaxed);
            lfo.phaseOffset.store(0.0f, std::memory_order_relaxed);
            lfo.shape.store(0.50f, std::memory_order_relaxed);
            lfo.smoothing.store(0.05f, std::memory_order_relaxed);
            lfo.drift.store(0.0f, std::memory_order_relaxed);
            lfo.audioSyncMix.store(0.0f, std::memory_order_relaxed);
            lfo.bipolar.store(true, std::memory_order_relaxed);

            for (int s = 0; s < kNumSlots; ++s) {
                for (int k = 0; k < 8; ++k) {
                    // Default route: LFO 1 modulates FX 1 P3 (X Pan / Smooth Motion) at +0.25
                    float initMod = (l == 0 && s == 0 && k == 2) ? 0.25f : 0.0f;
                    m_programs[p].modMatrix[l][s][k].store(initMod, std::memory_order_relaxed);
                }
            }
        }
    }
}

void Lpd8Controller::setActiveProgram(int progIndex)
{
    m_activeProgram.store(std::clamp(progIndex, 0, kNumPrograms - 1), std::memory_order_release);
    markLedsDirty();
}

void Lpd8Controller::setFocusTarget(FocusTarget target)
{
    m_focusTarget.store(static_cast<int>(target), std::memory_order_release);
    markLedsDirty();
}

int Lpd8Controller::findPadByNote(int note) const
{
    for (int i = 0; i < 8; ++i) {
        if (m_mapping.padNote[i].load(std::memory_order_acquire) == note)
            return i;
    }
    return -1;
}

int Lpd8Controller::findPadByCc(int cc) const
{
    for (int i = 0; i < 8; ++i) {
        if (m_mapping.padCc[i].load(std::memory_order_acquire) == cc)
            return i;
    }
    return -1;
}

int Lpd8Controller::findKnobByCc(int cc) const
{
    for (int i = 0; i < 8; ++i) {
        if (m_mapping.knobCc[i].load(std::memory_order_acquire) == cc)
            return i;
    }
    // Akai LPD8 mk2 factory Program 1 uses CC 70..77 for K1..K8
    if (!m_mapping.customKnobMap.load(std::memory_order_acquire) && cc >= 70 && cc <= 77) {
        return cc - 70;
    }
    return -1;
}

void Lpd8Controller::learnPad(int padIdx, const MidiMessage &msg)
{
    if (padIdx < 0 || padIdx >= 8)
        return;
    uint8_t type = msg.status & 0xF0;
    if (type == 0x90 || type == 0x80) {
        m_mapping.padNote[padIdx].store(msg.data1, std::memory_order_release);
    } else if (type == 0xB0) {
        m_mapping.padCc[padIdx].store(msg.data1, std::memory_order_release);
    }
}

void Lpd8Controller::learnKnob(int knobIdx, const MidiMessage &msg)
{
    if (knobIdx < 0 || knobIdx >= 8)
        return;
    if ((msg.status & 0xF0) == 0xB0) {
        m_mapping.knobCc[knobIdx].store(msg.data1, std::memory_order_release);
        m_mapping.customKnobMap.store(true, std::memory_order_release);
    }
}

void Lpd8Controller::learnProgram(int progIdx, const MidiMessage &msg)
{
    if (progIdx < 0 || progIdx >= kNumPrograms)
        return;
    uint8_t type = msg.status & 0xF0;
    if (type == 0xC0 || type == 0x90 || type == 0xB0) {
        m_mapping.progTriggerType[progIdx].store(type, std::memory_order_release);
        m_mapping.progChangeVal[progIdx].store(msg.data1, std::memory_order_release);
        m_mapping.progLearned[progIdx].store(true, std::memory_order_release);
    }
}

void Lpd8Controller::handlePadSync(int padIdx, bool isOn)
{
    if (padIdx < 0 || padIdx >= 8)
        return;
    int progIdx = m_activeProgram.load(std::memory_order_acquire);
    ProgramState &prog = m_programs[progIdx];
    if (padIdx < 4) {
        prog.slotEnabled[padIdx].store(isOn, std::memory_order_release);
    } else {
        prog.lfos[padIdx - 4].enabled.store(isOn, std::memory_order_release);
    }
    markLedsDirty();
}

void Lpd8Controller::handlePadPress(int padIdx)
{
    if (padIdx < 0 || padIdx >= 8)
        return;
#ifdef _WIN32
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    m_padPressQpc[padIdx].store(now.QuadPart, std::memory_order_release);
#endif
    m_padLongFired[padIdx].store(false, std::memory_order_release);
    m_padHeld[padIdx].store(true, std::memory_order_release);
}

void Lpd8Controller::handlePadRelease(int padIdx)
{
    if (padIdx < 0 || padIdx >= 8)
        return;

    bool wasHeld = m_padHeld[padIdx].exchange(false, std::memory_order_acq_rel);
    bool longFired = m_padLongFired[padIdx].load(std::memory_order_acquire);

    if (wasHeld && !longFired) {
        int progIdx = m_activeProgram.load(std::memory_order_acquire);
        ProgramState &prog = m_programs[progIdx];
        if (padIdx < 4) {
            bool cur = prog.slotEnabled[padIdx].load(std::memory_order_acquire);
            prog.slotEnabled[padIdx].store(!cur, std::memory_order_release);
        } else {
            int lfoIdx = padIdx - 4;
            bool cur = prog.lfos[lfoIdx].enabled.load(std::memory_order_acquire);
            prog.lfos[lfoIdx].enabled.store(!cur, std::memory_order_release);
        }
    }
    // Always re-sync LEDs on pad release because Momentary LPD8 firmware turns LED off on finger-up
    markLedsDirty();
}

void Lpd8Controller::updateHoldTimers()
{
#ifdef _WIN32
    if (m_qpcFreq.QuadPart <= 0)
        return;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    for (int i = 0; i < 8; ++i) {
        if (!m_padHeld[i].load(std::memory_order_acquire))
            continue;
        if (m_padLongFired[i].load(std::memory_order_acquire))
            continue;
        int64_t startQpc = m_padPressQpc[i].load(std::memory_order_acquire);
        double elapsed = static_cast<double>(now.QuadPart - startQpc) /
                         static_cast<double>(m_qpcFreq.QuadPart);
        if (elapsed >= kLongPressSec) {
            m_padLongFired[i].store(true, std::memory_order_release);
            FocusTarget target = (i < 4)
                ? static_cast<FocusTarget>(static_cast<int>(FocusTarget::Slot1) + i)
                : static_cast<FocusTarget>(static_cast<int>(FocusTarget::Lfo1) + (i - 4));
            setFocusTarget(target);
        }
    }
#endif
}

float Lpd8Controller::getFocusedKnobValue(int knobIdx) const
{
    int k = knobIdx & 7;
    int progIdx = m_activeProgram.load(std::memory_order_acquire);
    const ProgramState &prog = m_programs[progIdx];
    FocusTarget target = getFocusTarget();

    if (target == FocusTarget::Overview) {
        if (k < 4)
            return prog.lfos[k].depth.load(std::memory_order_acquire);
        return prog.slotParams[k - 4][0].load(std::memory_order_acquire);
    }

    int t = static_cast<int>(target);
    if (t >= 1 && t <= 4) {
        return prog.slotParams[t - 1][k].load(std::memory_order_acquire);
    }

    int lfoIdx = t - 5;
    const auto &lfo = prog.lfos[lfoIdx];
    switch (k) {
    case 0: return lfo.depth.load(std::memory_order_acquire);
    case 1: return static_cast<float>(lfo.waveform.load(std::memory_order_acquire)) / 5.0f;
    case 2: return static_cast<float>(lfo.division.load(std::memory_order_acquire)) / 7.0f;
    case 3: return lfo.phaseOffset.load(std::memory_order_acquire);
    case 4: return (lfo.shape.load(std::memory_order_acquire) - 0.05f) / 0.90f;
    case 5: return lfo.smoothing.load(std::memory_order_acquire) / 0.95f;
    case 6: return lfo.drift.load(std::memory_order_acquire);
    case 7: return lfo.audioSyncMix.load(std::memory_order_acquire);
    default: return 0.0f;
    }
}

void Lpd8Controller::setFocusedKnobValue(int knobIdx, float normVal)
{
    handleKnobTurn(knobIdx, std::clamp(normVal, 0.0f, 1.0f));
}

void Lpd8Controller::handleKnobTurn(int knobIdx, float normVal)
{
    int k = knobIdx & 7;
    int progIdx = m_activeProgram.load(std::memory_order_acquire);
    ProgramState &prog = m_programs[progIdx];
    FocusTarget target = getFocusTarget();

    if (target == FocusTarget::Overview) {
        if (k < 4) {
            prog.lfos[k].depth.store(normVal, std::memory_order_release);
        } else {
            prog.slotParams[k - 4][0].store(normVal, std::memory_order_release);
        }
        return;
    }

    int t = static_cast<int>(target);
    if (t >= 1 && t <= 4) {
        prog.slotParams[t - 1][k].store(normVal, std::memory_order_release);
        return;
    }

    int lfoIdx = t - 5;
    auto &lfo = prog.lfos[lfoIdx];
    switch (k) {
    case 0: lfo.depth.store(normVal, std::memory_order_release); break;
    case 1: lfo.waveform.store(std::clamp(static_cast<int>(std::lround(normVal * 5.0f)), 0, 5), std::memory_order_release); break;
    case 2: lfo.division.store(std::clamp(static_cast<int>(std::lround(normVal * 7.0f)), 0, 7), std::memory_order_release); break;
    case 3: lfo.phaseOffset.store(normVal, std::memory_order_release); break;
    case 4: lfo.shape.store(std::clamp(0.05f + normVal * 0.90f, 0.05f, 0.95f), std::memory_order_release); break;
    case 5: lfo.smoothing.store(std::clamp(normVal * 0.95f, 0.0f, 0.95f), std::memory_order_release); break;
    case 6: lfo.drift.store(normVal, std::memory_order_release); break;
    case 7: lfo.audioSyncMix.store(normVal, std::memory_order_release); break;
    default: break;
    }
}

void Lpd8Controller::processMidiMessage(const MidiMessage &msg)
{
    uint8_t msgType = msg.status & 0xF0;
    uint8_t channel = msg.status & 0x0F;

    if (m_autoChannelSwitch.load(std::memory_order_acquire) &&
        (msgType == 0x90 || msgType == 0x80 || msgType == 0xB0)) {
        for (int i = 0; i < kNumPrograms; ++i) {
            if (m_mapping.progChannel[i].load(std::memory_order_acquire) == static_cast<int>(channel)) {
                int prev = m_activeProgram.exchange(i, std::memory_order_acq_rel);
                if (prev != i) {
                    markLedsDirty();
                }
                break;
            }
        }
    }

    if (msgType == 0xC0) {
        for (int i = 0; i < kNumPrograms; ++i) {
            int t = m_mapping.progTriggerType[i].load(std::memory_order_acquire);
            if (t == 0xC0 && m_mapping.progChangeVal[i].load(std::memory_order_acquire) == msg.data1) {
                setActiveProgram(i);
                return;
            }
        }
        setActiveProgram(msg.data1 % kNumPrograms);
        return;
    }

    if (msgType == 0x90 && msg.data2 > 0) {
        for (int i = 0; i < kNumPrograms; ++i) {
            if (m_mapping.progLearned[i].load(std::memory_order_acquire) &&
                m_mapping.progTriggerType[i].load(std::memory_order_acquire) == 0x90 &&
                m_mapping.progChangeVal[i].load(std::memory_order_acquire) == msg.data1) {
                setActiveProgram(i);
                return;
            }
        }
    }

    if (msgType == 0xB0 && msg.data2 > 0) {
        for (int i = 0; i < kNumPrograms; ++i) {
            if (m_mapping.progLearned[i].load(std::memory_order_acquire) &&
                m_mapping.progTriggerType[i].load(std::memory_order_acquire) == 0xB0 &&
                m_mapping.progChangeVal[i].load(std::memory_order_acquire) == msg.data1) {
                setActiveProgram(i);
                return;
            }
        }
    }

    if (msgType == 0x90 || msgType == 0x80) {
        int padIdx = findPadByNote(msg.data1);
        if (padIdx >= 0) {
            bool isPress = (msgType == 0x90 && msg.data2 > 0);
            if (m_padSyncMode.load(std::memory_order_acquire)) {
                handlePadSync(padIdx, isPress);
            } else if (isPress) {
                handlePadPress(padIdx);
            } else {
                handlePadRelease(padIdx);
            }
        }
        return;
    }

    if (msgType == 0xB0) {
        int knobIdx = findKnobByCc(msg.data1);
        if (knobIdx >= 0) {
            float normVal = static_cast<float>(msg.data2) / 127.0f;
            handleKnobTurn(knobIdx, normVal);
            return;
        }

        int padIdx = findPadByCc(msg.data1);
        if (padIdx >= 0) {
            if (m_ccFocusMode.load(std::memory_order_acquire)) {
                FocusTarget target = (padIdx < 4)
                    ? static_cast<FocusTarget>(static_cast<int>(FocusTarget::Slot1) + padIdx)
                    : static_cast<FocusTarget>(static_cast<int>(FocusTarget::Lfo1) + (padIdx - 4));
                setFocusTarget(target);
            } else {
                bool isOn = (msg.data2 > 0);
                if (m_padSyncMode.load(std::memory_order_acquire)) {
                    handlePadSync(padIdx, isOn);
                } else if (isOn) {
                    handlePadPress(padIdx);
                } else {
                    handlePadRelease(padIdx);
                }
            }
        }
    }
}

} // namespace obs_rhythm_fx::midi
