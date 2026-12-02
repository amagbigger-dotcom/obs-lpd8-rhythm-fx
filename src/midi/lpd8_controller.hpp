#pragma once

#include "midi/midi_engine.hpp"
#include <array>
#include <atomic>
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
    std::atomic<int> division{2};           // K3: 0..7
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
    // [slot][0..3 = P1..P4, 4 = Wet/Dry Mix, 5 = Audio Beat->P1, 6 = Audio Bass->P1, 7 = Audio High->P2]
    std::array<std::array<std::atomic<float>, 8>, 4> slotParams;
    std::array<LfoProgramState, 4> lfos;
    // Modulation Matrix: [lfo 0..3][slot 0..3][param 0..7], range -1.0 .. +1.0 (0.0 = off)
    std::array<std::array<std::array<std::atomic<float>, 8>, 4>, 4> modMatrix;
};

struct MidiMapping {
    std::array<std::atomic<int>, 8> padNote;
    std::array<std::atomic<int>, 8> padCc;
    std::array<std::atomic<int>, 8> knobCc;
    std::array<std::atomic<int>, 4> progChangeVal;
    std::array<std::atomic<int>, 4> progTriggerType; // 0xC0 = ProgChg, 0x90 = Note, 0xB0 = CC
    std::array<std::atomic<bool>, 4> progLearned;
    std::array<std::atomic<int>, 4> progChannel;     // 0-based MIDI ch (default Ch2..Ch5 = 1..4; Ch1=global knobs)
    std::atomic<bool> customKnobMap{false};
};

class Lpd8Controller {
public:
    static constexpr int kNumPrograms = 4;
    static constexpr int kNumSlots = 4;
    static constexpr int kNumLfos = 4;
    static constexpr double kLongPressSec = 0.45;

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
    MidiMapping &mapping() { return m_mapping; }
    const MidiMapping &mapping() const { return m_mapping; }

    ProgramState &program(int idx) { return m_programs[idx & 3]; }
    const ProgramState &program(int idx) const { return m_programs[idx & 3]; }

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
    std::atomic<bool> m_autoChannelSwitch{true};
    std::atomic<bool> m_padSyncMode{false};
    std::atomic<bool> m_ccFocusMode{false};
    std::atomic<uint64_t> m_ledDirtyCounter{1};

    std::array<std::atomic<bool>, 8> m_padHeld{};
    std::array<std::atomic<bool>, 8> m_padLongFired{};
    std::array<std::atomic<int64_t>, 8> m_padPressQpc{};
#ifdef _WIN32
    LARGE_INTEGER m_qpcFreq{};
#endif
};

} // namespace obs_rhythm_fx::midi
