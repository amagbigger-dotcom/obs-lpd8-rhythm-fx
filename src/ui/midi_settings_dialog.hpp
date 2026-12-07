#pragma once

#include <QDialog>
#include <array>
#include <cstdint>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTimer;

namespace obs_rhythm_fx::ui {

class MidiSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit MidiSettingsDialog(QWidget *parent = nullptr);
    ~MidiSettingsDialog() override = default;

    void refreshFromContext();

signals:
    void mappingChanged();

private slots:
    void onPollTimer();
    void onMidiInChanged(int idx);
    void onMidiOutChanged(int idx);
    void onClockChanged(int idx);
    void onRefreshPorts();
    void onBehaviorToggled();
    void onSaveProfile();
    void onLoadProfile();
    void onResetFactory();

private:
    void buildUi();
    void clearLearnState();
    void syncUiFromMapping();

    QComboBox *m_midiInCombo = nullptr;
    QComboBox *m_midiOutCombo = nullptr;
    QComboBox *m_clockCombo = nullptr;
    QCheckBox *m_autoChCheck = nullptr;
    QCheckBox *m_padSyncCheck = nullptr;
    QCheckBox *m_ccFocusCheck = nullptr;
    QCheckBox *m_customKnobCheck = nullptr;
    QLabel *m_monitorLabel = nullptr;

    std::array<QSpinBox *, 8> m_knobCcSpins{};
    std::array<QPushButton *, 8> m_knobLearnBtns{};

    std::array<QSpinBox *, 8> m_padNoteSpins{};
    std::array<QSpinBox *, 8> m_padCcSpins{};
    std::array<QPushButton *, 8> m_padLearnBtns{};

    std::array<QComboBox *, 8> m_progTypeCombos{};
    std::array<QSpinBox *, 8> m_progValSpins{};
    std::array<QSpinBox *, 8> m_progChSpins{};
    std::array<QPushButton *, 8> m_progLearnBtns{};

    QTimer *m_pollTimer = nullptr;
    uint64_t m_lastSeq = 0;
    int m_learnKind = 0;  // 0=none, 1=knob, 2=pad, 3=prog
    int m_learnIndex = -1;
    bool m_updating = false;
};

} // namespace obs_rhythm_fx::ui
