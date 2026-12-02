#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace obs_rhythm_fx::midi {

struct MidiMessage {
    uint8_t status = 0;
    uint8_t data1 = 0;
    uint8_t data2 = 0;
};

using MidiEventCallback = std::function<void(const MidiMessage &)>;

class MidiEngine {
public:
    MidiEngine();
    ~MidiEngine();

    static std::vector<std::string> enumerateInputDevices();

    bool openDevice(int deviceIndex);
    void closeDevice();
    bool isOpen() const { return m_isOpen.load(std::memory_order_acquire); }
    int currentDeviceIndex() const { return m_deviceIndex; }

    void setEventCallback(MidiEventCallback cb);

    // MIDI Clock (24 PPQN) & Transport state
    double getDetectedBpm() const { return m_detectedBpm.load(std::memory_order_acquire); }
    bool hasExternalClock() const { return m_hasExternalClock.load(std::memory_order_acquire); }
    bool isTransportRunning() const { return m_transportRunning.load(std::memory_order_acquire); }
    uint64_t getClockTickCount() const { return m_clockTicks.load(std::memory_order_acquire); }
    double getBeatPosition() const;

    // Fallback BPM when no external MIDI clock is present
    void setInternalBpm(double bpm);
    double getInternalBpm() const { return m_internalBpm.load(std::memory_order_acquire); }
    void tapTempo();
    void updateFallbackClock(double deltaSeconds);

private:
    void handleShortMessage(uint32_t rawMsg);
    void handleClockPulse();

#ifdef _WIN32
    static void CALLBACK midiInCallback(HMIDIIN hMidiIn, UINT wMsg, DWORD_PTR dwInstance,
                                        DWORD_PTR dwParam1, DWORD_PTR dwParam2);
    HMIDIIN m_hMidiIn = nullptr;
    LARGE_INTEGER m_qpcFreq{};
    int64_t m_lastClockQpc = 0;
    int64_t m_lastTapQpc = 0;
#endif

    int m_deviceIndex = -1;
    std::atomic<bool> m_isOpen{false};
    std::atomic<bool> m_hasExternalClock{false};
    std::atomic<bool> m_transportRunning{true};
    std::atomic<double> m_detectedBpm{120.0};
    std::atomic<double> m_internalBpm{120.0};
    std::atomic<uint64_t> m_clockTicks{0};
    std::atomic<double> m_internalBeatAccum{0.0};

    double m_intervalSmoother = 0.0;
    MidiEventCallback m_callback;
};

} // namespace obs_rhythm_fx::midi
