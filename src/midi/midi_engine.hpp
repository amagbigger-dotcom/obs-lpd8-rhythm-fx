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
    int sourceDeviceIndex = -1;
};

using MidiEventCallback = std::function<void(const MidiMessage &)>;

class MidiEngine {
public:
    // clockDeviceIndex: -2 = Listen on ALL available MIDI input ports, -1 = Controller port only, >= 0 = Specific port
    static constexpr int kClockAllPorts = -2;
    static constexpr int kClockDisabled = -1;

    MidiEngine();
    ~MidiEngine();

    static std::vector<std::string> enumerateInputDevices();
    static int findLpd8DeviceIndex();

    bool openDevice(int deviceIndex);
    void closeDevice();
    bool isOpen() const { return m_isOpen.load(std::memory_order_acquire); }
    int currentDeviceIndex() const { return m_deviceIndex; }

    void openClockDevice(int clockDeviceIndex);
    void closeClockDevices();
    int currentClockDeviceIndex() const { return m_clockDeviceIndex; }
    int activeClockSourceIndex() const { return m_activeClockSourceIndex.load(std::memory_order_acquire); }

    void setEventCallback(MidiEventCallback cb);

    // Last non-clock MIDI message for MIDI Learn & live monitor (lock-free)
    MidiMessage getLastMidiMessage(uint64_t *outSeq = nullptr) const;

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
    struct PortContext {
        MidiEngine *engine = nullptr;
        int deviceIndex = -1;
        bool allowControllerEvents = false;
        bool allowClockEvents = true;
    };

    void handleShortMessage(uint32_t rawMsg, const PortContext &port);
    void handleClockPulse(int sourceDeviceIndex);

#ifdef _WIN32
    static void CALLBACK midiInCallback(HMIDIIN hMidiIn, UINT wMsg, DWORD_PTR dwInstance,
                                        DWORD_PTR dwParam1, DWORD_PTR dwParam2);
    HMIDIIN m_hControllerIn = nullptr;
    PortContext m_controllerCtx{};

    struct ClockHandle {
        HMIDIIN handle = nullptr;
        PortContext ctx{};
    };
    std::vector<ClockHandle> m_clockHandles;

    LARGE_INTEGER m_qpcFreq{};
    std::atomic<int64_t> m_lastClockQpc{0};
    int64_t m_lastTapQpc = 0;
#endif

    int m_deviceIndex = -1;
    int m_clockDeviceIndex = kClockAllPorts;
    std::atomic<int> m_activeClockSourceIndex{-1};

    std::atomic<bool> m_isOpen{false};
    std::atomic<bool> m_hasExternalClock{false};
    std::atomic<bool> m_transportRunning{true};
    std::atomic<double> m_detectedBpm{120.0};
    std::atomic<double> m_internalBpm{120.0};
    std::atomic<uint64_t> m_clockTicks{0};
    std::atomic<double> m_internalBeatAccum{0.0};

    std::atomic<uint32_t> m_lastRawMsg{0};
    std::atomic<int> m_lastMsgSource{-1};
    std::atomic<uint64_t> m_lastMsgSeq{0};

    double m_intervalSmoother = 0.0;
    MidiEventCallback m_callback;
};

} // namespace obs_rhythm_fx::midi
