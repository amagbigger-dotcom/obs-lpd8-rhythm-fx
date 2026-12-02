#pragma once

#include "midi/midi_engine.hpp"
#include <array>
#include <atomic>
#include <cstdint>

namespace obs_rhythm_fx::midi {

enum class KnobMode : int {
    LiveChain = 0, // K5..K8 control Slot 1..4 main parameter (P1)
    SlotFocus = 1  // K5..K8 control selected Slot's P1, P2, P3, P4
};

struct ProgramState {
    std::array<std::atomic<int>, 4> slotEffectId;
    std::array<std::atomic<bool>, 4> slotEnabled;
    std::array<std::array<std::atomic<float>, 4>, 4> slotParams; // [slot][p1..p4]

    std::array<std::atomic<bool>, 4> lfoEnabled;
    std::array<std::atomic<float>, 4> lfoDepth; // Controlled by K1..K4
};

class Lpd8Controller {
public:
    static constexpr int kNumPrograms = 4;
    static constexpr int kNumSlots = 4;
    static constexpr int kNumLfos = 4;

    Lpd8Controller();

    void processMidiMessage(const MidiMessage &msg);

    int getActiveProgram() const { return m_activeProgram.load(std::memory_order_acquire); }
    void setActiveProgram(int progIndex);

    KnobMode getKnobMode() const { return static_cast<KnobMode>(m_knobMode.load(std::memory_order_acquire)); }
    void setKnobMode(KnobMode mode) { m_knobMode.store(static_cast<int>(mode), std::memory_order_release); }

    int getFocusedSlot() const { return m_focusedSlot.load(std::memory_order_acquire); }
    void setFocusedSlot(int slot) { m_focusedSlot.store(slot & 3, std::memory_order_release); }

    ProgramState &program(int idx) { return m_programs[idx & 3]; }
    const ProgramState &program(int idx) const { return m_programs[idx & 3]; }

private:
    std::array<ProgramState, kNumPrograms> m_programs;
    std::atomic<int> m_activeProgram{0};
    std::atomic<int> m_knobMode{static_cast<int>(KnobMode::LiveChain)};
    std::atomic<int> m_focusedSlot{0};
};

} // namespace obs_rhythm_fx::midi
