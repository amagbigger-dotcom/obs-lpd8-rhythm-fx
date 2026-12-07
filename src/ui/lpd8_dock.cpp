#include "ui/lpd8_dock.hpp"
#include "ui/midi_settings_dialog.hpp"
#include "filter/effect_registry.hpp"
#include "filter/rhythm_filter.hpp"

#include <obs-frontend-api.h>
#include <obs.h>

#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QProgressBar>
#include <QPushButton>
#include <QSizePolicy>
#include <QSlider>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace obs_rhythm_fx::ui {

namespace {
constexpr const char *kDockId = "obs_lpd8_rhythm_fx_dock";

const char *kWaveNames[6] = {"Sine", "Tri", "SawUp", "SawDn", "Square", "S&H"};
const char *kDivNames[13] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8D", "2", "4", "8", "16", "32"};
const char *kLfoHex[4]    = {"#06b6d4", "#22c55e", "#c084fc", "#facc15"};
const char *kLfoBgOn[4]   = {"#164e63", "#14532d", "#4c1d95", "#713f12"};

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

struct CamEnumContext {
    obs_source_t *selfFilter = nullptr;
    obs_source_t *selfParent = nullptr;
    QStringList obsCamNames;
    QStringList obsCamDevIds;
    QStringList otherVideoNames;
};

bool enumObsCamerasCb(void *param, obs_source_t *source)
{
    auto *ctx = static_cast<CamEnumContext *>(param);
    if (!ctx || !source || source == ctx->selfFilter || source == ctx->selfParent)
        return true;

    uint32_t caps = obs_source_get_output_flags(source);
    if ((caps & OBS_SOURCE_VIDEO) == 0)
        return true;

    const char *name = obs_source_get_name(source);
    if (!name || !name[0])
        return true;

    const char *id = obs_source_get_id(source);
    if (id && (std::string(id) == "dshow_input" || std::string(id) == "v4l2_input" || std::string(id) == "av_capture_input")) {
        ctx->obsCamNames.append(QString::fromUtf8(name));
        obs_data_t *s = obs_source_get_settings(source);
        if (s) {
            const char *devId = obs_data_get_string(s, "video_device_id");
            if (devId && devId[0]) {
                ctx->obsCamDevIds.append(QString::fromUtf8(devId));
            }
            obs_data_release(s);
        }
    } else {
        ctx->otherVideoNames.append(QString::fromUtf8(name));
    }
    return true;
}
} // namespace

// ============================================================================
// ModDial: Custom 270° rotary knob with colored bipolar LFO arcs & live dot
// ============================================================================

const std::array<QColor, 4> &ModDial::lfoColors()
{
    static const std::array<QColor, 4> colors = {
        QColor("#06b6d4"), // LFO 1: Cyan
        QColor("#22c55e"), // LFO 2: Green
        QColor("#c084fc"), // LFO 3: Purple
        QColor("#facc15")  // LFO 4: Yellow
    };
    return colors;
}

ModDial::ModDial(QWidget *parent) : QWidget(parent)
{
    setFixedSize(58, 58);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Húzás fel/le: érték állítása | LFO Link módban: -100%..+100% modulációs arány (dupla katt: 0%)");
}

void ModDial::setBaseValue(float v)
{
    float clamped = std::clamp(v, 0.0f, 1.0f);
    if (std::abs(m_baseValue - clamped) > 0.0005f) {
        m_baseValue = clamped;
        update();
    }
}

void ModDial::setLiveValue(float v)
{
    float clamped = std::clamp(v, 0.0f, 1.0f);
    if (std::abs(m_liveValue - clamped) > 0.0005f) {
        m_liveValue = clamped;
        update();
    }
}

void ModDial::setModAmounts(const std::array<float, 4> &mods)
{
    if (m_modAmounts != mods) {
        m_modAmounts = mods;
        update();
    }
}

void ModDial::setLfoEnabled(const std::array<bool, 4> &enabled)
{
    if (m_lfoEnabled != enabled) {
        m_lfoEnabled = enabled;
        update();
    }
}

void ModDial::setActiveLinkLfo(int lfoIndex)
{
    if (m_activeLinkLfo != lfoIndex) {
        m_activeLinkLfo = lfoIndex;
        update();
    }
}

void ModDial::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    const float cx = w * 0.5f;
    const float cy = h * 0.5f;

    // 270 deg track: 225 deg (bottom-left) clockwise to -45 deg (bottom-right)
    // In Qt drawArc, angles are in 1/16th of a degree, counter-clockwise from 3 o'clock
    const int startDeg16 = 225 * 16;
    const int fullSpan16 = -270 * 16;

    // Outer colored LFO modulation arcs
    QRectF modRect(5.0, 5.0, w - 10.0, h - 10.0);
    const auto &colors = lfoColors();

    // Base track background
    p.setPen(QPen(QColor("#3f3f46"), 4.0, Qt::SolidLine, Qt::RoundCap));
    QRectF trackRect(11.0, 11.0, w - 22.0, h - 22.0);
    p.drawArc(trackRect, startDeg16, fullSpan16);

    // Base value arc (cyan-blue)
    p.setPen(QPen(QColor("#38bdf8"), 4.0, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(trackRect, startDeg16, static_cast<int>(-m_baseValue * 270.0f * 16.0f));

    // Draw each assigned LFO's bipolar arc around the outer ring
    for (int l = 0; l < 4; ++l) {
        float amt = m_modAmounts[l];
        if (std::abs(amt) < 0.005f && m_activeLinkLfo != l)
            continue;

        bool isActiveLink = (m_activeLinkLfo == l);
        QColor col = colors[l];
        if (isActiveLink) {
            // Subtle full outer halo when linking this LFO
            QColor halo = col;
            halo.setAlpha(55);
            p.setPen(QPen(halo, 3.0, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(modRect, startDeg16, fullSpan16);
        }

        if (std::abs(amt) >= 0.005f && (m_lfoEnabled[l] || isActiveLink)) {
            // Start from baseValue angle; positive goes CW (negative Qt angle), negative goes CCW (positive Qt angle)
            float baseAngleDeg = 225.0f - m_baseValue * 270.0f;
            float spanDeg = -amt * 270.0f;
            // Clamp arc visually within track bounds [225 .. -45]
            float endAngleDeg = std::clamp(baseAngleDeg + spanDeg, -45.0f, 225.0f);
            float clampedSpanDeg = endAngleDeg - baseAngleDeg;

            QColor arcCol = col;
            if (!m_lfoEnabled[l] && isActiveLink) {
                arcCol.setAlpha(110);
            }
            p.setPen(QPen(arcCol, isActiveLink ? 4.0 : 2.5, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(modRect, static_cast<int>(baseAngleDeg * 16.0f), static_cast<int>(clampedSpanDeg * 16.0f));
        }
    }

    // Inner knob body
    float innerR = (w - 30.0f) * 0.5f;
    p.setPen(QPen(m_activeLinkLfo >= 0 ? colors[m_activeLinkLfo] : QColor("#52525b"), m_activeLinkLfo >= 0 ? 2.0 : 1.5));
    p.setBrush(QColor("#27272a"));
    p.drawEllipse(QPointF(cx, cy), innerR, innerR);

    // Center bipolar marker if in LFO link mode, or value needle in normal mode
    constexpr float kDegToRad = 3.14159265f / 180.0f;
    if (m_activeLinkLfo >= 0) {
        float amt = m_modAmounts[m_activeLinkLfo];
        float angleDeg = 90.0f - amt * 135.0f; // 0 = top (90 deg), -1 = 225 deg, +1 = -45 deg
        float rad = angleDeg * kDegToRad;
        p.setPen(QPen(colors[m_activeLinkLfo], 2.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx, cy), QPointF(cx + std::cos(rad) * (innerR - 3.0f), cy - std::sin(rad) * (innerR - 3.0f)));
    } else {
        float angleDeg = 225.0f - m_baseValue * 270.0f;
        float rad = angleDeg * kDegToRad;
        p.setPen(QPen(QColor("#f4f4f5"), 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx, cy), QPointF(cx + std::cos(rad) * (innerR - 3.0f), cy - std::sin(rad) * (innerR - 3.0f)));
    }

    // Live modulated indicator dot on track
    if (std::abs(m_liveValue - m_baseValue) > 0.005f) {
        float liveDeg = 225.0f - m_liveValue * 270.0f;
        float rad = liveDeg * kDegToRad;
        float rDot = (w - 22.0f) * 0.5f;
        QPointF dotPos(cx + std::cos(rad) * rDot, cy - std::sin(rad) * rDot);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ffffff"));
        p.drawEllipse(dotPos, 3.0, 3.0);
    }
}

void ModDial::mousePressEvent(QMouseEvent *event)
{
    emit knobInteracted();
    if (event->button() == Qt::RightButton && m_activeLinkLfo >= 0) {
        m_modAmounts[m_activeLinkLfo] = 0.0f;
        emit modAmountChanged(m_activeLinkLfo, 0.0f);
        update();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        if (m_externalDragFlag) *m_externalDragFlag = true;
        m_dragStartY = event->pos().y();
        m_dragStartVal = (m_activeLinkLfo >= 0) ? m_modAmounts[m_activeLinkLfo] : m_baseValue;
    }
}

void ModDial::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging) return;
    int dy = m_dragStartY - event->pos().y();
    float sensitivity = (event->modifiers() & Qt::ShiftModifier) ? 0.002f : 0.008f;

    if (m_activeLinkLfo >= 0) {
        float next = std::clamp(m_dragStartVal + static_cast<float>(dy) * sensitivity * 1.5f, -1.0f, 1.0f);
        if (std::abs(next) < 0.03f) next = 0.0f; // slight center detent
        m_modAmounts[m_activeLinkLfo] = next;
        emit modAmountChanged(m_activeLinkLfo, next);
    } else {
        float next = std::clamp(m_dragStartVal + static_cast<float>(dy) * sensitivity, 0.0f, 1.0f);
        m_baseValue = next;
        emit baseValueChanged(next);
    }
    update();
}

void ModDial::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
    if (m_externalDragFlag) *m_externalDragFlag = false;
}

void ModDial::mouseDoubleClickEvent(QMouseEvent *)
{
    if (m_activeLinkLfo >= 0) {
        m_modAmounts[m_activeLinkLfo] = 0.0f;
        emit modAmountChanged(m_activeLinkLfo, 0.0f);
        update();
    }
}

void ModDial::wheelEvent(QWheelEvent *event)
{
    emit knobInteracted();
    float step = (event->angleDelta().y() > 0 ? 1.0f : -1.0f) * 0.04f;
    if (m_activeLinkLfo >= 0) {
        float next = std::clamp(m_modAmounts[m_activeLinkLfo] + step, -1.0f, 1.0f);
        m_modAmounts[m_activeLinkLfo] = next;
        emit modAmountChanged(m_activeLinkLfo, next);
    } else {
        float next = std::clamp(m_baseValue + step, 0.0f, 1.0f);
        m_baseValue = next;
        emit baseValueChanged(next);
    }
    update();
    event->accept();
}

// ============================================================================
// Lpd8Dock
// ============================================================================

Lpd8Dock::Lpd8Dock(QWidget *parent) : QWidget(parent)
{
    setupUi();
    populateFilterCombo();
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
        "QProgressBar { background-color: #27272a; border: none; border-radius: 2px; }"
        "QProgressBar::chunk { background-color: #06b6d4; border-radius: 2px; }"
    );

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 5, 6, 5);
    root->setSpacing(4);

    // === 1. COMPACT STUDIO HEADER BOX (25px crisp controls, no long-name width bloat) ===
    auto *topStudioBox = new QFrame(this);
    topStudioBox->setObjectName("topStudioBox");
    topStudioBox->setStyleSheet(
        "QFrame#topStudioBox { background-color: #18181d; border: 1px solid #303038; border-radius: 5px; }"
        "QFrame#topStudioBox QLabel { border: none; background: transparent; }"
        "QFrame#topStudioBox QPushButton { padding: 2px 6px; }"
        "QFrame#topStudioBox QComboBox { padding: 2px 6px; }"
    );
    auto *topBoxLayout = new QVBoxLayout(topStudioBox);
    topBoxLayout->setContentsMargins(7, 5, 7, 5);
    topBoxLayout->setSpacing(4);

    // Row 1: Forrás | Audio | ↻ | Morph | Mentés / Betöltés
    auto *topRowA = new QHBoxLayout();
    topRowA->setSpacing(5);

    auto *srcLbl = new QLabel("Forrás:", topStudioBox);
    srcLbl->setStyleSheet("color: #a1a1aa; font-weight: bold;");
    topRowA->addWidget(srcLbl);
    m_targetFilterCombo = new QComboBox(topStudioBox);
    m_targetFilterCombo->setFixedHeight(25);
    m_targetFilterCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_targetFilterCombo->setMinimumContentsLength(14);
    m_targetFilterCombo->setMinimumWidth(135);
    m_targetFilterCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_targetFilterCombo->setToolTip("Melyik forráson lévő 'OBS LPD8 Rhythm FX' szűrőt vezérli a Dock és a kontroller (● = aktív jelenet)");
    connect(m_targetFilterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onTargetFilterChanged);
    topRowA->addWidget(m_targetFilterCombo, 3);

    auto *audLbl = new QLabel("Audio:", topStudioBox);
    audLbl->setStyleSheet("color: #a1a1aa; font-weight: bold;");
    topRowA->addWidget(audLbl);
    m_audioCombo = new QComboBox(topStudioBox);
    m_audioCombo->setFixedHeight(25);
    m_audioCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_audioCombo->setMinimumContentsLength(12);
    m_audioCombo->setMinimumWidth(115);
    m_audioCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_audioCombo->setToolTip("Audio forrás a Beat / Bass / High modulációhoz és az élő BPM követéshez");
    connect(m_audioCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onAudioSourceChanged);
    topRowA->addWidget(m_audioCombo, 2);

    m_refreshBtn = new QPushButton("↻", topStudioBox);
    m_refreshBtn->setFixedSize(26, 25);
    m_refreshBtn->setToolTip("Forrás / Audio / Kamera / MIDI eszközök frissítése");
    connect(m_refreshBtn, &QPushButton::clicked, this, &Lpd8Dock::onRefreshDevicesClicked);
    topRowA->addWidget(m_refreshBtn);

    auto *morphLbl = new QLabel("Morph:", topStudioBox);
    morphLbl->setStyleSheet("color: #a1a1aa; font-weight: bold;");
    topRowA->addWidget(morphLbl);
    m_morphCombo = new QComboBox(topStudioBox);
    m_morphCombo->setFixedSize(96, 25);
    m_morphCombo->setToolTip("Átúszás hossza program- és effektváltáskor (1 kör = 16 step = 4 beat)");
    m_morphCombo->addItem("Azonnali (0)", 0);
    m_morphCombo->addItem("1 kör (16st)", 1);
    m_morphCombo->addItem("2 kör", 2);
    m_morphCombo->addItem("4 kör", 4);
    m_morphCombo->addItem("8 kör", 8);
    m_morphCombo->addItem("16 kör", 16);
    m_morphCombo->setCurrentIndex(1);
    connect(m_morphCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onMorphLengthChanged);
    topRowA->addWidget(m_morphCombo);

    m_saveBtn = new QPushButton("MENTÉS", topStudioBox);
    m_saveBtn->setFixedSize(56, 25);
    m_saveBtn->setToolTip("Mind a 8 program + modulációk mentése JSON fájlba");
    connect(m_saveBtn, &QPushButton::clicked, this, &Lpd8Dock::onSavePresetClicked);
    topRowA->addWidget(m_saveBtn);

    m_loadBtn = new QPushButton("BETÖLTÉS", topStudioBox);
    m_loadBtn->setFixedSize(64, 25);
    m_loadBtn->setToolTip("8 programos JSON preset visszatöltése");
    connect(m_loadBtn, &QPushButton::clicked, this, &Lpd8Dock::onLoadPresetClicked);
    topRowA->addWidget(m_loadBtn);

    topBoxLayout->addLayout(topRowA);

    // Row 2: Beat Meter | BPM | TAP | FOLLOW | Range | ⚙ MIDI | MIDI LEARN | Live MIDI Status
    auto *topRowB = new QHBoxLayout();
    topRowB->setSpacing(5);

    m_audioMeter = new QProgressBar(topStudioBox);
    m_audioMeter->setRange(0, 100);
    m_audioMeter->setTextVisible(false);
    m_audioMeter->setFixedSize(40, 10);
    topRowB->addWidget(m_audioMeter);

    m_bpmLabel = new QLabel("120.0 BPM (INT)", topStudioBox);
    m_bpmLabel->setFixedSize(134, 25);
    m_bpmLabel->setStyleSheet("font-weight: bold; color: #facc15; padding: 0 2px;");
    topRowB->addWidget(m_bpmLabel);

    m_tapBtn = new QPushButton("TAP", topStudioBox);
    m_tapBtn->setFixedSize(38, 25);
    m_tapBtn->setToolTip("Manuális tempó megadás (nagy műfajváltásnál pl. 125 → 180 BPM-re azonnal átállítja a Follow-t is)");
    connect(m_tapBtn, &QPushButton::clicked, this, &Lpd8Dock::onTapTempoClicked);
    topRowB->addWidget(m_tapBtn);

    m_followBtn = new QPushButton("FOLLOW", topStudioBox);
    m_followBtn->setCheckable(true);
    m_followBtn->setFixedSize(58, 25);
    m_followBtn->setStyleSheet("QPushButton:checked { background-color: #0891b2; border-color: #22d3ee; color: #ffffff; }");
    m_followBtn->setToolTip("Élő Audio BPM követő (BTrack + Tempo Histogram): automatikusan leköveti a választott Audio forrás tempóját");
    connect(m_followBtn, &QPushButton::toggled, this, &Lpd8Dock::onAudioFollowToggled);
    topRowB->addWidget(m_followBtn);

    m_bpmRangeCombo = new QComboBox(topStudioBox);
    m_bpmRangeCombo->setFixedSize(112, 25);
    m_bpmRangeCombo->setToolTip("Audio Follow BPM tartomány (véd a dupla/fele tempó tévesztéstől; nagy ugrásnál nyomj TAP-ot)");
    m_bpmRangeCombo->addItem("70–160 (House)", 0);
    m_bpmRangeCombo->addItem("115–195 (DnB)", 1);
    m_bpmRangeCombo->addItem("65–195 (Széles)", 2);
    connect(m_bpmRangeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onBpmRangeChanged);
    topRowB->addWidget(m_bpmRangeCombo);

    m_midiSettingsBtn = new QPushButton("⚙ MIDI", topStudioBox);
    m_midiSettingsBtn->setFixedSize(64, 25);
    m_midiSettingsBtn->setToolTip("MIDI Beállítások & Kontroller Kiosztás (In/Out/Clock portok, CC/Pad Learn tábla, Profil mentés/betöltés)");
    connect(m_midiSettingsBtn, &QPushButton::clicked, this, &Lpd8Dock::onMidiSettingsClicked);
    topRowB->addWidget(m_midiSettingsBtn);

    m_learnBtn = new QPushButton("MIDI LEARN", topStudioBox);
    m_learnBtn->setCheckable(true);
    m_learnBtn->setFixedSize(80, 25);
    m_learnBtn->setStyleSheet("QPushButton:checked { background-color: #eab308; color: #000000; border-color: #fde047; }");
    connect(m_learnBtn, &QPushButton::toggled, this, &Lpd8Dock::onMidiLearnToggled);
    topRowB->addWidget(m_learnBtn);

    m_lastMidiLabel = new QLabel("MIDI: --", topStudioBox);
    m_lastMidiLabel->setFixedHeight(25);
    m_lastMidiLabel->setMinimumWidth(100);
    m_lastMidiLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_lastMidiLabel->setStyleSheet("background-color: #111114; border: 1px solid #27272a; border-radius: 3px; color: #a1a1aa; font-size: 10px; padding: 0 6px;");
    topRowB->addWidget(m_lastMidiLabel, 1);

    topBoxLayout->addLayout(topRowB);

    // Row 3: Kamera | CAM | Keverés | Mix Slider | FX Routing
    auto *camBar = new QHBoxLayout();
    camBar->setSpacing(5);

    auto *camLbl = new QLabel("Kamera:", topStudioBox);
    camLbl->setStyleSheet("color: #a1a1aa; font-weight: bold;");
    camBar->addWidget(camLbl);
    m_camCombo = new QComboBox(topStudioBox);
    m_camCombo->setFixedHeight(25);
    m_camCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_camCombo->setMinimumContentsLength(14);
    m_camCombo->setMinimumWidth(135);
    m_camCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_camCombo->setToolTip("OBS videóforrás / kamera kiválasztása a keveréshez");
    connect(m_camCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onCameraSourceChanged);
    camBar->addWidget(m_camCombo, 2);

    m_camEnableBtn = new QPushButton("CAM KI", topStudioBox);
    m_camEnableBtn->setCheckable(true);
    m_camEnableBtn->setFixedSize(66, 25);
    m_camEnableBtn->setStyleSheet("QPushButton:checked { background-color: #16a34a; border-color: #4ade80; color: #ffffff; }");
    m_camEnableBtn->setToolTip("Kamera / másodlagos kép keverésének be- és kikapcsolása");
    connect(m_camEnableBtn, &QPushButton::toggled, this, &Lpd8Dock::onCameraEnabledToggled);
    camBar->addWidget(m_camEnableBtn);

    auto *blendLbl = new QLabel("Keverés:", topStudioBox);
    blendLbl->setStyleSheet("color: #a1a1aa; font-weight: bold;");
    camBar->addWidget(blendLbl);
    m_camBlendCombo = new QComboBox(topStudioBox);
    m_camBlendCombo->setFixedSize(134, 25);
    m_camBlendCombo->addItem("Normál", 0);
    m_camBlendCombo->addItem("Szendvics (Add)", 1);
    m_camBlendCombo->addItem("Screen (Szitázás)", 2);
    m_camBlendCombo->addItem("Szendvics (Multiply)", 3);
    m_camBlendCombo->addItem("Negatív Különbség", 4);
    m_camBlendCombo->addItem("Pozitív Kivonás", 5);
    m_camBlendCombo->addItem("Inverz Kivonás", 6);
    m_camBlendCombo->addItem("Exclusion", 7);
    m_camBlendCombo->addItem("Overlay", 8);
    m_camBlendCombo->addItem("Világosabb (Max)", 9);
    m_camBlendCombo->addItem("Sötétebb (Min)", 10);
    connect(m_camBlendCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Lpd8Dock::onCameraBlendChanged);
    camBar->addWidget(m_camBlendCombo);

    m_camMixSlider = new QSlider(Qt::Horizontal, topStudioBox);
    m_camMixSlider->setRange(0, 100);
    m_camMixSlider->setValue(50);
    m_camMixSlider->setMinimumWidth(70);
    m_camMixSlider->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_camMixSlider->setToolTip("Kamera keverési arány (0%..100%)");
    connect(m_camMixSlider, &QSlider::valueChanged, this, &Lpd8Dock::onCameraMixChanged);
    camBar->addWidget(m_camMixSlider, 1);

    m_camMixLabel = new QLabel("50%", topStudioBox);
    m_camMixLabel->setFixedSize(32, 25);
    m_camMixLabel->setStyleSheet("color: #38bdf8; font-weight: bold;");
    camBar->addWidget(m_camMixLabel);

    m_camPreFxBtn = new QPushButton("FX: Csak Forrás", topStudioBox);
    m_camPreFxBtn->setCheckable(true);
    m_camPreFxBtn->setFixedSize(114, 25);
    m_camPreFxBtn->setStyleSheet("QPushButton:checked { background-color: #d97706; border-color: #fbbf24; color: #000000; }");
    m_camPreFxBtn->setToolTip("KI: az effektek csak a fő forrásra hatnak (kamera tiszta marad).\nBE: az effektek a kameraképre is hatnak a forrással együtt.");
    connect(m_camPreFxBtn, &QPushButton::toggled, this, &Lpd8Dock::onCameraPreFxToggled);
    camBar->addWidget(m_camPreFxBtn);

    topBoxLayout->addLayout(camBar);
    root->addWidget(topStudioBox);

    // === 2. FOCUS BANNER ===
    auto *bannerBar = new QHBoxLayout();
    auto *logo = new QLabel("AKAI LPD8 mk2 — RHYTHM FX", this);
    logo->setStyleSheet("font-size: 13px; font-weight: bold; color: #f4f4f5;");
    m_focusBanner = new QLabel("PROG 1  |  K1–K8 FÓKUSZ: FX 1", this);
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

    // === 3. HARDWARE CHASSIS: [LEFT PROGS] [CENTER 2x4 PADS] [RIGHT 2x4 MOD DIALS] ===
    auto *chassis = new QFrame(this);
    chassis->setStyleSheet("QFrame { background-color: #1c1c21; border: 1px solid #3f3f46; border-radius: 6px; }");
    auto *hwLayout = new QHBoxLayout(chassis);
    hwLayout->setContentsMargins(8, 8, 8, 8);
    hwLayout->setSpacing(10);

    // --- Left: PROG 1..8 (2x4) + OVERVIEW + AUTO CH + PAD SYNC ---
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(5);
    auto *progTitle = new QLabel("PROGRAMS (1–8)", this);
    progTitle->setStyleSheet("border: none; color: #a1a1aa; font-size: 10px; font-weight: bold;");
    progTitle->setAlignment(Qt::AlignCenter);
    leftCol->addWidget(progTitle);

    auto *progGrid = new QGridLayout();
    progGrid->setSpacing(4);
    for (int p = 0; p < 8; ++p) {
        m_progBtns[p] = new QPushButton(QString("P%1").arg(p + 1), this);
        m_progBtns[p]->setCheckable(true);
        m_progBtns[p]->setFixedSize(36, 24);
        m_progBtns[p]->setToolTip(QString("Program %1 (MIDI Ch%2 vagy PROG CHNG + PAD %1)").arg(p + 1).arg(p + 2));
        m_progBtns[p]->setStyleSheet(
            "QPushButton { background-color: #27272a; border: 1px solid #3f3f46; font-size: 10px; }"
            "QPushButton:checked { background-color: #ea580c; border-color: #fb923c; color: #ffffff; }"
        );
        connect(m_progBtns[p], &QPushButton::clicked, this, [this, p]() { onProgramClicked(p); });
        progGrid->addWidget(m_progBtns[p], p % 4, p / 4);
    }
    leftCol->addLayout(progGrid);

    m_overviewBtn = new QPushButton("OVERVIEW", this);
    m_overviewBtn->setFixedSize(76, 24);
    m_overviewBtn->setToolTip("K1-4 = LFO 1-4 Depth | K5-8 = FX 1-4 P1");
    connect(m_overviewBtn, &QPushButton::clicked, this, &Lpd8Dock::onOverviewClicked);
    leftCol->addWidget(m_overviewBtn);

    m_autoChBtn = new QPushButton("CH 2-9 AUTO", this);
    m_autoChBtn->setCheckable(true);
    m_autoChBtn->setFixedSize(76, 22);
    m_autoChBtn->setToolTip("Be: Ch2..Ch9 = PROG 1..8 (Global Ch1 a potmétereké)");
    m_autoChBtn->setStyleSheet(
        "QPushButton { font-size: 9px; background-color: #27272a; }"
        "QPushButton:checked { background-color: #0284c7; border-color: #38bdf8; }"
    );
    connect(m_autoChBtn, &QPushButton::toggled, this, &Lpd8Dock::onAutoChannelToggled);
    leftCol->addWidget(m_autoChBtn);

    m_padSyncBtn = new QPushButton("PAD: LED SYNC", this);
    m_padSyncBtn->setCheckable(true);
    m_padSyncBtn->setFixedSize(76, 22);
    m_padSyncBtn->setToolTip("Ki (Momentary — ajánlott): Rövid nyomás = Ki/Be (+ RGB LED visszajelzés), Hosszú (~0.45s) = K1–K8 Fókusz.\n"
                             "Be (Toggle): Ha az Akai LPD8 Toggle módban van (Note On = BE, Note Off = KI).");
    m_padSyncBtn->setStyleSheet(
        "QPushButton { font-size: 9px; background-color: #27272a; }"
        "QPushButton:checked { background-color: #16a34a; border-color: #4ade80; color: #ffffff; }"
    );
    connect(m_padSyncBtn, &QPushButton::toggled, this, &Lpd8Dock::onPadSyncToggled);
    leftCol->addWidget(m_padSyncBtn);

    auto *progHint = new QLabel("HW: P1–P8\n(Ch2–9 / PC)", this);
    progHint->setAlignment(Qt::AlignCenter);
    progHint->setStyleSheet("border: none; color: #71717a; font-size: 9px;");
    progHint->setToolTip("Momentary mód: rövid nyomás = Ki/Be (+ RGB LED), hosszú nyomás = K1–K8 Fókusz.\n"
                         "Program 1–4 váltás: Ch2–Ch5 (PROGRAM+PAD) vagy PROG CHNG + PAD 1–4.");
    leftCol->addWidget(progHint);
    leftCol->addStretch();
    hwLayout->addLayout(leftCol);

    // --- Center: 2x4 Pads ---
    auto *padGrid = new QGridLayout();
    padGrid->setSpacing(6);
    const auto &allEffects = filter::EffectRegistry::allEffects();

    for (int col = 0; col < 4; ++col) {
        // Top row: PAD 5..8 (LFO 1..4) with colored meter + LINK button
        int topIdx = 4 + col;
        auto *topCell = new QVBoxLayout();
        topCell->setSpacing(3);

        m_lfoMeters[col] = new QProgressBar(this);
        m_lfoMeters[col]->setRange(0, 100);
        m_lfoMeters[col]->setTextVisible(false);
        m_lfoMeters[col]->setFixedHeight(5);
        m_lfoMeters[col]->setStyleSheet(QString("QProgressBar { background-color: #27272a; border: none; } "
                                                "QProgressBar::chunk { background-color: %1; }").arg(kLfoHex[col]));
        topCell->addWidget(m_lfoMeters[col]);

        m_pads[topIdx] = new QPushButton(QString("PAD %1\nLFO %2").arg(topIdx + 1).arg(col + 1), this);
        m_pads[topIdx]->setFixedSize(104, 48);
        m_pads[topIdx]->setToolTip("Rövid kattintás: LFO Ki/Be | Hosszan nyomva: 8 potméter LFO módba");
        connect(m_pads[topIdx], &QPushButton::pressed, this, [this, topIdx]() { onPadPressed(topIdx); });
        connect(m_pads[topIdx], &QPushButton::released, this, [this, topIdx]() { onPadReleased(topIdx); });
        topCell->addWidget(m_pads[topIdx]);

        // Edit + Colored Link button row under LFO pad
        auto *lfoBtnRow = new QHBoxLayout();
        lfoBtnRow->setSpacing(3);
        m_editBtns[topIdx] = new QPushButton("EDIT", this);
        m_editBtns[topIdx]->setFixedHeight(21);
        m_editBtns[topIdx]->setStyleSheet("font-size: 9px; padding: 1px;");
        connect(m_editBtns[topIdx], &QPushButton::clicked, this, [this, topIdx]() { onFocusButtonClicked(topIdx); });

        m_linkBtns[col] = new QPushButton("⊕ LINK", this);
        m_linkBtns[col]->setCheckable(true);
        m_linkBtns[col]->setFixedHeight(21);
        m_linkBtns[col]->setToolTip("Kapcsold be, majd húzd fel/le az Effekt potmétereit (-100%..+100%) az LFO ráhelyezéséhez!");
        m_linkBtns[col]->setStyleSheet(
            QString("QPushButton { font-size: 9px; padding: 1px; color: %1; border-color: %1; }"
                    "QPushButton:checked { background-color: %1; color: #000000; }").arg(kLfoHex[col])
        );
        connect(m_linkBtns[col], &QPushButton::toggled, this, [this, col](bool chk) { onLfoLinkToggled(col, chk); });

        lfoBtnRow->addWidget(m_editBtns[topIdx], 1);
        lfoBtnRow->addWidget(m_linkBtns[col], 1);
        topCell->addLayout(lfoBtnRow);
        padGrid->addLayout(topCell, 0, col);

        // Bottom row: PAD 1..4 (FX 1..4) + Effect Combo + EDIT
        int botIdx = col;
        auto *botCell = new QVBoxLayout();
        botCell->setSpacing(3);

        m_pads[botIdx] = new QPushButton(QString("PAD %1\nFX %2").arg(botIdx + 1).arg(col + 1), this);
        m_pads[botIdx]->setFixedSize(104, 48);
        m_pads[botIdx]->setToolTip("Rövid kattintás: Effekt Ki/Be | Hosszan nyomva: 8 potméter Effekt módba");
        connect(m_pads[botIdx], &QPushButton::pressed, this, [this, botIdx]() { onPadPressed(botIdx); });
        connect(m_pads[botIdx], &QPushButton::released, this, [this, botIdx]() { onPadReleased(botIdx); });
        botCell->addWidget(m_pads[botIdx]);

        m_effectCombos[col] = new QComboBox(this);
        m_effectCombos[col]->setFixedWidth(104);
        m_effectCombos[col]->setStyleSheet("font-size: 10px;");
        for (const auto &eff : allEffects) {
            m_effectCombos[col]->addItem(QString::fromUtf8(eff.displayName), eff.id);
        }
        connect(m_effectCombos[col], QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, col](int idx) { onSlotEffectChanged(col, idx); });
        botCell->addWidget(m_effectCombos[col]);

        m_editBtns[botIdx] = new QPushButton(QString("EDIT FX %1").arg(col + 1), this);
        m_editBtns[botIdx]->setFixedHeight(21);
        m_editBtns[botIdx]->setStyleSheet("font-size: 9px; padding: 1px;");
        connect(m_editBtns[botIdx], &QPushButton::clicked, this, [this, botIdx]() { onFocusButtonClicked(botIdx); });
        botCell->addWidget(m_editBtns[botIdx]);

        padGrid->addLayout(botCell, 1, col);
    }

    auto *centerCol = new QVBoxLayout();
    centerCol->setSpacing(6);
    centerCol->addLayout(padGrid);

    // 3 Global Horizontal Audio Sliders right below EDIT FX buttons
    auto *audioBar = new QHBoxLayout();
    audioBar->setSpacing(10);
    static const char *audioNames[3] = {"BEAT", "BASS", "HIGH"};
    static const char *audioColors[3] = {"#f97316", "#06b6d4", "#a855f7"};
    for (int i = 0; i < 3; ++i) {
        auto *itemBox = new QHBoxLayout();
        itemBox->setSpacing(4);
        m_audioSliderLabels[i] = new QLabel(QString("%1 0%").arg(audioNames[i]), this);
        m_audioSliderLabels[i]->setFixedWidth(64);
        m_audioSliderLabels[i]->setStyleSheet(QString("border: none; font-size: 10px; font-weight: bold; color: %1;").arg(audioColors[i]));

        m_audioSliders[i] = new QSlider(Qt::Horizontal, this);
        m_audioSliders[i]->setRange(-100, 100);
        m_audioSliders[i]->setValue(0);
        m_audioSliders[i]->setSingleStep(5);
        m_audioSliders[i]->setFixedWidth(72);
        m_audioSliders[i]->setToolTip(QString("Globális %1 zenei ritmus moduláció (-100%..+100%)").arg(audioNames[i]));
        connect(m_audioSliders[i], &QSlider::valueChanged, this, &Lpd8Dock::onGlobalAudioChanged);

        auto *rstBtn = new QPushButton("0", this);
        rstBtn->setFixedSize(16, 16);
        rstBtn->setStyleSheet("font-size: 9px; padding: 0; border-radius: 3px;");
        rstBtn->setToolTip("Visszaállítás 0%-ra");
        connect(rstBtn, &QPushButton::clicked, this, [this, i]() { m_audioSliders[i]->setValue(0); });

        itemBox->addWidget(m_audioSliderLabels[i]);
        itemBox->addWidget(m_audioSliders[i]);
        itemBox->addWidget(rstBtn);
        audioBar->addLayout(itemBox);
    }
    centerCol->addLayout(audioBar);
    hwLayout->addLayout(centerCol);

    // --- Right: 2x4 Custom ModDials K1..K8 ---
    auto *knobGrid = new QGridLayout();
    knobGrid->setSpacing(6);
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 4; ++col) {
            int kIdx = row * 4 + col;
            auto *cell = new QVBoxLayout();
            cell->setSpacing(1);
            cell->setAlignment(Qt::AlignCenter);

            m_knobs[kIdx] = new ModDial(this);
            connect(m_knobs[kIdx], &ModDial::baseValueChanged, this, [this, kIdx](float v) { onKnobBaseChanged(kIdx, v); });
            connect(m_knobs[kIdx], &ModDial::modAmountChanged, this, [this, kIdx](int l, float a) { onKnobModChanged(kIdx, l, a); });
            connect(m_knobs[kIdx], &ModDial::knobInteracted, this, [this, kIdx]() { onKnobInteracted(kIdx); });

            m_knobLabels[kIdx] = new QLabel(QString("K%1").arg(kIdx + 1), this);
            m_knobLabels[kIdx]->setAlignment(Qt::AlignCenter);
            m_knobLabels[kIdx]->setFixedWidth(72);
            m_knobLabels[kIdx]->setStyleSheet("border: none; font-size: 10px; font-weight: bold; color: #d4d4d8;");

            m_knobValues[kIdx] = new QLabel("0%", this);
            m_knobValues[kIdx]->setAlignment(Qt::AlignCenter);
            m_knobValues[kIdx]->setFixedWidth(72);
            m_knobValues[kIdx]->setStyleSheet("border: none; font-size: 10px; color: #38bdf8;");

            cell->addWidget(m_knobs[kIdx], 0, Qt::AlignCenter);
            cell->addWidget(m_knobLabels[kIdx]);
            cell->addWidget(m_knobValues[kIdx]);
            knobGrid->addLayout(cell, row, col);
        }
    }
    hwLayout->addLayout(knobGrid);

    topStudioBox->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    chassis->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    root->addWidget(chassis);
}

void Lpd8Dock::populateFilterCombo()
{
    if (!m_targetFilterCombo)
        return;

    m_updatingFromEngine = true;
    m_targetFilterCombo->clear();

    auto instances = filter::listFilterInstances();
    auto *activeCtx = filter::getActiveFilterContext();

    if (instances.empty()) {
        m_targetFilterCombo->addItem("-- Nincs szűrő --", QVariant::fromValue(static_cast<quintptr>(0)));
    } else {
        int selIdx = -1;
        for (size_t i = 0; i < instances.size(); ++i) {
            const auto &inst = instances[i];
            QString txt = QString("%1 %2")
                              .arg(inst.parentActive ? "●" : "○")
                              .arg(QString::fromUtf8(inst.label.c_str()));
            m_targetFilterCombo->addItem(txt, QVariant::fromValue(reinterpret_cast<quintptr>(inst.ctx)));
            if (inst.ctx == activeCtx) {
                selIdx = static_cast<int>(i);
            }
        }
        if (selIdx >= 0) {
            m_targetFilterCombo->setCurrentIndex(selIdx);
        }
    }
    m_updatingFromEngine = false;
}

void Lpd8Dock::populateDeviceCombos()
{
    m_updatingFromEngine = true;

    auto *ctx = filter::getActiveFilterContext();
    QString curAudio = ctx ? QString::fromUtf8(ctx->audioSourceName.c_str()) : "";

    m_audioCombo->clear();
    m_audioCombo->addItem("-- Kikapcsolva --", "");
    obs_enum_sources(enumAudioSourcesCb, m_audioCombo);
    int aIdx = m_audioCombo->findData(curAudio);
    if (aIdx >= 0) m_audioCombo->setCurrentIndex(aIdx);

    QString curCam;
    if (ctx) {
        std::lock_guard<std::mutex> lock(ctx->camMutex);
        curCam = QString::fromUtf8(ctx->camSourceName.c_str());
    }
    m_camCombo->clear();
    m_camCombo->addItem("-- Nincs kamera --", "");

    CamEnumContext cEnum;
    cEnum.selfFilter = ctx ? ctx->source : nullptr;
    cEnum.selfParent = (ctx && ctx->source) ? obs_filter_get_parent(ctx->source) : nullptr;
    obs_enum_sources(enumObsCamerasCb, &cEnum);
    for (const QString &obsCam : cEnum.obsCamNames) {
        m_camCombo->addItem(QString("[OBS CAM] %1").arg(obsCam), obsCam);
    }

    auto hwCams = filter::enumerateHardwareCameras();
    QString firstSpec = cEnum.obsCamNames.isEmpty() ? QString() : cEnum.obsCamNames.first();
    for (const auto &hw : hwCams) {
        QString devIdQ = QString::fromUtf8(hw.deviceId.c_str());
        if (cEnum.obsCamDevIds.contains(devIdQ)) {
            continue; // Already listed via its OBS dshow_input source
        }
        QString spec = QString("dshow:%1").arg(devIdQ);
        m_camCombo->addItem(QString("[CAM] %1").arg(QString::fromUtf8(hw.friendlyName.c_str())), spec);
        if (firstSpec.isEmpty()) {
            firstSpec = spec;
        }
    }

    if (curCam.isEmpty() && !firstSpec.isEmpty() && ctx) {
        curCam = firstSpec;
        QByteArray utf8 = curCam.toUtf8();
        filter::setFilterCameraSource(ctx, utf8.constData());
    }
    for (const QString &otherName : cEnum.otherVideoNames) {
        m_camCombo->addItem(otherName, otherName);
    }
    int camIdx = m_camCombo->findData(curCam);
    if (camIdx >= 0) m_camCombo->setCurrentIndex(camIdx);

    m_updatingFromEngine = false;

    if (m_midiDialog && m_midiDialog->isVisible()) {
        m_midiDialog->refreshFromContext();
    }
}

void Lpd8Dock::onRefreshDevicesClicked()
{
    populateFilterCombo();
    populateDeviceCombos();
}

void Lpd8Dock::onTargetFilterChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0)
        return;

    quintptr ptrVal = m_targetFilterCombo->itemData(comboIndex).value<quintptr>();
    if (ptrVal == 0)
        return;

    auto instances = filter::listFilterInstances();
    for (const auto &inst : instances) {
        if (reinterpret_cast<quintptr>(inst.ctx) == ptrVal) {
            filter::setActiveFilterContext(inst.ctx, true);
            m_lastFilterCtx = inst.ctx;
            m_autoConnectTried = false;
            populateDeviceCombos();
            updatePadAndKnobVisuals();
            break;
        }
    }
}

void Lpd8Dock::onMidiSettingsClicked()
{
    if (!m_midiDialog) {
        m_midiDialog = new MidiSettingsDialog(this);
        connect(m_midiDialog, &MidiSettingsDialog::mappingChanged, this, [this]() {
            populateDeviceCombos();
            updatePadAndKnobVisuals();
        });
    }
    m_midiDialog->refreshFromContext();
    m_midiDialog->show();
    m_midiDialog->raise();
    m_midiDialog->activateWindow();
}

void Lpd8Dock::onAudioFollowToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterAudioFollow(ctx, checked);
    }
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onBpmRangeChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    int rangeMode = m_bpmRangeCombo->itemData(comboIndex).toInt();
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterAudioFollowRange(ctx, rangeMode);
    }
}

void Lpd8Dock::onAudioSourceChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        QByteArray utf8 = m_audioCombo->itemData(comboIndex).toString().toUtf8();
        filter::setFilterAudioSource(ctx, utf8.constData());
    }
}

void Lpd8Dock::onCameraSourceChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        QByteArray utf8 = m_camCombo->itemData(comboIndex).toString().toUtf8();
        filter::setFilterCameraSource(ctx, utf8.constData());
    }
}

void Lpd8Dock::onCameraEnabledToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterCameraEnabled(ctx, checked);
        m_camEnableBtn->setText(checked ? "● CAM BE" : "CAM KI");
    }
}

void Lpd8Dock::onCameraBlendChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterCameraBlendMode(ctx, m_camBlendCombo->itemData(comboIndex).toInt());
    }
}

void Lpd8Dock::onCameraMixChanged(int value)
{
    if (m_updatingFromEngine) return;
    m_camMixLabel->setText(QString("%1%").arg(value));
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterCameraMix(ctx, static_cast<float>(value) / 100.0f);
    }
}

void Lpd8Dock::onCameraPreFxToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    m_camPreFxBtn->setText(checked ? "FX: Kamera is!" : "FX: Csak Forrás");
    if (auto *ctx = filter::getActiveFilterContext()) {
        filter::setFilterCameraPreFx(ctx, checked);
    }
}

void Lpd8Dock::onTapTempoClicked()
{
    if (auto *ctx = filter::getActiveFilterContext()) ctx->midiEngine.tapTempo();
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
        m_lastMidiLabel->setText("LEARN: Kattints Padra/K-ra!");
    } else {
        m_lastMidiLabel->setText("MIDI: --");
    }
}

void Lpd8Dock::onProgramClicked(int progIndex)
{
    if (m_learnMode) {
        m_learnTargetType = 3;
        m_learnTargetIndex = progIndex;
        m_lastMidiLabel->setText(QString("LEARN: PROG CHNG / PAD -> PROG %1").arg(progIndex + 1));
        updatePadAndKnobVisuals();
        return;
    }
    if (auto *ctx = filter::getActiveFilterContext()) {
        ctx->lpd8.setActiveProgram(progIndex);
        updatePadAndKnobVisuals();
    } else {
        updatePadAndKnobVisuals();
    }
}

void Lpd8Dock::onOverviewClicked()
{
    for (auto *btn : m_linkBtns) btn->setChecked(false);
    m_activeLinkLfo = -1;
    if (auto *ctx = filter::getActiveFilterContext()) {
        ctx->lpd8.setFocusTarget(midi::FocusTarget::Overview);
        updatePadAndKnobVisuals();
    }
}

void Lpd8Dock::onLfoLinkToggled(int lfoIndex, bool checked)
{
    if (m_updatingFromEngine) return;
    if (checked) {
        m_updatingFromEngine = true;
        for (int i = 0; i < 4; ++i) {
            if (i != lfoIndex) m_linkBtns[i]->setChecked(false);
        }
        m_updatingFromEngine = false;
        m_activeLinkLfo = lfoIndex;

        // If currently focused on Overview or an LFO, switch focus to Slot 1 so FX knobs are immediately visible
        if (auto *ctx = filter::getActiveFilterContext()) {
            int t = static_cast<int>(ctx->lpd8.getFocusTarget());
            if (t < 1 || t > 4) {
                ctx->lpd8.setFocusTarget(midi::FocusTarget::Slot1);
            }
        }
    } else {
        if (m_activeLinkLfo == lfoIndex) {
            m_activeLinkLfo = -1;
        }
    }
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onAutoChannelToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    if (auto *ctx = filter::getActiveFilterContext()) ctx->lpd8.setAutoChannelSwitch(checked);
}

void Lpd8Dock::onPadSyncToggled(bool checked)
{
    if (m_updatingFromEngine) return;
    if (auto *ctx = filter::getActiveFilterContext()) ctx->lpd8.setPadSyncMode(checked);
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
        m_lastMidiLabel->setText(QString("LEARN: Nyomd meg PAD %1-et!").arg(padIndex + 1));
        return;
    }
    m_heldUiPad = padIndex;
    m_uiLongFired = false;
    m_holdTimer->start(550);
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
        if (auto *ctx = filter::getActiveFilterContext()) {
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

    // If clicking EDIT on an LFO, exit LFO Link placement mode
    if (padIndex >= 4 && m_activeLinkLfo >= 0) {
        m_updatingFromEngine = true;
        for (auto *b : m_linkBtns) b->setChecked(false);
        m_updatingFromEngine = false;
        m_activeLinkLfo = -1;
    }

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
    for (int p = 0; p < 8; ++p) {
        if (p == 4) continue; // preserve Wet/Dry Mix
        prog.slotParams[slotIndex][p].store(desc.defaultParams[p], std::memory_order_release);
    }
    updatePadAndKnobVisuals();
}

void Lpd8Dock::onKnobInteracted(int knobIndex)
{
    if (m_learnMode) {
        m_learnTargetType = 2;
        m_learnTargetIndex = knobIndex;
        m_lastMidiLabel->setText(QString("LEARN: Tekerd K%1-et!").arg(knobIndex + 1));
    }
}

void Lpd8Dock::onKnobBaseChanged(int knobIndex, float newVal)
{
    if (m_updatingFromEngine || m_learnMode) return;
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;
    ctx->lpd8.setFocusedKnobValue(knobIndex, newVal);
    m_knobValues[knobIndex]->setText(formatKnobDisplay(knobIndex, newVal));
}

void Lpd8Dock::onKnobModChanged(int knobIndex, int lfoIndex, float newAmount)
{
    if (m_updatingFromEngine || m_learnMode) return;
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    int t = static_cast<int>(ctx->lpd8.getFocusTarget());
    int slot = -1;
    int param = knobIndex;

    if (t >= 1 && t <= 4) {
        slot = t - 1;
    } else if (t == 0 && knobIndex >= 4) {
        slot = knobIndex - 4;
        param = 0;
    }

    if (slot >= 0) {
        int progIdx = ctx->lpd8.getActiveProgram();
        ctx->lpd8.program(progIdx).modMatrix[lfoIndex][slot][param].store(newAmount, std::memory_order_release);
        m_knobValues[knobIndex]->setText(QString("LFO%1 %2%3%").arg(lfoIndex + 1).arg(newAmount > 0 ? "+" : "").arg(qRound(newAmount * 100.0f)));
    }
}

QString Lpd8Dock::formatKnobDisplay(int knobIdx, float normVal) const
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return QString("%1%").arg(qRound(normVal * 100.0f));

    auto target = ctx->lpd8.getFocusTarget();
    int t = static_cast<int>(target);

    if (m_activeLinkLfo >= 0 && ((t >= 1 && t <= 4) || (t == 0 && knobIdx >= 4))) {
        int slot = (t >= 1 && t <= 4) ? (t - 1) : (knobIdx - 4);
        int param = (t >= 1 && t <= 4) ? knobIdx : 0;
        int progIdx = ctx->lpd8.getActiveProgram();
        float amt = ctx->lpd8.program(progIdx).modMatrix[m_activeLinkLfo][slot][param].load(std::memory_order_acquire);
        return QString("LFO%1 %2%3%").arg(m_activeLinkLfo + 1).arg(amt > 0 ? "+" : "").arg(qRound(amt * 100.0f));
    }

    if (t >= 1 && t <= 4) {
        int s = t - 1;
        int progIdx = ctx->lpd8.getActiveProgram();
        const auto &desc = filter::EffectRegistry::getEffect(
            ctx->lpd8.program(progIdx).slotEffectId[s].load(std::memory_order_acquire));
        QString pName = QString::fromUtf8(desc.paramNames[knobIdx]);
        if (pName == "Hue" || pName == "Szög") {
            return QString("%1°").arg(qRound(normVal * 360.0f));
        }
        if (pName == "RGB Forgatás") {
            return QString("%1°").arg(qRound((normVal - 0.5f) * 36.0f));
        }
        if (pName == "Csavarás") {
            return QString("%1°").arg(qRound((normVal - 0.5f) * 1440.0f));
        }
        if (desc.id == 8 && pName == "Tükörmód") {
            static const char *kMirrorModes[6] = {"Bal>Jobb", "Jobb>Bal", "Fel>Le", "Le>Fel", "Quad 4x", "Gyémánt"};
            int modeIdx = static_cast<int>(normVal * 5.999f);
            if (modeIdx < 0) modeIdx = 0;
            else if (modeIdx > 5) modeIdx = 5;
            return QString::fromUtf8(kMirrorModes[modeIdx]);
        }
        if (desc.id == 8 && pName == "Forgatás") {
            return QString("%1°").arg(qRound((normVal - 0.5f) * 360.0f));
        }
        if (desc.id == 8 && pName == "Csempe") {
            return QString("%1x").arg(1.0 + static_cast<double>(normVal) * 3.0, 0, 'f', 1);
        }
        if (desc.id == 9 && pName == "Zoom") {
            return QString("%1x").arg(1.0 + static_cast<double>(normVal) * 1.8, 0, 'f', 2);
        }
        if (desc.id == 9 && pName == "Forgatás") {
            return QString("%1°").arg(qRound((normVal - 0.5f) * 90.0f));
        }
        if (desc.id == 11 && pName == "Forgatás") {
            return QString("%1°").arg(qRound((normVal - 0.5f) * 360.0f));
        }
        if (desc.id == 11 && pName == "Alagút Forma") {
            static const char *kTunnelModes[4] = {"Droste", "3D Kör", "3D Négyzet", "3D Prizma"};
            int modeIdx = static_cast<int>(normVal * 3.999f);
            if (modeIdx < 0) modeIdx = 0;
            else if (modeIdx > 3) modeIdx = 3;
            return QString::fromUtf8(kTunnelModes[modeIdx]);
        }
        if (desc.id == 11 && pName == "Auto Repülés") {
            int pct = qRound((normVal - 0.5f) * 200.0f);
            return (std::abs(normVal - 0.5f) <= 0.025f) ? QString("0% (Áll)") : QString("%1%2%").arg(pct > 0 ? "+" : "").arg(pct);
        }
        if (desc.id == 12 && pName == "Hue Forgatás") {
            return QString("%1°").arg(qRound(normVal * 360.0f));
        }
        if (desc.id == 12 && pName == "Telítettség") {
            float satPct = (normVal <= 0.5f) ? (normVal * 200.0f) : (100.0f + (normVal - 0.5f) * 300.0f);
            return QString("%1%").arg(qRound(satPct));
        }
        if (desc.id == 12 && pName == "Szín Mód") {
            static const char *kColorModes[4] = {"Normál", "Duotone", "Thermal", "Acid"};
            int modeIdx = static_cast<int>(normVal * 3.999f);
            if (modeIdx < 0) modeIdx = 0;
            else if (modeIdx > 3) modeIdx = 3;
            return QString::fromUtf8(kColorModes[modeIdx]);
        }
        if (desc.id == 12 && pName == "Kontraszt") {
            float kCon = (normVal <= 0.5f) ? (0.25f + normVal * 1.5f) : (1.0f + (normVal - 0.5f) * 4.4f);
            return QString("%1x").arg(static_cast<double>(kCon), 0, 'f', 2);
        }
        if (desc.id == 13 && pName == "Rács Szög") {
            if (std::abs(normVal - 0.5f) <= 0.015f) return QString("0°");
            return QString("%1°").arg(qRound((normVal - 0.5f) * 180.0f));
        }
        if (desc.id == 13 && pName == "Rács Mód") {
            static const char *kHalftoneModes[4] = {"Kör", "OLED Kocka", "Képregény", "Vonal"};
            int modeIdx = static_cast<int>(normVal * 3.999f);
            if (modeIdx < 0) modeIdx = 0;
            else if (modeIdx > 3) modeIdx = 3;
            return QString::fromUtf8(kHalftoneModes[modeIdx]);
        }
        if (desc.id == 15 && pName == "Ütem Osztás") {
            static const char *kStrobeDivs[6] = {"Kézi (LFO)", "1/2", "1/4", "1/8", "1/16", "1/32"};
            int dIdx = static_cast<int>(normVal * 5.999f);
            if (dIdx < 0) dIdx = 0;
            else if (dIdx > 5) dIdx = 5;
            return QString::fromUtf8(kStrobeDivs[dIdx]);
        }
        if (desc.id == 15 && pName == "Strobe Mód") {
            static const char *kStrobeModes[4] = {"Blackout", "Xenon Vaku", "Negatív", "Redőny"};
            int mIdx = static_cast<int>(normVal * 3.999f);
            if (mIdx < 0) mIdx = 0;
            else if (mIdx > 3) mIdx = 3;
            return QString::fromUtf8(kStrobeModes[mIdx]);
        }
        if (pName == "Sat") {
            return QString("%1%").arg(qRound(normVal * 200.0f));
        }
        return QString("%1%").arg(qRound(normVal * 100.0f));
    }

    if (t >= 5 && t <= 8) {
        switch (knobIdx) {
        case 1: return kWaveNames[std::clamp(static_cast<int>(std::lround(normVal * 5.0f)), 0, 5)];
        case 2: return kDivNames[midi::Lpd8Controller::normToDivision(normVal)];
        case 3: return QString("%1°").arg(qRound(normVal * 360.0f));
        case 4: return QString("%1%").arg(qRound((0.05f + normVal * 0.90f) * 100.0f));
        default: return QString("%1%").arg(qRound(normVal * 100.0f));
        }
    }
    return QString("%1%").arg(qRound(normVal * 100.0f));
}

void Lpd8Dock::onSyncTimer()
{
    auto *ctx = filter::getActiveFilterContext();
    auto instances = filter::listFilterInstances();

    QString filterListKey = QString::number(reinterpret_cast<quintptr>(ctx));
    for (const auto &inst : instances) {
        filterListKey += QString("|%1:%2:%3")
                             .arg(reinterpret_cast<quintptr>(inst.ctx))
                             .arg(inst.parentActive ? 1 : 0)
                             .arg(QString::fromUtf8(inst.label.c_str()));
    }
    if (filterListKey != m_prevFilterListKey) {
        m_prevFilterListKey = filterListKey;
        populateFilterCombo();
    }

    if (ctx != m_lastFilterCtx) {
        m_lastFilterCtx = ctx;
        m_autoConnectTried = false;
        if (ctx && ctx->midiEngine.currentDeviceIndex() < 0 && ctx->midiDeviceName != "__none__" && !m_autoConnectTried) {
            m_autoConnectTried = true;
            int autoDev = midi::MidiEngine::findLpd8DeviceIndex();
            if (autoDev >= 0) {
                filter::setFilterMidiDevice(ctx, autoDev);
            }
        }
        populateDeviceCombos();
    }

    if (!ctx) {
        QString noCtxMsg = "Adj hozzá egy 'OBS LPD8 Rhythm FX' szűrőt valamelyik forráshoz!";
        if (m_prevBannerText != noCtxMsg) {
            m_prevBannerText = noCtxMsg;
            m_focusBanner->setText(noCtxMsg);
        }
        return;
    }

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
            } else if (m_learnTargetType == 3 && (type == 0xC0 || (type == 0x90 && lastMsg.data2 > 0) || (type == 0xB0 && lastMsg.data2 > 0))) {
                ctx->lpd8.learnProgram(m_learnTargetIndex, lastMsg);
                QString kind = (type == 0xC0) ? "PC" : (type == 0x90 ? "Note" : "CC");
                m_lastMidiLabel->setText(QString("OK! PROG %1 (%2 %3)").arg(m_learnTargetIndex + 1).arg(kind).arg(lastMsg.data1));
                m_learnTargetType = 0;
            }
        } else if (!m_learnMode) {
            bool noteOn = (type == 0x90 && lastMsg.data2 > 0);
            QString msgText = (type == 0x90 || type == 0x80) ? QString("Note %1 %2").arg(lastMsg.data1).arg(noteOn ? "ON" : "OFF")
                            : (type == 0xB0) ? QString("CC %1=%2").arg(lastMsg.data1).arg(lastMsg.data2)
                            : (type == 0xC0) ? QString("ProgChg %1").arg(lastMsg.data1 + 1)
                            : QString("0x%1").arg(lastMsg.status, 2, 16);
            m_lastMidiLabel->setText(QString("Ch%1 %2").arg(ch).arg(msgText));
        }
    }

    bool extClk = ctx->midiEngine.hasExternalClock();
    bool followOn = !extClk && ctx->midiEngine.isAudioFollowEnabled();
    float followConf = ctx->midiEngine.getAudioFollowConfidence();
    double bpm = extClk ? ctx->midiEngine.getDetectedBpm() : ctx->midiEngine.getInternalBpm();
    const char *srcTag = extClk ? "MIDI CLK" : (followOn ? (followConf >= 0.32f ? "FOLLOW" : "HOLD") : "INT");
    m_bpmLabel->setText(QString("%1 BPM (%2)").arg(bpm, 0, 'f', 1).arg(srcTag));
    QString bpmStyle;
    if (extClk) {
        bpmStyle = "font-weight: bold; color: #4ade80; padding: 0 2px;";
    } else if (followOn) {
        bpmStyle = (followConf >= 0.32f)
            ? "font-weight: bold; color: #22d3ee; padding: 0 2px;"
            : "font-weight: bold; color: #94a3b8; padding: 0 2px;";
    } else {
        bpmStyle = "font-weight: bold; color: #facc15; padding: 0 2px;";
    }
    if (m_prevBpmStyle != bpmStyle) {
        m_prevBpmStyle = bpmStyle;
        m_bpmLabel->setStyleSheet(bpmStyle);
    }

    m_audioMeter->setValue(std::clamp(qRound((ctx->audioEngine.getBeatPulse() + ctx->audioEngine.getBass()) * 55.0f), 0, 100));
    for (int l = 0; l < 4; ++l) {
        float lv = ctx->evaluatedLfoValues[l].load(std::memory_order_acquire);
        m_lfoMeters[l]->setValue(std::clamp(qRound(lv * 100.0f), 0, 100));
    }

    updatePadAndKnobVisuals();

    // Bidirectional Akai LPD8 mk2 RGB pad LED sync
    const int progIdx = ctx->lpd8.getActiveProgram();
    const auto &prog = ctx->lpd8.program(progIdx);
    const int focusIdx = static_cast<int>(ctx->lpd8.getFocusTarget());

    std::array<midi::PadRgb, 8> leds{};
    for (int col = 0; col < 4; ++col) {
        bool fxOn = prog.slotEnabled[col].load(std::memory_order_acquire);
        bool fxFocus = (focusIdx == 1 + col);
        if (fxOn) {
            leds[col] = fxFocus ? midi::PadRgb{127, 95, 25} : midi::PadRgb{127, 28, 0};
        } else {
            leds[col] = fxFocus ? midi::PadRgb{16, 16, 20} : midi::PadRgb{0, 0, 0};
        }

        static constexpr midi::PadRgb kLfoBase[4] = {
            {0, 95, 127},   // LFO 1: Cyan
            {0, 127, 15},   // LFO 2: Green
            {85, 0, 127},   // LFO 3: Purple
            {127, 90, 0}    // LFO 4: Yellow
        };
        bool lfoOn = prog.lfos[col].enabled.load(std::memory_order_acquire);
        bool lfoFocus = (focusIdx == 5 + col);
        const auto &c = kLfoBase[col];
        if (lfoOn) {
            leds[4 + col] = lfoFocus
                ? midi::PadRgb{
                      static_cast<uint8_t>(std::min(127, c.r + 40)),
                      static_cast<uint8_t>(std::min(127, c.g + 40)),
                      static_cast<uint8_t>(std::min(127, c.b + 40))}
                : c;
        } else {
            leds[4 + col] = lfoFocus
                ? midi::PadRgb{
                      static_cast<uint8_t>(c.r / 7),
                      static_cast<uint8_t>(c.g / 7),
                      static_cast<uint8_t>(c.b / 7)}
                : midi::PadRgb{0, 0, 0};
        }
    }

    uint64_t dirtyCounter = ctx->lpd8.ledDirtyCounter();
    bool forceSend = false;
    if (dirtyCounter != m_prevLedDirtyCounter) {
        m_prevLedDirtyCounter = dirtyCounter;
        m_ledReassertTicks = 2; // Re-assert twice (40ms + 80ms) after Momentary finger-up wipes LED
    }
    if (m_ledReassertTicks > 0) {
        --m_ledReassertTicks;
        forceSend = true;
    }
    ctx->midiEngine.sendPadLeds(leds, forceSend);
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

    for (int p = 0; p < midi::Lpd8Controller::kNumPrograms; ++p) {
        m_progBtns[p]->setChecked(p == progIdx);
    }
    m_autoChBtn->setChecked(ctx->lpd8.isAutoChannelSwitch());
    m_padSyncBtn->setChecked(ctx->lpd8.isPadSyncMode());

    int morphIdx = m_morphCombo->findData(ctx->lpd8.getTransitionLoops());
    if (morphIdx >= 0 && m_morphCombo->currentIndex() != morphIdx) {
        m_morphCombo->setCurrentIndex(morphIdx);
    }

    bool followOn = ctx->midiEngine.isAudioFollowEnabled();
    if (m_followBtn->isChecked() != followOn) {
        m_followBtn->setChecked(followOn);
    }
    int rangeIdx = m_bpmRangeCombo->findData(ctx->midiEngine.getAudioFollowRange());
    if (rangeIdx >= 0 && m_bpmRangeCombo->currentIndex() != rangeIdx) {
        m_bpmRangeCombo->setCurrentIndex(rangeIdx);
    }

    bool camOn = ctx->camEnabled.load(std::memory_order_acquire);
    m_camEnableBtn->setChecked(camOn);
    m_camEnableBtn->setText(camOn ? "● CAM BE" : "CAM KI");
    int camBlend = ctx->camBlendMode.load(std::memory_order_acquire);
    int cbIdx = m_camBlendCombo->findData(camBlend);
    if (cbIdx >= 0 && m_camBlendCombo->currentIndex() != cbIdx) {
        m_camBlendCombo->setCurrentIndex(cbIdx);
    }
    int camMixPct = qRound(ctx->camMix.load(std::memory_order_acquire) * 100.0f);
    if (m_camMixSlider->value() != camMixPct) {
        m_camMixSlider->setValue(camMixPct);
    }
    m_camMixLabel->setText(QString("%1%").arg(camMixPct));
    bool camPre = ctx->camPreFx.load(std::memory_order_acquire);
    m_camPreFxBtn->setChecked(camPre);
    m_camPreFxBtn->setText(camPre ? "FX: Kamera is!" : "FX: Csak Forrás");

    const int gBeat = qRound(ctx->lpd8.getGlobalAudioBeat() * 100.0f);
    const int gBass = qRound(ctx->lpd8.getGlobalAudioBass() * 100.0f);
    const int gHigh = qRound(ctx->lpd8.getGlobalAudioHigh() * 100.0f);
    const int gVals[3] = {gBeat, gBass, gHigh};
    static const char *gNames[3] = {"BEAT", "BASS", "HIGH"};
    for (int i = 0; i < 3; ++i) {
        if (m_audioSliders[i]->value() != gVals[i]) {
            m_audioSliders[i]->setValue(gVals[i]);
        }
        m_audioSliderLabels[i]->setText(QString("%1 %2%3%").arg(gNames[i]).arg(gVals[i] > 0 ? "+" : "").arg(gVals[i]));
    }

    QString bannerText;
    QString bannerStyle;
    if (m_activeLinkLfo >= 0) {
        bannerText = QString("LFO %1 LINK MÓD — Húzd fel/le a potmétereket a -100%..+100% arányhoz! (Jobb klikk = 0%)").arg(m_activeLinkLfo + 1);
        bannerStyle = QString("font-size: 11px; font-weight: bold; color: %1;").arg(kLfoHex[m_activeLinkLfo]);
        m_bipolarBtn->setVisible(false);
    } else {
        bannerStyle = "font-size: 11px; font-weight: bold; color: #fbbf24;";
        if (focusTarget == midi::FocusTarget::Overview) {
            bannerText = QString("PROG %1  |  OVERVIEW (K1–K4: LFO Depth | K5–K8: FX P1)").arg(progIdx + 1);
            m_bipolarBtn->setVisible(false);
        } else if (t >= 1 && t <= 4) {
            int s = t - 1;
            const auto &desc = filter::EffectRegistry::getEffect(prog.slotEffectId[s].load(std::memory_order_acquire));
            bannerText = QString("PROG %1  |  K1–K8 FÓKUSZ: FX %2 — %3").arg(progIdx + 1).arg(s + 1).arg(QString::fromUtf8(desc.displayName));
            m_bipolarBtn->setVisible(false);
        } else {
            int l = t - 5;
            bannerText = QString("PROG %1  |  K1–K8 FÓKUSZ: LFO %2 (8 paraméter)").arg(progIdx + 1).arg(l + 1);
            m_bipolarBtn->setVisible(true);
            m_bipolarBtn->setChecked(prog.lfos[l].bipolar.load(std::memory_order_acquire));
        }
    }
    if (m_prevBannerText != bannerText) {
        m_prevBannerText = bannerText;
        m_focusBanner->setText(bannerText);
    }
    if (m_prevBannerStyle != bannerStyle) {
        m_prevBannerStyle = bannerStyle;
        m_focusBanner->setStyleSheet(bannerStyle);
    }

    std::array<bool, 4> lfoEnabledArr{false, false, false, false};

    for (int col = 0; col < 4; ++col) {
        int effId = prog.slotEffectId[col].load(std::memory_order_acquire);
        const auto &desc = filter::EffectRegistry::getEffect(effId);
        bool fxOn = prog.slotEnabled[col].load(std::memory_order_acquire);
        bool fxFocused = (t == 1 + col);
        bool fxHeld = ctx->lpd8.isPadHeld(col);

        int cIdx = m_effectCombos[col]->findData(effId);
        if (cIdx >= 0 && m_effectCombos[col]->currentIndex() != cIdx) {
            m_effectCombos[col]->setCurrentIndex(cIdx);
        }

        QString fxText = QString("PAD %1 (FX%2) %3\n%4")
                             .arg(col + 1).arg(col + 1).arg(fxOn ? "● BE" : "○ KI")
                             .arg(QString::fromUtf8(desc.displayName));
        QString fxBorder = fxFocused ? "#facc15" : (fxHeld ? "#ffffff" : (fxOn ? "#f97316" : "#3f3f46"));
        QString fxBg = fxOn ? "#7c2d12" : "#27272a";
        QString fxStyle = QString("QPushButton { background-color: %1; border: %2px solid %3; border-radius: 6px; color: %4; font-size: 10px; }")
                              .arg(fxBg).arg(fxFocused ? 3 : 2).arg(fxBorder, fxOn ? "#ffffff" : "#a1a1aa");
        QString fxEditStyle = fxFocused
            ? "font-size: 9px; padding: 1px; background-color: #ca8a04; color: #000000; border-color: #fde047;"
            : "font-size: 9px; padding: 1px;";

        if (m_prevPadText[col] != fxText) { m_prevPadText[col] = fxText; m_pads[col]->setText(fxText); }
        if (m_prevPadStyle[col] != fxStyle) { m_prevPadStyle[col] = fxStyle; m_pads[col]->setStyleSheet(fxStyle); }
        if (m_prevEditStyle[col] != fxEditStyle) { m_prevEditStyle[col] = fxEditStyle; m_editBtns[col]->setStyleSheet(fxEditStyle); }

        int topIdx = 4 + col;
        const auto &lfo = prog.lfos[col];
        bool lfoOn = lfo.enabled.load(std::memory_order_acquire);
        lfoEnabledArr[col] = lfoOn;
        bool lfoFocused = (t == 5 + col);
        bool lfoHeld = ctx->lpd8.isPadHeld(topIdx);
        int w = std::clamp(lfo.waveform.load(std::memory_order_acquire), 0, 5);
        int d = std::clamp(lfo.division.load(std::memory_order_acquire), 0, 12);

        QString lfoText = QString("PAD %1 (LFO%2) %3\n%4 %5")
                              .arg(topIdx + 1).arg(col + 1).arg(lfoOn ? "● BE" : "○ KI")
                              .arg(kWaveNames[w], kDivNames[d]);
        QString lfoBorder = lfoFocused ? "#facc15" : (lfoHeld ? "#ffffff" : (lfoOn ? kLfoHex[col] : "#3f3f46"));
        QString lfoBg = lfoOn ? kLfoBgOn[col] : "#27272a";
        QString lfoStyle = QString("QPushButton { background-color: %1; border: %2px solid %3; border-radius: 6px; color: %4; font-size: 10px; }")
                               .arg(lfoBg).arg(lfoFocused ? 3 : 2).arg(lfoBorder, lfoOn ? "#ffffff" : "#a1a1aa");
        QString lfoEditStyle = lfoFocused
            ? "font-size: 9px; padding: 1px; background-color: #ca8a04; color: #000000; border-color: #fde047;"
            : "font-size: 9px; padding: 1px;";

        if (m_prevPadText[topIdx] != lfoText) { m_prevPadText[topIdx] = lfoText; m_pads[topIdx]->setText(lfoText); }
        if (m_prevPadStyle[topIdx] != lfoStyle) { m_prevPadStyle[topIdx] = lfoStyle; m_pads[topIdx]->setStyleSheet(lfoStyle); }
        if (m_prevEditStyle[topIdx] != lfoEditStyle) { m_prevEditStyle[topIdx] = lfoEditStyle; m_editBtns[topIdx]->setStyleSheet(lfoEditStyle); }
    }

    for (int k = 0; k < 8; ++k) {
        float val = ctx->lpd8.getFocusedKnobValue(k);
        if (!m_knobs[k]->isDragging()) {
            m_knobs[k]->setBaseValue(val);
        }

        std::array<float, 4> mods{0.0f, 0.0f, 0.0f, 0.0f};
        float liveVal = val;
        bool showLinkOnKnob = false;

        if (t >= 1 && t <= 4) {
            int s = t - 1;
            for (int l = 0; l < 4; ++l) {
                mods[l] = prog.modMatrix[l][s][k].load(std::memory_order_acquire);
            }
            liveVal = ctx->displayModParams[s][k].load(std::memory_order_acquire);
            showLinkOnKnob = true;
        } else if (t == 0 && k >= 4) {
            int s = k - 4;
            for (int l = 0; l < 4; ++l) {
                mods[l] = prog.modMatrix[l][s][0].load(std::memory_order_acquire);
            }
            liveVal = ctx->displayModParams[s][0].load(std::memory_order_acquire);
            showLinkOnKnob = true;
        }

        m_knobs[k]->setModAmounts(mods);
        m_knobs[k]->setLfoEnabled(lfoEnabledArr);
        m_knobs[k]->setLiveValue(liveVal);
        m_knobs[k]->setActiveLinkLfo(showLinkOnKnob ? m_activeLinkLfo : -1);
        m_knobValues[k]->setText(formatKnobDisplay(k, val));

        QString lbl;
        if (focusTarget == midi::FocusTarget::Overview) {
            lbl = (k < 4) ? QString("K%1 LFO%2 Dep").arg(k + 1).arg(k + 1)
                          : QString("K%1 FX%2 P1").arg(k + 1).arg(k - 3);
        } else if (t >= 1 && t <= 4) {
            int s = t - 1;
            const auto &desc = filter::EffectRegistry::getEffect(prog.slotEffectId[s].load(std::memory_order_acquire));
            lbl = QString("K%1 %2").arg(k + 1).arg(QString::fromUtf8(desc.paramNames[k]));
        } else {
            static const char *lfoParamNames[8] = {
                "K1 Depth", "K2 Wave", "K3 Div", "K4 Phase",
                "K5 Shape", "K6 Smooth", "K7 Drift", "K8 AudioSync"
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

void Lpd8Dock::onMorphLengthChanged(int comboIndex)
{
    if (m_updatingFromEngine || comboIndex < 0) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        ctx->lpd8.setTransitionLoops(m_morphCombo->itemData(comboIndex).toInt());
    }
}

void Lpd8Dock::onGlobalAudioChanged()
{
    if (m_updatingFromEngine) return;
    if (auto *ctx = filter::getActiveFilterContext()) {
        ctx->lpd8.setGlobalAudioBeat(static_cast<float>(m_audioSliders[0]->value()) / 100.0f);
        ctx->lpd8.setGlobalAudioBass(static_cast<float>(m_audioSliders[1]->value()) / 100.0f);
        ctx->lpd8.setGlobalAudioHigh(static_cast<float>(m_audioSliders[2]->value()) / 100.0f);
    }
}

void Lpd8Dock::onSavePresetClicked()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    QString path = QFileDialog::getSaveFileName(this, "Rhythm FX Preset Mentése", "lpd8_rhythm_fx_preset.json", "JSON Preset (*.json)");
    if (path.isEmpty()) return;

    QJsonObject root;
    root["version"] = 1;
    root["activeProgram"] = ctx->lpd8.getActiveProgram();
    root["transitionLoops"] = ctx->lpd8.getTransitionLoops();
    root["globalAudioBeat"] = ctx->lpd8.getGlobalAudioBeat();
    root["globalAudioBass"] = ctx->lpd8.getGlobalAudioBass();
    root["globalAudioHigh"] = ctx->lpd8.getGlobalAudioHigh();
    root["camEnabled"] = ctx->camEnabled.load(std::memory_order_acquire);
    root["camBlend"] = ctx->camBlendMode.load(std::memory_order_acquire);
    root["camMix"] = ctx->camMix.load(std::memory_order_acquire);
    root["camPreFx"] = ctx->camPreFx.load(std::memory_order_acquire);
    root["audioFollow"] = ctx->midiEngine.isAudioFollowEnabled();
    root["audioBpmRange"] = ctx->midiEngine.getAudioFollowRange();

    QJsonArray progArr;
    for (int p = 0; p < midi::Lpd8Controller::kNumPrograms; ++p) {
        const auto &prog = ctx->lpd8.program(p);
        QJsonObject po;

        QJsonArray slotsArr;
        for (int s = 0; s < 4; ++s) {
            QJsonObject so;
            so["effect"] = prog.slotEffectId[s].load(std::memory_order_acquire);
            so["enabled"] = prog.slotEnabled[s].load(std::memory_order_acquire);
            QJsonArray pArr;
            for (int k = 0; k < 8; ++k) {
                pArr.append(prog.slotParams[s][k].load(std::memory_order_acquire));
            }
            so["params"] = pArr;
            slotsArr.append(so);
        }
        po["slots"] = slotsArr;

        QJsonArray lfoArr;
        for (int l = 0; l < 4; ++l) {
            const auto &lfo = prog.lfos[l];
            QJsonObject lo;
            lo["enabled"] = lfo.enabled.load(std::memory_order_acquire);
            lo["depth"] = lfo.depth.load(std::memory_order_acquire);
            lo["wave"] = lfo.waveform.load(std::memory_order_acquire);
            lo["div"] = lfo.division.load(std::memory_order_acquire);
            lo["phase"] = lfo.phaseOffset.load(std::memory_order_acquire);
            lo["shape"] = lfo.shape.load(std::memory_order_acquire);
            lo["smooth"] = lfo.smoothing.load(std::memory_order_acquire);
            lo["drift"] = lfo.drift.load(std::memory_order_acquire);
            lo["audioMix"] = lfo.audioSyncMix.load(std::memory_order_acquire);
            lo["bipolar"] = lfo.bipolar.load(std::memory_order_acquire);

            QJsonArray mArr;
            for (int s = 0; s < 4; ++s) {
                for (int k = 0; k < 8; ++k) {
                    mArr.append(prog.modMatrix[l][s][k].load(std::memory_order_acquire));
                }
            }
            lo["mod"] = mArr;
            lfoArr.append(lo);
        }
        po["lfos"] = lfoArr;
        progArr.append(po);
    }
    root["programs"] = progArr;

    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.close();
        m_lastMidiLabel->setText("Preset mentve!");
    }
}

void Lpd8Dock::onLoadPresetClicked()
{
    auto *ctx = filter::getActiveFilterContext();
    if (!ctx) return;

    QString path = QFileDialog::getOpenFileName(this, "Rhythm FX Preset Betöltése", "", "JSON Preset (*.json)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) return;

    QJsonObject root = doc.object();
    if (root.contains("transitionLoops")) ctx->lpd8.setTransitionLoops(root["transitionLoops"].toInt(1));
    if (root.contains("globalAudioBeat")) ctx->lpd8.setGlobalAudioBeat(static_cast<float>(root["globalAudioBeat"].toDouble(0.0)));
    if (root.contains("globalAudioBass")) ctx->lpd8.setGlobalAudioBass(static_cast<float>(root["globalAudioBass"].toDouble(0.0)));
    if (root.contains("globalAudioHigh")) ctx->lpd8.setGlobalAudioHigh(static_cast<float>(root["globalAudioHigh"].toDouble(0.0)));
    if (root.contains("camEnabled")) filter::setFilterCameraEnabled(ctx, root["camEnabled"].toBool(false));
    if (root.contains("camBlend")) filter::setFilterCameraBlendMode(ctx, root["camBlend"].toInt(0));
    if (root.contains("camMix")) filter::setFilterCameraMix(ctx, static_cast<float>(root["camMix"].toDouble(0.5)));
    if (root.contains("camPreFx")) filter::setFilterCameraPreFx(ctx, root["camPreFx"].toBool(false));
    if (root.contains("audioFollow")) filter::setFilterAudioFollow(ctx, root["audioFollow"].toBool(false));
    if (root.contains("audioBpmRange")) filter::setFilterAudioFollowRange(ctx, root["audioBpmRange"].toInt(0));

    QJsonArray progArr = root["programs"].toArray();
    int numP = std::min<int>(static_cast<int>(progArr.size()), midi::Lpd8Controller::kNumPrograms);
    for (int p = 0; p < numP; ++p) {
        QJsonObject po = progArr[p].toObject();
        auto &prog = ctx->lpd8.program(p);

        QJsonArray slotsArr = po["slots"].toArray();
        for (int s = 0; s < std::min<int>(static_cast<int>(slotsArr.size()), 4); ++s) {
            QJsonObject so = slotsArr[s].toObject();
            prog.slotEffectId[s].store(so["effect"].toInt(0), std::memory_order_release);
            prog.slotEnabled[s].store(so["enabled"].toBool(false), std::memory_order_release);
            QJsonArray pArr = so["params"].toArray();
            for (int k = 0; k < std::min<int>(static_cast<int>(pArr.size()), 8); ++k) {
                prog.slotParams[s][k].store(static_cast<float>(pArr[k].toDouble(0.5)), std::memory_order_release);
            }
        }

        QJsonArray lfoArr = po["lfos"].toArray();
        for (int l = 0; l < std::min<int>(static_cast<int>(lfoArr.size()), 4); ++l) {
            QJsonObject lo = lfoArr[l].toObject();
            auto &lfo = prog.lfos[l];
            lfo.enabled.store(lo["enabled"].toBool(false), std::memory_order_release);
            lfo.depth.store(static_cast<float>(lo["depth"].toDouble(0.5)), std::memory_order_release);
            lfo.waveform.store(lo["wave"].toInt(0), std::memory_order_release);
            lfo.division.store(lo["div"].toInt(2), std::memory_order_release);
            lfo.phaseOffset.store(static_cast<float>(lo["phase"].toDouble(0.0)), std::memory_order_release);
            lfo.shape.store(static_cast<float>(lo["shape"].toDouble(0.5)), std::memory_order_release);
            lfo.smoothing.store(static_cast<float>(lo["smooth"].toDouble(0.05)), std::memory_order_release);
            lfo.drift.store(static_cast<float>(lo["drift"].toDouble(0.0)), std::memory_order_release);
            lfo.audioSyncMix.store(static_cast<float>(lo["audioMix"].toDouble(0.0)), std::memory_order_release);
            lfo.bipolar.store(lo["bipolar"].toBool(true), std::memory_order_release);

            QJsonArray mArr = lo["mod"].toArray();
            for (int s = 0; s < 4; ++s) {
                for (int k = 0; k < 8; ++k) {
                    int idx = s * 8 + k;
                    if (idx < mArr.size()) {
                        prog.modMatrix[l][s][k].store(static_cast<float>(mArr[idx].toDouble(0.0)), std::memory_order_release);
                    }
                }
            }
        }
    }

    if (root.contains("activeProgram")) {
        ctx->lpd8.setActiveProgram(root["activeProgram"].toInt(0));
    } else {
        ctx->lpd8.markLedsDirty();
    }
    updatePadAndKnobVisuals();
    m_lastMidiLabel->setText("Preset betöltve!");
}

void unregisterLpd8Dock()
{
    obs_frontend_remove_dock(kDockId);
}

} // namespace obs_rhythm_fx::ui
