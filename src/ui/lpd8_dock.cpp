#include "ui/lpd8_dock.hpp"
#include "filter/rhythm_filter.hpp"
#include "filter/effect_registry.hpp"

#include <obs-frontend-api.h>
#include <QDial>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

namespace obs_rhythm_fx::ui {

namespace {
constexpr const char *kDockId = "obs_lpd8_rhythm_fx_dock";
} // namespace

Lpd8Dock::Lpd8Dock(QWidget *parent) : QWidget(parent)
{
    setupUi();

    m_syncTimer = new QTimer(this);
    connect(m_syncTimer, &QTimer::timeout, this, &Lpd8Dock::onSyncTimer);
    m_syncTimer->start(50);
}

void Lpd8Dock::setupUi()
{
    setStyleSheet(
        "QWidget { background-color: #18181b; color: #e4e4e7; font-family: 'Segoe UI', sans-serif; }"
        "QLabel#HeaderTitle { font-size: 13px; font-weight: bold; color: #f4f4f5; }"
        "QLabel#StatusLabel { font-size: 11px; color: #a1a1aa; }"
        "QPushButton#SideBtn { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 4px; "
        "  padding: 6px 4px; font-size: 10px; font-weight: bold; min-width: 58px; }"
        "QPushButton#SideBtn:checked { background-color: #dc2626; border-color: #ef4444; color: #ffffff; }"
        "QDial { background-color: #27272a; }"
    );

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(10, 8, 10, 8);
    rootLayout->setSpacing(8);

    // Top status bar
    auto *headerLayout = new QHBoxLayout();
    auto *titleLabel = new QLabel("AKAI LPD8 mk2", this);
    titleLabel->setObjectName("HeaderTitle");
    m_statusLabel = new QLabel("PROG 1  |  120.0 BPM  |  LIVE", this);
    m_statusLabel->setObjectName("StatusLabel");
    m_statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    headerLayout->addWidget(m_statusLabel);
    rootLayout->addLayout(headerLayout);

    // Main hardware layout: [Left Buttons] [2x4 Pads] [2x4 Knobs]
    auto *hwLayout = new QHBoxLayout();
    hwLayout->setSpacing(12);

    // 1. Left side buttons (PROGRAM, LIVE/FOCUS)
    auto *sideLayout = new QVBoxLayout();
    sideLayout->setSpacing(6);
    m_programBtn = new QPushButton("PROGRAM", this);
    m_programBtn->setObjectName("SideBtn");
    m_programBtn->setCheckable(true);
    connect(m_programBtn, &QPushButton::toggled, this, &Lpd8Dock::onProgramButtonToggled);

    m_modeBtn = new QPushButton("LIVE / FOCUS", this);
    m_modeBtn->setObjectName("SideBtn");
    m_modeBtn->setCheckable(true);
    connect(m_modeBtn, &QPushButton::toggled, this, &Lpd8Dock::onModeButtonToggled);

    sideLayout->addWidget(m_programBtn);
    sideLayout->addWidget(m_modeBtn);
    sideLayout->addStretch();
    hwLayout->addLayout(sideLayout);

    // 2. Center 2x4 Pads (Top: PAD 5..8, Bottom: PAD 1..4)
    auto *padGrid = new QGridLayout();
    padGrid->setSpacing(6);
    for (int col = 0; col < 4; ++col) {
        // Top row: PAD 5..8 (indices 4..7)
        int topIdx = 4 + col;
        m_pads[topIdx] = new QPushButton(QString("PAD %1\nLFO %2").arg(topIdx + 1).arg(col + 1), this);
        m_pads[topIdx]->setFixedSize(64, 52);
        connect(m_pads[topIdx], &QPushButton::clicked, this, [this, topIdx]() { onPadClicked(topIdx); });
        padGrid->addWidget(m_pads[topIdx], 0, col);

        // Bottom row: PAD 1..4 (indices 0..3)
        int botIdx = col;
        m_pads[botIdx] = new QPushButton(QString("PAD %1\nFX %2").arg(botIdx + 1).arg(col + 1), this);
        m_pads[botIdx]->setFixedSize(64, 52);
        connect(m_pads[botIdx], &QPushButton::clicked, this, [this, botIdx]() { onPadClicked(botIdx); });
        padGrid->addWidget(m_pads[botIdx], 1, col);
    }
    hwLayout->addLayout(padGrid);

    // 3. Right 2x4 Knobs (Top: K1..K4, Bottom: K5..K8)
    auto *knobGrid = new QGridLayout();
    knobGrid->setSpacing(6);
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 2; ++row) {
            int kIdx = row * 4 + col;
            auto *cell = new QVBoxLayout();
            cell->setSpacing(2);
            cell->setAlignment(Qt::AlignCenter);

            m_knobs[kIdx] = new QDial(this);
            m_knobs[kIdx]->setRange(0, 100);
            m_knobs[kIdx]->setNotchesVisible(true);
            m_knobs[kIdx]->setFixedSize(46, 46);
            connect(m_knobs[kIdx], &QDial::valueChanged, this, [this, kIdx](int v) { onKnobChanged(kIdx, v); });

            m_knobLabels[kIdx] = new QLabel(QString("K%1").arg(kIdx + 1), this);
            m_knobLabels[kIdx]->setAlignment(Qt::AlignCenter);
            m_knobLabels[kIdx]->setStyleSheet("font-size: 10px; color: #a1a1aa;");

            cell->addWidget(m_knobs[kIdx]);
            cell->addWidget(m_knobLabels[kIdx]);
            knobGrid->addLayout(cell, row, col);
        }
    }
    hwLayout->addLayout(knobGrid);

    rootLayout->addLayout(hwLayout);
    updatePadStyles();
}

void Lpd8Dock::onProgramButtonToggled(bool checked)
{
    m_programSelectMode = checked;
    updatePadStyles();
}

void Lpd8Dock::onModeButtonToggled(bool checked)
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx)
        return;
    ctx->lpd8.setKnobMode(checked ? midi::KnobMode::SlotFocus : midi::KnobMode::LiveChain);
}

void Lpd8Dock::onPadClicked(int padIndex)
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx)
        return;

    if (m_programSelectMode && padIndex >= 0 && padIndex < 4) {
        ctx->lpd8.setActiveProgram(padIndex);
        m_programBtn->setChecked(false);
        return;
    }

    int progIdx = ctx->lpd8.getActiveProgram();
    auto &prog = ctx->lpd8.program(progIdx);

    if (padIndex >= 0 && padIndex < 4) {
        bool cur = prog.slotEnabled[padIndex].load(std::memory_order_acquire);
        prog.slotEnabled[padIndex].store(!cur, std::memory_order_release);
        if (ctx->lpd8.getKnobMode() == midi::KnobMode::SlotFocus) {
            ctx->lpd8.setFocusedSlot(padIndex);
        }
    } else if (padIndex >= 4 && padIndex < 8) {
        int lfoIdx = padIndex - 4;
        bool cur = prog.lfoEnabled[lfoIdx].load(std::memory_order_acquire);
        prog.lfoEnabled[lfoIdx].store(!cur, std::memory_order_release);
    }
    updatePadStyles();
}

void Lpd8Dock::onKnobChanged(int knobIndex, int value)
{
    if (m_updatingFromEngine)
        return;

    auto *ctx = filter::getActiveFilterContext();
    if (!ctx)
        return;

    float norm = static_cast<float>(value) / 100.0f;
    int progIdx = ctx->lpd8.getActiveProgram();
    auto &prog = ctx->lpd8.program(progIdx);

    if (knobIndex >= 0 && knobIndex < 4) {
        prog.lfoDepth[knobIndex].store(norm, std::memory_order_release);
    } else if (knobIndex >= 4 && knobIndex < 8) {
        int idx = knobIndex - 4;
        if (ctx->lpd8.getKnobMode() == midi::KnobMode::LiveChain) {
            prog.slotParams[idx][0].store(norm, std::memory_order_release);
        } else {
            int slot = ctx->lpd8.getFocusedSlot();
            prog.slotParams[slot][idx].store(norm, std::memory_order_release);
        }
    }
}

void Lpd8Dock::onSyncTimer()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) {
        m_statusLabel->setText("No active Rhythm FX filter");
        return;
    }

    int progIdx = ctx->lpd8.getActiveProgram();
    auto &prog = ctx->lpd8.program(progIdx);
    double bpm = ctx->midiEngine.getDetectedBpm();
    bool isFocus = (ctx->lpd8.getKnobMode() == midi::KnobMode::SlotFocus);
    int focusSlot = ctx->lpd8.getFocusedSlot();

    m_statusLabel->setText(
        QString("PROG %1  |  %2 BPM  |  %3")
            .arg(progIdx + 1)
            .arg(bpm, 0, 'f', 1)
            .arg(isFocus ? QString("FOCUS FX%1").arg(focusSlot + 1) : "LIVE")
    );

    m_updatingFromEngine = true;
    for (int i = 0; i < 4; ++i) {
        if (!m_knobs[i]->isSliderDown()) {
            int v = static_cast<int>(std::lround(prog.lfoDepth[i].load(std::memory_order_acquire) * 100.0f));
            m_knobs[i]->setValue(v);
        }
        int kBottom = 4 + i;
        if (!m_knobs[kBottom]->isSliderDown()) {
            float pVal = isFocus
                ? prog.slotParams[focusSlot][i].load(std::memory_order_acquire)
                : prog.slotParams[i][0].load(std::memory_order_acquire);
            m_knobs[kBottom]->setValue(static_cast<int>(std::lround(pVal * 100.0f)));
        }
        m_knobLabels[kBottom]->setText(
            isFocus ? QString("K%1 P%2").arg(kBottom + 1).arg(i + 1)
                    : QString("K%1 FX%2").arg(kBottom + 1).arg(i + 1)
        );
    }
    m_updatingFromEngine = false;

    updatePadStyles();
}

void Lpd8Dock::updatePadStyles()
{
    auto *ctx = filter::getActiveFilterContext();
    int progIdx = ctx ? ctx->lpd8.getActiveProgram() : 0;

    for (int i = 0; i < 8; ++i) {
        bool active = false;
        if (ctx) {
            const auto &prog = ctx->lpd8.program(progIdx);
            if (i < 4) {
                active = m_programSelectMode ? (i == progIdx) : prog.slotEnabled[i].load(std::memory_order_acquire);
            } else {
                active = prog.lfoEnabled[i - 4].load(std::memory_order_acquire);
            }
        }

        QString border = active ? (i < 4 ? "#f97316" : "#06b6d4") : "#3f3f46";
        QString bg = active ? (i < 4 ? "#431407" : "#083344") : "#27272a";
        QString text = active ? "#ffffff" : "#a1a1aa";

        m_pads[i]->setStyleSheet(
            QString("QPushButton { background-color: %1; border: 2px solid %2; border-radius: 6px; "
                    "color: %3; font-size: 10px; font-weight: bold; }")
                .arg(bg, border, text)
        );
    }
}

void registerLpd8Dock()
{
    auto *dock = new Lpd8Dock();
    obs_frontend_add_dock_by_id(kDockId, "Akai LPD8 mk2 Controller", dock);
}

void unregisterLpd8Dock()
{
    obs_frontend_remove_dock(kDockId);
}

} // namespace obs_rhythm_fx::ui
