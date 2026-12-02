#include "midi/midi_engine.hpp"
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::midi {

MidiEngine::MidiEngine()
{
#ifdef _WIN32
    QueryPerformanceFrequency(&m_qpcFreq);
#endif
}

MidiEngine::~MidiEngine()
{
    closeDevice();
}

std::vector<std::string> MidiEngine::enumerateInputDevices()
{
    std::vector<std::string> devices;
#ifdef _WIN32
    UINT numDevs = midiInGetNumDevs();
    for (UINT i = 0; i < numDevs; ++i) {
        MIDIINCAPSA caps{};
        if (midiInGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
            devices.emplace_back(caps.szPname);
        }
    }
#endif
    return devices;
}

bool MidiEngine::openDevice(int deviceIndex)
{
    closeDevice();
    if (deviceIndex < 0)
        return false;

#ifdef _WIN32
    if (deviceIndex >= static_cast<int>(midiInGetNumDevs()))
        return false;

    MMRESULT res = midiInOpen(&m_hMidiIn, static_cast<UINT>(deviceIndex),
                              reinterpret_cast<DWORD_PTR>(&MidiEngine::midiInCallback),
                              reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION);
    if (res != MMSYSERR_NOERROR) {
        m_hMidiIn = nullptr;
        return false;
    }

    m_deviceIndex = deviceIndex;
    m_lastClockQpc = 0;
    m_intervalSmoother = 0.0;
    m_isOpen.store(true, std::memory_order_release);
    midiInStart(m_hMidiIn);
    return true;
#else
    return false;
#endif
}

void MidiEngine::closeDevice()
{
#ifdef _WIN32
    if (m_hMidiIn != nullptr) {
        m_isOpen.store(false, std::memory_order_release);
        midiInStop(m_hMidiIn);
        midiInReset(m_hMidiIn);
        midiInClose(m_hMidiIn);
        m_hMidiIn = nullptr;
    }
#endif
    m_deviceIndex = -1;
    m_hasExternalClock.store(false, std::memory_order_release);
}

void MidiEngine::setEventCallback(MidiEventCallback cb)
{
    m_callback = std::move(cb);
}

void MidiEngine::setInternalBpm(double bpm)
{
    m_internalBpm.store(std::clamp(bpm, 30.0, 300.0), std::memory_order_release);
}

void MidiEngine::tapTempo()
{
#ifdef _WIN32
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (m_lastTapQpc > 0 && m_qpcFreq.QuadPart > 0) {
        double dt = static_cast<double>(now.QuadPart - m_lastTapQpc) /
                    static_cast<double>(m_qpcFreq.QuadPart);
        if (dt > 0.2 && dt < 2.0) {
            double bpm = 60.0 / dt;
            setInternalBpm(bpm);
        }
    }
    m_lastTapQpc = now.QuadPart;
#endif
}

void MidiEngine::updateFallbackClock(double deltaSeconds)
{
#ifdef _WIN32
    if (m_hasExternalClock.load(std::memory_order_acquire) && m_lastClockQpc > 0) {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        double elapsed = static_cast<double>(now.QuadPart - m_lastClockQpc) /
                         static_cast<double>(m_qpcFreq.QuadPart);
        if (elapsed > 0.5) {
            // External MIDI clock stopped arriving
            m_hasExternalClock.store(false, std::memory_order_release);
        }
    }
#endif
    if (!m_hasExternalClock.load(std::memory_order_acquire)) {
        double bpm = m_internalBpm.load(std::memory_order_acquire);
        double beatsPerSec = bpm / 60.0;
        double cur = m_internalBeatAccum.load(std::memory_order_relaxed);
        m_internalBeatAccum.store(cur + deltaSeconds * beatsPerSec, std::memory_order_release);
    }
}

double MidiEngine::getBeatPosition() const
{
    if (m_hasExternalClock.load(std::memory_order_acquire)) {
        // 24 PPQN = 24 ticks per quarter note
        return static_cast<double>(m_clockTicks.load(std::memory_order_acquire)) / 24.0;
    }
    return m_internalBeatAccum.load(std::memory_order_acquire);
}

void MidiEngine::handleClockPulse()
{
#ifdef _WIN32
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (m_lastClockQpc > 0 && m_qpcFreq.QuadPart > 0) {
        double dt = static_cast<double>(now.QuadPart - m_lastClockQpc) /
                    static_cast<double>(m_qpcFreq.QuadPart);
        if (dt > 0.001 && dt < 0.25) {
            // Exponential moving average to eliminate USB jitter
            if (m_intervalSmoother <= 0.0)
                m_intervalSmoother = dt;
            else
                m_intervalSmoother = m_intervalSmoother * 0.85 + dt * 0.15;

            double bpm = 60.0 / (m_intervalSmoother * 24.0);
            m_detectedBpm.store(std::clamp(bpm, 30.0, 300.0), std::memory_order_release);
            m_hasExternalClock.store(true, std::memory_order_release);
        }
    }
    m_lastClockQpc = now.QuadPart;
#endif
    if (m_transportRunning.load(std::memory_order_acquire)) {
        m_clockTicks.fetch_add(1, std::memory_order_acq_rel);
    }
}

void MidiEngine::handleShortMessage(uint32_t rawMsg)
{
    uint8_t status = static_cast<uint8_t>(rawMsg & 0xFF);
    uint8_t data1  = static_cast<uint8_t>((rawMsg >> 8) & 0xFF);
    uint8_t data2  = static_cast<uint8_t>((rawMsg >> 16) & 0xFF);

    // System Real-Time Messages (0xF8..0xFF)
    if (status >= 0xF8) {
        if (status == 0xF8) {
            handleClockPulse();
        } else if (status == 0xFA) { // Start
            m_clockTicks.store(0, std::memory_order_release);
            m_transportRunning.store(true, std::memory_order_release);
        } else if (status == 0xFB) { // Continue
            m_transportRunning.store(true, std::memory_order_release);
        } else if (status == 0xFC) { // Stop
            m_transportRunning.store(false, std::memory_order_release);
        }
        return;
    }

    if (m_callback) {
        m_callback(MidiMessage{status, data1, data2});
    }
}

#ifdef _WIN32
void CALLBACK MidiEngine::midiInCallback(HMIDIIN, UINT wMsg, DWORD_PTR dwInstance,
                                         DWORD_PTR dwParam1, DWORD_PTR)
{
    if (wMsg == MIM_DATA && dwInstance != 0) {
        auto *self = reinterpret_cast<MidiEngine *>(dwInstance);
        self->handleShortMessage(static_cast<uint32_t>(dwParam1));
    }
}
#endif

} // namespace obs_rhythm_fx::midi
