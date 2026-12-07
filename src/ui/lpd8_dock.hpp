#pragma once

#include <QColor>
#include <QWidget>
#include <array>
#include <cstdint>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QTimer;

namespace obs_rhythm_fx::ui {

class MidiSettingsDialog;

class ModDial : public QWidget {
    Q_OBJECT

public:
    explicit ModDial(QWidget *parent = nullptr);

    void setBaseValue(float v); // 0.0 .. 1.0
    float baseValue() const { return m_baseValue; }

    void setLiveValue(float v); // 0.0 .. 1.0 (base + mod)
    void setModAmounts(const std::array<float, 4> &mods); // -1.0 .. +1.0 per LFO
    void setLfoEnabled(const std::array<bool, 4> &enabled);
    void setActiveLinkLfo(int lfoIndex); // -1 = normal knob mode, 0..3 = LFO link amount mode
    void setIsDraggingOut(bool *outDragging) { m_externalDragFlag = outDragging; }

    bool isDragging() const { return m_dragging; }

    static const std::array<QColor, 4> &lfoColors();

signals:
    void baseValueChanged(float newVal);
    void modAmountChanged(int lfoIndex, float newAmount);
    void knobInteracted();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    float m_baseValue = 0.5f;
    float m_liveValue = 0.5f;
    std::array<float, 4> m_modAmounts{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<bool, 4> m_lfoEnabled{true, false, false, false};
    int m_activeLinkLfo = -1;

    bool m_dragging = false;
    bool *m_externalDragFlag = nullptr;
    int m_dragStartY = 0;
    float m_dragStartVal = 0.0f;
};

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
    void onLfoLinkToggled(int lfoIndex, bool checked);
    void onSlotEffectChanged(int slotIndex, int comboIndex);
    void onKnobBaseChanged(int knobIndex, float newVal);
    void onKnobModChanged(int knobIndex, int lfoIndex, float newAmount);
    void onKnobInteracted(int knobIndex);
    void onProgramClicked(int progIndex);
    void onOverviewClicked();
    void onBipolarToggled(bool checked);
    void onAutoChannelToggled(bool checked);
    void onPadSyncToggled(bool checked);
    void onTargetFilterChanged(int comboIndex);
    void onMidiSettingsClicked();
    void onAudioFollowToggled(bool checked);
    void onBpmRangeChanged(int comboIndex);
    void onAudioSourceChanged(int comboIndex);
    void onCameraSourceChanged(int comboIndex);
    void onCameraEnabledToggled(bool checked);
    void onCameraBlendChanged(int comboIndex);
    void onCameraMixChanged(int value);
    void onCameraPreFxToggled(bool checked);
    void onRefreshDevicesClicked();
    void onTapTempoClicked();
    void onMidiLearnToggled(bool checked);
    void onMorphLengthChanged(int comboIndex);
    void onGlobalAudioChanged();
    void onSavePresetClicked();
    void onLoadPresetClicked();

private:
    void setupUi();
    void populateFilterCombo();
    void populateDeviceCombos();
    void updatePadAndKnobVisuals();
    QString formatKnobDisplay(int knobIdx, float normVal) const;

    // Top Studio Control & Sync Bar + Camera Mix Bar
    QComboBox *m_targetFilterCombo = nullptr;
    QComboBox *m_audioCombo = nullptr;
    QComboBox *m_camCombo = nullptr;
    QPushButton *m_camEnableBtn = nullptr;
    QComboBox *m_camBlendCombo = nullptr;
    QSlider *m_camMixSlider = nullptr;
    QLabel *m_camMixLabel = nullptr;
    QPushButton *m_camPreFxBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_tapBtn = nullptr;
    QPushButton *m_followBtn = nullptr;
    QComboBox *m_bpmRangeCombo = nullptr;
    QPushButton *m_midiSettingsBtn = nullptr;
    QPushButton *m_learnBtn = nullptr;
    QComboBox *m_morphCombo = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_loadBtn = nullptr;
    QLabel *m_bpmLabel = nullptr;
    QLabel *m_lastMidiLabel = nullptr;
    QProgressBar *m_audioMeter = nullptr;
    MidiSettingsDialog *m_midiDialog = nullptr;

    // Left panel: PROG 1..8 (2x4), OVERVIEW, AUTO CH, PAD SYNC
    std::array<QPushButton *, 8> m_progBtns{};
    QPushButton *m_overviewBtn = nullptr;
    QPushButton *m_autoChBtn = nullptr;
    QPushButton *m_padSyncBtn = nullptr;
    QPushButton *m_bipolarBtn = nullptr;
    QLabel *m_focusBanner = nullptr;

    // Global Audio Sliders below EDIT FX buttons (Beat, Bass, High)
    std::array<QSlider *, 3> m_audioSliders{};
    std::array<QLabel *, 3> m_audioSliderLabels{};

    // Center 2x4 Pads: 0..3 = PAD 1..4 (FX), 4..7 = PAD 5..8 (LFO)
    std::array<QPushButton *, 8> m_pads{};
    std::array<QPushButton *, 8> m_editBtns{};
    std::array<QPushButton *, 4> m_linkBtns{}; // Colored ⊕ LFO Link buttons
    std::array<QComboBox *, 4> m_effectCombos{};
    std::array<QProgressBar *, 4> m_lfoMeters{};

    // Right 2x4 Custom ModDials: 0..3 = K1..K4 (top), 4..7 = K5..K8 (bottom)
    std::array<ModDial *, 8> m_knobs{};
    std::array<QLabel *, 8> m_knobLabels{};
    std::array<QLabel *, 8> m_knobValues{};

    QTimer *m_syncTimer = nullptr;
    QTimer *m_holdTimer = nullptr;
    int m_heldUiPad = -1;
    bool m_uiLongFired = false;
    bool m_updatingFromEngine = false;
    int m_activeLinkLfo = -1; // -1 = none, 0..3 = placing/editing LFO 1..4 ratio on FX knobs

    // MIDI Learn state
    bool m_learnMode = false;
    int m_learnTargetType = 0; // 0=none, 1=pad, 2=knob, 3=program
    int m_learnTargetIndex = -1;
    uint64_t m_lastSeenMidiSeq = 0;

    void *m_lastFilterCtx = nullptr;
    bool m_autoConnectTried = false;
    QString m_prevFilterListKey{};
    uint64_t m_prevLedDirtyCounter = 0;
    int m_ledReassertTicks = 0;

    std::array<QString, 8> m_prevPadText{};
    std::array<QString, 8> m_prevPadStyle{};
    std::array<QString, 8> m_prevEditStyle{};
    QString m_prevBannerText{};
    QString m_prevBannerStyle{};
    QString m_prevBpmStyle{};
};

void registerLpd8Dock();
void unregisterLpd8Dock();

} // namespace obs_rhythm_fx::ui
