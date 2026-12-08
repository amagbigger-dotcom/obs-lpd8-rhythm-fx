#pragma once

#include "midi/midi_engine.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace obs_rhythm_fx::midi {

enum class FocusTarget : int {
    Overview = 0, // K1..K4 = LFO 1..4 Depth, K5..K8 = Slot 1..4 P1
    Slot1 = 1,
    Slot2 = 2,
    Slot3 = 3,
    Slot4 = 4,
    Lfo1 = 5,
    Lfo2 = 6,
    Lfo3 = 7,
    Lfo4 = 8
};

struct LfoProgramState {
    std::atomic<bool> enabled{false};
    std::atomic<float> depth{0.50f};        // K1: Master intensity scaling all assigned targets
    std::atomic<int> waveform{0};           // K2: 0..5
    std::atomic<int> division{2};           // K3: 0..12 (1/32..32 bars)
    std::atomic<float> phaseOffset{0.0f};   // K4: 0..1 (0..360 deg)
    std::atomic<float> shape{0.50f};        // K5: 0.05..0.95 (PWM / skew / curve)
    std::atomic<float> smoothing{0.05f};    // K6: 0..0.95
    std::atomic<float> drift{0.0f};         // K7: 0..1
    std::atomic<float> audioSyncMix{0.0f};  // K8: 0..1
    std::atomic<bool> bipolar{true};
};

struct ProgramState {
    std::array<std::atomic<int>, 4> slotEffectId;
    std::array<std::atomic<bool>, 4> slotEnabled;
    // [slot][0..3 = P1..P4, 4 = Wet/Dry, 5 = Add/Glow, 6 = Boost/Gamma, 7 = Mask/Vignette]
    std::array<std::array<std::atomic<float>, 8>, 4> slotParams;
    std::array<LfoProgramState, 4> lfos;
    // Modulation Matrix: [lfo 0..3][slot 0..3][param 0..7], range -1.0 .. +1.0 (0.0 = off)
    std::array<std::array<std::array<std::atomic<float>, 8>, 4>, 4> modMatrix;
};

struct MidiMapping {
    std::array<std::atomic<int>, 8> padNote;
    std::array<std::atomic<int>, 8> padCc;
    std::array<std::atomic<int>, 8> knobCc;
    std::array<std::atomic<int>, 8> progChangeVal;
    std::array<std::atomic<int>, 8> progTriggerType; // 0xC0 = ProgChg, 0x90 = Note, 0xB0 = CC
    std::array<std::atomic<bool>, 8> progLearned;
    std::array<std::atomic<int>, 8> progChannel;     // 0-based MIDI ch (default Ch2..Ch9 = 1..8; Ch1=global knobs)
    std::atomic<bool> customKnobMap{false};
};

class Lpd8Controller {
public:
    static constexpr int kNumPrograms = 8;
    static constexpr int kNumSlots = 4;
    static constexpr int kNumLfos = 4;
    static constexpr int kNumDivisions = 13;
    static constexpr double kLongPressSec = 0.45;
    static constexpr std::array<int, kNumDivisions> kDivOrder = {5, 4, 3, 6, 7, 2, 1, 0, 8, 9, 10, 11, 12};

    static float divisionToNorm(int divId)
    {
        for (int i = 0; i < kNumDivisions; ++i) {
            if (kDivOrder[i] == divId) {
                return static_cast<float>(i) / static_cast<float>(kNumDivisions - 1);
            }
        }
        return 5.0f / static_cast<float>(kNumDivisions - 1);
    }

    static int normToDivision(float normVal)
    {
        float c = std::clamp(normVal, 0.0f, 1.0f);
        int idx = std::clamp(static_cast<int>(std::lround(c * static_cast<float>(kNumDivisions - 1))), 0, kNumDivisions - 1);
        return kDivOrder[idx];
    }

    Lpd8Controller();

    void processMidiMessage(const MidiMessage &msg);
    void updateHoldTimers();

    int getActiveProgram() const { return m_activeProgram.load(std::memory_order_acquire); }
    void setActiveProgram(int progIndex);

    FocusTarget getFocusTarget() const { return static_cast<FocusTarget>(m_focusTarget.load(std::memory_order_acquire)); }
    void setFocusTarget(FocusTarget target);

    bool isAutoChannelSwitch() const { return m_autoChannelSwitch.load(std::memory_order_acquire); }
    void setAutoChannelSwitch(bool en) { m_autoChannelSwitch.store(en, std::memory_order_release); }

    bool isPadSyncMode() const { return m_padSyncMode.load(std::memory_order_acquire); }
    void setPadSyncMode(bool en) { m_padSyncMode.store(en, std::memory_order_release); }

    bool isCcFocusMode() const { return m_ccFocusMode.load(std::memory_order_acquire); }
    void setCcFocusMode(bool en) { m_ccFocusMode.store(en, std::memory_order_release); }

    // Global Audio Reactive Sliders (-1.0 .. +1.0, applied across active FX)
    float getGlobalAudioBeat() const { return m_globalAudioBeat.load(std::memory_order_acquire); }
    void setGlobalAudioBeat(float v) { m_globalAudioBeat.store(std::clamp(v, -1.0f, 1.0f), std::memory_order_release); }
    float getGlobalAudioBass() const { return m_globalAudioBass.load(std::memory_order_acquire); }
    void setGlobalAudioBass(float v) { m_globalAudioBass.store(std::clamp(v, -1.0f, 1.0f), std::memory_order_release); }
    float getGlobalAudioHigh() const { return m_globalAudioHigh.load(std::memory_order_acquire); }
    void setGlobalAudioHigh(float v) { m_globalAudioHigh.store(std::clamp(v, -1.0f, 1.0f), std::memory_order_release); }

    // Transition length in 16-step sequencer loops: 0 (Off), 1, 2, 4, 8, 16
    int getTransitionLoops() const { return m_transitionLoops.load(std::memory_order_acquire); }
    void setTransitionLoops(int loops) { m_transitionLoops.store(std::clamp(loops, 0, 16), std::memory_order_release); }

    bool isPadHeld(int padIdx) const { return m_padHeld[padIdx & 7].load(std::memory_order_acquire); }
    uint64_t ledDirtyCounter() const { return m_ledDirtyCounter.load(std::memory_order_acquire); }
    void markLedsDirty() { m_ledDirtyCounter.fetch_add(1, std::memory_order_acq_rel); }

    // Helper to read/write knob 0..7 in current FocusTarget
    float getFocusedKnobValue(int knobIdx) const;
    void setFocusedKnobValue(int knobIdx, float normVal);

    // MIDI Learn
    void learnPad(int padIdx, const MidiMessage &msg);
    void learnKnob(int knobIdx, const MidiMessage &msg);
    void learnProgram(int progIdx, const MidiMessage &msg);
    void resetMappingToDefaults();
    MidiMapping &mapping() { return m_mapping; }
    const MidiMapping &mapping() const { return m_mapping; }

    ProgramState &program(int idx) { return m_programs[idx & 7]; }
    const ProgramState &program(int idx) const { return m_programs[idx & 7]; }

private:
    void handlePadPress(int padIdx);
    void handlePadRelease(int padIdx);
    void handlePadSync(int padIdx, bool isOn);
    void handleKnobTurn(int knobIdx, float normVal);
    int findPadByNote(int note) const;
    int findPadByCc(int cc) const;
    int findKnobByCc(int cc) const;

    std::array<ProgramState, kNumPrograms> m_programs;
    MidiMapping m_mapping;
    std::atomic<int> m_activeProgram{0};
    std::atomic<int> m_focusTarget{static_cast<int>(FocusTarget::Slot1)};
    std::atomic<bool> m_autoChannelSwitch{false};
    std::atomic<bool> m_padSyncMode{false};
    std::atomic<bool> m_ccFocusMode{false};
    std::atomic<float> m_globalAudioBeat{0.0f};
    std::atomic<float> m_globalAudioBass{0.0f};
    std::atomic<float> m_globalAudioHigh{0.0f};
    std::atomic<int> m_transitionLoops{1};
    std::atomic<uint64_t> m_ledDirtyCounter{1};

    std::array<std::atomic<bool>, 8> m_padHeld{};
    std::array<std::atomic<bool>, 8> m_padLongFired{};
    std::array<std::atomic<int64_t>, 8> m_padPressQpc{};
#ifdef _WIN32
    LARGE_INTEGER m_qpcFreq{};
#endif
};

} // namespace obs_rhythm_fx::midi
