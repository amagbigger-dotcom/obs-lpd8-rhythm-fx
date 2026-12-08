#include "ui/midi_settings_dialog.hpp"
#include "filter/rhythm_filter.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <atomic>

namespace obs_rhythm_fx::ui {

MidiSettingsDialog::MidiSettingsDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("MIDI Beállítások & Kontroller Mappelő");
    setMinimumWidth(640);
    setStyleSheet(
        "QDialog { background-color: #18181b; color: #e4e4e7; font-size: 11px; }"
        "QGroupBox { border: 1px solid #3f3f46; border-radius: 5px; margin-top: 8px; padding-top: 10px; font-weight: bold; color: #f4f4f5; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
        "QComboBox, QSpinBox { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 4px; padding: 3px 6px; color: #f4f4f5; }"
        "QTabWidget::pane { border: 1px solid #3f3f46; background-color: #1c1c21; border-radius: 4px; }"
        "QTabBar::tab { background-color: #27272a; color: #a1a1aa; padding: 6px 12px; border: 1px solid #3f3f46; border-bottom: none; border-top-left-radius: 4px; border-top-right-radius: 4px; }"
        "QTabBar::tab:selected { background-color: #1c1c21; color: #facc15; font-weight: bold; }"
        "QPushButton { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 4px; padding: 4px 8px; font-weight: bold; color: #f4f4f5; }"
        "QPushButton:hover { border-color: #71717a; }"
        "QPushButton:checked { background-color: #eab308; color: #000000; border-color: #fde047; }"
    );

    buildUi();
    refreshFromContext();

    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &MidiSettingsDialog::onPollTimer);
    m_pollTimer->start(40);
}

void MidiSettingsDialog::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setSpacing(8);

    // === 1. Live MIDI Monitor ===
    m_monitorLabel = new QLabel("Utolsó bejövő MIDI jel: -- (Mozgass egy potmétert vagy üss meg egy padot!)", this);
    m_monitorLabel->setStyleSheet("background-color: #09090b; border: 1px solid #3f3f46; border-radius: 4px; padding: 6px; color: #4ade80; font-weight: bold;");
    root->addWidget(m_monitorLabel);

    // === 2. Ports & Global Sync ===
    auto *portBox = new QGroupBox("MIDI Eszközök & Viselkedés", this);
    auto *pGrid = new QGridLayout(portBox);
    pGrid->setSpacing(6);

    pGrid->addWidget(new QLabel("Kontroller Bemenet:", this), 0, 0);
    m_midiInCombo = new QComboBox(this);
    connect(m_midiInCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MidiSettingsDialog::onMidiInChanged);
    pGrid->addWidget(m_midiInCombo, 0, 1);

    pGrid->addWidget(new QLabel("MIDI Kimenet (LED):", this), 1, 0);
    m_midiOutCombo = new QComboBox(this);
    connect(m_midiOutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MidiSettingsDialog::onMidiOutChanged);
    pGrid->addWidget(m_midiOutCombo, 1, 1);

    pGrid->addWidget(new QLabel("MIDI Clock Port:", this), 2, 0);
    m_clockCombo = new QComboBox(this);
    connect(m_clockCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MidiSettingsDialog::onClockChanged);
    pGrid->addWidget(m_clockCombo, 2, 1);

    auto *refreshBtn = new QPushButton("↻ Portok Frissítése", this);
    connect(refreshBtn, &QPushButton::clicked, this, &MidiSettingsDialog::onRefreshPorts);
    pGrid->addWidget(refreshBtn, 0, 2, 3, 1);

    auto *flagRow = new QHBoxLayout();
    m_autoChCheck = new QCheckBox("AUTO CH (Program csatornaváltás)", this);
    m_padSyncCheck = new QCheckBox("PAD SYNC (Toggle szinkron)", this);
    m_ccFocusCheck = new QCheckBox("CC FOCUS", this);
    m_customKnobCheck = new QCheckBox("Egyedi K1–K8 CC térkép", this);
    connect(m_autoChCheck, &QCheckBox::toggled, this, &MidiSettingsDialog::onBehaviorToggled);
    connect(m_padSyncCheck, &QCheckBox::toggled, this, &MidiSettingsDialog::onBehaviorToggled);
    connect(m_ccFocusCheck, &QCheckBox::toggled, this, &MidiSettingsDialog::onBehaviorToggled);
    connect(m_customKnobCheck, &QCheckBox::toggled, this, &MidiSettingsDialog::onBehaviorToggled);
    flagRow->addWidget(m_autoChCheck);
    flagRow->addWidget(m_padSyncCheck);
    flagRow->addWidget(m_ccFocusCheck);
    flagRow->addWidget(m_customKnobCheck);
    flagRow->addStretch();
    pGrid->addLayout(flagRow, 3, 0, 1, 3);

    root->addWidget(portBox);

    // === 3. 3-Tab Controller Mapping ===
    auto *tabs = new QTabWidget(this);

    // Tab 1: Knobs K1..K8
    auto *knobTab = new QWidget(this);
    auto *kGrid = new QGridLayout(knobTab);
    kGrid->setSpacing(6);
    kGrid->addWidget(new QLabel("<b>Potméter</b>", this), 0, 0);
    kGrid->addWidget(new QLabel("<b>MIDI CC (0–127)</b>", this), 0, 1);
    kGrid->addWidget(new QLabel("<b>Tanítás</b>", this), 0, 2);
    for (int i = 0; i < 8; ++i) {
        int r = i + 1;
        kGrid->addWidget(new QLabel(QString("K%1 (%2)").arg(i + 1).arg(i < 4 ? "Felső sor" : "Alsó sor"), this), r, 0);

        m_knobCcSpins[i] = new QSpinBox(this);
        m_knobCcSpins[i]->setRange(-1, 127);
        m_knobCcSpins[i]->setSpecialValueText("KI");
        connect(m_knobCcSpins[i], QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {
            if (m_updating) return;
            if (auto *ctx = filter::getActiveFilterContext()) {
                ctx->lpd8.mapping().knobCc[i].store(v, std::memory_order_release);
                ctx->lpd8.mapping().customKnobMap.store(true, std::memory_order_release);
                m_updating = true;
                m_customKnobCheck->setChecked(true);
                m_updating = false;
                filter::saveFilterSettings(ctx);
                emit mappingChanged();
            }
        });
        kGrid->addWidget(m_knobCcSpins[i], r, 1);

        m_knobLearnBtns[i] = new QPushButton("LEARN", this);
        m_knobLearnBtns[i]->setCheckable(true);
        connect(m_knobLearnBtns[i], &QPushButton::clicked, this, [this, i](bool checked) {
            clearLearnState();
            if (checked) {
                m_learnKind = 1;
                m_learnIndex = i;
                m_knobLearnBtns[i]->setChecked(true);
                m_monitorLabel->setText(QString("TANÍTÁS: Tekerd el az új kontroller K%1 potméterét!").arg(i + 1));
            }
        });
        kGrid->addWidget(m_knobLearnBtns[i], r, 2);
    }
    kGrid->setColumnStretch(3, 1);
    tabs->addTab(knobTab, "Potméterek (K1–K8)");

    // Tab 2: Pads 1..8
    auto *padTab = new QWidget(this);
    auto *padGrid = new QGridLayout(padTab);
    padGrid->setSpacing(6);
    padGrid->addWidget(new QLabel("<b>Pad</b>", this), 0, 0);
    padGrid->addWidget(new QLabel("<b>MIDI Note</b>", this), 0, 1);
    padGrid->addWidget(new QLabel("<b>MIDI CC</b>", this), 0, 2);
    padGrid->addWidget(new QLabel("<b>Tanítás</b>", this), 0, 3);
    for (int i = 0; i < 8; ++i) {
        int r = i + 1;
        QString pLbl = (i < 4) ? QString("PAD %1 (FX %2)").arg(i + 1).arg(i + 1)
                               : QString("PAD %1 (LFO %2)").arg(i + 1).arg(i - 3);
        padGrid->addWidget(new QLabel(pLbl, this), r, 0);

        m_padNoteSpins[i] = new QSpinBox(this);
        m_padNoteSpins[i]->setRange(-1, 127);
        m_padNoteSpins[i]->setSpecialValueText("KI");
        connect(m_padNoteSpins[i], QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {
            if (m_updating) return;
            if (auto *ctx = filter::getActiveFilterContext()) {
                ctx->lpd8.mapping().padNote[i].store(v, std::memory_order_release);
                filter::saveFilterSettings(ctx);
                emit mappingChanged();
            }
        });
        padGrid->addWidget(m_padNoteSpins[i], r, 1);

        m_padCcSpins[i] = new QSpinBox(this);
        m_padCcSpins[i]->setRange(-1, 127);
        m_padCcSpins[i]->setSpecialValueText("KI");
        connect(m_padCcSpins[i], QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {
            if (m_updating) return;
            if (auto *ctx = filter::getActiveFilterContext()) {
                ctx->lpd8.mapping().padCc[i].store(v, std::memory_order_release);
                filter::saveFilterSettings(ctx);
                emit mappingChanged();
            }
        });
        padGrid->addWidget(m_padCcSpins[i], r, 2);

        m_padLearnBtns[i] = new QPushButton("LEARN", this);
        m_padLearnBtns[i]->setCheckable(true);
        connect(m_padLearnBtns[i], &QPushButton::clicked, this, [this, i](bool checked) {
            clearLearnState();
            if (checked) {
                m_learnKind = 2;
                m_learnIndex = i;
                m_padLearnBtns[i]->setChecked(true);
                m_monitorLabel->setText(QString("TANÍTÁS: Üsd meg / nyomd meg a kontroller PAD %1 gombját!").arg(i + 1));
            }
        });
        padGrid->addWidget(m_padLearnBtns[i], r, 3);
    }
    tabs->addTab(padTab, "Padok (PAD 1–8)");

    // Tab 3: Programs 1..8
    auto *progTab = new QWidget(this);
    auto *prGrid = new QGridLayout(progTab);
    prGrid->setSpacing(6);
    prGrid->addWidget(new QLabel("<b>Program</b>", this), 0, 0);
    prGrid->addWidget(new QLabel("<b>Trigger Típus</b>", this), 0, 1);
    prGrid->addWidget(new QLabel("<b>Érték</b>", this), 0, 2);
    prGrid->addWidget(new QLabel("<b>AUTO CH Csatorna</b>", this), 0, 3);
    prGrid->addWidget(new QLabel("<b>Tanítás</b>", this), 0, 4);
    for (int i = 0; i < 8; ++i) {
        int r = i + 1;
        prGrid->addWidget(new QLabel(QString("PROG %1").arg(i + 1), this), r, 0);

        m_progTypeCombos[i] = new QComboBox(this);
        m_progTypeCombos[i]->addItem("ProgChg (PC)", 0xC0);
        m_progTypeCombos[i]->addItem("Note", 0x90);
        m_progTypeCombos[i]->addItem("CC", 0xB0);
        connect(m_progTypeCombos[i], QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int idx) {
            if (m_updating || idx < 0) return;
            if (auto *ctx = filter::getActiveFilterContext()) {
                ctx->lpd8.mapping().progTriggerType[i].store(m_progTypeCombos[i]->itemData(idx).toInt(), std::memory_order_release);
                ctx->lpd8.mapping().progLearned[i].store(true, std::memory_order_release);
                filter::saveFilterSettings(ctx);
                emit mappingChanged();
            }
        });
        prGrid->addWidget(m_progTypeCombos[i], r, 1);

        m_progValSpins[i] = new QSpinBox(this);
        m_progValSpins[i]->setRange(0, 127);
        connect(m_progValSpins[i], QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {
            if (m_updating) return;
            if (auto *ctx = filter::getActiveFilterContext()) {
                ctx->lpd8.mapping().progChangeVal[i].store(v, std::memory_order_release);
                ctx->lpd8.mapping().progLearned[i].store(true, std::memory_order_release);
                filter::saveFilterSettings(ctx);
                emit mappingChanged();
            }
        });
        prGrid->addWidget(m_progValSpins[i], r, 2);

        m_progChSpins[i] = new QSpinBox(this);
        m_progChSpins[i]->setRange(1, 16);
        m_progChSpins[i]->setPrefix("Ch ");
        connect(m_progChSpins[i], QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int ch1Based) {
            if (m_updating) return;
            if (auto *ctx = filter::getActiveFilterContext()) {
                ctx->lpd8.mapping().progChannel[i].store(ch1Based - 1, std::memory_order_release);
                filter::saveFilterSettings(ctx);
                emit mappingChanged();
            }
        });
        prGrid->addWidget(m_progChSpins[i], r, 3);

        m_progLearnBtns[i] = new QPushButton("LEARN", this);
        m_progLearnBtns[i]->setCheckable(true);
        connect(m_progLearnBtns[i], &QPushButton::clicked, this, [this, i](bool checked) {
            clearLearnState();
            if (checked) {
                m_learnKind = 3;
                m_learnIndex = i;
                m_progLearnBtns[i]->setChecked(true);
                m_monitorLabel->setText(QString("TANÍTÁS: Küldj PC / Note / CC jelet a PROG %1-hez!").arg(i + 1));
            }
        });
        prGrid->addWidget(m_progLearnBtns[i], r, 4);
    }
    tabs->addTab(progTab, "Programok (PROG 1–8)");

    root->addWidget(tabs);

    // === 4. Profile Save / Load / Reset Footer ===
    auto *foot = new QHBoxLayout();
    auto *saveProfBtn = new QPushButton("Kontroller Profil Mentése (.json)", this);
    saveProfBtn->setStyleSheet("background-color: #0e7490; border-color: #22d3ee;");
    connect(saveProfBtn, &QPushButton::clicked, this, &MidiSettingsDialog::onSaveProfile);

    auto *loadProfBtn = new QPushButton("Kontroller Profil Betöltése (.json)", this);
    loadProfBtn->setStyleSheet("background-color: #1d4ed8; border-color: #60a5fa;");
    connect(loadProfBtn, &QPushButton::clicked, this, &MidiSettingsDialog::onLoadProfile);

    auto *resetBtn = new QPushButton("Gyári Akai LPD8 mk2", this);
    connect(resetBtn, &QPushButton::clicked, this, &MidiSettingsDialog::onResetFactory);

    auto *closeBtn = new QPushButton("Bezárás", this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    foot->addWidget(saveProfBtn);
    foot->addWidget(loadProfBtn);
    foot->addWidget(resetBtn);
    foot->addStretch();
    foot->addWidget(closeBtn);
    root->addLayout(foot);
}

void MidiSettingsDialog::clearLearnState()
{
    m_learnKind = 0;
    m_learnIndex = -1;
    for (auto *b : m_knobLearnBtns) b->setChecked(false);
    for (auto *b : m_padLearnBtns) b->setChecked(false);
    for (auto *b : m_progLearnBtns) b->setChecked(false);
}

void MidiSettingsDialog::refreshFromContext()
{
    m_updating = true;
    auto *ctx = filter::getActiveFilterContext();

    int curIn = ctx ? ctx->midiEngine.currentDeviceIndex() : -1;
    int curOut = ctx ? ctx->midiEngine.requestedOutDeviceIndex() : midi::MidiEngine::kOutAuto;
    int curClk = ctx ? ctx->midiEngine.currentClockDeviceIndex() : midi::MidiEngine::kClockAllPorts;

    auto inDevs = midi::MidiEngine::enumerateInputDevices();
    m_midiInCombo->clear();
    m_midiInCombo->addItem("-- Nincs --", -1);
    for (size_t i = 0; i < inDevs.size(); ++i) {
        m_midiInCombo->addItem(QString::fromUtf8(inDevs[i].c_str()), static_cast<int>(i));
    }
    int inIdx = m_midiInCombo->findData(curIn);
    if (inIdx >= 0) m_midiInCombo->setCurrentIndex(inIdx);

    auto outDevs = midi::MidiEngine::enumerateOutputDevices();
    m_midiOutCombo->clear();
    m_midiOutCombo->addItem("Auto (Akai LPD8)", midi::MidiEngine::kOutAuto);
    m_midiOutCombo->addItem("-- Kikapcsolva --", midi::MidiEngine::kOutDisabled);
    for (size_t i = 0; i < outDevs.size(); ++i) {
        m_midiOutCombo->addItem(QString::fromUtf8(outDevs[i].c_str()), static_cast<int>(i));
    }
    int outIdx = m_midiOutCombo->findData(curOut);
    if (outIdx >= 0) m_midiOutCombo->setCurrentIndex(outIdx);

    m_clockCombo->clear();
    m_clockCombo->addItem("Bármely port (Auto)", midi::MidiEngine::kClockAllPorts);
    m_clockCombo->addItem("Csak kontroller", midi::MidiEngine::kClockDisabled);
    for (size_t i = 0; i < inDevs.size(); ++i) {
        m_clockCombo->addItem(QString::fromUtf8(inDevs[i].c_str()), static_cast<int>(i));
    }
    int cIdx = m_clockCombo->findData(curClk);
    if (cIdx >= 0) m_clockCombo->setCurrentIndex(cIdx);

    if (ctx) {
        ctx->midiEngine.getLastMidiMessage(&m_lastSeq);
    }

    m_updating = false;
    syncUiFromMapping();
}

void MidiSettingsDialog::syncUiFromMapping()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    m_updating = true;
    m_autoChCheck->setChecked(ctx->lpd8.isAutoChannelSwitch());
    m_padSyncCheck->setChecked(ctx->lpd8.isPadSyncMode());
    m_ccFocusCheck->setChecked(ctx->lpd8.isCcFocusMode());

    const auto &map = ctx->lpd8.mapping();
    m_customKnobCheck->setChecked(map.customKnobMap.load(std::memory_order_acquire));

    for (int i = 0; i < 8; ++i) {
        m_knobCcSpins[i]->setValue(map.knobCc[i].load(std::memory_order_acquire));
        m_padNoteSpins[i]->setValue(map.padNote[i].load(std::memory_order_acquire));
        m_padCcSpins[i]->setValue(map.padCc[i].load(std::memory_order_acquire));

        int t = map.progTriggerType[i].load(std::memory_order_acquire);
        int tIdx = m_progTypeCombos[i]->findData(t);
        m_progTypeCombos[i]->setCurrentIndex(tIdx >= 0 ? tIdx : 0);
        m_progValSpins[i]->setValue(map.progChangeVal[i].load(std::memory_order_acquire));
        m_progChSpins[i]->setValue(map.progChannel[i].load(std::memory_order_acquire) + 1);
    }
    m_updating = false;
}

void MidiSettingsDialog::onPollTimer()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    uint64_t seq = 0;
    midi::MidiMessage msg = ctx->midiEngine.getLastMidiMessage(&seq);
    if (seq == m_lastSeq) return;
    m_lastSeq = seq;

    uint8_t type = msg.status & 0xF0;
    int ch = (msg.status & 0x0F) + 1;
    QString desc = (type == 0xB0) ? QString("CC %1 = %2").arg(msg.data1).arg(msg.data2)
                 : (type == 0x90) ? QString("Note %1 (%2)").arg(msg.data1).arg(msg.data2 > 0 ? "ON" : "OFF")
                 : (type == 0x80) ? QString("Note %1 OFF").arg(msg.data1)
                 : (type == 0xC0) ? QString("ProgChg %1").arg(msg.data1)
                 : QString("0x%1 %2 %3").arg(msg.status, 2, 16).arg(msg.data1).arg(msg.data2);

    if (m_learnKind == 1 && type == 0xB0 && m_learnIndex >= 0 && m_learnIndex < 8) {
        ctx->lpd8.learnKnob(m_learnIndex, msg);
        filter::saveFilterSettings(ctx);
        int learnedIdx = m_learnIndex;
        clearLearnState();
        syncUiFromMapping();
        m_monitorLabel->setText(QString("OK! K%1 -> CC %2 (Ch %3)").arg(learnedIdx + 1).arg(msg.data1).arg(ch));
        emit mappingChanged();
        return;
    }
    if (m_learnKind == 2 && (type == 0x90 || type == 0xB0) && m_learnIndex >= 0 && m_learnIndex < 8) {
        ctx->lpd8.learnPad(m_learnIndex, msg);
        filter::saveFilterSettings(ctx);
        int learnedIdx = m_learnIndex;
        clearLearnState();
        syncUiFromMapping();
        m_monitorLabel->setText(QString("OK! PAD %1 -> %2").arg(learnedIdx + 1).arg(desc));
        emit mappingChanged();
        return;
    }
    if (m_learnKind == 3 && (type == 0xC0 || (type == 0x90 && msg.data2 > 0) || (type == 0xB0 && msg.data2 > 0))
        && m_learnIndex >= 0 && m_learnIndex < 8) {
        ctx->lpd8.learnProgram(m_learnIndex, msg);
        filter::saveFilterSettings(ctx);
        int learnedIdx = m_learnIndex;
        clearLearnState();
        syncUiFromMapping();
        m_monitorLabel->setText(QString("OK! PROG %1 -> %2").arg(learnedIdx + 1).arg(desc));
        emit mappingChanged();
        return;
    }

    m_monitorLabel->setText(QString("Utolsó bejövő MIDI jel: Ch %1 | %2").arg(ch).arg(desc));
}

void MidiSettingsDialog::onMidiInChanged(int idx)
{
    if (m_updating || idx < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterMidiDevice(ctx, m_midiInCombo->itemData(idx).toInt());
        emit mappingChanged();
    }
}

void MidiSettingsDialog::onMidiOutChanged(int idx)
{
    if (m_updating || idx < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterMidiOutDevice(ctx, m_midiOutCombo->itemData(idx).toInt());
        emit mappingChanged();
    }
}

void MidiSettingsDialog::onClockChanged(int idx)
{
    if (m_updating || idx < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterClockDevice(ctx, m_clockCombo->itemData(idx).toInt());
        emit mappingChanged();
    }
}

void MidiSettingsDialog::onRefreshPorts()
{
    refreshFromContext();
}

void MidiSettingsDialog::onBehaviorToggled()
{
    if (m_updating) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        ctx->lpd8.setAutoChannelSwitch(m_autoChCheck->isChecked());
        ctx->lpd8.setPadSyncMode(m_padSyncCheck->isChecked());
        ctx->lpd8.setCcFocusMode(m_ccFocusCheck->isChecked());
        ctx->lpd8.mapping().customKnobMap.store(m_customKnobCheck->isChecked(), std::memory_order_release);
        filter::saveFilterSettings(ctx);
        emit mappingChanged();
    }
}

void MidiSettingsDialog::onSaveProfile()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    QString path = QFileDialog::getSaveFileName(this, "Kontroller Profil Mentése", "midi_controller_profile.json", "JSON Profil (*.json)");
    if (path.isEmpty()) return;

    QJsonObject root;
    root["profileVersion"] = 1;
    root["midiInName"] = QString::fromUtf8(ctx->midiDeviceName.c_str());
    root["midiOutName"] = QString::fromUtf8(ctx->midiOutDeviceName.c_str());
    root["clockName"] = QString::fromUtf8(ctx->clockDeviceName.c_str());
    root["autoChSwitch"] = ctx->lpd8.isAutoChannelSwitch();
    root["padSyncMode"] = ctx->lpd8.isPadSyncMode();
    root["ccFocusMode"] = ctx->lpd8.isCcFocusMode();

    const auto &map = ctx->lpd8.mapping();
    root["customKnobMap"] = map.customKnobMap.load(std::memory_order_acquire);

    QJsonArray kArr, pnArr, pcArr, ptArr, pvArr, pchArr;
    for (int i = 0; i < 8; ++i) {
        kArr.append(map.knobCc[i].load(std::memory_order_acquire));
        pnArr.append(map.padNote[i].load(std::memory_order_acquire));
        pcArr.append(map.padCc[i].load(std::memory_order_acquire));
        ptArr.append(map.progTriggerType[i].load(std::memory_order_acquire));
        pvArr.append(map.progChangeVal[i].load(std::memory_order_acquire));
        pchArr.append(map.progChannel[i].load(std::memory_order_acquire));
    }
    root["knobCc"] = kArr;
    root["padNote"] = pnArr;
    root["padCc"] = pcArr;
    root["progTriggerType"] = ptArr;
    root["progChangeVal"] = pvArr;
    root["progChannel"] = pchArr;

    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.close();
        m_monitorLabel->setText("Kontroller profil elmentve!");
    }
}

void MidiSettingsDialog::onLoadProfile()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    QString path = QFileDialog::getOpenFileName(this, "Kontroller Profil Betöltése", "", "JSON Profil (*.json)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) return;

    QJsonObject root = doc.object();
    if (root.contains("autoChSwitch")) ctx->lpd8.setAutoChannelSwitch(root["autoChSwitch"].toBool(false));
    if (root.contains("padSyncMode")) ctx->lpd8.setPadSyncMode(root["padSyncMode"].toBool(false));
    if (root.contains("ccFocusMode")) ctx->lpd8.setCcFocusMode(root["ccFocusMode"].toBool(false));

    auto &map = ctx->lpd8.mapping();
    if (root.contains("customKnobMap")) {
        map.customKnobMap.store(root["customKnobMap"].toBool(false), std::memory_order_release);
    }

    QJsonArray kArr = root["knobCc"].toArray();
    QJsonArray pnArr = root["padNote"].toArray();
    QJsonArray pcArr = root["padCc"].toArray();
    QJsonArray ptArr = root["progTriggerType"].toArray();
    QJsonArray pvArr = root["progChangeVal"].toArray();
    QJsonArray pchArr = root["progChannel"].toArray();

    for (int i = 0; i < 8; ++i) {
        if (i < kArr.size()) map.knobCc[i].store(kArr[i].toInt(70 + i), std::memory_order_release);
        if (i < pnArr.size()) map.padNote[i].store(pnArr[i].toInt(36 + i), std::memory_order_release);
        if (i < pcArr.size()) map.padCc[i].store(pcArr[i].toInt(12 + i), std::memory_order_release);
        if (i < ptArr.size()) {
            map.progTriggerType[i].store(ptArr[i].toInt(0xC0), std::memory_order_release);
            map.progLearned[i].store(true, std::memory_order_release);
        }
        if (i < pvArr.size()) map.progChangeVal[i].store(pvArr[i].toInt(i), std::memory_order_release);
        if (i < pchArr.size()) map.progChannel[i].store(pchArr[i].toInt(1 + i), std::memory_order_release);
    }

    QString inName = root["midiInName"].toString();
    if (!inName.isEmpty() && inName != "__none__") {
        int foundIn = midi::MidiEngine::findDeviceByName(inName.toStdString());
        if (foundIn >= 0) {
            filter::setFilterMidiDevice(ctx, foundIn);
        }
    }

    QString outName = root["midiOutName"].toString();
    if (outName == "__auto__") {
        filter::setFilterMidiOutDevice(ctx, midi::MidiEngine::kOutAuto);
    } else if (outName == "__disabled__") {
        filter::setFilterMidiOutDevice(ctx, midi::MidiEngine::kOutDisabled);
    } else if (!outName.isEmpty()) {
        int foundOut = midi::MidiEngine::findOutDeviceByName(outName.toStdString());
        if (foundOut >= 0) {
            filter::setFilterMidiOutDevice(ctx, foundOut);
        }
    }

    QString clkName = root["clockName"].toString();
    if (clkName == "__all__") {
        filter::setFilterClockDevice(ctx, midi::MidiEngine::kClockAllPorts);
    } else if (clkName == "__disabled__") {
        filter::setFilterClockDevice(ctx, midi::MidiEngine::kClockDisabled);
    } else if (!clkName.isEmpty()) {
        int foundClk = midi::MidiEngine::findDeviceByName(clkName.toStdString());
        if (foundClk >= 0) {
            filter::setFilterClockDevice(ctx, foundClk);
        }
    }

    filter::saveFilterSettings(ctx);
    refreshFromContext();
    m_monitorLabel->setText("Kontroller profil betöltve!");
    emit mappingChanged();
}

void MidiSettingsDialog::onResetFactory()
{
    if (auto *ctx = filter::getActiveFilterContext()) {
        ctx->lpd8.resetMappingToDefaults();
        ctx->lpd8.setAutoChannelSwitch(false);
        ctx->lpd8.setPadSyncMode(false);
        ctx->lpd8.setCcFocusMode(false);
        filter::saveFilterSettings(ctx);
        syncUiFromMapping();
        m_monitorLabel->setText("Gyári Akai LPD8 mk2 kiosztás visszaállítva!");
        emit mappingChanged();
    }
}

} // namespace obs_rhythm_fx::ui
