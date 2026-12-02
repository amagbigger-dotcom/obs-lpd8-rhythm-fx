#include "ui/lpd8_dock.hpp"
#include "filter/effect_registry.hpp"
#include "filter/rhythm_filter.hpp"

#include <obs-frontend-api.h>
#include <obs.h>

#include <QComboBox>
#include <QDial>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::ui {

namespace {
constexpr const char *kDockId = "obs_lpd8_rhythm_fx_dock";

const char *kWaveNames[6] = {"Sine", "Tri", "SawUp", "SawDn", "Square", "S&H"};
const char *kDivNames[8]  = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8D"};

bool enumAudioSourcesCb(void *param, obs_source_t *source)
{
    uint32_t caps = obs_source_get_output_flags(source);
    if ((caps & OBS_SOURCE_AUDIO) != 0) {
        auto *combo = static_cast<QComboBox *>(param);
        const char *name = obs_source_get_name(source);
        if (name) {
            combo->addItem(QString::fromUtf8(name), QString::fromUtf8(name));
        }
    }
    return true;
}
} // namespace

Lpd8Dock::Lpd8Dock(QWidget *parent) : QWidget(parent)
{
    setupUi();
    populateDeviceCombos();

    m_holdTimer = new QTimer(this);
    m_holdTimer->setSingleShot(true);
    connect(m_holdTimer, &QTimer::timeout, this, &Lpd8Dock::onPadHoldTimeout);

    m_syncTimer = new QTimer(this);
    connect(m_syncTimer, &QTimer::timeout, this, &Lpd8Dock::onSyncTimer);
    m_syncTimer->start(40);
}

void Lpd8Dock::setupUi()
{
    setStyleSheet(
        "QWidget { background-color: #141417; color: #e4e4e7; font-family: 'Segoe UI', sans-serif; font-size: 11px; }"
        "QComboBox { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 3px; padding: 2px 6px; color: #f4f4f5; }"
        "QComboBox QAbstractItemView { background-color: #27272a; color: #f4f4f5; selection-background-color: #ea580c; }"
        "QPushButton { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 4px; padding: 4px 6px; font-weight: bold; }"
        "QPushButton:hover { border-color: #71717a; }"
        "QPushButton:checked { background-color: #dc2626; border-color: #f87171; color: #ffffff; }"
        "QDial { background-color: #27272a; }"
        "QProgressBar { background-color: #27272a; border: none; border-radius: 2px; }"
        "QProgressBar::chunk { background-color: #06b6d4; border-radius: 2px; }"
    );

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // === 1. TOP CONNECTION & SYNC BAR ===
    auto *topBar = new QHBoxLayout();
    topBar->setSpacing(6);

    topBar->addWidget(new QLabel("Controller:", this));
    m_midiCombo = new QComboBox(this);
    m_midiCombo->setMinimumWidth(130);
    connect(m_midiCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onMidiDeviceChanged);
    topBar->addWidget(m_midiCombo);

    topBar->addWidget(new QLabel("Clock:", this));
    m_clockCombo = new QComboBox(this);
    m_clockCombo->setMinimumWidth(130);
    connect(m_clockCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onClockDeviceChanged);
    topBar->addWidget(m_clockCombo);

    topBar->addWidget(new QLabel("Audio:", this));
    m_audioCombo = new QComboBox(this);
    m_audioCombo->setMinimumWidth(110);
    connect(m_audioCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onAudioSourceChanged);
    topBar->addWidget(m_audioCombo);

    m_refreshBtn = new QPushButton("↻", this);
    m_refreshBtn->setFixedWidth(26);
    m_refreshBtn->setToolTip("MIDI / Audio eszközök frissítése");
    connect(m_refreshBtn, &QPushButton::clicked, this, &Lpd8Dock::onRefreshDevicesClicked);
    topBar->addWidget(m_refreshBtn);

    m_audioMeter = new QProgressBar(this);
    m_audioMeter->setRange(0, 100);
    m_audioMeter->setTextVisible(false);
    m_audioMeter->setFixedSize(50, 10);
    topBar->addWidget(m_audioMeter);

    m_bpmLabel = new QLabel("120.0 BPM (INT)", this);
    m_bpmLabel->setFixedWidth(135);
    m_bpmLabel->setStyleSheet("font-weight: bold; color: #facc15; padding: 0 4px;");
    topBar->addWidget(m_bpmLabel);

    m_tapBtn = new QPushButton("TAP", this);
    m_tapBtn->setFixedWidth(40);
    connect(m_tapBtn, &QPushButton::clicked, this, &Lpd8Dock::onTapTempoClicked);
    topBar->addWidget(m_tapBtn);

    m_learnBtn = new QPushButton("MIDI LEARN", this);
    m_learnBtn->setCheckable(true);
    m_learnBtn->setFixedWidth(88);
    m_learnBtn->setStyleSheet("QPushButton:checked { background-color: #eab308; color: #000000; border-color: #fde047; }");
    connect(m_learnBtn, &QPushButton::toggled, this, &Lpd8Dock::onMidiLearnToggled);
    topBar->addWidget(m_learnBtn);

    m_lastMidiLabel = new QLabel("MIDI: --", this);
    m_lastMidiLabel->setFixedWidth(155);
    m_lastMidiLabel->setStyleSheet("color: #a1a1aa; font-size: 10px;");
    topBar->addWidget(m_lastMidiLabel);

    topBar->addStretch();
    root->addLayout(topBar);

    // === 2. FOCUS BANNER ===
    auto *bannerBar = new QHBoxLayout();
    auto *logo = new QLabel("AKAI LPD8 mk2 — RHYTHM FX", this);
    logo->setStyleSheet("font-size: 13px; font-weight: bold; color: #f4f4f5;");
    m_focusBanner = new QLabel("Potméterek: OVERVIEW (K1–K4: LFO Depth | K5–K8: FX P1)", this);
    m_focusBanner->setStyleSheet("font-size: 11px; font-weight: bold; color: #fbbf24;");
    m_bipolarBtn = new QPushButton("BIPOLAR", this);
    m_bipolarBtn->setCheckable(true);
    m_bipolarBtn->setVisible(false);
    m_bipolarBtn->setStyleSheet("QPushButton:checked { background-color: #0891b2; border-color: #22d3ee; }");
    connect(m_bipolarBtn, &QPushButton::toggled, this, &Lpd8Dock::onBipolarToggled);

    bannerBar->addWidget(logo);
    bannerBar->addSpacing(16);
    bannerBar->addWidget(m_focusBanner);
    bannerBar->addStretch();
    bannerBar->addWidget(m_bipolarBtn);
    root->addLayout(bannerBar);

    // === 3. HARDWARE CHASSIS: [LEFT PROGS] [CENTER 2x4 PADS] [RIGHT 2x4 KNOBS] ===
    auto *chassis = new QFrame(this);
    chassis->setStyleSheet("QFrame { background-color: #1c1c21; border: 1px solid #3f3f46; border-radius: 6px; }");
    auto *hwLayout = new QHBoxLayout(chassis);
    hwLayout->setContentsMargins(10, 10, 10, 10);
    hwLayout->setSpacing(14);

    // --- Left: PROG 1..4 + OVERVIEW + AUTO CH ---
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(5);
    auto *progTitle = new QLabel("PROGRAMS", this);
    progTitle->setStyleSheet("border: none; color: #a1a1aa; font-size: 10px; font-weight: bold;");
    progTitle->setAlignment(Qt::AlignCenter);
    leftCol->addWidget(progTitle);

    for (int p = 0; p < 4; ++p) {
        m_progBtns[p] = new QPushButton(QString("PROG %1").arg(p + 1), this);
        m_progBtns[p]->setCheckable(true);
        m_progBtns[p]->setFixedSize(76, 26);
        m_progBtns[p]->setStyleSheet(
            "QPushButton { background-color: #27272a; border: 1px solid #3f3f46; }"
            "QPushButton:checked { background-color: #ea580c; border-color: #fb923c; color: #ffffff; }"
        );
        connect(m_progBtns[p], &QPushButton::clicked, this, [this, p]() { onProgramClicked(p); });
        leftCol->addWidget(m_progBtns[p]);
    }

    m_overviewBtn = new QPushButton("OVERVIEW", this);
    m_overviewBtn->setFixedSize(76, 26);
    m_overviewBtn->setToolTip("Potméterek visszaállítása Overview nézetre (K1-4 LFO Depth, K5-8 FX P1)");
    connect(m_overviewBtn, &QPushButton::clicked, this, &Lpd8Dock::onOverviewClicked);
    leftCol->addWidget(m_overviewBtn);

    m_autoChBtn = new QPushButton("CH 1-4 AUTO", this);
    m_autoChBtn->setCheckable(true);
    m_autoChBtn->setFixedSize(76, 22);
    m_autoChBtn->setStyleSheet(
        "QPushButton { font-size: 9px; background-color: #27272a; }"
        "QPushButton:checked { background-color: #0284c7; border-color: #38bdf8; }"
    );
    m_autoChBtn->setToolTip("Ha az LPD8 Editorban PROG 1-4 külön MIDI Channel 1-4-re van állítva, automatikusan vált");
    connect(m_autoChBtn, &QPushButton::toggled, this, &Lpd8Dock::onAutoChannelToggled);
    leftCol->addWidget(m_autoChBtn);
    leftCol->addStretch();
    hwLayout->addLayout(leftCol);

    // --- Center: 2x4 Pads (Top: PAD 5..8 = LFO 1..4, Bottom: PAD 1..4 = FX 1..4 + Effect Dropdown) ---
    auto *padGrid = new QGridLayout();
    padGrid->setSpacing(8);
    const auto &allEffects = filter::EffectRegistry::allEffects();

    for (int col = 0; col < 4; ++col) {
        // Top row: PAD 5..8 (indices 4..7 = LFO 1..4)
        int topIdx = 4 + col;
        auto *topCell = new QVBoxLayout();
        topCell->setSpacing(3);

        m_lfoMeters[col] = new QProgressBar(this);
        m_lfoMeters[col]->setRange(0, 100);
        m_lfoMeters[col]->setTextVisible(false);
        m_lfoMeters[col]->setFixedHeight(5);
        topCell->addWidget(m_lfoMeters[col]);

        m_pads[topIdx] = new QPushButton(QString("PAD %1\nLFO %2").arg(topIdx + 1).arg(col + 1), this);
        m_pads[topIdx]->setFixedSize(108, 56);
        m_pads[topIdx]->setToolTip("Rövid kattintás: LFO Ki/Be | Hosszan nyomva: 8 potméter LFO módba");
        connect(m_pads[topIdx], &QPushButton::pressed, this, [this, topIdx]() { onPadPressed(topIdx); });
        connect(m_pads[topIdx], &QPushButton::released, this, [this, topIdx]() { onPadReleased(topIdx); });
        topCell->addWidget(m_pads[topIdx]);

        m_editBtns[topIdx] = new QPushButton(QString("EDIT LFO %1").arg(col + 1), this);
        m_editBtns[topIdx]->setFixedHeight(20);
        m_editBtns[topIdx]->setStyleSheet("font-size: 9px; padding: 1px;");
        connect(m_editBtns[topIdx], &QPushButton::clicked, this, [this, topIdx]() { onFocusButtonClicked(topIdx); });
        topCell->addWidget(m_editBtns[topIdx]);

        padGrid->addLayout(topCell, 0, col);

        // Bottom row: PAD 1..4 (indices 0..3 = FX 1..4)
        int botIdx = col;
        auto *botCell = new QVBoxLayout();
        botCell->setSpacing(3);

        m_pads[botIdx] = new QPushButton(QString("PAD %1\nFX %2").arg(botIdx + 1).arg(col + 1), this);
        m_pads[botIdx]->setFixedSize(108, 56);
        m_pads[botIdx]->setToolTip("Rövid kattintás: Effekt Ki/Be | Hosszan nyomva: 8 potméter Effekt módba");
        connect(m_pads[botIdx], &QPushButton::pressed, this, [this, botIdx]() { onPadPressed(botIdx); });
        connect(m_pads[botIdx], &QPushButton::released, this, [this, botIdx]() { onPadReleased(botIdx); });
        botCell->addWidget(m_pads[botIdx]);

        m_effectCombos[col] = new QComboBox(this);
        m_effectCombos[col]->setFixedWidth(108);
        m_effectCombos[col]->setStyleSheet("font-size: 10px;");
        for (const auto &eff : allEffects) {
            m_effectCombos[col]->addItem(QString::fromUtf8(eff.displayName), eff.id);
        }
        connect(m_effectCombos[col], QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, col](int idx) { onSlotEffectChanged(col, idx); });
        botCell->addWidget(m_effectCombos[col]);

        m_editBtns[botIdx] = new QPushButton(QString("EDIT FX %1").arg(col + 1), this);
        m_editBtns[botIdx]->setFixedHeight(20);
        m_editBtns[botIdx]->setStyleSheet("font-size: 9px; padding: 1px;");
        connect(m_editBtns[botIdx], &QPushButton::clicked, this, [this, botIdx]() { onFocusButtonClicked(botIdx); });
        botCell->addWidget(m_editBtns[botIdx]);

        padGrid->addLayout(botCell, 1, col);
    }
    hwLayout->addLayout(padGrid);

    // --- Right: 2x4 Knobs K1..K8 with dynamic labels & values ---
    auto *knobGrid = new QGridLayout();
    knobGrid->setSpacing(8);
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 4; ++col) {
            int kIdx = row * 4 + col;
            auto *cell = new QVBoxLayout();
            cell->setSpacing(1);
            cell->setAlignment(Qt::AlignCenter);

            m_knobs[kIdx] = new QDial(this);
            m_knobs[kIdx]->setRange(0, 100);
            m_knobs[kIdx]->setNotchesVisible(true);
            m_knobs[kIdx]->setFixedSize(48, 48);
            connect(m_knobs[kIdx], &QDial::valueChanged, this, [this, kIdx](int v) { onKnobChanged(kIdx, v); });

            m_knobLabels[kIdx] = new QLabel(QString("K%1").arg(kIdx + 1), this);
            m_knobLabels[kIdx]->setAlignment(Qt::AlignCenter);
            m_knobLabels[kIdx]->setFixedWidth(74);
            m_knobLabels[kIdx]->setStyleSheet("border: none; font-size: 10px; font-weight: bold; color: #d4d4d8;");

            m_knobValues[kIdx] = new QLabel("0%", this);
            m_knobValues[kIdx]->setAlignment(Qt::AlignCenter);
            m_knobValues[kIdx]->setFixedWidth(74);
            m_knobValues[kIdx]->setStyleSheet("border: none; font-size: 10px; color: #38bdf8;");

            cell->addWidget(m_knobs[kIdx], 0, Qt::AlignCenter);
            cell->addWidget(m_knobLabels[kIdx]);
            cell->addWidget(m_knobValues[kIdx]);
            knobGrid->addLayout(cell, row, col);
        }
    }
    hwLayout->addLayout(knobGrid);

    root->addWidget(chassis);
}

void Lpd8Dock::populateDeviceCombos()
{
    m_updatingFromEngine = true;

    auto *ctx = filter::getActiveFilterContext();
    int curMidi = ctx ? ctx->midiEngine.currentDeviceIndex() : -1;
    int curClock = ctx ? ctx->midiEngine.currentClockDeviceIndex() : midi::MidiEngine::kClockAllPorts;
    QString curAudio = ctx ? QString::fromUtf8(ctx->audioSourceName.c_str()) : "";

    m_midiCombo->clear();
    m_midiCombo->addItem("-- Nincs --", -1);
    auto devs = midi::MidiEngine::enumerateInputDevices();
    for (size_t i = 0; i < devs.size(); ++i) {
        m_midiCombo->addItem(QString::fromUtf8(devs[i].c_str()), static_cast<int>(i));
    }
    int mIdx = m_midiCombo->findData(curMidi);
    if (mIdx >= 0) m_midiCombo->setCurrentIndex(mIdx);

    m_clockCombo->clear();
    m_clockCombo->addItem("Bármely port (Auto)", midi::MidiEngine::kClockAllPorts);
    m_clockCombo->addItem("Csak kontroller", midi::MidiEngine::kClockDisabled);
    for (size_t i = 0; i < devs.size(); ++i) {
        m_clockCombo->addItem(QString::fromUtf8(devs[i].c_str()), static_cast<int>(i));
    }
    int cIdx = m_clockCombo->findData(curClock);
    if (cIdx >= 0) m_clockCombo->setCurrentIndex(cIdx);

    m_audioCombo->clear();
    m_audioCombo->addItem("-- Kikapcsolva --", "");
    obs_enum_sources(enumAudioSourcesCb, m_audioCombo);
    int aIdx = m_audioCombo->findData(curAudio);
    if (aIdx >= 0) m_audioCombo->setCurrentIndex(aIdx);

    m_updatingFromEngine = false;
}

void Lpd8Dock::onRefreshDevicesClicked()
{
    populateDeviceCombos();
}

void Lpd8Dock::onMidiDeviceChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    auto *ctx = filter::getActiveFilterContext();
    if (ctx) {
        filter::setFilterMidiDevice(ctx, m_midiCombo->itemData(comboIndex).toInt());
    }
}

void Lpd8Dock::onClockDeviceChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    auto *ctx = filter::getActiveFilterContext();
    if (ctx) {
        filter::setFilterClockDevice(ctx, m_clockCombo->itemData(comboIndex).toInt());
    }
}

void Lpd8Dock::onAudioSourceChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    auto *ctx = filter::getActiveFilterContext();
    if (ctx) {
        QByteArray utf8 = m_audioCombo->itemData(comboIndex).toString().toUtf8();
        filter::setFilterAudioSource(ctx, utf8.constData());
    }
}

void Lpd8Dock::onTapTempoClicked()
{
    auto *ctx = filter::getActiveFilterContext();
    if (ctx) ctx->midiEngine.tapTempo();
}

void Lpd8Dock::onMidiLearnToggled(bool checked)
{
    m_learnMode = checked;
    m_learnTargetType = 0;
    m_learnTargetIndex = -1;
    if (checked) {
        if (auto *ctx = filter::getActiveFilterContext()) {
            ctx->midiEngine.getLastMidiMessage(&m_lastSeenMidiSeq);
        }
        m_lastMidiLabel->setText("LEARN: Kattints egy Padra/Potméterre!");
    } else {
        m_lastMidiLabel->setText("MIDI: --");
    }
}

void Lpd8Dock::onProgramClicked(int progIndex)
{
    if (m_learnMode) {
        m_learnTargetType = 3;
        m_learnTargetIndex = progIndex;
        m_lastMidiLabel->setText(QString("LEARN: PROG CHNG+PAD %1!").arg(progIndex + 1));
        updatePadAndKnobVisuals();
        return;
    }
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;
    ctx->lpd8.setActiveProgram(progIndex);
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onOverviewClicked()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;
    ctx->lpd8.setFocusTarget(midi::FocusTarget::Overview);
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onAutoChannelToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    auto *ctx = filter::getActiveFilterContext();
    if (ctx) ctx->lpd8.setAutoChannelSwitch(checked);
}

void Lpd8Dock::onBipolarToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;
    int t = static_cast<int>(ctx->lpd8.getFocusTarget());
    if (t >= 5 && t <= 8) {
        int progIdx = ctx->lpd8.getActiveProgram();
        ctx->lpd8.program(progIdx).lfos[t - 5].bipolar.store(checked, std::memory_order_release);
    }
}

void Lpd8Dock::onPadPressed(int padIndex)
{
    if (m_learnMode) {
        m_learnTargetType = 1;
        m_learnTargetIndex = padIndex;
        m_lastMidiLabel->setText(QString("LEARN: Nyomd meg a fizikai PAD %1-et!").arg(padIndex + 1));
        return;
    }
    m_heldUiPad = padIndex;
    m_uiLongFired = false;
    m_holdTimer->start(350);
}

void Lpd8Dock::onPadHoldTimeout()
{
    if (m_heldUiPad < 0) return;
    m_uiLongFired = true;
    onFocusButtonClicked(m_heldUiPad);
}

void Lpd8Dock::onPadReleased(int padIndex)
{
    if (m_learnMode) return;
    m_holdTimer->stop();
    if (m_heldUiPad == padIndex && !m_uiLongFired) {
        auto *ctx = filter::getActiveFilterContext();
        if (ctx) {
            int progIdx = ctx->lpd8.getActiveProgram();
            auto &prog = ctx->lpd8.program(progIdx);
            if (padIndex < 4) {
                bool cur = prog.slotEnabled[padIndex].load(std::memory_order_acquire);
                prog.slotEnabled[padIndex].store(!cur, std::memory_order_release);
            } else {
                int lfoIdx = padIndex - 4;
                bool cur = prog.lfos[lfoIdx].enabled.load(std::memory_order_acquire);
                prog.lfos[lfoIdx].enabled.store(!cur, std::memory_order_release);
            }
        }
    }
    m_heldUiPad = -1;
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onFocusButtonClicked(int padIndex)
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;
    midi::FocusTarget target = (padIndex < 4)
        ? static_cast<midi::FocusTarget>(static_cast<int>(midi::FocusTarget::Slot1) + padIndex)
        : static_cast<midi::FocusTarget>(static_cast<int>(midi::FocusTarget::Lfo1) + (padIndex - 4));
    ctx->lpd8.setFocusTarget(target);
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onSlotEffectChanged(int slotIndex, int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    int effId = m_effectCombos[slotIndex]->itemData(comboIndex).toInt();
    int progIdx = ctx->lpd8.getActiveProgram();
    auto &prog = ctx->lpd8.program(progIdx);
    prog.slotEffectId[slotIndex].store(effId, std::memory_order_release);

    const auto &desc = filter::EffectRegistry::getEffect(effId);
    for (int p = 0; p < 4; ++p) {
        prog.slotParams[slotIndex][p].store(desc.defaultParams[p], std::memory_order_release);
    }
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onKnobChanged(int knobIndex, int value)
{
    if (m_updatingFromEngine) return;
    if (m_learnMode) {
        m_learnTargetType = 2;
        m_learnTargetIndex = knobIndex;
        m_lastMidiLabel->setText(QString("LEARN: Tekerd meg a fizikai K%1-et!").arg(knobIndex + 1));
        return;
    }
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;
    ctx->lpd8.setFocusedKnobValue(knobIndex, static_cast<float>(value) / 100.0f);
    m_knobValues[knobIndex]->setText(formatKnobDisplay(knobIndex, static_cast<float>(value) / 100.0f));
}

QString Lpd8Dock::formatKnobDisplay(int knobIdx, float normVal) const
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return QString("%1%").arg(qRound(normVal * 100.0f));

    auto target = ctx->lpd8.getFocusTarget();
    int t = static_cast<int>(target);

    if (t >= 1 && t <= 4) {
        if (knobIdx >= 5) {
            int pct = qRound((normVal - 0.5f) * 200.0f);
            return QString("%1%2%").arg(pct > 0 ? "+" : "").arg(pct);
        }
        return QString("%1%").arg(qRound(normVal * 100.0f));
    }

    if (t >= 5 && t <= 8) {
        switch (knobIdx) {
        case 1: return kWaveNames[std::clamp(static_cast<int>(std::lround(normVal * 5.0f)), 0, 5)];
        case 2: return kDivNames[std::clamp(static_cast<int>(std::lround(normVal * 7.0f)), 0, 7)];
        case 3: return QString("FX %1").arg(std::clamp(static_cast<int>(std::lround(normVal * 3.0f)), 0, 3) + 1);
        case 4: return QString("P%1").arg(std::clamp(static_cast<int>(std::lround(normVal * 3.0f)), 0, 3) + 1);
        case 6: return QString("%1°").arg(qRound(normVal * 360.0f));
        default: return QString("%1%").arg(qRound(normVal * 100.0f));
        }
    }
    return QString("%1%").arg(qRound(normVal * 100.0f));
}

void Lpd8Dock::onSyncTimer()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) {
        m_focusBanner->setText("Adj hozzá egy 'OBS LPD8 Rhythm FX' szűrőt valamelyik forráshoz!");
        return;
    }

    // Check incoming MIDI messages (for monitor & MIDI Learn)
    uint64_t seq = 0;
    midi::MidiMessage lastMsg = ctx->midiEngine.getLastMidiMessage(&seq);
    if (seq != m_lastSeenMidiSeq) {
        m_lastSeenMidiSeq = seq;
        uint8_t type = lastMsg.status & 0xF0;
        int ch = (lastMsg.status & 0x0F) + 1;

        if (m_learnMode && m_learnTargetType != 0) {
            if (m_learnTargetType == 1 && (type == 0x90 || type == 0xB0)) {
                ctx->lpd8.learnPad(m_learnTargetIndex, lastMsg);
                m_lastMidiLabel->setText(QString("OK! PAD %1 (%2 %3)").arg(m_learnTargetIndex + 1).arg(type == 0x90 ? "Note" : "CC").arg(lastMsg.data1));
                m_learnTargetType = 0;
            } else if (m_learnTargetType == 2 && type == 0xB0) {
                ctx->lpd8.learnKnob(m_learnTargetIndex, lastMsg);
                m_lastMidiLabel->setText(QString("OK! K%1 (CC %2)").arg(m_learnTargetIndex + 1).arg(lastMsg.data1));
                m_learnTargetType = 0;
            } else if (m_learnTargetType == 3 && type == 0xC0) {
                ctx->lpd8.learnProgram(m_learnTargetIndex, lastMsg);
                m_lastMidiLabel->setText(QString("OK! PROG %1 (PC %2)").arg(m_learnTargetIndex + 1).arg(lastMsg.data1));
                m_learnTargetType = 0;
            }
        } else if (!m_learnMode) {
            QString msgText = (type == 0x90 || type == 0x80) ? QString("Note %1").arg(lastMsg.data1)
                            : (type == 0xB0) ? QString("CC %1=%2").arg(lastMsg.data1).arg(lastMsg.data2)
                            : (type == 0xC0) ? QString("ProgChg %1").arg(lastMsg.data1 + 1)
                            : QString("0x%1").arg(lastMsg.status, 2, 16);
            m_lastMidiLabel->setText(QString("Ch%1 %2").arg(ch).arg(msgText));
        }
    }

    // BPM & Clock sync badge
    bool extClk = ctx->midiEngine.hasExternalClock();
    double bpm = extClk ? ctx->midiEngine.getDetectedBpm() : ctx->midiEngine.getInternalBpm();
    m_bpmLabel->setText(QString("%1 BPM (%2)").arg(bpm, 0, 'f', 1).arg(extClk ? "MIDI CLK" : "INT"));
    m_bpmLabel->setStyleSheet(extClk
        ? "font-weight: bold; color: #4ade80; padding: 0 4px;"
        : "font-weight: bold; color: #facc15; padding: 0 4px;");

    // Audio & LFO live meters
    m_audioMeter->setValue(std::clamp(qRound((ctx->audioEngine.getBeatPulse() + ctx->audioEngine.getBass()) * 55.0f), 0, 100));
    for (int l = 0; l < 4; ++l) {
        float lv = std::abs(ctx->evaluatedLfoValues[l].load(std::memory_order_acquire));
        m_lfoMeters[l]->setValue(std::clamp(qRound(lv * 100.0f), 0, 100));
    }

    updatePadAndKnobVisuals();
}

void Lpd8Dock::updatePadAndKnobVisuals()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    m_updatingFromEngine = true;

    int progIdx = ctx->lpd8.getActiveProgram();
    const auto &prog = ctx->lpd8.program(progIdx);
    auto focusTarget = ctx->lpd8.getFocusTarget();
    int t = static_cast<int>(focusTarget);

    for (int p = 0; p < 4; ++p) {
        m_progBtns[p]->setChecked(p == progIdx);
    }
    m_autoChBtn->setChecked(ctx->lpd8.isAutoChannelSwitch());

    // Update focus banner & bipolar button
    if (focusTarget == midi::FocusTarget::Overview) {
        m_focusBanner->setText(QString("PROG %1  |  Potméterek: OVERVIEW (K1–K4: LFO Depth | K5–K8: FX P1)").arg(progIdx + 1));
        m_bipolarBtn->setVisible(false);
    } else if (t >= 1 && t <= 4) {
        int s = t - 1;
        const auto &desc = filter::EffectRegistry::getEffect(prog.slotEffectId[s].load(std::memory_order_acquire));
        m_focusBanner->setText(QString("PROG %1  |  K1–K8 FÓKUSZ: FX %2 — %3").arg(progIdx + 1).arg(s + 1).arg(QString::fromUtf8(desc.displayName)));
        m_bipolarBtn->setVisible(false);
    } else {
        int l = t - 5;
        m_focusBanner->setText(QString("PROG %1  |  K1–K8 FÓKUSZ: LFO %2 (8 paraméter)").arg(progIdx + 1).arg(l + 1));
        m_bipolarBtn->setVisible(true);
        m_bipolarBtn->setChecked(prog.lfos[l].bipolar.load(std::memory_order_acquire));
    }

    // Update Pads & Effect Combos
    for (int col = 0; col < 4; ++col) {
        // Bottom FX Pad (0..3)
        int effId = prog.slotEffectId[col].load(std::memory_order_acquire);
        const auto &desc = filter::EffectRegistry::getEffect(effId);
        bool fxOn = prog.slotEnabled[col].load(std::memory_order_acquire);
        bool fxFocused = (t == 1 + col);
        bool fxHeld = ctx->lpd8.isPadHeld(col);

        int cIdx = m_effectCombos[col]->findData(effId);
        if (cIdx >= 0 && m_effectCombos[col]->currentIndex() != cIdx) {
            m_effectCombos[col]->setCurrentIndex(cIdx);
        }

        m_pads[col]->setText(QString("PAD %1 (FX%2)\n%3").arg(col + 1).arg(col + 1).arg(QString::fromUtf8(desc.displayName)));
        QString fxBorder = fxFocused ? "#facc15" : (fxHeld ? "#ffffff" : (fxOn ? "#f97316" : "#3f3f46"));
        QString fxBg = fxOn ? "#7c2d12" : "#27272a";
        m_pads[col]->setStyleSheet(QString("QPushButton { background-color: %1; border: %2px solid %3; border-radius: 6px; color: %4; font-size: 10px; }")
                                       .arg(fxBg).arg(fxFocused ? 3 : 2).arg(fxBorder, fxOn ? "#ffffff" : "#a1a1aa"));
        m_editBtns[col]->setStyleSheet(fxFocused
            ? "font-size: 9px; padding: 1px; background-color: #ca8a04; color: #000000; border-color: #fde047;"
            : "font-size: 9px; padding: 1px;");

        // Top LFO Pad (4..7)
        int topIdx = 4 + col;
        const auto &lfo = prog.lfos[col];
        bool lfoOn = lfo.enabled.load(std::memory_order_acquire);
        bool lfoFocused = (t == 5 + col);
        bool lfoHeld = ctx->lpd8.isPadHeld(topIdx);
        int w = std::clamp(lfo.waveform.load(std::memory_order_acquire), 0, 5);
        int d = std::clamp(lfo.division.load(std::memory_order_acquire), 0, 7);
        int ts = std::clamp(lfo.targetSlot.load(std::memory_order_acquire), 0, 3);

        m_pads[topIdx]->setText(QString("PAD %1 (LFO%2)\n%3 %4 -> FX%5").arg(topIdx + 1).arg(col + 1).arg(kWaveNames[w], kDivNames[d]).arg(ts + 1));
        QString lfoBorder = lfoFocused ? "#facc15" : (lfoHeld ? "#ffffff" : (lfoOn ? "#06b6d4" : "#3f3f46"));
        QString lfoBg = lfoOn ? "#164e63" : "#27272a";
        m_pads[topIdx]->setStyleSheet(QString("QPushButton { background-color: %1; border: %2px solid %3; border-radius: 6px; color: %4; font-size: 10px; }")
                                          .arg(lfoBg).arg(lfoFocused ? 3 : 2).arg(lfoBorder, lfoOn ? "#ffffff" : "#a1a1aa"));
        m_editBtns[topIdx]->setStyleSheet(lfoFocused
            ? "font-size: 9px; padding: 1px; background-color: #ca8a04; color: #000000; border-color: #fde047;"
            : "font-size: 9px; padding: 1px;");
    }

    // Update Knobs K1..K8 values & dynamic labels
    for (int k = 0; k < 8; ++k) {
        float val = ctx->lpd8.getFocusedKnobValue(k);
        if (!m_knobs[k]->isSliderDown()) {
            m_knobs[k]->setValue(std::clamp(static_cast<int>(std::lround(val * 100.0f)), 0, 100));
        }
        m_knobValues[k]->setText(formatKnobDisplay(k, val));

        QString lbl;
        if (focusTarget == midi::FocusTarget::Overview) {
            lbl = (k < 4) ? QString("K%1 LFO%2 Dep").arg(k + 1).arg(k + 1)
                          : QString("K%1 FX%2 P1").arg(k + 1).arg(k - 3);
        } else if (t >= 1 && t <= 4) {
            int s = t - 1;
            const auto &desc = filter::EffectRegistry::getEffect(prog.slotEffectId[s].load(std::memory_order_acquire));
            if (k < 4) lbl = QString("K%1 %2").arg(k + 1).arg(QString::fromUtf8(desc.paramNames[k]));
            else if (k == 4) lbl = "K5 Wet/Dry";
            else if (k == 5) lbl = "K6 Beat->P1";
            else if (k == 6) lbl = "K7 Bass->P1";
            else lbl = "K8 High->P2";
        } else {
            static const char *lfoParamNames[8] = {
                "K1 Depth", "K2 Wave", "K3 Div", "K4 TargetFX",
                "K5 TargetP", "K6 Smooth", "K7 Phase", "K8 AudioSync"
            };
            lbl = lfoParamNames[k];
        }
        m_knobLabels[k]->setText(lbl);
    }

    m_updatingFromEngine = false;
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
