#pragma once

#include <QWidget>
#include <array>
#include <cstdint>

class QComboBox;
class QDial;
class QLabel;
class QProgressBar;
class QPushButton;
class QTimer;

namespace obs_rhythm_fx::ui {

class Lpd8Dock : public QWidget {
    Q_OBJECT

public:
    explicit Lpd8Dock(QWidget *parent = nullptr);
    ~Lpd8Dock() override = default;

private slots:
    void onSyncTimer();
    void onPadPressed(int padIndex);
    void onPadReleased(int padIndex);
    void onPadHoldTimeout();
    void onFocusButtonClicked(int padIndex);
    void onSlotEffectChanged(int slotIndex, int comboIndex);
    void onKnobChanged(int knobIndex, int value);
    void onProgramClicked(int progIndex);
    void onOverviewClicked();
    void onBipolarToggled(bool checked);
    void onAutoChannelToggled(bool checked);
    void onMidiDeviceChanged(int comboIndex);
    void onClockDeviceChanged(int comboIndex);
    void onAudioSourceChanged(int comboIndex);
    void onRefreshDevicesClicked();
    void onTapTempoClicked();
    void onMidiLearnToggled(bool checked);

private:
    void setupUi();
    void populateDeviceCombos();
    void updatePadAndKnobVisuals();
    QString formatKnobDisplay(int knobIdx, float normVal) const;

    // Top MIDI / Clock / Audio bar
    QComboBox *m_midiCombo = nullptr;
    QComboBox *m_clockCombo = nullptr;
    QComboBox *m_audioCombo = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_tapBtn = nullptr;
    QPushButton *m_learnBtn = nullptr;
    QLabel *m_bpmLabel = nullptr;
    QLabel *m_lastMidiLabel = nullptr;
    QProgressBar *m_audioMeter = nullptr;

    // Left panel: PROG 1..4, OVERVIEW, AUTO CH, Bipolar
    std::array<QPushButton *, 4> m_progBtns{};
    QPushButton *m_overviewBtn = nullptr;
    QPushButton *m_autoChBtn = nullptr;
    QPushButton *m_bipolarBtn = nullptr;
    QLabel *m_focusBanner = nullptr;

    // Center 2x4 Pads: 0..3 = PAD 1..4 (FX), 4..7 = PAD 5..8 (LFO)
    std::array<QPushButton *, 8> m_pads{};
    std::array<QPushButton *, 8> m_editBtns{};
    std::array<QComboBox *, 4> m_effectCombos{};
    std::array<QProgressBar *, 4> m_lfoMeters{};

    // Right 2x4 Knobs: 0..3 = K1..K4 (top), 4..7 = K5..K8 (bottom)
    std::array<QDial *, 8> m_knobs{};
    std::array<QLabel *, 8> m_knobLabels{};
    std::array<QLabel *, 8> m_knobValues{};

    QTimer *m_syncTimer = nullptr;
    QTimer *m_holdTimer = nullptr;
    int m_heldUiPad = -1;
    bool m_uiLongFired = false;
    bool m_updatingFromEngine = false;

    // MIDI Learn state
    bool m_learnMode = false;
    int m_learnTargetType = 0; // 0=none, 1=pad, 2=knob
    int m_learnTargetIndex = -1;
    uint64_t m_lastSeenMidiSeq = 0;
};

void registerLpd8Dock();
void unregisterLpd8Dock();

} // namespace obs_rhythm_fx::ui
