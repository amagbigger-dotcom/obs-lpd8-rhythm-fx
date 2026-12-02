#include "midi/lpd8_controller.hpp"
#include <algorithm>

namespace obs_rhythm_fx::midi {

Lpd8Controller::Lpd8Controller()
{
    // Initialize default 4-program effect chains matching lpd8_default_programs.json
    const int defaultEffects[4][4] = {
        {0, 1, 2, 9},   // PROG 1: Kaleidoscope, Fisheye, RGB Grid, Beat Zoom
        {6, 5, 3, 4},   // PROG 2: Slice Glitch, RGB Split, Wave Warp, Pixelate
        {7, 8, 11, 12}, // PROG 3: Swirl, Quad Mirror, Tunnel, Hue/Solarize
        {10, 13, 14, 15}// PROG 4: CRT/VHS, Halftone, Edge Glow, Strobe
    };

    for (int p = 0; p < kNumPrograms; ++p) {
        for (int s = 0; s < kNumSlots; ++s) {
            m_programs[p].slotEffectId[s].store(defaultEffects[p][s], std::memory_order_relaxed);
            m_programs[p].slotEnabled[s].store(s == 0, std::memory_order_relaxed);
            m_programs[p].slotParams[s][0].store(0.35f, std::memory_order_relaxed);
            m_programs[p].slotParams[s][1].store(0.50f, std::memory_order_relaxed);
            m_programs[p].slotParams[s][2].store(0.50f, std::memory_order_relaxed);
            m_programs[p].slotParams[s][3].store(0.50f, std::memory_order_relaxed);
        }
        for (int l = 0; l < kNumLfos; ++l) {
            m_programs[p].lfoEnabled[l].store(l == 0, std::memory_order_relaxed);
            m_programs[p].lfoDepth[l].store(0.40f, std::memory_order_relaxed);
        }
    }
}

void Lpd8Controller::setActiveProgram(int progIndex)
{
    m_activeProgram.store(std::clamp(progIndex, 0, kNumPrograms - 1), std::memory_order_release);
}

void Lpd8Controller::processMidiMessage(const MidiMessage &msg)
{
    uint8_t msgType = msg.status & 0xF0;
    uint8_t channel = msg.status & 0x0F; // 0..15 (Ch 1..4 maps to PROG 1..4)

    // Auto-switch active program if message comes on MIDI Channel 1..4
    if (channel < kNumPrograms) {
        m_activeProgram.store(channel, std::memory_order_release);
    }

    int progIdx = m_activeProgram.load(std::memory_order_acquire);
    ProgramState &prog = m_programs[progIdx];

    // Program Change message directly selects PROG 1..4
    if (msgType == 0xC0) {
        if (msg.data1 < kNumPrograms) {
            m_activeProgram.store(msg.data1, std::memory_order_release);
        }
        return;
    }

    // Note On (Pad press: PAD 1..4 = Effect On/Off, PAD 5..8 = LFO On/Off)
    // Default Akai LPD8 mk2 pad notes: 36..43 (C1..G1), also supports 0..7
    if (msgType == 0x90 && msg.data2 > 0) {
        int padIdx = -1;
        if (msg.data1 >= 36 && msg.data1 <= 43) {
            padIdx = msg.data1 - 36;
        } else if (msg.data1 <= 7) {
            padIdx = msg.data1;
        }

        if (padIdx >= 0 && padIdx < 4) {
            // Bottom row PAD 1..4 -> Toggle Effect Slot 1..4
            bool cur = prog.slotEnabled[padIdx].load(std::memory_order_acquire);
            prog.slotEnabled[padIdx].store(!cur, std::memory_order_release);
            m_focusedSlot.store(padIdx, std::memory_order_release);
        } else if (padIdx >= 4 && padIdx < 8) {
            // Top row PAD 5..8 -> Toggle LFO 1..4
            int lfoIdx = padIdx - 4;
            bool cur = prog.lfoEnabled[lfoIdx].load(std::memory_order_acquire);
            prog.lfoEnabled[lfoIdx].store(!cur, std::memory_order_release);
        }
        return;
    }

    // Control Change (Knobs K1..K8 -> CC 1..8, or Pad CC mode -> CC 20..27)
    if (msgType == 0xB0) {
        float normVal = static_cast<float>(msg.data2) / 127.0f;

        // Top row knobs K1..K4 (CC 1..4) -> LFO 1..4 Intensity (Depth)
        if (msg.data1 >= 1 && msg.data1 <= 4) {
            int lfoIdx = msg.data1 - 1;
            prog.lfoDepth[lfoIdx].store(normVal, std::memory_order_release);
            return;
        }

        // Bottom row knobs K5..K8 (CC 5..8) -> Effect Parameters
        if (msg.data1 >= 5 && msg.data1 <= 8) {
            int knobIdx = msg.data1 - 5; // 0..3
            if (getKnobMode() == KnobMode::LiveChain) {
                // Controls P1 of Slot 1..4 aligned with PAD 1..4
                prog.slotParams[knobIdx][0].store(normVal, std::memory_order_release);
            } else {
                // Controls P1..P4 of currently focused Effect Slot
                int slot = m_focusedSlot.load(std::memory_order_acquire);
                prog.slotParams[slot][knobIdx].store(normVal, std::memory_order_release);
            }
            return;
        }

        // Optional Pad CC mode (CC 20..27)
        if (msg.data1 >= 20 && msg.data1 <= 27 && msg.data2 > 0) {
            int padIdx = msg.data1 - 20;
            if (padIdx < 4) {
                bool cur = prog.slotEnabled[padIdx].load(std::memory_order_acquire);
                prog.slotEnabled[padIdx].store(!cur, std::memory_order_release);
                m_focusedSlot.store(padIdx, std::memory_order_release);
            } else {
                int lfoIdx = padIdx - 4;
                bool cur = prog.lfoEnabled[lfoIdx].load(std::memory_order_acquire);
                prog.lfoEnabled[lfoIdx].store(!cur, std::memory_order_release);
            }
        }
    }
}

} // namespace obs_rhythm_fx::midi
