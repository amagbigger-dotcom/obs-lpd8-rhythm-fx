#pragma once

#include <QWidget>
#include <array>

class QPushButton;
class QDial;
class QLabel;
class QTimer;

namespace obs_rhythm_fx::ui {

class Lpd8Dock : public QWidget {
    Q_OBJECT

public:
    explicit Lpd8Dock(QWidget *parent = nullptr);
    ~Lpd8Dock() override = default;

private slots:
    void onSyncTimer();
    void onPadClicked(int padIndex);
    void onKnobChanged(int knobIndex, int value);
    void onProgramButtonToggled(bool checked);
    void onModeButtonToggled(bool checked);

private:
    void setupUi();
    void updatePadStyles();

    QLabel *m_statusLabel = nullptr;
    QPushButton *m_programBtn = nullptr;
    QPushButton *m_modeBtn = nullptr;

    // 0..3 = PAD 1..4 (bottom row), 4..7 = PAD 5..8 (top row)
    std::array<QPushButton *, 8> m_pads{};
    // 0..3 = K1..K4 (top row), 4..7 = K5..K8 (bottom row)
    std::array<QDial *, 8> m_knobs{};
    std::array<QLabel *, 8> m_knobLabels{};

    QTimer *m_syncTimer = nullptr;
    bool m_programSelectMode = false;
    bool m_updatingFromEngine = false;
};

void registerLpd8Dock();
void unregisterLpd8Dock();

} // namespace obs_rhythm_fx::ui
