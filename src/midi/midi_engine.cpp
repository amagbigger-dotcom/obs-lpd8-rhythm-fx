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
    closeClockDevices();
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

int MidiEngine::findLpd8DeviceIndex()
{
    auto devices = enumerateInputDevices();
    auto toLower = [](std::string s) {
        for (char &c : s) {
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        }
        return s;
    };

    for (size_t i = 0; i < devices.size(); ++i) {
        if (toLower(devices[i]).find("lpd8") != std::string::npos) {
            return static_cast<int>(i);
        }
    }
    for (size_t i = 0; i < devices.size(); ++i) {
        if (toLower(devices[i]).find("akai") != std::string::npos) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool MidiEngine::openDevice(int deviceIndex)
{
    int savedClock = m_clockDeviceIndex;
    closeClockDevices();
    closeDevice();

    if (deviceIndex >= 0) {
#ifdef _WIN32
        if (deviceIndex < static_cast<int>(midiInGetNumDevs())) {
            m_controllerCtx = PortContext{this, deviceIndex, true, true};
            MMRESULT res = midiInOpen(&m_hControllerIn, static_cast<UINT>(deviceIndex),
                                      reinterpret_cast<DWORD_PTR>(&MidiEngine::midiInCallback),
                                      reinterpret_cast<DWORD_PTR>(&m_controllerCtx), CALLBACK_FUNCTION);
            if (res == MMSYSERR_NOERROR) {
                m_deviceIndex = deviceIndex;
                m_isOpen.store(true, std::memory_order_release);
                midiInStart(m_hControllerIn);
            } else {
                m_hControllerIn = nullptr;
            }
        }
#endif
    }

    openClockDevice(savedClock);
    return m_isOpen.load(std::memory_order_acquire);
}

void MidiEngine::closeDevice()
{
#ifdef _WIN32
    if (m_hControllerIn != nullptr) {
        m_isOpen.store(false, std::memory_order_release);
        midiInStop(m_hControllerIn);
        midiInReset(m_hControllerIn);
        midiInClose(m_hControllerIn);
        m_hControllerIn = nullptr;
    }
#endif
    m_deviceIndex = -1;
}

void MidiEngine::openClockDevice(int clockDeviceIndex)
{
    closeClockDevices();
    m_clockDeviceIndex = clockDeviceIndex;
    m_lastClockQpc.store(0, std::memory_order_release);
    m_intervalSmoother = 0.0;
    m_hasExternalClock.store(false, std::memory_order_release);
    m_activeClockSourceIndex.store(-1, std::memory_order_release);

    if (clockDeviceIndex == kClockDisabled)
        return;

#ifdef _WIN32
    UINT numDevs = midiInGetNumDevs();
    auto tryOpenClockPort = [this](UINT idx) {
        if (static_cast<int>(idx) == m_deviceIndex) {
            return; // Controller port already receives clock messages
        }
        ClockHandle ch;
        ch.ctx = PortContext{this, static_cast<int>(idx), false, true};
        m_clockHandles.push_back(ch);
        auto &stored = m_clockHandles.back();
        MMRESULT res = midiInOpen(&stored.handle, idx,
                                  reinterpret_cast<DWORD_PTR>(&MidiEngine::midiInCallback),
                                  reinterpret_cast<DWORD_PTR>(&stored.ctx), CALLBACK_FUNCTION);
        if (res == MMSYSERR_NOERROR) {
            midiInStart(stored.handle);
        } else {
            m_clockHandles.pop_back();
        }
    };

    if (clockDeviceIndex == kClockAllPorts) {
        // Reserve upfront so vector never reallocates and invalidates PortContext pointers
        m_clockHandles.reserve(numDevs);
        for (UINT i = 0; i < numDevs; ++i) {
            tryOpenClockPort(i);
        }
    } else if (clockDeviceIndex >= 0 && static_cast<UINT>(clockDeviceIndex) < numDevs) {
        m_clockHandles.reserve(1);
        tryOpenClockPort(static_cast<UINT>(clockDeviceIndex));
    }
#endif
}

void MidiEngine::closeClockDevices()
{
#ifdef _WIN32
    for (auto &ch : m_clockHandles) {
        if (ch.handle != nullptr) {
            midiInStop(ch.handle);
            midiInReset(ch.handle);
            midiInClose(ch.handle);
            ch.handle = nullptr;
        }
    }
    m_clockHandles.clear();
#endif
    m_hasExternalClock.store(false, std::memory_order_release);
    m_activeClockSourceIndex.store(-1, std::memory_order_release);
}

void MidiEngine::setEventCallback(MidiEventCallback cb)
{
    m_callback = std::move(cb);
}

MidiMessage MidiEngine::getLastMidiMessage(uint64_t *outSeq) const
{
    uint64_t seq = m_lastMsgSeq.load(std::memory_order_acquire);
    uint32_t raw = m_lastRawMsg.load(std::memory_order_acquire);
    int src = m_lastMsgSource.load(std::memory_order_acquire);
    if (outSeq)
        *outSeq = seq;
    return MidiMessage{
        static_cast<uint8_t>(raw & 0xFF),
        static_cast<uint8_t>((raw >> 8) & 0xFF),
        static_cast<uint8_t>((raw >> 16) & 0xFF),
        src
    };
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
    int64_t lastQpc = m_lastClockQpc.load(std::memory_order_acquire);
    if (m_hasExternalClock.load(std::memory_order_acquire) && lastQpc > 0) {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        double elapsed = static_cast<double>(now.QuadPart - lastQpc) /
                         static_cast<double>(m_qpcFreq.QuadPart);
        if (elapsed > 0.5) {
            m_hasExternalClock.store(false, std::memory_order_release);
            m_activeClockSourceIndex.store(-1, std::memory_order_release);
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
        return static_cast<double>(m_clockTicks.load(std::memory_order_acquire)) / 24.0;
    }
    return m_internalBeatAccum.load(std::memory_order_acquire);
}

void MidiEngine::handleClockPulse(int sourceDeviceIndex)
{
    int curSource = m_activeClockSourceIndex.load(std::memory_order_acquire);
    if (curSource != -1 && curSource != sourceDeviceIndex &&
        m_hasExternalClock.load(std::memory_order_acquire)) {
        // Lock onto the first active clock source until it stops
        return;
    }

#ifdef _WIN32
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    int64_t prevQpc = m_lastClockQpc.exchange(now.QuadPart, std::memory_order_acq_rel);
    if (prevQpc > 0 && m_qpcFreq.QuadPart > 0) {
        double dt = static_cast<double>(now.QuadPart - prevQpc) /
                    static_cast<double>(m_qpcFreq.QuadPart);
        if (dt > 0.001 && dt < 0.25) {
            if (m_intervalSmoother <= 0.0)
                m_intervalSmoother = dt;
            else
                m_intervalSmoother = m_intervalSmoother * 0.85 + dt * 0.15;

            double bpm = 60.0 / (m_intervalSmoother * 24.0);
            m_detectedBpm.store(std::clamp(bpm, 30.0, 300.0), std::memory_order_release);
            m_hasExternalClock.store(true, std::memory_order_release);
            m_activeClockSourceIndex.store(sourceDeviceIndex, std::memory_order_release);
        }
    }
#endif
    if (m_transportRunning.load(std::memory_order_acquire)) {
        m_clockTicks.fetch_add(1, std::memory_order_acq_rel);
    }
}

void MidiEngine::handleShortMessage(uint32_t rawMsg, const PortContext &port)
{
    uint8_t status = static_cast<uint8_t>(rawMsg & 0xFF);
    uint8_t data1  = static_cast<uint8_t>((rawMsg >> 8) & 0xFF);
    uint8_t data2  = static_cast<uint8_t>((rawMsg >> 16) & 0xFF);

    if (status >= 0xF8) {
        if (!port.allowClockEvents)
            return;
        if (status == 0xF8) {
            handleClockPulse(port.deviceIndex);
        } else if (status == 0xFA) {
            m_clockTicks.store(0, std::memory_order_release);
            m_transportRunning.store(true, std::memory_order_release);
        } else if (status == 0xFB) {
            m_transportRunning.store(true, std::memory_order_release);
        } else if (status == 0xFC) {
            m_transportRunning.store(false, std::memory_order_release);
        }
        return;
    }

    if (!port.allowControllerEvents)
        return;

    m_lastRawMsg.store(rawMsg, std::memory_order_release);
    m_lastMsgSource.store(port.deviceIndex, std::memory_order_release);
    m_lastMsgSeq.fetch_add(1, std::memory_order_acq_rel);

    if (m_callback) {
        m_callback(MidiMessage{status, data1, data2, port.deviceIndex});
    }
}

#ifdef _WIN32
void CALLBACK MidiEngine::midiInCallback(HMIDIIN, UINT wMsg, DWORD_PTR dwInstance,
                                         DWORD_PTR dwParam1, DWORD_PTR)
{
    if (wMsg == MIM_DATA && dwInstance != 0) {
        auto *port = reinterpret_cast<PortContext *>(dwInstance);
        if (port->engine) {
            port->engine->handleShortMessage(static_cast<uint32_t>(dwParam1), *port);
        }
    }
}
#endif

} // namespace obs_rhythm_fx::midi
