#include "Pages.h"
#include "Theme.h"
#include "cooling/FanController.h"
#include "rgb/RgbController.h"

#include <QColorDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QPainter>
#include <QRadialGradient>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

namespace acc {

using ChartSeries = TelemetryChartWidget::Series;

namespace {

QWidget *createScrollContent(QScrollArea *area, QVBoxLayout **outLayout) {
    area->setWidgetResizable(true);
    auto *container = new QWidget(area);
    container->setStyleSheet(QStringLiteral("background-color: #000000;"));
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(10);
    area->setWidget(container);
    *outLayout = layout;
    return container;
}

QColor tempAccent(double tempC) {
    if (tempC >= 85.0) return QColor(0xFF, 0x3B, 0x30);
    if (tempC >= 70.0) return QColor(0xFF, 0xB8, 0x00);
    return QColor(0x00, 0xCC, 0xFF);
}

QString formatZoneLabel(const QString &zoneHex) {
    if (zoneHex == QStringLiteral("0xf0")) return QStringLiteral("0xf0 — Section 1 (Main / Left)");
    if (zoneHex == QStringLiteral("0xf1")) return QStringLiteral("0xf1 — Section 2 (Mid)");
    if (zoneHex == QStringLiteral("0xf2")) return QStringLiteral("0xf2 — Section 3 (Right)");
    if (zoneHex == QStringLiteral("0xf3")) return QStringLiteral("0xf3 — Section 4 (Light Bar)");
    if (zoneHex == QStringLiteral("0xf6")) return QStringLiteral("0xf6 — Lid Logo");
    return zoneHex;
}

QString formatEffectButtonLabel(const QString &fx) {
    if (fx == QStringLiteral("none")) return QStringLiteral("Static");
    if (fx == QStringLiteral("cycle")) return QStringLiteral("Cycle");
    return fx.left(1).toUpper() + fx.mid(1);
}

QString effectIconRes(const QString &fx) {
    if (fx == QStringLiteral("none")) return QStringLiteral(":/icons/fx_static.svg");
    if (fx == QStringLiteral("breath") || fx == QStringLiteral("breathing")) return QStringLiteral(":/icons/fx_breath.svg");
    if (fx == QStringLiteral("cycle")) return QStringLiteral(":/icons/fx_cycle.svg");
    if (fx == QStringLiteral("wave")) return QStringLiteral(":/icons/fx_wave.svg");
    if (fx == QStringLiteral("flash") || fx == QStringLiteral("pulse")) return QStringLiteral(":/icons/fx_flash.svg");
    if (fx == QStringLiteral("tempo") || fx == QStringLiteral("music")) return QStringLiteral(":/icons/fx_tempo.svg");
    if (fx == QStringLiteral("dance")) return QStringLiteral(":/icons/fx_dance.svg");
    return QStringLiteral(":/icons/fx_random.svg");
}

QIcon makeTintedEffectIcon(const QString &resPath) {
    QIcon src(resPath);
    if (src.isNull()) return QIcon();
    return src;
}

double displayTempValue(double tempC, const QString &unit) {
    return unit == QStringLiteral("F") ? (tempC * 9.0 / 5.0 + 32.0) : tempC;
}

QString tempUnitSuffix(const QString &unit) {
    return unit == QStringLiteral("F") ? QStringLiteral("°F") : QStringLiteral("°C");
}

QString formatTemp(double tempC, const QString &unit) {
    return QStringLiteral("%1 %2")
        .arg(qRound(displayTempValue(tempC, unit)))
        .arg(tempUnitSuffix(unit));
}

QPixmap renderLaptopRgbPreview(const QColor &glowColor, bool powerOn, int brightness, const QString &activeZone = QStringLiteral("0xf0")) {
    QPixmap canvas(420, 215);
    canvas.fill(QColor(0x00, 0x00, 0x00));
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool lit = powerOn && brightness > 0 && glowColor.isValid();
    if (lit) {
        QColor c = glowColor;
        c.setAlpha(40 + brightness * 30);
        QRadialGradient rg(QPointF(210, 128), 165.0);
        rg.setColorAt(0.0, c);
        c.setAlpha(0);
        rg.setColorAt(1.0, c);
        p.fillRect(canvas.rect(), rg);
    }

    QPolygonF lidOuter;
    lidOuter << QPointF(108, 22) << QPointF(312, 22) << QPointF(294, 102) << QPointF(126, 102);
    p.setPen(QPen(QColor(0x4C, 0x56, 0x64), 1.6));
    p.setBrush(QColor(0x0A, 0x0E, 0x14));
    p.drawPolygon(lidOuter);

    QPolygonF screenInner;
    screenInner << QPointF(117, 29) << QPointF(303, 29) << QPointF(288, 96) << QPointF(132, 96);
    p.setPen(QPen(QColor(0x26, 0x2F, 0x3C), 1.0));
    p.setBrush(QColor(0x04, 0x07, 0x0B));
    p.drawPolygon(screenInner);

    const bool logoFocus = (activeZone == QStringLiteral("0xf6"));
    QColor logoCol = lit ? glowColor : QColor(0x3D, 0x47, 0x54);
    logoCol.setAlpha(lit ? (logoFocus ? 255 : 150) : 140);
    p.setPen(QPen(logoCol, logoFocus ? 2.2 : 1.5));
    p.drawLine(QPointF(203, 56), QPointF(210, 48));
    p.drawLine(QPointF(210, 48), QPointF(217, 56));
    p.drawLine(QPointF(203, 62), QPointF(210, 70));
    p.drawLine(QPointF(210, 70), QPointF(217, 62));

    QPolygonF baseDeck;
    baseDeck << QPointF(126, 104) << QPointF(294, 104) << QPointF(346, 184) << QPointF(74, 184);
    p.setPen(QPen(QColor(0x52, 0x5D, 0x6C), 1.6));
    p.setBrush(QColor(0x0D, 0x12, 0x19));
    p.drawPolygon(baseDeck);

    const QStringList zoneIds = {QStringLiteral("0xf0"), QStringLiteral("0xf1"), QStringLiteral("0xf2")};
    for (int z = 0; z < 3; ++z) {
        const qreal t0 = z / 3.0;
        const qreal t1 = (z + 1) / 3.0;
        auto lerp = [](qreal a, qreal b, qreal t) { return a + (b - a) * t; };
        const qreal topY = 112.0;
        const qreal botY = 148.0;
        QPolygonF zonePoly;
        zonePoly << QPointF(lerp(136, 284, t0), topY)
                 << QPointF(lerp(136, 284, t1) - 3.0, topY)
                 << QPointF(lerp(106, 314, t1) - 3.0, botY)
                 << QPointF(lerp(106, 314, t0), botY);
        const bool isFocused = (activeZone == zoneIds.at(z));
        QColor zFill = lit ? glowColor : QColor(0x1C, 0x22, 0x2C);
        zFill.setAlpha(lit ? ((isFocused ? 80 : 40) + brightness * 24) : 160);
        QColor zBorder = lit ? glowColor : QColor(0x36, 0x40, 0x4E);
        zBorder.setAlpha(lit ? (isFocused ? 255 : 145) : 180);
        p.setPen(QPen(zBorder, isFocused ? 1.8 : 1.0));
        p.setBrush(zFill);
        p.drawPolygon(zonePoly);

        p.setPen(QPen(QColor(0x05, 0x07, 0x0B, 170), 1.0));
        for (int row = 1; row <= 3; ++row) {
            const qreal ry = lerp(topY, botY, row / 4.0);
            const qreal rx0 = lerp(lerp(136, 284, t0), lerp(106, 314, t0), row / 4.0);
            const qreal rx1 = lerp(lerp(136, 284, t1) - 3.0, lerp(106, 314, t1) - 3.0, row / 4.0);
            p.drawLine(QPointF(rx0 + 2.0, ry), QPointF(rx1 - 2.0, ry));
        }
    }

    QPolygonF trackpad;
    trackpad << QPointF(178, 155) << QPointF(242, 155) << QPointF(248, 175) << QPointF(172, 175);
    p.setPen(QPen(QColor(0x36, 0x40, 0x4E), 1.0));
    p.setBrush(QColor(0x08, 0x0B, 0x10));
    p.drawPolygon(trackpad);

    const bool barFocus = (activeZone == QStringLiteral("0xf3"));
    QColor barCol = lit ? glowColor : QColor(0x30, 0x39, 0x46);
    barCol.setAlpha(lit ? (barFocus ? 255 : 190) : 150);
    p.setPen(QPen(barCol, barFocus ? 3.5 : 2.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(86, 187), QPointF(334, 187));

    return canvas;
}

QPixmap renderBatteryArt(int percent, bool acOnline) {
    QPixmap canvas(135, 208);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor tone = percent < 20 ? QColor(0xFF, 0x3B, 0x30)
                      : (percent < 45 ? QColor(0xFF, 0xB8, 0x00) : QColor(0x00, 0xCC, 0xFF));

    QColor glow = tone;
    glow.setAlpha(45);
    QRadialGradient rg(QPointF(67.5, 110.0), 82.0);
    rg.setColorAt(0.0, glow);
    rg.setColorAt(1.0, Qt::transparent);
    p.fillRect(canvas.rect(), rg);

    p.setPen(QPen(tone, 2.2));
    p.setBrush(QColor(0x05, 0x0A, 0x10));
    p.drawRect(QRectF(47.0, 14.0, 41.0, 14.0));

    const QRectF body(22.0, 28.0, 91.0, 166.0);
    p.setPen(QPen(tone, 2.4));
    p.drawRect(body);
    const QRectF inner = body.adjusted(7.0, 7.0, -7.0, -7.0);
    p.setPen(QPen(QColor(tone.red(), tone.green(), tone.blue(), 110), 1.0));
    p.drawRect(inner);

    const qreal frac = qBound(0.0, percent / 100.0, 1.0);
    const qreal fillH = inner.height() * frac;
    if (fillH > 2.0) {
        QColor fillCol = tone;
        fillCol.setAlpha(90);
        p.fillRect(QRectF(inner.left() + 2.0, inner.bottom() - fillH, inner.width() - 4.0, fillH), fillCol);
        p.fillRect(QRectF(inner.left() + 2.0, inner.bottom() - fillH, inner.width() - 4.0, 2.5), tone);
    }

    if (acOnline) {
        QPolygonF bolt;
        bolt << QPointF(73, 76) << QPointF(54, 112) << QPointF(67, 112)
             << QPointF(62, 146) << QPointF(83, 108) << QPointF(70, 108);
        p.setPen(QPen(QColor(0xF4, 0xF7, 0xFB), 1.4));
        p.setBrush(tone);
        p.drawPolygon(bolt);
    }
    return canvas;
}

}  // namespace

// ===================== OverviewPage (Windows CC40 Figure 1 Reconstruction) =====================

OverviewPage::OverviewPage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);
    root->setContentsMargins(18, 8, 18, 10);
    root->setSpacing(8);

    // 1. Hardware identification strip (left: "System" + CPU/GPU lines) + FAN speed control (right) matching Figure 1
    auto *topMetaRow = new QHBoxLayout();
    auto *hwCol = new QVBoxLayout();
    hwCol->setSpacing(2);
    auto *sysTitle = new QLabel(QStringLiteral("System"), this);
    sysTitle->setObjectName(QStringLiteral("PageHeroTitle"));
    m_cpuModelLine = new QLabel(QStringLiteral("Detecting processor..."), this);
    m_cpuModelLine->setObjectName(QStringLiteral("PageSubLine"));
    m_gpuModelLine = new QLabel(QStringLiteral("Detecting graphics..."), this);
    m_gpuModelLine->setObjectName(QStringLiteral("PageSubLine"));
    hwCol->addWidget(sysTitle);
    hwCol->addWidget(m_cpuModelLine);
    hwCol->addWidget(m_gpuModelLine);
    topMetaRow->addLayout(hwCol);
    topMetaRow->addStretch();

    auto *fanHdrCol = new QVBoxLayout();
    fanHdrCol->setAlignment(Qt::AlignBottom | Qt::AlignRight);
    auto *fanTopLine = new QHBoxLayout();
    auto *fanIcon = new QLabel(this);
    fanIcon->setPixmap(QIcon(QStringLiteral(":/icons/ic_fan.svg")).pixmap(22, 22));
    auto *fanHdrTitle = new QLabel(QStringLiteral("FAN speed control"), this);
    fanHdrTitle->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 500; color: #E8EEF5;"));
    m_fanPill = new StatusPill(QStringLiteral("Auto"), PillTone::Info, this);
    fanTopLine->addWidget(fanIcon);
    fanTopLine->addSpacing(6);
    fanTopLine->addWidget(fanHdrTitle);
    fanTopLine->addSpacing(8);
    fanTopLine->addWidget(m_fanPill);
    fanHdrCol->addLayout(fanTopLine);
    topMetaRow->addLayout(fanHdrCol);
    root->addLayout(topMetaRow);

    // 2. Open Hero Telemetry Row directly on #000000 (Left stats | Center Radial Dial | Right Fan Panel)
    auto *heroRow = new QHBoxLayout();
    heroRow->setSpacing(14);

    // --- Left Column: Huge MHz + Temp numbers, then slanted CPU & GPU usage bars ---
    auto *leftCol = new QWidget(this);
    leftCol->setMinimumWidth(250);
    leftCol->setMaximumWidth(340);
    auto *leftLay = new QVBoxLayout(leftCol);
    leftLay->setContentsMargins(0, 6, 4, 6);
    leftLay->setSpacing(6);

    auto makeHeroPair = [&](QLabel **valOut, const QString &unit, const QString &sub) {
        auto *box = new QVBoxLayout();
        box->setSpacing(0);
        auto *numRow = new QHBoxLayout();
        numRow->setSpacing(4);
        auto *val = new QLabel(QStringLiteral("--"), leftCol);
        val->setObjectName(QStringLiteral("HeroMetricValue"));
        auto *u = new QLabel(unit, leftCol);
        u->setObjectName(QStringLiteral("HeroMetricUnit"));
        u->setAlignment(Qt::AlignBottom | Qt::AlignLeft);
        numRow->addWidget(val);
        numRow->addWidget(u);
        numRow->addStretch();
        auto *subLbl = new QLabel(sub, leftCol);
        subLbl->setObjectName(QStringLiteral("HeroCyanSub"));
        box->addLayout(numRow);
        box->addWidget(subLbl);
        *valOut = val;
        return box;
    };

    auto *cpuHeroRow = new QHBoxLayout();
    cpuHeroRow->setSpacing(18);
    cpuHeroRow->addLayout(makeHeroPair(&m_cpuClockHero, QStringLiteral("MHz"), QStringLiteral("CPU clock speed")));
    cpuHeroRow->addLayout(makeHeroPair(&m_cpuTempHero, QStringLiteral("°C"), QStringLiteral("Temperature")));
    leftLay->addLayout(cpuHeroRow);

    auto *gpuHeroRow = new QHBoxLayout();
    gpuHeroRow->setSpacing(18);
    gpuHeroRow->addLayout(makeHeroPair(&m_gpuClockHero, QStringLiteral("MHz"), QStringLiteral("GPU clock speed")));
    gpuHeroRow->addLayout(makeHeroPair(&m_gpuTempHero, QStringLiteral("°C"), QStringLiteral("Temperature")));
    leftLay->addLayout(gpuHeroRow);

    leftLay->addSpacing(12);

    auto *cpuUsageHdr = new QHBoxLayout();
    cpuUsageHdr->addWidget(new QLabel(QStringLiteral("CPU usage"), leftCol));
    cpuUsageHdr->addStretch();
    m_cpuLoadText = new QLabel(QStringLiteral("0 %"), leftCol);
    m_cpuLoadText->setStyleSheet(QStringLiteral("color: #F4F7FB; font-weight: 500;"));
    cpuUsageHdr->addWidget(m_cpuLoadText);
    m_cpuBar = new SegmentedMeterBar(leftCol);
    m_cpuBar->setSegmentCount(34);
    m_cpuMetaLabel = new QLabel(QStringLiteral("RAPL locked • EPP balance"), leftCol);
    m_cpuMetaLabel->setObjectName(QStringLiteral("MutedText"));
    leftLay->addLayout(cpuUsageHdr);
    leftLay->addWidget(m_cpuBar);
    leftLay->addWidget(m_cpuMetaLabel);

    leftLay->addSpacing(4);

    auto *gpuUsageHdr = new QHBoxLayout();
    gpuUsageHdr->addWidget(new QLabel(QStringLiteral("GPU usage"), leftCol));
    gpuUsageHdr->addStretch();
    m_gpuLoadText = new QLabel(QStringLiteral("0 %"), leftCol);
    m_gpuLoadText->setStyleSheet(QStringLiteral("color: #F4F7FB; font-weight: 500;"));
    gpuUsageHdr->addWidget(m_gpuLoadText);
    m_gpuBar = new SegmentedMeterBar(leftCol);
    m_gpuBar->setSegmentCount(34);
    m_gpuMetaLabel = new QLabel(QStringLiteral("VRAM / Power"), leftCol);
    m_gpuMetaLabel->setObjectName(QStringLiteral("MutedText"));
    leftLay->addLayout(gpuUsageHdr);
    leftLay->addWidget(m_gpuBar);
    leftLay->addWidget(m_gpuMetaLabel);
    leftLay->addStretch();

    // --- Center Column: Radial Clock/Temperature Speedometer ---
    m_heroDial = new HeroDualArcDial(this);
    connect(m_heroDial, &HeroDualArcDial::targetModeToggled, this, [this](HeroDualArcDial::TargetMode mode) {
        m_heroShowGpu = (mode == HeroDualArcDial::TargetMode::Gpu);
        refreshHeroDial(m_lastSnap, m_lastTempUnit);
    });

    // --- Right Column: CC40 Checkboxes alongside Huge RPM + Slanted Fan Bars ---
    auto *rightCol = new QWidget(this);
    rightCol->setMinimumWidth(260);
    rightCol->setMaximumWidth(350);
    auto *rightLay = new QVBoxLayout(rightCol);
    rightLay->setContentsMargins(4, 6, 0, 6);
    rightLay->setSpacing(6);

    auto *fanTopSplit = new QHBoxLayout();
    fanTopSplit->setSpacing(12);

    auto *radioCol = new QVBoxLayout();
    radioCol->setSpacing(9);
    auto *fanBtnGrp = new QButtonGroup(rightCol);
    m_fanAutoRadio = new QRadioButton(QStringLiteral("Automatic"), rightCol);
    m_fanNoiselessRadio = new QRadioButton(QStringLiteral("Noiseless"), rightCol);
    m_fanMaxRadio = new QRadioButton(QStringLiteral("Maximum"), rightCol);
    m_fanCustomRadio = new QRadioButton(QStringLiteral("Custom (50%)"), rightCol);
    fanBtnGrp->addButton(m_fanAutoRadio);
    fanBtnGrp->addButton(m_fanNoiselessRadio);
    fanBtnGrp->addButton(m_fanMaxRadio);
    fanBtnGrp->addButton(m_fanCustomRadio);
    m_fanAutoRadio->setChecked(true);
    radioCol->addWidget(m_fanAutoRadio);
    radioCol->addWidget(m_fanNoiselessRadio);
    radioCol->addWidget(m_fanMaxRadio);
    radioCol->addWidget(m_fanCustomRadio);
    radioCol->addStretch();

    connect(m_fanAutoRadio, &QRadioButton::clicked, this, &OverviewPage::fanAutoRequested);
    connect(m_fanNoiselessRadio, &QRadioButton::clicked, this, [this]() {
        emit fanManualDutyRequested(35, 35, QStringLiteral("noiseless"));
    });
    connect(m_fanMaxRadio, &QRadioButton::clicked, this, [this]() {
        emit fanManualDutyRequested(100, 100, QStringLiteral("max"));
    });
    connect(m_fanCustomRadio, &QRadioButton::clicked, this, [this]() {
        emit fanManualDutyRequested(50, 50, QStringLiteral("custom"));
    });

    auto *rpmCol = new QVBoxLayout();
    rpmCol->setSpacing(10);
    auto makeRpmBlock = [&](QLabel **valOut, const QString &sub) {
        auto *blk = new QVBoxLayout();
        blk->setSpacing(0);
        auto *r = new QHBoxLayout();
        r->setSpacing(4);
        auto *v = new QLabel(QStringLiteral("--"), rightCol);
        v->setObjectName(QStringLiteral("HeroMetricValue"));
        v->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *u = new QLabel(QStringLiteral("RPM"), rightCol);
        u->setObjectName(QStringLiteral("HeroMetricUnit"));
        u->setAlignment(Qt::AlignBottom | Qt::AlignRight);
        r->addStretch();
        r->addWidget(v);
        r->addWidget(u);
        auto *s = new QLabel(sub, rightCol);
        s->setObjectName(QStringLiteral("HeroCyanSub"));
        s->setAlignment(Qt::AlignRight);
        blk->addLayout(r);
        blk->addWidget(s);
        *valOut = v;
        return blk;
    };
    rpmCol->addLayout(makeRpmBlock(&m_cpuFanRpmLabel, QStringLiteral("CPU fan speed")));
    rpmCol->addLayout(makeRpmBlock(&m_gpuFanRpmLabel, QStringLiteral("GPU fan speed")));
    rpmCol->addStretch();

    fanTopSplit->addLayout(radioCol);
    fanTopSplit->addLayout(rpmCol, 1);
    rightLay->addLayout(fanTopSplit);

    rightLay->addSpacing(8);

    auto *cpuFanHdr = new QHBoxLayout();
    cpuFanHdr->addWidget(new QLabel(QStringLiteral("CPU FAN"), rightCol));
    cpuFanHdr->addStretch();
    m_cpuFanDutyBadge = new QLabel(QStringLiteral("0 %"), rightCol);
    m_cpuFanDutyBadge->setStyleSheet(QStringLiteral("color: #F4F7FB; font-weight: 500;"));
    cpuFanHdr->addWidget(m_cpuFanDutyBadge);
    m_cpuFanBar = new SegmentedMeterBar(rightCol);
    m_cpuFanBar->setSegmentCount(34);
    rightLay->addLayout(cpuFanHdr);
    rightLay->addWidget(m_cpuFanBar);

    auto *gpuFanHdr = new QHBoxLayout();
    gpuFanHdr->addWidget(new QLabel(QStringLiteral("GPU FAN"), rightCol));
    gpuFanHdr->addStretch();
    m_gpuFanDutyBadge = new QLabel(QStringLiteral("0 %"), rightCol);
    m_gpuFanDutyBadge->setStyleSheet(QStringLiteral("color: #F4F7FB; font-weight: 500;"));
    gpuFanHdr->addWidget(m_gpuFanDutyBadge);
    m_gpuFanBar = new SegmentedMeterBar(rightCol);
    m_gpuFanBar->setSegmentCount(34);
    rightLay->addLayout(gpuFanHdr);
    rightLay->addWidget(m_gpuFanBar);

    m_fanNoteLabel = new QLabel(rightCol);
    m_fanNoteLabel->setObjectName(QStringLiteral("MutedText"));
    m_fanNoteLabel->setWordWrap(true);
    rightLay->addWidget(m_fanNoteLabel);
    rightLay->addStretch();

    heroRow->addWidget(leftCol, 3);
    heroRow->addWidget(m_heroDial, 5);
    heroRow->addWidget(rightCol, 3);
    root->addLayout(heroRow, 1);

    // 3. Bottom Strip (Flipped cleanly with < / > between 3 sharp dotted boxes and Thermal Timeline)
    m_bottomStack = new QStackedWidget(this);
    m_bottomStack->setFixedHeight(214);

    // --- Bottom Strip Page 0: Memory and storage | GPU switch | Configuration ---
    auto *stripZero = new QWidget(m_bottomStack);
    auto *bottomRow = new QHBoxLayout(stripZero);
    bottomRow->setContentsMargins(0, 0, 0, 0);
    bottomRow->setSpacing(12);

    // Box 1: Memory and storage (bg_mem_gauge open 270-degree dials)
    auto *memCard = new CardWidget(QStringLiteral("Memory and storage"), stripZero);
    auto *ringsRow = new QHBoxLayout();
    m_ramRing = new RingGaugeWidget(QStringLiteral("Memory"), memCard);
    m_storageRing = new RingGaugeWidget(QStringLiteral("Storage"), memCard);
    ringsRow->addWidget(m_ramRing);
    ringsRow->addWidget(m_storageRing);
    memCard->bodyLayout()->addLayout(ringsRow, 1);
    bottomRow->addWidget(memCard, 1);

    // Box 2: GPU switch (sharp square checkboxes matching Figure 5)
    auto *gpuCard = new CardWidget(QStringLiteral("GPU switch"), stripZero);
    gpuCard->setHeaderIcon(QStringLiteral(":/icons/ic_gpu_switch.svg"));
    auto *gpuGrp = new QButtonGroup(gpuCard);
    m_gpuIgpuRadio = new QRadioButton(QStringLiteral("Integrated GPU only (Eco)"), gpuCard);
    m_gpuDynamicRadio = new QRadioButton(QStringLiteral("Dynamic (PRIME Offload)"), gpuCard);
    m_gpuDgpuRadio = new QRadioButton(QStringLiteral("Discrete GPU only (dGPU Launch)"), gpuCard);
    gpuGrp->addButton(m_gpuIgpuRadio);
    gpuGrp->addButton(m_gpuDynamicRadio);
    gpuGrp->addButton(m_gpuDgpuRadio);
    m_gpuSwitchNoteLabel = new QLabel(gpuCard);
    m_gpuSwitchNoteLabel->setObjectName(QStringLiteral("MutedText"));
    m_gpuSwitchNoteLabel->setWordWrap(true);

    connect(m_gpuIgpuRadio, &QRadioButton::clicked, this, [this]() { emit gpuSwitchModeSelected(QStringLiteral("integrated")); });
    connect(m_gpuDynamicRadio, &QRadioButton::clicked, this, [this]() { emit gpuSwitchModeSelected(QStringLiteral("dynamic")); });
    connect(m_gpuDgpuRadio, &QRadioButton::clicked, this, [this]() { emit gpuSwitchModeSelected(QStringLiteral("discrete")); });

    gpuCard->bodyLayout()->addWidget(m_gpuIgpuRadio);
    gpuCard->bodyLayout()->addWidget(m_gpuDynamicRadio);
    gpuCard->bodyLayout()->addWidget(m_gpuDgpuRadio);
    gpuCard->bodyLayout()->addWidget(m_gpuSwitchNoteLabel);
    gpuCard->bodyLayout()->addStretch();
    bottomRow->addWidget(gpuCard, 1);

    // Box 3: Configuration (CC40 icon-switched hatched slider: Blue Light / Brightness / Volume + Battery)
    auto *cfgCard = new CardWidget(QStringLiteral("Configuration"), stripZero);
    cfgCard->setHeaderBadge(QStringLiteral("KDE / PipeWire"), PillTone::Info);

    auto *cfgTitleRow = new QHBoxLayout();
    m_cfgActiveTitle = new QLabel(QStringLiteral("Brightness"), cfgCard);
    m_cfgActiveTitle->setStyleSheet(QStringLiteral("color: #DCE4EE; font-size: 12px; font-weight: 500;"));
    m_cfgActiveValue = new QLabel(QStringLiteral("50 %"), cfgCard);
    m_cfgActiveValue->setStyleSheet(QStringLiteral("color: #00CCFF; font-size: 12px; font-weight: 600;"));
    cfgTitleRow->addWidget(m_cfgActiveTitle);
    cfgTitleRow->addStretch();
    cfgTitleRow->addWidget(m_cfgActiveValue);
    cfgCard->bodyLayout()->addLayout(cfgTitleRow);

    m_cfgSlider = new HatchedSliderWidget(0, 100, cfgCard);
    m_cfgSlider->setValue(50);
    m_cfgSlider->setEdgeLabels(QStringLiteral("0"), QStringLiteral("100"));
    connect(m_cfgSlider, &HatchedSliderWidget::valueChanged, this, [this](int val) {
        if (m_activeConfigMode == 1) {
            m_cachedBrightPct = val;
            m_cfgActiveValue->setText(QStringLiteral("%1 %").arg(val));
        } else if (m_activeConfigMode == 2) {
            m_cachedVolPct = val;
            m_cfgActiveValue->setText(QStringLiteral("%1 %").arg(val));
        }
    });
    connect(m_cfgSlider, &HatchedSliderWidget::sliderReleased, this, [this]() {
        if (m_activeConfigMode == 1) emit screenBrightnessRequested(m_cfgSlider->value());
        else if (m_activeConfigMode == 2) emit audioVolumeRequested(m_cfgSlider->value());
    });
    cfgCard->bodyLayout()->addWidget(m_cfgSlider);

    m_batterySummaryLabel = new QLabel(QStringLiteral("Battery: --"), cfgCard);
    m_batterySummaryLabel->setObjectName(QStringLiteral("MutedText"));
    cfgCard->bodyLayout()->addWidget(m_batterySummaryLabel);

    auto *cfgIconsRow = new QHBoxLayout();
    cfgIconsRow->addStretch();
    auto makeCfgBtn = [&](const QString &iconRes, const QString &tip, int modeIdx) {
        auto *b = new QToolButton(cfgCard);
        b->setIcon(QIcon(iconRes));
        b->setIconSize(QSize(20, 20));
        b->setCheckable(true);
        b->setFixedSize(30, 26);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: none; border-bottom: 2px solid transparent; }"
            "QToolButton:hover { background: #0C1218; }"
            "QToolButton:checked { border-bottom: 2px solid #00CCFF; }"));
        connect(b, &QToolButton::clicked, this, [this, modeIdx]() { setConfigControlMode(modeIdx); });
        return b;
    };
    m_cfgBlueBtn = makeCfgBtn(QStringLiteral(":/icons/ic_blue_light.svg"), QStringLiteral("Blue light filter (KDE Night Light)"), 0);
    m_cfgBrightBtn = makeCfgBtn(QStringLiteral(":/icons/ic_brightness.svg"), QStringLiteral("Screen Brightness"), 1);
    m_cfgVolBtn = makeCfgBtn(QStringLiteral(":/icons/ic_volume.svg"), QStringLiteral("Audio Volume"), 2);
    m_cfgBrightBtn->setChecked(true);
    cfgIconsRow->addWidget(m_cfgBlueBtn);
    cfgIconsRow->addWidget(m_cfgBrightBtn);
    cfgIconsRow->addWidget(m_cfgVolBtn);
    cfgCard->bodyLayout()->addLayout(cfgIconsRow);
    bottomRow->addWidget(cfgCard, 1);

    m_bottomStack->addWidget(stripZero);

    // --- Bottom Strip Page 1: Live Thermal Timeline ---
    auto *chartCard = new CardWidget(QStringLiteral("Live Thermal Timeline (CPU / dGPU / NVMe)"), m_bottomStack);
    m_tempChart = new TelemetryChartWidget(chartCard);
    chartCard->bodyLayout()->addWidget(m_tempChart, 1);
    m_bottomStack->addWidget(chartCard);

    root->addWidget(m_bottomStack);

    // 4. Corner < / > Pager matching Figure 1 bottom bar
    auto *pagerRow = new QHBoxLayout();
    m_prevStripBtn = new QPushButton(QStringLiteral("<  System Cards"), this);
    m_prevStripBtn->setObjectName(QStringLiteral("ArrowPagerBtn"));
    m_prevStripBtn->setCursor(Qt::PointingHandCursor);
    m_pageDotsLabel = new QLabel(QStringLiteral("Page 1 / 2  (Click > for Thermal Timeline)"), this);
    m_pageDotsLabel->setObjectName(QStringLiteral("MutedText"));
    m_pageDotsLabel->setAlignment(Qt::AlignCenter);
    m_nextStripBtn = new QPushButton(QStringLiteral("Thermal Chart  >"), this);
    m_nextStripBtn->setObjectName(QStringLiteral("ArrowPagerBtn"));
    m_nextStripBtn->setCursor(Qt::PointingHandCursor);

    connect(m_prevStripBtn, &QPushButton::clicked, this, [this]() {
        m_bottomStack->setCurrentIndex(0);
        m_pageDotsLabel->setText(QStringLiteral("Page 1 / 2  (Click > for Thermal Timeline)"));
    });
    connect(m_nextStripBtn, &QPushButton::clicked, this, [this]() {
        m_bottomStack->setCurrentIndex(1);
        m_pageDotsLabel->setText(QStringLiteral("Page 2 / 2  (Live Thermal Timeline)"));
    });

    pagerRow->addWidget(m_prevStripBtn);
    pagerRow->addStretch();
    pagerRow->addWidget(m_pageDotsLabel);
    pagerRow->addStretch();
    pagerRow->addWidget(m_nextStripBtn);
    root->addLayout(pagerRow);
}

void OverviewPage::setConfigControlMode(int modeIndex) {
    m_activeConfigMode = modeIndex;
    m_cfgBlueBtn->setChecked(modeIndex == 0);
    m_cfgBrightBtn->setChecked(modeIndex == 1);
    m_cfgVolBtn->setChecked(modeIndex == 2);

    if (modeIndex == 0) {
        m_cfgActiveTitle->setText(QStringLiteral("Blue light filter"));
        m_cfgActiveValue->setText(m_cachedNightText);
        m_cfgSlider->setEnabled(false);
        m_cfgSlider->setRange(0, 100);
        m_cfgSlider->setValue(50);
    } else if (modeIndex == 1) {
        m_cfgActiveTitle->setText(QStringLiteral("Brightness"));
        m_cfgActiveValue->setText(QStringLiteral("%1 %").arg(m_cachedBrightPct));
        m_cfgSlider->setEnabled(true);
        m_cfgSlider->setRange(0, 100);
        m_cfgSlider->setEdgeLabels(QStringLiteral("0"), QStringLiteral("100"));
        const QSignalBlocker bs(m_cfgSlider);
        m_cfgSlider->setValue(m_cachedBrightPct);
    } else {
        m_cfgActiveTitle->setText(QStringLiteral("Volume"));
        m_cfgActiveValue->setText(QStringLiteral("%1 %").arg(m_cachedVolPct));
        m_cfgSlider->setEnabled(true);
        m_cfgSlider->setRange(0, 100);
        m_cfgSlider->setEdgeLabels(QStringLiteral("0"), QStringLiteral("100"));
        const QSignalBlocker bs(m_cfgSlider);
        m_cfgSlider->setValue(m_cachedVolPct);
    }
}

void OverviewPage::refreshHeroDial(const SystemSnapshot &snap, const QString &tempUnit) {
    if (!m_heroShowGpu) {
        const double clk = snap.cpu.avgFreqMHz;
        const double tmp = snap.cpu.tempAvailable ? displayTempValue(snap.cpu.packageTempC, tempUnit) : 0.0;
        m_heroDial->setTargetMode(HeroDualArcDial::TargetMode::Cpu);
        m_heroDial->setTelemetry(clk, std::max(4400.0, snap.cpu.maxFreqMHz), tmp,
                                 m_cachedCpuName.isEmpty() ? QStringLiteral("CPU") : m_cachedCpuName,
                                 formatTemp(snap.cpu.packageTempC, tempUnit));
    } else {
        const bool switchAllowed = GpuManager::isGpuSwitchingAllowedForProfile(snap.powerProfile.activeProfile);
        const bool gpuActive = switchAllowed && snap.gpu.nvidiaAvailable;
        const double clk = gpuActive ? snap.gpu.clockGraphicsMHz : 0.0;
        const double tmp = gpuActive && snap.gpu.tempAvailable ? displayTempValue(snap.gpu.tempC, tempUnit) : 0.0;
        m_heroDial->setTargetMode(HeroDualArcDial::TargetMode::Gpu);
        m_heroDial->setTelemetry(clk, std::max(1800.0, static_cast<double>(snap.gpu.clockMaxGraphicsMHz)), tmp,
                                 snap.gpu.name,
                                 gpuActive ? formatTemp(snap.gpu.tempC, tempUnit)
                                           : (!switchAllowed ? QStringLiteral("Quiet (Disabled)") : QStringLiteral("Idle")));
    }
}

void OverviewPage::setFanOverrideState(bool manualActive, const QString &modeName) {
    const QSignalBlocker b1(m_fanAutoRadio), b2(m_fanNoiselessRadio), b3(m_fanMaxRadio), b4(m_fanCustomRadio);
    if (!manualActive || modeName == QStringLiteral("auto")) m_fanAutoRadio->setChecked(true);
    else if (modeName == QStringLiteral("noiseless")) m_fanNoiselessRadio->setChecked(true);
    else if (modeName == QStringLiteral("max")) m_fanMaxRadio->setChecked(true);
    else m_fanCustomRadio->setChecked(true);
}

void OverviewPage::updateData(const SystemSnapshot &snap, const QList<TempHistoryPoint> &history,
                              const HardwareCapabilities &caps, const AppSettings &settings) {
    m_lastSnap = snap;
    m_lastTempUnit = settings.temperatureUnit;

    m_cachedCpuName = !snap.cpu.modelName.isEmpty() ? snap.cpu.modelName
                    : (!caps.cpuModel.isEmpty() ? caps.cpuModel : QStringLiteral("CPU"));
    if (snap.cpu.coreCount > 0) {
        m_cpuModelLine->setText(QStringLiteral("%1 (%2 Threads)").arg(m_cachedCpuName).arg(snap.cpu.coreCount));
    } else {
        m_cpuModelLine->setText(m_cachedCpuName);
    }
    if (!snap.gpu.name.isEmpty()) {
        m_cachedDgpuName = snap.gpu.name;
        m_gpuModelLine->setText(snap.gpu.name);
    } else if (!caps.dgpuLabel.isEmpty()) {
        m_cachedDgpuName = caps.dgpuLabel;
        m_gpuModelLine->setText(caps.dgpuLabel);
    } else if (!snap.gpu.igpuName.isEmpty()) {
        m_gpuModelLine->setText(snap.gpu.igpuName);
    }

    if (snap.cpu.available) {
        m_cpuClockHero->setText(QString::number(qRound(snap.cpu.avgFreqMHz)));
        m_cpuTempHero->setText(snap.cpu.tempAvailable ? QString::number(qRound(displayTempValue(snap.cpu.packageTempC, settings.temperatureUnit))) : QStringLiteral("--"));
        m_cpuLoadText->setText(QStringLiteral("%1 %").arg(qRound(snap.cpu.utilizationPercent)));
        m_cpuBar->setFraction(snap.cpu.utilizationPercent / 100.0, tempAccent(snap.cpu.packageTempC));
        const QString pwr = snap.cpu.powerAvailable ? QStringLiteral("%1 W").arg(snap.cpu.powerWatts, 0, 'f', 1) : QStringLiteral("RAPL locked");
        m_cpuMetaLabel->setText(QStringLiteral("%1 • EPP: %2").arg(pwr, snap.cpu.epp.isEmpty() ? snap.cpu.governor : snap.cpu.epp));
    }

    const bool switchAllowed = GpuManager::isGpuSwitchingAllowedForProfile(snap.powerProfile.activeProfile);
    const QString effGpuMode = GpuManager::effectiveSwitchModeForProfile(snap.powerProfile.activeProfile, settings.gpuSwitchMode);

    if (switchAllowed && effGpuMode != QStringLiteral("integrated") && snap.gpu.nvidiaAvailable) {
        m_gpuClockHero->setText(QString::number(snap.gpu.clockGraphicsMHz));
        m_gpuTempHero->setText(snap.gpu.tempAvailable ? QString::number(qRound(displayTempValue(snap.gpu.tempC, settings.temperatureUnit))) : QStringLiteral("--"));
        m_gpuLoadText->setText(QStringLiteral("%1 %").arg(snap.gpu.utilizationGpuPercent));
        m_gpuBar->setFraction(snap.gpu.utilizationGpuPercent / 100.0, tempAccent(snap.gpu.tempC));
        const QString pwr = snap.gpu.powerAvailable ? QStringLiteral("%1 W").arg(snap.gpu.powerAvgWatts, 0, 'f', 1) : QStringLiteral("N/A");
        m_gpuMetaLabel->setText(QStringLiteral("VRAM %1/%2 MiB • %3")
                                    .arg(snap.gpu.memoryUsedMiB).arg(snap.gpu.memoryTotalMiB).arg(pwr));
    } else {
        m_gpuClockHero->setText(QStringLiteral("--"));
        m_gpuTempHero->setText(QStringLiteral("--"));
        m_gpuLoadText->setText(!switchAllowed ? QStringLiteral("Disabled")
                             : (effGpuMode == QStringLiteral("integrated") ? QStringLiteral("iGPU Only")
                             : (snap.gpu.skippedDueToSuspend ? QStringLiteral("D3cold") : QStringLiteral("Idle"))));
        m_gpuBar->setFraction(0.0, QColor(0x52, 0x5B, 0x68));
        m_gpuMetaLabel->setText(!switchAllowed
            ? QStringLiteral("Disabled in Quiet mode (Integrated GPU only)")
            : snap.gpu.nvidiaStatusMessage);
    }

    refreshHeroDial(snap, settings.temperatureUnit);

    const bool fanWriteUnlocked = caps.manualFanControlAllowed && snap.fan.manualControlSupported;
    m_fanAutoRadio->setEnabled(fanWriteUnlocked);
    m_fanNoiselessRadio->setEnabled(fanWriteUnlocked);
    m_fanMaxRadio->setEnabled(fanWriteUnlocked);
    m_fanCustomRadio->setEnabled(fanWriteUnlocked);

    if (snap.fan.rpmAvailable) {
        m_fanPill->setStatus(fanWriteUnlocked ? QStringLiteral("Watchdog Armed") : QStringLiteral("Auto (%1)").arg(snap.fan.modeLabel),
                             fanWriteUnlocked ? PillTone::Info : PillTone::Success);
        m_cpuFanRpmLabel->setText(QString::number(snap.fan.cpuFanAvailable ? snap.fan.cpuFanRpm : snap.fan.rpm));
        const int cpuDuty = snap.fan.cpuDutyPercent >= 0 ? snap.fan.cpuDutyPercent : qRound((snap.fan.cpuFanRpm / 6000.0) * 100.0);
        m_cpuFanDutyBadge->setText(QStringLiteral("%1 %").arg(cpuDuty));
        m_cpuFanBar->setValue(cpuDuty, QColor(0x00, 0xCC, 0xFF));

        if (snap.fan.gpuFanAvailable) {
            m_gpuFanRpmLabel->setText(QString::number(snap.fan.gpuFanRpm));
            const int gpuDuty = snap.fan.gpuDutyPercent >= 0 ? snap.fan.gpuDutyPercent : qRound((snap.fan.gpuFanRpm / 6000.0) * 100.0);
            m_gpuFanDutyBadge->setText(QStringLiteral("%1 %").arg(gpuDuty));
            m_gpuFanBar->setValue(gpuDuty, QColor(0x00, 0xCC, 0xFF));
        } else {
            m_gpuFanRpmLabel->setText(QStringLiteral("--"));
            m_gpuFanDutyBadge->setText(QStringLiteral("--"));
            m_gpuFanBar->setValue(0);
        }
    } else {
        m_fanPill->setStatus(QStringLiteral("Locked (Auto)"), PillTone::Warning);
        m_cpuFanRpmLabel->setText(QStringLiteral("--"));
        m_gpuFanRpmLabel->setText(QStringLiteral("--"));
    }
    m_fanNoteLabel->setText(fanWriteUnlocked
        ? QStringLiteral("Watchdog armed: >=25% floor, >=85°C boost, >=90°C auto.")
        : caps.fanSafetyExplanation);

    if (snap.memory.available) {
        m_ramRing->setReading(snap.memory.usedPercent,
                              QStringLiteral("%1%").arg(qRound(snap.memory.usedPercent)),
                              QStringLiteral("%1 / %2 GiB").arg(snap.memory.usedGiB, 0, 'f', 1).arg(snap.memory.totalGiB, 0, 'f', 1));
    }
    if (snap.memory.storageAvailable) {
        m_storageRing->setReading(snap.memory.storageUsedPercent,
                                  QStringLiteral("%1%").arg(qRound(snap.memory.storageUsedPercent)),
                                  QStringLiteral("%1 / %2 GiB").arg(snap.memory.storageUsedGiB, 0, 'f', 0).arg(snap.memory.storageTotalGiB, 0, 'f', 0));
    }

    m_gpuIgpuRadio->setEnabled(switchAllowed);
    m_gpuDynamicRadio->setEnabled(switchAllowed);
    m_gpuDgpuRadio->setEnabled(switchAllowed);
    {
        const QSignalBlocker b1(m_gpuIgpuRadio), b2(m_gpuDynamicRadio), b3(m_gpuDgpuRadio);
        if (effGpuMode == QStringLiteral("integrated")) m_gpuIgpuRadio->setChecked(true);
        else if (effGpuMode == QStringLiteral("discrete")) m_gpuDgpuRadio->setChecked(true);
        else m_gpuDynamicRadio->setChecked(true);
    }
    if (!switchAllowed) {
        m_gpuSwitchNoteLabel->setText(QStringLiteral("Quiet mode locks GPU Switch to Integrated GPU only (Intel UHD). Switch to Entertainment or Performance to change GPU mode."));
    } else {
        const QString modeDesc = effGpuMode == QStringLiteral("integrated") ? QStringLiteral("Integrated GPU only")
                               : (effGpuMode == QStringLiteral("discrete") ? QStringLiteral("Discrete GPU only") : QStringLiteral("Dynamic (PRIME)"));
        m_gpuSwitchNoteLabel->setText(QStringLiteral("Active: %1 — %2").arg(modeDesc, snap.gpu.muxExplanation));
    }

    if (snap.quickControls.brightnessAvailable) m_cachedBrightPct = snap.quickControls.brightnessPercent;
    if (snap.quickControls.volumeAvailable) m_cachedVolPct = snap.quickControls.volumePercent;
    m_cachedNightText = snap.quickControls.nightLightAvailable
        ? QStringLiteral("%1 (%2 K)").arg(snap.quickControls.nightLightActive ? QStringLiteral("On") : QStringLiteral("Off"))
                                     .arg(snap.quickControls.nightLightTempK)
        : QStringLiteral("Off (6500 K)");

    if (!m_cfgSlider->isSliderDown()) {
        setConfigControlMode(m_activeConfigMode);
    }

    if (snap.battery.present) {
        const QString limitTxt = snap.battery.flexiEnabled
            ? QStringLiteral(" • FlexiCharger %1–%2%").arg(snap.battery.chargeStartPercent).arg(snap.battery.chargeStopPercent)
            : QString();
        m_batterySummaryLabel->setText(QStringLiteral("Battery: %1% (%2 • %3%4)")
            .arg(snap.battery.capacityPercent)
            .arg(snap.battery.status,
                 snap.battery.acOnline ? QStringLiteral("AC Online") : QStringLiteral("Battery"),
                 limitTxt));
    }

    ChartSeries cpuS{QStringLiteral("CPU"), QColor(0x00, 0xCC, 0xFF), {}};
    ChartSeries gpuS{QStringLiteral("dGPU"), QColor(0x00, 0xFF, 0x53), {}};
    ChartSeries nvmeS{QStringLiteral("NVMe"), QColor(0xFF, 0xB8, 0x00), {}};
    for (const auto &pt : history) {
        if (pt.hasCpu) cpuS.values.append(displayTempValue(pt.cpuTempC, settings.temperatureUnit));
        if (pt.hasGpu) gpuS.values.append(displayTempValue(pt.gpuTempC, settings.temperatureUnit));
        if (pt.hasNvme) nvmeS.values.append(displayTempValue(pt.nvmeTempC, settings.temperatureUnit));
    }
    m_tempChart->setSeries({cpuS, gpuS, nvmeS},
                           displayTempValue(25.0, settings.temperatureUnit),
                           displayTempValue(100.0, settings.temperatureUnit),
                           tempUnitSuffix(settings.temperatureUnit));
}

// ===================== CoolingPage =====================

CoolingPage::CoolingPage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    auto *topRow = new QHBoxLayout();
    topRow->setSpacing(12);

    auto *summaryCard = new CardWidget(QStringLiteral("Live Thermals & Fan Telemetry"), this);
    summaryCard->setHeaderIcon(QStringLiteral(":/icons/ic_fan.svg"));
    m_thermalPill = new StatusPill(QStringLiteral("Normal"), PillTone::Success, summaryCard);
    m_cpuTempLabel = new QLabel(QStringLiteral("CPU: --"), summaryCard);
    m_gpuTempLabel = new QLabel(QStringLiteral("dGPU: --"), summaryCard);
    m_cpuTempLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 300; color: #F4F7FB;"));
    m_gpuTempLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 300; color: #F4F7FB;"));
    m_fanRpmLabel = new QLabel(QStringLiteral("Fan RPM: probing..."), summaryCard);
    m_fanRpmLabel->setStyleSheet(QStringLiteral("color: #00CCFF; font-weight: 500;"));
    m_coolingStatusLabel = new QLabel(summaryCard);
    m_coolingStatusLabel->setObjectName(QStringLiteral("MutedText"));
    m_coolingStatusLabel->setWordWrap(true);

    auto *tHeader = new QHBoxLayout();
    tHeader->addWidget(m_cpuTempLabel);
    tHeader->addSpacing(18);
    tHeader->addWidget(m_gpuTempLabel);
    tHeader->addStretch();
    tHeader->addWidget(m_thermalPill);

    auto *gaugesRow = new QHBoxLayout();
    m_cpuFanGauge = new ArcGaugeWidget(QStringLiteral("CPU Fan (FAN1)"), summaryCard);
    m_gpuFanGauge = new ArcGaugeWidget(QStringLiteral("GPU Fan (FAN2)"), summaryCard);
    gaugesRow->addWidget(m_cpuFanGauge);
    gaugesRow->addWidget(m_gpuFanGauge);

    summaryCard->bodyLayout()->addLayout(tHeader);
    summaryCard->bodyLayout()->addWidget(m_fanRpmLabel);
    summaryCard->bodyLayout()->addLayout(gaugesRow);
    summaryCard->bodyLayout()->addWidget(m_coolingStatusLabel);

    m_safetyCard = new CardWidget(QStringLiteral("FAN Speed Control & Watchdog"), this);
    m_safetyCard->setHeaderBadge(QStringLiteral("Watchdog"), PillTone::Info);

    auto *modeGrid = new QGridLayout();
    auto *mg = new QButtonGroup(m_safetyCard);
    m_modeAuto = new QRadioButton(QStringLiteral("Automatic (BIOS EC)"), m_safetyCard);
    m_modeNoiseless = new QRadioButton(QStringLiteral("Noiseless (35% Floor)"), m_safetyCard);
    m_modeMax = new QRadioButton(QStringLiteral("Maximum (100% Blast)"), m_safetyCard);
    m_modeCustom = new QRadioButton(QStringLiteral("Custom Duty"), m_safetyCard);
    mg->addButton(m_modeAuto); mg->addButton(m_modeNoiseless);
    mg->addButton(m_modeMax);  mg->addButton(m_modeCustom);
    m_modeAuto->setChecked(true);
    modeGrid->addWidget(m_modeAuto, 0, 0);
    modeGrid->addWidget(m_modeNoiseless, 0, 1);
    modeGrid->addWidget(m_modeMax, 1, 0);
    modeGrid->addWidget(m_modeCustom, 1, 1);
    m_safetyCard->bodyLayout()->addLayout(modeGrid);

    m_lockedFanSlider = new HatchedSliderWidget(25, 100, m_safetyCard);
    m_lockedFanSlider->setValue(50);
    m_lockedFanSlider->setEdgeLabels(QStringLiteral("25%"), QStringLiteral("100%"));
    m_fanDutyPreviewLabel = new QLabel(QStringLiteral("50%"), m_safetyCard);
    m_fanDutyPreviewLabel->setStyleSheet(QStringLiteral("color: #00CCFF; font-weight: 500;"));
    m_fanSafetyReason = new QLabel(m_safetyCard);
    m_fanSafetyReason->setWordWrap(true);
    m_fanFeedbackLabel = new QLabel(m_safetyCard);
    m_fanFeedbackLabel->setWordWrap(true);

    connect(m_modeAuto, &QRadioButton::clicked, this, &CoolingPage::fanAutoRequested);
    connect(m_modeNoiseless, &QRadioButton::clicked, this, [this]() {
        emit fanManualDutyRequested(35, 35, QStringLiteral("noiseless"));
    });
    connect(m_modeMax, &QRadioButton::clicked, this, [this]() {
        emit fanManualDutyRequested(100, 100, QStringLiteral("max"));
    });
    connect(m_modeCustom, &QRadioButton::clicked, this, [this]() {
        const int v = m_lockedFanSlider->value();
        emit fanManualDutyRequested(v, v, QStringLiteral("custom"));
    });
    connect(m_lockedFanSlider, &HatchedSliderWidget::valueChanged, this, [this](int) {
        refreshCustomSliderPreview(m_lastManualUnlocked);
    });
    connect(m_lockedFanSlider, &HatchedSliderWidget::sliderReleased, this, [this]() {
        if (m_lastManualUnlocked) {
            const int v = m_lockedFanSlider->value();
            emit fanManualDutyRequested(v, v, QStringLiteral("custom"));
        }
    });

    auto *sliderHdr = new QHBoxLayout();
    sliderHdr->addWidget(new QLabel(QStringLiteral("Manual Fan Duty (Safe 25%–100%):"), m_safetyCard));
    sliderHdr->addStretch();
    sliderHdr->addWidget(m_fanDutyPreviewLabel);
    m_safetyCard->bodyLayout()->addLayout(sliderHdr);
    m_safetyCard->bodyLayout()->addWidget(m_lockedFanSlider);
    m_safetyCard->bodyLayout()->addWidget(m_fanSafetyReason);
    m_safetyCard->bodyLayout()->addWidget(m_fanFeedbackLabel);

    topRow->addWidget(summaryCard, 1);
    topRow->addWidget(m_safetyCard, 1);
    root->addLayout(topRow);

    auto *chartsRow = new QHBoxLayout();
    chartsRow->setSpacing(12);
    auto *tempHistCard = new CardWidget(QStringLiteral("Temperature History"), this);
    m_historyChart = new TelemetryChartWidget(tempHistCard);
    tempHistCard->bodyLayout()->addWidget(m_historyChart);
    auto *fanHistCard = new CardWidget(QStringLiteral("Fan RPM History"), this);
    m_fanHistoryChart = new TelemetryChartWidget(fanHistCard);
    fanHistCard->bodyLayout()->addWidget(m_fanHistoryChart);
    chartsRow->addWidget(tempHistCard, 1);
    chartsRow->addWidget(fanHistCard, 1);
    root->addLayout(chartsRow);

    auto *sensorCard = new CardWidget(QStringLiteral("Hardware Thermal Sensors"), this);
    m_sensorTable = new QTableWidget(0, 4, sensorCard);
    m_sensorTable->setHorizontalHeaderLabels({QStringLiteral("Source"), QStringLiteral("Sensor"), QStringLiteral("Temp"), QStringLiteral("Critical")});
    m_sensorTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_sensorTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_sensorTable->setMinimumHeight(150);
    sensorCard->bodyLayout()->addWidget(m_sensorTable);
    root->addWidget(sensorCard);
}

void CoolingPage::updateData(const SystemSnapshot &snap, const QList<TempHistoryPoint> &history,
                             const HardwareCapabilities &caps, const QString &tempUnit) {
    const double maxT = std::max(snap.cpu.tempAvailable ? snap.cpu.packageTempC : 0.0,
                                 snap.gpu.nvidiaAvailable ? snap.gpu.tempC : 0.0);
    if (maxT >= 85.0) m_thermalPill->setStatus(QStringLiteral("Hot"), PillTone::Danger);
    else if (maxT >= 72.0) m_thermalPill->setStatus(QStringLiteral("Warm"), PillTone::Warning);
    else m_thermalPill->setStatus(QStringLiteral("Healthy"), PillTone::Success);

    m_cpuTempLabel->setText(QStringLiteral("CPU: %1").arg(snap.cpu.tempAvailable ? formatTemp(snap.cpu.packageTempC, tempUnit) : QStringLiteral("N/A")));
    m_gpuTempLabel->setText(QStringLiteral("dGPU: %1").arg(snap.gpu.nvidiaAvailable ? formatTemp(snap.gpu.tempC, tempUnit) : QStringLiteral("Idle")));

    if (snap.fan.rpmAvailable) {
        const QString cpuStr = snap.fan.cpuFanAvailable
            ? QStringLiteral("CPU %1 RPM (%2%)").arg(snap.fan.cpuFanRpm).arg(snap.fan.cpuDutyPercent >= 0 ? snap.fan.cpuDutyPercent : 0)
            : QStringLiteral("%1 RPM").arg(snap.fan.rpm);
        const QString gpuStr = snap.fan.gpuFanAvailable
            ? QStringLiteral(" • GPU %1 RPM (%2%)").arg(snap.fan.gpuFanRpm).arg(snap.fan.gpuDutyPercent >= 0 ? snap.fan.gpuDutyPercent : 0)
            : QString();
        m_fanRpmLabel->setText(QStringLiteral("%1%2 [%3]").arg(cpuStr, gpuStr, snap.fan.backendName));
    } else {
        m_fanRpmLabel->setText(snap.fan.statusMessage);
    }
    m_coolingStatusLabel->setText(snap.fan.statusMessage);

    if (snap.fan.cpuFanAvailable) {
        m_cpuFanGauge->setValue(snap.fan.cpuFanRpm, 6000.0, QString::number(snap.fan.cpuFanRpm),
                                QStringLiteral("RPM • %1%").arg(snap.fan.cpuDutyPercent >= 0 ? snap.fan.cpuDutyPercent : 0));
    } else {
        m_cpuFanGauge->setUnavailable(QStringLiteral("alg_fan unloaded"));
    }
    if (snap.fan.gpuFanAvailable) {
        m_gpuFanGauge->setValue(snap.fan.gpuFanRpm, 6000.0, QString::number(snap.fan.gpuFanRpm),
                                QStringLiteral("RPM • %1%").arg(snap.fan.gpuDutyPercent >= 0 ? snap.fan.gpuDutyPercent : 0));
    } else {
        m_gpuFanGauge->setUnavailable(QStringLiteral("No GPU sensor"));
    }

    const bool fanWriteUnlocked = caps.manualFanControlAllowed && snap.fan.manualControlSupported;
    m_lastManualUnlocked = fanWriteUnlocked;
    m_modeAuto->setEnabled(fanWriteUnlocked);
    m_modeNoiseless->setEnabled(fanWriteUnlocked);
    m_modeMax->setEnabled(fanWriteUnlocked);
    m_modeCustom->setEnabled(fanWriteUnlocked);
    m_lockedFanSlider->setEnabled(fanWriteUnlocked);

    m_safetyCard->setHeaderBadge(fanWriteUnlocked ? QStringLiteral("Watchdog Armed") : QStringLiteral("Locked"),
                                 fanWriteUnlocked ? PillTone::Info : PillTone::Warning);
    if (!fanWriteUnlocked) {
        setFanOverrideState(false, QStringLiteral("auto"), m_lockedFanSlider->value());
    }
    refreshCustomSliderPreview(fanWriteUnlocked);

    m_fanSafetyReason->setText(caps.fanSafetyExplanation);
    m_fanSafetyReason->setStyleSheet(fanWriteUnlocked ? QStringLiteral("color: #00FF53;") : QStringLiteral("color: #FFB800;"));

    ChartSeries cpuS{QStringLiteral("CPU"), QColor(0x00, 0xCC, 0xFF), {}};
    ChartSeries gpuS{QStringLiteral("dGPU"), QColor(0x00, 0xFF, 0x53), {}};
    ChartSeries nvmeS{QStringLiteral("NVMe"), QColor(0xFF, 0xB8, 0x00), {}};
    ChartSeries fan1S{QStringLiteral("CPU Fan"), QColor(0x00, 0xCC, 0xFF), {}};
    ChartSeries fan2S{QStringLiteral("GPU Fan"), QColor(0x00, 0xFF, 0x53), {}};
    for (const auto &pt : history) {
        if (pt.hasCpu) cpuS.values.append(displayTempValue(pt.cpuTempC, tempUnit));
        if (pt.hasGpu) gpuS.values.append(displayTempValue(pt.gpuTempC, tempUnit));
        if (pt.hasNvme) nvmeS.values.append(displayTempValue(pt.nvmeTempC, tempUnit));
        if (pt.hasCpuFanRpm) fan1S.values.append(static_cast<double>(pt.cpuFanRpm));
        if (pt.hasGpuFanRpm) fan2S.values.append(static_cast<double>(pt.gpuFanRpm));
    }
    m_historyChart->setSeries({cpuS, gpuS, nvmeS}, displayTempValue(25.0, tempUnit), displayTempValue(100.0, tempUnit), tempUnitSuffix(tempUnit));
    m_fanHistoryChart->setSeries({fan1S, fan2S}, 0.0, 6000.0, QStringLiteral(" RPM"));

    m_sensorTable->setRowCount(snap.thermals.size());
    for (int i = 0; i < snap.thermals.size(); ++i) {
        const auto &t = snap.thermals.at(i);
        m_sensorTable->setItem(i, 0, new QTableWidgetItem(t.source));
        m_sensorTable->setItem(i, 1, new QTableWidgetItem(t.label));
        m_sensorTable->setItem(i, 2, new QTableWidgetItem(formatTemp(t.tempC, tempUnit)));
        m_sensorTable->setItem(i, 3, new QTableWidgetItem(t.hasCrit ? formatTemp(t.critC, tempUnit) : QStringLiteral("—")));
    }
}

void CoolingPage::refreshCustomSliderPreview(bool unlocked) {
    const int pct = m_lockedFanSlider->value();
    const int raw = FanController::percentToRawDuty(pct);
    m_fanDutyPreviewLabel->setText(QStringLiteral("%1% (SCMD 0x68 raw 0x%2 • %3)")
        .arg(pct).arg(raw, 2, 16, QLatin1Char('0')).arg(unlocked ? QStringLiteral("15s Watchdog") : QStringLiteral("Locked")));
}

void CoolingPage::setFanOverrideState(bool manualActive, const QString &modeName, int targetPercent) {
    m_manualActive = manualActive;
    m_activeModeName = modeName;
    const QSignalBlocker b1(m_modeAuto), b2(m_modeNoiseless), b3(m_modeMax), b4(m_modeCustom);
    if (!manualActive || modeName == QStringLiteral("auto")) m_modeAuto->setChecked(true);
    else if (modeName == QStringLiteral("noiseless")) m_modeNoiseless->setChecked(true);
    else if (modeName == QStringLiteral("max")) m_modeMax->setChecked(true);
    else m_modeCustom->setChecked(true);
    if (!m_lockedFanSlider->isSliderDown() && targetPercent >= 25 && targetPercent <= 100) {
        const QSignalBlocker bs(m_lockedFanSlider);
        m_lockedFanSlider->setValue(targetPercent);
    }
    refreshCustomSliderPreview(m_lastManualUnlocked);
}

void CoolingPage::setFanActionFeedback(const QString &msg, bool isError) {
    m_fanFeedbackLabel->setText(msg);
    m_fanFeedbackLabel->setStyleSheet(isError ? QStringLiteral("color: #FF5C54;") : QStringLiteral("color: #00FF53;"));
}

// ===================== RgbPage (Windows CC40 Figure 14 & 15 LED Keyboard) =====================

RgbPage::RgbPage(QWidget *parent)
    : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    // 1. Top status header
    auto *hdrRow = new QHBoxLayout();
    m_rgbPill = new StatusPill(QStringLiteral("Probing"), PillTone::Muted, this);
    m_backendLabel = new QLabel(QStringLiteral("CLV0001 /dev/alg_rgb"), this);
    m_backendLabel->setStyleSheet(QStringLiteral("font-weight: 500; font-size: 13px; color: #F4F7FB;"));
    m_stateLabel = new QLabel(this);
    m_stateLabel->setStyleSheet(QStringLiteral("color: #00CCFF; font-size: 12px;"));
    m_liveFrameDot = new QLabel(this);
    m_liveFrameDot->setFixedSize(18, 18);
    m_liveFrameDot->setStyleSheet(QStringLiteral("background-color: #00CCFF; border: 1px solid #00CCFF; border-radius: 0px;"));

    hdrRow->addWidget(m_rgbPill);
    hdrRow->addWidget(m_backendLabel);
    hdrRow->addStretch();
    hdrRow->addWidget(m_stateLabel);
    hdrRow->addSpacing(8);
    hdrRow->addWidget(new QLabel(QStringLiteral("Live Frame:"), this));
    hdrRow->addWidget(m_liveFrameDot);
    root->addLayout(hdrRow);

    // 2. Upper Split: Left interactive notebook glow preview + Zone selector | Right Color Swatches & Zone Controls
    auto *upperSplit = new QHBoxLayout();
    upperSplit->setSpacing(14);

    auto *previewCol = new QVBoxLayout();
    m_chassisPreviewLabel = new QLabel(this);
    m_chassisPreviewLabel->setAlignment(Qt::AlignCenter);
    m_chassisPreviewLabel->setMinimumSize(390, 215);
    m_chassisPreviewLabel->setPixmap(renderLaptopRgbPreview(m_selectedColor, true, 2, m_activeZoneHex));
    previewCol->addWidget(m_chassisPreviewLabel, 1);

    // CC40 Figure 14 horizontal zone bar: Section 1 | Section 2 | Section 3 | Light Bar | Logo
    auto *zoneTabRow = new QHBoxLayout();
    zoneTabRow->setSpacing(4);
    m_zoneCombo = new QComboBox(this);
    for (const QString &z : RgbController::supportedZones()) {
        m_zoneCombo->addItem(formatZoneLabel(z), z);
        const QString shortTxt = z == QStringLiteral("0xf0") ? QStringLiteral("Section 1")
                               : z == QStringLiteral("0xf1") ? QStringLiteral("Section 2")
                               : z == QStringLiteral("0xf2") ? QStringLiteral("Section 3")
                               : z == QStringLiteral("0xf3") ? QStringLiteral("Light Bar")
                                                             : QStringLiteral("Logo");
        auto *zb = new QPushButton(shortTxt, this);
        zb->setObjectName(QStringLiteral("PresetChip"));
        zb->setCheckable(true);
        zb->setProperty("zoneHex", z);
        connect(zb, &QPushButton::clicked, this, [this, z]() {
            m_activeZoneHex = z;
            const int idx = m_zoneCombo->findData(z);
            if (idx >= 0) m_zoneCombo->setCurrentIndex(idx);
            for (auto *b : m_zoneSectionBtns) b->setChecked(b->property("zoneHex").toString() == z);
            m_chassisPreviewLabel->setPixmap(renderLaptopRgbPreview(m_selectedColor, true, m_algBrightnessSlider->value(), m_activeZoneHex));
        });
        m_zoneSectionBtns.append(zb);
        zoneTabRow->addWidget(zb);
    }
    if (!m_zoneSectionBtns.isEmpty()) m_zoneSectionBtns.first()->setChecked(true);
    previewCol->addLayout(zoneTabRow);

    auto *colorCard = new CardWidget(QStringLiteral("Color Swatch & Zone Power"), this);
    colorCard->setHeaderBadge(QStringLiteral("CLV0001 /dev/alg_rgb"), PillTone::Info);

    auto *zComboRow = new QHBoxLayout();
    zComboRow->addWidget(new QLabel(QStringLiteral("Target Zone:"), colorCard));
    zComboRow->addWidget(m_zoneCombo, 1);
    colorCard->bodyLayout()->addLayout(zComboRow);

    auto *swatchRow = new QHBoxLayout();
    swatchRow->setSpacing(6);
    const QList<QPair<QString, QColor>> presets = {
        {QStringLiteral("Acer Cyan"),  QColor(0x00, 0xCC, 0xFF)},
        {QStringLiteral("Ice Blue"),   QColor(0x38, 0xBD, 0xF8)},
        {QStringLiteral("Emerald"),    QColor(0x00, 0xFF, 0x53)},
        {QStringLiteral("Crimson"),    QColor(0xFF, 0x3B, 0x30)},
        {QStringLiteral("Amber"),      QColor(0xFF, 0xB8, 0x00)},
        {QStringLiteral("Violet"),     QColor(0xA8, 0x55, 0xF7)},
        {QStringLiteral("Pure White"), QColor(0xFF, 0xFF, 0xFF)}
    };
    for (const auto &pr : presets) {
        auto *sw = new QPushButton(colorCard);
        sw->setFixedSize(26, 26);
        sw->setToolTip(pr.first);
        sw->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; border: 1px solid #4A5564; border-radius: 0px; }"
            "QPushButton:hover { border: 1px solid #FFFFFF; }").arg(pr.second.name()));
        connect(sw, &QPushButton::clicked, this, [this, c = pr.second]() {
            m_selectedColor = c;
            m_selectedColorPreview->setStyleSheet(QStringLiteral("background-color: %1; border: 1px solid #00CCFF; border-radius: 0px;").arg(c.name()));
            m_chassisPreviewLabel->setPixmap(renderLaptopRgbPreview(c, true, m_algBrightnessSlider->value(), m_activeZoneHex));
            emit algColorRequested(c.red(), c.green(), c.blue(), m_zoneCombo->currentData().toString());
        });
        swatchRow->addWidget(sw);
        m_swatchButtons.append(sw);
    }

    m_selectedColorPreview = new QLabel(colorCard);
    m_selectedColorPreview->setFixedSize(36, 26);
    m_selectedColorPreview->setStyleSheet(QStringLiteral("background-color: #00CCFF; border: 1px solid #00CCFF; border-radius: 0px;"));
    m_pickColorBtn = new QPushButton(QStringLiteral("Pick Color..."), colorCard);
    m_pickColorBtn->setObjectName(QStringLiteral("SecondaryButton"));
    m_applyColorBtn = new QPushButton(QStringLiteral("Apply Color"), colorCard);
    m_applyColorBtn->setObjectName(QStringLiteral("PrimaryButton"));
    connect(m_pickColorBtn, &QPushButton::clicked, this, [this]() {
        const QColor chosen = QColorDialog::getColor(m_selectedColor, this, QStringLiteral("Choose Keyboard Color"));
        if (chosen.isValid()) {
            m_selectedColor = chosen;
            m_selectedColorPreview->setStyleSheet(QStringLiteral("background-color: %1; border: 1px solid #00CCFF; border-radius: 0px;").arg(chosen.name()));
            m_chassisPreviewLabel->setPixmap(renderLaptopRgbPreview(chosen, true, m_algBrightnessSlider->value(), m_activeZoneHex));
        }
    });
    connect(m_applyColorBtn, &QPushButton::clicked, this, [this]() {
        emit algColorRequested(m_selectedColor.red(), m_selectedColor.green(), m_selectedColor.blue(),
                               m_zoneCombo->currentData().toString());
    });
    swatchRow->addWidget(m_selectedColorPreview);
    swatchRow->addWidget(m_pickColorBtn);
    swatchRow->addWidget(m_applyColorBtn);
    colorCard->bodyLayout()->addLayout(swatchRow);

    auto *pwrRow = new QHBoxLayout();
    m_powerOnBtn = new QPushButton(QStringLiteral("Power On"), colorCard);
    m_powerOnBtn->setObjectName(QStringLiteral("PrimaryButton"));
    m_powerOffBtn = new QPushButton(QStringLiteral("Turn Off"), colorCard);
    m_powerOffBtn->setObjectName(QStringLiteral("SecondaryButton"));
    m_resetBtn = new QPushButton(QStringLiteral("Reset Default"), colorCard);
    m_resetBtn->setObjectName(QStringLiteral("SecondaryButton"));
    connect(m_powerOnBtn, &QPushButton::clicked, this, [this]() { emit algPowerRequested(true); });
    connect(m_powerOffBtn, &QPushButton::clicked, this, [this]() { emit algPowerRequested(false); });
    connect(m_resetBtn, &QPushButton::clicked, this, [this]() { emit algResetRequested(); });
    pwrRow->addWidget(m_powerOnBtn);
    pwrRow->addWidget(m_powerOffBtn);
    pwrRow->addWidget(m_resetBtn);
    pwrRow->addStretch();
    colorCard->bodyLayout()->addLayout(pwrRow);

    m_detailsLabel = new QLabel(colorCard);
    m_detailsLabel->setObjectName(QStringLiteral("MutedText"));
    m_detailsLabel->setWordWrap(true);
    colorCard->bodyLayout()->addWidget(m_detailsLabel);
    colorCard->bodyLayout()->addStretch(1);

    upperSplit->addLayout(previewCol, 5);
    upperSplit->addWidget(colorCard, 6);
    root->addLayout(upperSplit);

    // 3. Signature CC40 Full-Width Rainbow Horizon Line
    auto *rainbowDivider = new QFrame(this);
    rainbowDivider->setFixedHeight(3);
    rainbowDivider->setStyleSheet(QStringLiteral(
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
        "stop:0.0 #FF2A2A, stop:0.18 #FFB800, stop:0.38 #00FF53, stop:0.58 #00CCFF, stop:0.78 #7B3FFF, stop:1.0 #FF2AE6);"));
    root->addWidget(rainbowDivider);

    // 4. Lower Dock: LED Effects (left) + Speed & 5-Step Brightness (right)
    auto *lowerSplit = new QHBoxLayout();
    lowerSplit->setSpacing(14);

    auto *fxCard = new CardWidget(QStringLiteral("Keyboard Effects (_DSM 0x67)"), this);
    auto *fxGrid = new QGridLayout();
    fxGrid->setSpacing(6);
    const QStringList effects = RgbController::supportedEffects();
    for (int i = 0; i < effects.size(); ++i) {
        const QString &fx = effects.at(i);
        auto *btn = new QPushButton(formatEffectButtonLabel(fx), fxCard);
        btn->setObjectName(QStringLiteral("PresetChip"));
        btn->setIcon(makeTintedEffectIcon(effectIconRes(fx)));
        btn->setIconSize(QSize(18, 18));
        btn->setCheckable(true);
        btn->setProperty("effectName", fx);
        connect(btn, &QPushButton::clicked, this, [this, fx]() {
            emit algEffectRequested(fx, m_speedSlider->value(), m_zoneCombo->currentData().toString());
        });
        fxGrid->addWidget(btn, i / 3, i % 3);
        m_effectButtons.append(btn);
    }
    m_reactiveUnsupportedBtn = new QPushButton(QStringLiteral("Reactive / Per-Key (No HID)"), fxCard);
    m_reactiveUnsupportedBtn->setObjectName(QStringLiteral("SecondaryButton"));
    m_reactiveUnsupportedBtn->setEnabled(false);
    m_reactiveUnsupportedBtn->setToolTip(QStringLiteral("ITE HID 048D:8910 per-key controller is absent on this hardware."));
    fxGrid->addWidget(m_reactiveUnsupportedBtn, (effects.size() + 2) / 3, 0, 1, 2);
    fxCard->bodyLayout()->addLayout(fxGrid);
    fxCard->bodyLayout()->addStretch(1);

    auto *tuneCard = new CardWidget(QStringLiteral("Effect Speed & Brightness"), this);
    auto *spdHdr = new QHBoxLayout();
    spdHdr->addWidget(new QLabel(QStringLiteral("Effect Speed:"), tuneCard));
    spdHdr->addStretch();
    m_speedLabel = new QLabel(QStringLiteral("50% (Normal)"), tuneCard);
    m_speedLabel->setStyleSheet(QStringLiteral("color: #00CCFF; font-weight: 500;"));
    spdHdr->addWidget(m_speedLabel);
    m_speedSlider = new HatchedSliderWidget(1, 100, tuneCard);
    m_speedSlider->setValue(50);
    m_speedSlider->setEdgeLabels(QStringLiteral("Slow"), QStringLiteral("Fast"));
    connect(m_speedSlider, &HatchedSliderWidget::valueChanged, this, [this](int val) {
        const QString tag = val < 35 ? QStringLiteral("Slow") : (val > 70 ? QStringLiteral("Fast") : QStringLiteral("Normal"));
        m_speedLabel->setText(QStringLiteral("%1% (%2)").arg(val).arg(tag));
        emit algEffectSpeedChanged(val);
    });

    auto *brtHdr = new QHBoxLayout();
    brtHdr->addWidget(new QLabel(QStringLiteral("Brightness:"), tuneCard));
    brtHdr->addStretch();
    m_algBrightnessLabel = new QLabel(QStringLiteral("Level 2"), tuneCard);
    m_algBrightnessLabel->setStyleSheet(QStringLiteral("color: #00CCFF; font-weight: 500;"));
    brtHdr->addWidget(m_algBrightnessLabel);
    m_algBrightnessSlider = new HatchedSliderWidget(0, 4, tuneCard);
    m_algBrightnessSlider->setValue(2);
    m_algBrightnessSlider->setEdgeLabels(QStringLiteral("OFF"), QStringLiteral("4"));
    connect(m_algBrightnessSlider, &HatchedSliderWidget::valueChanged, this, [this](int val) {
        m_algBrightnessLabel->setText(val == 0 ? QStringLiteral("OFF (0)") : QStringLiteral("Level %1").arg(val));
    });
    connect(m_algBrightnessSlider, &HatchedSliderWidget::sliderReleased, this, [this]() {
        emit algBrightnessRequested(m_algBrightnessSlider->value());
    });

    tuneCard->bodyLayout()->addLayout(spdHdr);
    tuneCard->bodyLayout()->addWidget(m_speedSlider);
    tuneCard->bodyLayout()->addLayout(brtHdr);
    tuneCard->bodyLayout()->addWidget(m_algBrightnessSlider);
    tuneCard->bodyLayout()->addStretch(1);

    lowerSplit->addWidget(fxCard, 6);
    lowerSplit->addWidget(tuneCard, 5);
    root->addLayout(lowerSplit);

    // 5. Sysfs fallback (only visible when sysfs backlight present)
    m_sysfsFrame = new CardWidget(QStringLiteral("Linux Sysfs Backlight"), this);
    auto *sRow = new QHBoxLayout();
    m_sysfsSlider = new HatchedSliderWidget(0, 10, m_sysfsFrame);
    m_sysfsValLabel = new QLabel(QStringLiteral("0 / 0"), m_sysfsFrame);
    m_sysfsApplyBtn = new QPushButton(QStringLiteral("Apply"), m_sysfsFrame);
    m_sysfsApplyBtn->setObjectName(QStringLiteral("SecondaryButton"));
    connect(m_sysfsSlider, &HatchedSliderWidget::valueChanged, this, [this](int val) {
        m_sysfsValLabel->setText(QString::number(val));
    });
    connect(m_sysfsApplyBtn, &QPushButton::clicked, this, [this]() {
        emit sysfsBrightnessRequested(m_sysfsSlider->value());
    });
    sRow->addWidget(m_sysfsSlider, 1);
    sRow->addWidget(m_sysfsValLabel);
    sRow->addWidget(m_sysfsApplyBtn);
    static_cast<CardWidget *>(m_sysfsFrame)->bodyLayout()->addLayout(sRow);
    root->addWidget(m_sysfsFrame);

    m_feedbackLabel = new QLabel(this);
    m_feedbackLabel->setWordWrap(true);
    root->addWidget(m_feedbackLabel);
}

void RgbPage::updateData(const SystemSnapshot &snap, const HardwareCapabilities &caps) {
    const auto &rgb = snap.rgb;
    m_backendLabel->setText(rgb.backendName);
    m_stateLabel->setText(rgb.algRgbMode
        ? QStringLiteral("Power %1 • %2 • Level %3/4 • %4 • %5")
              .arg(rgb.powerOn ? QStringLiteral("ON") : QStringLiteral("OFF"), rgb.colorHex,
                   QString::number(rgb.brightness), rgb.effectName, rgb.zoneHex)
        : QStringLiteral("alg_rgb staged in drivers/alg-rgb/ (unloaded)"));
    m_detailsLabel->setText(QStringLiteral("%1 — %2").arg(rgb.statusMessage, caps.rgbExplanation));

    if (rgb.algRgbWritable) m_rgbPill->setStatus(QStringLiteral("ALG RGB Ready"), PillTone::Success);
    else if (rgb.algRgbPresent) m_rgbPill->setStatus(QStringLiteral("Read-Only"), PillTone::Warning);
    else m_rgbPill->setStatus(rgb.available ? QStringLiteral("Sysfs Active") : QStringLiteral("Unloaded"),
                              rgb.available ? PillTone::Success : PillTone::Muted);

    const bool algWrite = rgb.algRgbWritable;
    m_zoneCombo->setEnabled(algWrite);
    for (auto *zb : m_zoneSectionBtns) zb->setEnabled(algWrite);
    for (auto *sw : m_swatchButtons) sw->setEnabled(algWrite);
    m_pickColorBtn->setEnabled(algWrite);
    m_applyColorBtn->setEnabled(algWrite);
    m_algBrightnessSlider->setEnabled(algWrite);
    m_speedSlider->setEnabled(algWrite);
    for (auto *btn : m_effectButtons) {
        btn->setEnabled(algWrite);
        const QSignalBlocker b(btn);
        btn->setChecked(btn->property("effectName").toString() == rgb.effectName);
    }
    m_powerOnBtn->setEnabled(algWrite);
    m_powerOffBtn->setEnabled(algWrite);
    m_resetBtn->setEnabled(algWrite);

    if (!rgb.liveFrameHex.isEmpty()) {
        updateLivePreviewColor(QColor(rgb.liveFrameHex));
    }

    if (algWrite && !m_algBrightnessSlider->isSliderDown()) {
        const QSignalBlocker b(m_algBrightnessSlider);
        m_algBrightnessSlider->setValue(std::clamp(rgb.brightness, 0, 4));
        m_algBrightnessLabel->setText(rgb.brightness == 0 ? QStringLiteral("OFF (0)") : QStringLiteral("Level %1").arg(rgb.brightness));
    }
    if (algWrite && !m_speedSlider->isSliderDown()) {
        const QSignalBlocker b(m_speedSlider);
        m_speedSlider->setValue(std::clamp(rgb.effectSpeedPercent, 1, 100));
        const int val = m_speedSlider->value();
        m_speedLabel->setText(QStringLiteral("%1% (%2)").arg(val).arg(val < 35 ? QStringLiteral("Slow") : (val > 70 ? QStringLiteral("Fast") : QStringLiteral("Normal"))));
    }

    const bool sysfsAvail = !rgb.sysfsBacklightPath.isEmpty() && rgb.maxBrightness > 0;
    m_sysfsFrame->setVisible(sysfsAvail);
    if (sysfsAvail) {
        m_sysfsSlider->setRange(0, rgb.maxBrightness);
        if (!m_sysfsSlider->isSliderDown()) {
            const QSignalBlocker b(m_sysfsSlider);
            m_sysfsSlider->setValue(std::clamp(rgb.brightness, 0, rgb.maxBrightness));
            m_sysfsValLabel->setText(QStringLiteral("%1 / %2").arg(rgb.brightness).arg(rgb.maxBrightness));
        }
    }
}

void RgbPage::setActionFeedback(const QString &msg, bool isError) {
    m_feedbackLabel->setText(msg);
    m_feedbackLabel->setStyleSheet(isError ? QStringLiteral("color: #FF5C54;") : QStringLiteral("color: #00FF53;"));
}

void RgbPage::updateLivePreviewColor(const QColor &color) {
    if (!color.isValid() || !m_liveFrameDot) return;
    m_liveFrameDot->setStyleSheet(QStringLiteral("background-color: %1; border: 1px solid #00CCFF; border-radius: 0px;")
                                      .arg(color.name(QColor::HexRgb)));
    if (m_chassisPreviewLabel) {
        m_chassisPreviewLabel->setPixmap(renderLaptopRgbPreview(color, true, m_algBrightnessSlider->value(), m_activeZoneHex));
    }
}

// ===================== GpuPage =====================

GpuPage::GpuPage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    auto *igpuCard = new CardWidget(QStringLiteral("Integrated GPU (Primary Display)"), this);
    m_igpuSummary = new QLabel(QStringLiteral("Integrated Graphics — Probing..."), igpuCard);
    m_igpuSummary->setWordWrap(true);
    igpuCard->bodyLayout()->addWidget(m_igpuSummary);
    root->addWidget(igpuCard);

    auto *switchCard = new CardWidget(QStringLiteral("GPU switch"), this);
    switchCard->setHeaderIcon(QStringLiteral(":/icons/ic_gpu_switch.svg"));
    auto *sRow = new QHBoxLayout();
    auto *sg = new QButtonGroup(switchCard);
    m_switchIgpu = new QRadioButton(QStringLiteral("Integrated GPU only"), switchCard);
    m_switchDynamic = new QRadioButton(QStringLiteral("Dynamic (PRIME)"), switchCard);
    m_switchDgpu = new QRadioButton(QStringLiteral("Discrete GPU only (dGPU Launcher)"), switchCard);
    sg->addButton(m_switchIgpu); sg->addButton(m_switchDynamic); sg->addButton(m_switchDgpu);
    sRow->addWidget(m_switchIgpu); sRow->addWidget(m_switchDynamic); sRow->addWidget(m_switchDgpu);
    sRow->addStretch();
    switchCard->bodyLayout()->addLayout(sRow);

    connect(m_switchIgpu, &QRadioButton::clicked, this, [this]() { emit gpuSwitchModeSelected(QStringLiteral("integrated")); });
    connect(m_switchDynamic, &QRadioButton::clicked, this, [this]() { emit gpuSwitchModeSelected(QStringLiteral("dynamic")); });
    connect(m_switchDgpu, &QRadioButton::clicked, this, [this]() { emit gpuSwitchModeSelected(QStringLiteral("discrete")); });

    m_muxStatusLabel = new QLabel(switchCard);
    m_muxStatusLabel->setObjectName(QStringLiteral("MutedText"));
    m_muxStatusLabel->setWordWrap(true);
    switchCard->bodyLayout()->addWidget(m_muxStatusLabel);
    root->addWidget(switchCard);

    m_dgpuCard = new CardWidget(QStringLiteral("Dedicated GPU"), this);
    auto *dgpuCard = m_dgpuCard;
    auto *hdr = new QHBoxLayout();
    m_dgpuHeader = new QLabel(QStringLiteral("Probing..."), dgpuCard);
    m_dgpuHeader->setStyleSheet(QStringLiteral("font-weight: 500; font-size: 13px;"));
    m_dgpuPill = new StatusPill(QStringLiteral("Unknown"), PillTone::Muted, dgpuCard);
    hdr->addWidget(m_dgpuHeader); hdr->addStretch(); hdr->addWidget(m_dgpuPill);
    dgpuCard->bodyLayout()->addLayout(hdr);

    auto *tiles = new QHBoxLayout();
    m_dgpuTempTile = new MetricTileWidget(QStringLiteral("GPU Temp"), dgpuCard);
    m_dgpuUtilTile = new MetricTileWidget(QStringLiteral("Utilization"), dgpuCard);
    m_dgpuVramTile = new MetricTileWidget(QStringLiteral("VRAM Usage"), dgpuCard);
    m_dgpuPowerTile = new MetricTileWidget(QStringLiteral("Power Draw"), dgpuCard);
    tiles->addWidget(m_dgpuTempTile); tiles->addWidget(m_dgpuUtilTile);
    tiles->addWidget(m_dgpuVramTile); tiles->addWidget(m_dgpuPowerTile);
    dgpuCard->bodyLayout()->addLayout(tiles);

    m_dgpuSpecsLabel = new QLabel(dgpuCard);
    m_dgpuSpecsLabel->setObjectName(QStringLiteral("MutedText"));
    m_dgpuSpecsLabel->setWordWrap(true);
    dgpuCard->bodyLayout()->addWidget(m_dgpuSpecsLabel);
    root->addWidget(dgpuCard);

    auto *stackRow = new QHBoxLayout();
    auto *swCard = new CardWidget(QStringLiteral("Switcheroo-Control"), this);
    m_switcherooLabel = new QLabel(swCard);
    m_switcherooLabel->setWordWrap(true);
    swCard->bodyLayout()->addWidget(m_switcherooLabel);
    auto *lactCard = new CardWidget(QStringLiteral("LACT Daemon"), this);
    m_lactLabel = new QLabel(lactCard);
    m_lactLabel->setWordWrap(true);
    lactCard->bodyLayout()->addWidget(m_lactLabel);
    stackRow->addWidget(swCard, 1);
    stackRow->addWidget(lactCard, 1);
    root->addLayout(stackRow);

    auto *launchCard = new CardWidget(QStringLiteral("Application GPU Launcher"), this);
    auto *launchRow = new QHBoxLayout();
    m_appCombo = new QComboBox(launchCard);
    m_appCombo->setMinimumWidth(240);
    m_customCmdEdit = new QLineEdit(launchCard);
    m_customCmdEdit->setPlaceholderText(QStringLiteral("Or custom command (e.g. vkcube, glxgears)..."));
    m_launchBtn = new QPushButton(QStringLiteral("Launch with Selected GPU Mode"), launchCard);
    m_launchBtn->setObjectName(QStringLiteral("PrimaryButton"));
    launchRow->addWidget(m_appCombo, 2); launchRow->addWidget(m_customCmdEdit, 2); launchRow->addWidget(m_launchBtn);
    launchCard->bodyLayout()->addLayout(launchRow);
    m_launchStatus = new QLabel(QStringLiteral("Applies PRIME offload environment variables in Dynamic / Discrete modes."), launchCard);
    m_launchStatus->setObjectName(QStringLiteral("MutedText"));
    m_launchStatus->setWordWrap(true);
    launchCard->bodyLayout()->addWidget(m_launchStatus);
    root->addWidget(launchCard);

    connect(m_launchBtn, &QPushButton::clicked, this, [this]() {
        const QString custom = m_customCmdEdit->text().trimmed();
        const QString cmd = !custom.isEmpty() ? custom : m_appCombo->currentData().toString();
        if (!cmd.isEmpty()) emit launchGpuRequested(cmd);
    });

    auto *procCard = new CardWidget(QStringLiteral("Active NVIDIA Processes"), this);
    m_procTable = new QTableWidget(0, 3, procCard);
    m_procTable->setHorizontalHeaderLabels({QStringLiteral("PID"), QStringLiteral("Process"), QStringLiteral("VRAM (MiB)")});
    m_procTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_procTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_procTable->setMinimumHeight(130);
    procCard->bodyLayout()->addWidget(m_procTable);
    root->addWidget(procCard);
}

void GpuPage::setApps(const QList<LaunchableApp> &apps) {
    m_apps = apps;
    m_appCombo->clear();
    for (const auto &app : apps) m_appCombo->addItem(app.name, app.exec);
}

void GpuPage::updateData(const SystemSnapshot &snap, const QString &tempUnit, const QString &activeSwitchMode) {
    const auto &g = snap.gpu;
    const bool switchAllowed = GpuManager::isGpuSwitchingAllowedForProfile(snap.powerProfile.activeProfile);
    const QString effMode = GpuManager::effectiveSwitchModeForProfile(snap.powerProfile.activeProfile, activeSwitchMode);

    m_igpuSummary->setText(QStringLiteral("%1 • PCI %2 • Display: %3")
        .arg(g.igpuName, g.igpuPci, g.igpuDisplayMode.isEmpty() ? QStringLiteral("eDP-1 active") : g.igpuDisplayMode));

    m_switchIgpu->setEnabled(switchAllowed);
    m_switchDynamic->setEnabled(switchAllowed);
    m_switchDgpu->setEnabled(switchAllowed);
    {
        const QSignalBlocker b1(m_switchIgpu), b2(m_switchDynamic), b3(m_switchDgpu);
        if (effMode == QStringLiteral("integrated")) {
            m_switchIgpu->setChecked(true);
            m_launchBtn->setText(switchAllowed ? QStringLiteral("Launch on Integrated GPU")
                                               : QStringLiteral("Launch on Integrated GPU (Quiet Locked)"));
        } else if (effMode == QStringLiteral("discrete")) {
            m_switchDgpu->setChecked(true);
            m_launchBtn->setText(QStringLiteral("Launch on Discrete GPU"));
        } else {
            m_switchDynamic->setChecked(true);
            m_launchBtn->setText(QStringLiteral("Launch with dGPU PRIME"));
        }
    }
    m_muxStatusLabel->setText(!switchAllowed
        ? QStringLiteral("Locked to Integrated GPU only in Quiet mode. Switch to Entertainment or Performance to change GPU mode.")
        : g.muxExplanation);

    if (switchAllowed && g.nvidiaAvailable) {
        m_dgpuCard->setTitle(QStringLiteral("Dedicated GPU (%1)").arg(g.name));
        m_dgpuHeader->setText(QStringLiteral("%1 (Driver %2)").arg(g.name, g.driverVersion));
        m_dgpuPill->setStatus(QStringLiteral("Active (%1)").arg(g.runtimePmStatus), PillTone::Success);
        m_dgpuTempTile->setMetric(g.tempAvailable ? formatTemp(g.tempC, tempUnit) : QStringLiteral("N/A"),
                                  QStringLiteral("P-State %1").arg(g.pstate), g.tempAvailable ? qRound(g.tempC) : -1, tempAccent(g.tempC));
        m_dgpuUtilTile->setMetric(QStringLiteral("%1 %").arg(g.utilizationGpuPercent),
                                  QStringLiteral("Mem ctrl %1 %").arg(g.utilizationMemPercent), g.utilizationGpuPercent, QColor(0x00, 0xCC, 0xFF));
        const int vramPct = g.memoryTotalMiB > 0 ? qRound(100.0 * g.memoryUsedMiB / g.memoryTotalMiB) : 0;
        m_dgpuVramTile->setMetric(QStringLiteral("%1 MiB").arg(g.memoryUsedMiB),
                                  QStringLiteral("of %1 MiB").arg(g.memoryTotalMiB), vramPct, QColor(0x00, 0xFF, 0x53));
        m_dgpuPowerTile->setMetric(g.powerAvailable ? QStringLiteral("%1 W").arg(g.powerAvgWatts, 0, 'f', 1) : QStringLiteral("N/A"),
                                   g.powerAvailable ? QStringLiteral("Cap %1 W / Max %2 W").arg(g.powerDefaultLimitW, 0, 'f', 0).arg(g.powerMaxLimitW, 0, 'f', 0) : QStringLiteral("N/A"),
                                   g.powerAvailable && g.powerMaxLimitW > 0 ? qRound(100.0 * g.powerAvgWatts / g.powerMaxLimitW) : -1, QColor(0xFF, 0xB8, 0x00));
        m_dgpuSpecsLabel->setText(QStringLiteral("Graphics %1/%2 MHz • Mem %3 MHz • Instant %4 W")
            .arg(g.clockGraphicsMHz).arg(g.clockMaxGraphicsMHz).arg(g.clockMemoryMHz).arg(g.powerInstantWatts, 0, 'f', 1));
    } else if (!switchAllowed || g.skippedDueToSuspend) {
        m_dgpuHeader->setText(g.dgpuPresent ? QStringLiteral("Discrete NVIDIA GPU") : QStringLiteral("Integrated GPU Only"));
        m_dgpuPill->setStatus(!switchAllowed ? QStringLiteral("Disabled (Quiet)") : QStringLiteral("Suspended (D3cold)"), PillTone::Muted);
        m_dgpuTempTile->setMetric(QStringLiteral("--"), !switchAllowed ? QStringLiteral("Quiet iGPU mode") : QStringLiteral("PM suspended"));
        m_dgpuUtilTile->setMetric(QStringLiteral("--"), !switchAllowed ? QStringLiteral("dGPU disabled") : QStringLiteral("No wake poll"));
        m_dgpuVramTile->setMetric(QStringLiteral("--"), QStringLiteral("Paused"));
        m_dgpuPowerTile->setMetric(QStringLiteral("--"), !switchAllowed ? QStringLiteral("Quiet iGPU mode") : QStringLiteral("Zero-power idle"));
        m_dgpuSpecsLabel->setText(g.nvidiaStatusMessage);
    } else {
        m_dgpuHeader->setText(QStringLiteral("NVIDIA GPU Unavailable"));
        m_dgpuPill->setStatus(QStringLiteral("Unavailable"), PillTone::Warning);
        m_dgpuSpecsLabel->setText(g.nvidiaStatusMessage);
    }

    if (g.switcherooAvailable && !g.switcherooDevices.isEmpty()) {
        QStringList lines;
        for (const auto &d : g.switcherooDevices) {
            lines << QStringLiteral("[%1] %2%3%4").arg(d.index).arg(d.name,
                         d.isDefault ? QStringLiteral(" (Default)") : QString(),
                         d.isDiscrete ? QStringLiteral(" [Discrete]") : QString());
        }
        m_switcherooLabel->setText(lines.join(QChar('\n')));
    } else {
        m_switcherooLabel->setText(QStringLiteral("switcherooctl unavailable; direct PRIME env offload active."));
    }
    m_lactLabel->setText(QStringLiteral("LACT Service: %1").arg(g.lactStatus));

    m_procTable->setRowCount(g.processes.size());
    for (int i = 0; i < g.processes.size(); ++i) {
        const auto &p = g.processes.at(i);
        m_procTable->setItem(i, 0, new QTableWidgetItem(QString::number(p.pid)));
        m_procTable->setItem(i, 1, new QTableWidgetItem(p.name));
        m_procTable->setItem(i, 2, new QTableWidgetItem(QString::number(p.usedMemoryMiB)));
    }
}

void GpuPage::appendLaunchFeedback(const QString &msg, bool isError) {
    m_launchStatus->setText(msg);
    m_launchStatus->setStyleSheet(isError ? QStringLiteral("color: #FF5C54;") : QStringLiteral("color: #00FF53;"));
}

// ===================== PerformancePage =====================

PerformancePage::PerformancePage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    auto *hdrCard = new CardWidget(QStringLiteral("Power Modes"), this);
    auto *hdrRow = new QHBoxLayout();
    m_activePill = new StatusPill(QStringLiteral("Entertainment"), PillTone::Info, hdrCard);
    hdrRow->addWidget(new QLabel(QStringLiteral("Active Power Mode:"), hdrCard));
    hdrRow->addWidget(m_activePill);
    hdrRow->addStretch();
    hdrCard->bodyLayout()->addLayout(hdrRow);

    auto *cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(12);
    auto makeProfileBtn = [&](const QString &title, const QString &desc, const QString &id) {
        auto *btn = new QPushButton(QStringLiteral("%1\n\n%2").arg(title, desc), hdrCard);
        btn->setObjectName(QStringLiteral("PresetChip"));
        btn->setCheckable(true);
        btn->setMinimumHeight(115);
        connect(btn, &QPushButton::clicked, this, [this, id]() { emit profileSelected(id); });
        return btn;
    };
    m_perfCard = makeProfileBtn(QStringLiteral("Performance"),
                                QStringLiteral("Maximum sustained CPU/GPU boost clocks for gaming."),
                                QStringLiteral("performance"));
    m_balancedCard = makeProfileBtn(QStringLiteral("Entertainment"),
                                    QStringLiteral("Dynamic balanced scaling for daily productivity and video."),
                                    QStringLiteral("balanced"));
    m_quietCard = makeProfileBtn(QStringLiteral("Quiet"),
                                 QStringLiteral("Lower acoustics, power saving, cool surface temperature."),
                                 QStringLiteral("power-saver"));
    cardsRow->addWidget(m_perfCard); cardsRow->addWidget(m_balancedCard); cardsRow->addWidget(m_quietCard);
    hdrCard->bodyLayout()->addLayout(cardsRow);

    m_feedbackLabel = new QLabel(hdrCard);
    m_feedbackLabel->setObjectName(QStringLiteral("MutedText"));
    hdrCard->bodyLayout()->addWidget(m_feedbackLabel);
    root->addWidget(hdrCard);

    auto *detailCard = new CardWidget(QStringLiteral("Linux Power Subsystem"), this);
    m_backendInfoLabel = new QLabel(detailCard); m_backendInfoLabel->setWordWrap(true);
    m_cpuPolicyLabel = new QLabel(detailCard);   m_cpuPolicyLabel->setWordWrap(true);
    m_platformLimitLabel = new QLabel(detailCard); m_platformLimitLabel->setWordWrap(true);
    detailCard->bodyLayout()->addWidget(m_backendInfoLabel);
    detailCard->bodyLayout()->addWidget(m_cpuPolicyLabel);
    detailCard->bodyLayout()->addWidget(m_platformLimitLabel);
    root->addWidget(detailCard);
    root->addStretch();
}

void PerformancePage::updateData(const SystemSnapshot &snap, const HardwareCapabilities &caps) {
    const QString active = snap.powerProfile.activeProfile;
    const QString label = active == QStringLiteral("performance") ? QStringLiteral("Performance")
                        : active == QStringLiteral("balanced") ? QStringLiteral("Entertainment")
                        : active == QStringLiteral("power-saver") ? QStringLiteral("Quiet") : active;
    m_activePill->setStatus(label, PillTone::Info);
    m_perfCard->setChecked(active == QStringLiteral("performance"));
    m_balancedCard->setChecked(active == QStringLiteral("balanced"));
    m_quietCard->setChecked(active == QStringLiteral("power-saver"));

    m_backendInfoLabel->setText(QStringLiteral("Active Backend: %1 • Available: %2")
        .arg(snap.powerProfile.backend, snap.powerProfile.availableProfiles.join(QStringLiteral(", "))));
    m_cpuPolicyLabel->setText(QStringLiteral("intel_pstate Governor: %1 • EPP: %2 • Available: %3")
        .arg(snap.cpu.governor, snap.cpu.epp, snap.cpu.availableEpps.join(QStringLiteral(", "))));
    m_platformLimitLabel->setText(caps.acpiPlatformProfileSupported
        ? QStringLiteral("ACPI platform_profile: %1").arg(caps.acpiPlatformProfileChoices.join(QStringLiteral(", ")))
        : QStringLiteral("ACPI platform_profile absent; profiles tune CPU governor/EPP via power-profiles-daemon."));
}

void PerformancePage::setFeedback(const QString &msg, bool isError) {
    m_feedbackLabel->setText(msg);
    m_feedbackLabel->setStyleSheet(isError ? QStringLiteral("color: #FF5C54;") : QStringLiteral("color: #00FF53;"));
}

// ===================== BatteryPage (Windows CC40 Figure 6 FlexiCharger) =====================

BatteryPage::BatteryPage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    // Main Figure 6 open-canvas FlexiCharger stage: [Battery Wireframe Art + %] | [Battery Charge Options]
    auto *stageRow = new QHBoxLayout();
    stageRow->setSpacing(18);

    // Left hero column: Authentic ic_battery_healthy.png + huge thin % + status summary
    auto *leftArtPanel = new QWidget(this);
    leftArtPanel->setMinimumWidth(260);
    auto *leftArtLay = new QVBoxLayout(leftArtPanel);
    leftArtLay->setContentsMargins(10, 14, 10, 10);
    leftArtLay->setSpacing(10);

    auto *artRow = new QHBoxLayout();
    m_batteryArtLabel = new QLabel(leftArtPanel);
    m_batteryArtLabel->setPixmap(renderBatteryArt(80, false));
    auto *pctCol = new QVBoxLayout();
    pctCol->addStretch();
    m_batteryPercentHero = new QLabel(QStringLiteral("-- %"), leftArtPanel);
    m_batteryPercentHero->setStyleSheet(QStringLiteral("font-size: 38px; font-weight: 300; color: #F4F7FB;"));
    m_batteryStateSub = new QLabel(QStringLiteral("Probing BAT0..."), leftArtPanel);
    m_batteryStateSub->setObjectName(QStringLiteral("HeroCyanSub"));
    pctCol->addWidget(m_batteryPercentHero);
    pctCol->addWidget(m_batteryStateSub);
    pctCol->addSpacing(20);
    artRow->addStretch();
    artRow->addWidget(m_batteryArtLabel);
    artRow->addSpacing(12);
    artRow->addLayout(pctCol);
    artRow->addStretch();
    leftArtLay->addLayout(artRow);

    auto *tilesRow = new QHBoxLayout();
    tilesRow->setSpacing(8);
    m_healthTile = new MetricTileWidget(QStringLiteral("Health"), leftArtPanel);
    m_powerTile = new MetricTileWidget(QStringLiteral("Rate / V"), leftArtPanel);
    m_cyclesTile = new MetricTileWidget(QStringLiteral("Cycles"), leftArtPanel);
    tilesRow->addWidget(m_healthTile);
    tilesRow->addWidget(m_powerTile);
    tilesRow->addWidget(m_cyclesTile);
    leftArtLay->addLayout(tilesRow);

    m_detailsLabel = new QLabel(leftArtPanel);
    m_detailsLabel->setObjectName(QStringLiteral("MutedText"));
    m_detailsLabel->setWordWrap(true);
    leftArtLay->addWidget(m_detailsLabel);
    leftArtLay->addStretch();

    // Right column: Battery Charge Options (sharp dotted CardWidget)
    m_limitCard = new CardWidget(QStringLiteral("Battery Charge Options (FlexiCharger WMBB 0x76/0x77)"), this);
    m_limitCard->setHeaderIcon(QStringLiteral(":/icons/ic_charge_threshold.svg"));
    m_limitPill = new StatusPill(QStringLiteral("Probing"), PillTone::Muted, m_limitCard);

    auto *hdrRow = new QHBoxLayout();
    m_flexiEnableCheck = new QCheckBox(QStringLiteral("Enable FlexiCharger Charge Thresholds"), m_limitCard);
    m_flexiEnableCheck->setStyleSheet(QStringLiteral("font-weight: 600; color: #F4F7FB;"));
    hdrRow->addWidget(m_flexiEnableCheck);
    hdrRow->addStretch();
    hdrRow->addWidget(m_limitPill);
    m_limitCard->bodyLayout()->addLayout(hdrRow);

    auto *optGrp = new QButtonGroup(m_limitCard);
    m_presetMaxOpt = new QRadioButton(QStringLiteral("Maximum Battery Charge — Constantly charge battery to 100%"), m_limitCard);
    m_presetRecOpt = new QRadioButton(QStringLiteral("Recommended Battery Charge — Travel preset (60% – 90%)"), m_limitCard);
    m_presetCustomOpt = new QRadioButton(QStringLiteral("Custom Battery Charge — Set start and stop charge threshold"), m_limitCard);
    optGrp->addButton(m_presetMaxOpt);
    optGrp->addButton(m_presetRecOpt);
    optGrp->addButton(m_presetCustomOpt);
    m_limitCard->bodyLayout()->addWidget(m_presetMaxOpt);
    m_limitCard->bodyLayout()->addWidget(m_presetRecOpt);
    m_limitCard->bodyLayout()->addWidget(m_presetCustomOpt);

    m_limitCard->bodyLayout()->addSpacing(6);

    // Start / Stop threshold inputs + hatched sliders matching Figure 6
    auto *threshBox = new QVBoxLayout();
    threshBox->setContentsMargins(20, 0, 0, 0);
    threshBox->setSpacing(6);

    auto *startHdr = new QHBoxLayout();
    startHdr->addWidget(new QLabel(QStringLiteral("Start charging when capacity is under:"), m_limitCard));
    startHdr->addStretch();
    m_startSpin = new QSpinBox(m_limitCard);
    m_startSpin->setRange(10, 95);
    m_startSpin->setSuffix(QStringLiteral("%"));
    m_startSpin->setValue(40);
    startHdr->addWidget(m_startSpin);
    m_startSlider = new HatchedSliderWidget(10, 95, m_limitCard);
    m_startSlider->setValue(40);
    m_startSlider->setEdgeLabels(QStringLiteral("10%"), QStringLiteral("95%"));

    auto *stopHdr = new QHBoxLayout();
    stopHdr->addWidget(new QLabel(QStringLiteral("Stop charging when capacity reaches:"), m_limitCard));
    stopHdr->addStretch();
    m_stopSpin = new QSpinBox(m_limitCard);
    m_stopSpin->setRange(20, 100);
    m_stopSpin->setSuffix(QStringLiteral("%"));
    m_stopSpin->setValue(80);
    stopHdr->addWidget(m_stopSpin);
    m_stopSlider = new HatchedSliderWidget(20, 100, m_limitCard);
    m_stopSlider->setValue(80);
    m_stopSlider->setEdgeLabels(QStringLiteral("20%"), QStringLiteral("100%"));

    threshBox->addLayout(startHdr);
    threshBox->addWidget(m_startSlider);
    threshBox->addLayout(stopHdr);
    threshBox->addWidget(m_stopSlider);
    m_limitCard->bodyLayout()->addLayout(threshBox);

    auto *applyRow = new QHBoxLayout();
    m_applyFlexiBtn = new QPushButton(QStringLiteral("Apply FlexiCharger Settings"), m_limitCard);
    m_applyFlexiBtn->setObjectName(QStringLiteral("PrimaryButton"));
    m_flexiFeedbackLabel = new QLabel(m_limitCard);
    m_flexiFeedbackLabel->setWordWrap(true);
    applyRow->addWidget(m_applyFlexiBtn);
    applyRow->addWidget(m_flexiFeedbackLabel, 1);
    m_limitCard->bodyLayout()->addLayout(applyRow);

    m_limitExplanation = new QLabel(m_limitCard);
    m_limitExplanation->setObjectName(QStringLiteral("MutedText"));
    m_limitExplanation->setWordWrap(true);
    m_limitCard->bodyLayout()->addWidget(m_limitExplanation);
    m_limitCard->bodyLayout()->addStretch(1);

    // Sync signals
    connect(m_startSlider, &HatchedSliderWidget::valueChanged, this, [this](int val) {
        m_flexiUiDirty = true;
        const QSignalBlocker b(m_startSpin);
        m_startSpin->setValue(val);
        if (m_stopSpin->value() <= val) {
            const int nextStop = qMin(100, val + 5);
            const QSignalBlocker bs1(m_stopSpin), bs2(m_stopSlider);
            m_stopSpin->setValue(nextStop);
            m_stopSlider->setValue(nextStop);
        }
        const QSignalBlocker bo(m_presetCustomOpt);
        m_presetCustomOpt->setChecked(true);
        m_flexiEnableCheck->setChecked(true);
    });
    connect(m_startSpin, &QSpinBox::valueChanged, this, [this](int val) {
        m_flexiUiDirty = true;
        const QSignalBlocker b(m_startSlider);
        m_startSlider->setValue(val);
    });
    connect(m_stopSlider, &HatchedSliderWidget::valueChanged, this, [this](int val) {
        m_flexiUiDirty = true;
        const QSignalBlocker b(m_stopSpin);
        m_stopSpin->setValue(val);
        if (m_startSpin->value() >= val) {
            const int nextStart = qMax(10, val - 5);
            const QSignalBlocker bs1(m_startSpin), bs2(m_startSlider);
            m_startSpin->setValue(nextStart);
            m_startSlider->setValue(nextStart);
        }
        const QSignalBlocker bo(m_presetCustomOpt);
        m_presetCustomOpt->setChecked(true);
        m_flexiEnableCheck->setChecked(true);
    });
    connect(m_stopSpin, &QSpinBox::valueChanged, this, [this](int val) {
        m_flexiUiDirty = true;
        const QSignalBlocker b(m_stopSlider);
        m_stopSlider->setValue(val);
    });

    connect(m_presetMaxOpt, &QRadioButton::clicked, this, [this]() {
        m_flexiUiDirty = false;
        m_flexiEnableCheck->setChecked(false);
        emit flexiChargerRequested(false, m_startSpin->value(), 100);
    });
    connect(m_presetRecOpt, &QRadioButton::clicked, this, [this]() {
        m_flexiUiDirty = false;
        m_flexiEnableCheck->setChecked(true);
        m_startSpin->setValue(60); m_startSlider->setValue(60);
        m_stopSpin->setValue(90);  m_stopSlider->setValue(90);
        emit flexiChargerRequested(true, 60, 90);
    });
    connect(m_presetCustomOpt, &QRadioButton::clicked, this, [this]() {
        m_flexiEnableCheck->setChecked(true);
        m_flexiUiDirty = true;
    });
    connect(m_applyFlexiBtn, &QPushButton::clicked, this, [this]() {
        m_flexiUiDirty = false;
        emit flexiChargerRequested(m_flexiEnableCheck->isChecked(), m_startSpin->value(), m_stopSpin->value());
    });

    stageRow->addWidget(leftArtPanel, 4);
    stageRow->addWidget(m_limitCard, 6);
    root->addLayout(stageRow, 1);
}

void BatteryPage::updateData(const SystemSnapshot &snap, const HardwareCapabilities &caps) {
    const auto &b = snap.battery;
    if (!b.present) {
        m_batteryPercentHero->setText(QStringLiteral("N/A"));
        m_batteryStateSub->setText(QStringLiteral("No BAT0 found"));
        return;
    }

    m_batteryPercentHero->setText(QStringLiteral("%1 %").arg(b.capacityPercent));
    m_batteryStateSub->setText(QStringLiteral("%1 • %2").arg(b.status, b.acOnline ? QStringLiteral("AC Online") : QStringLiteral("Battery")));

    m_batteryArtLabel->setPixmap(renderBatteryArt(b.capacityPercent, b.acOnline));

    m_healthTile->setMetric(QStringLiteral("%1 %").arg(b.healthPercent, 0, 'f', 1),
                            QStringLiteral("%1/%2 mAh").arg(qRound(b.chargeFullMah)).arg(qRound(b.chargeDesignMah)),
                            qRound(b.healthPercent), QColor(0x00, 0xCC, 0xFF));
    m_powerTile->setMetric(QStringLiteral("%1 W").arg(b.powerW, 0, 'f', 1),
                           QStringLiteral("%1V • %2A").arg(b.voltageV, 0, 'f', 2).arg(b.currentA, 0, 'f', 2));
    m_cyclesTile->setMetric(b.cycleCount >= 0 ? QString::number(b.cycleCount) : QStringLiteral("N/A"),
                            b.acOnline ? QStringLiteral("AC Connected") : QStringLiteral("Discharging"));
    m_detailsLabel->setText(QStringLiteral("Model: %1 • %2 • %3 • Now: %4 mAh")
                                .arg(b.modelName, b.manufacturer, b.technology).arg(qRound(b.chargeNowMah)));

    const bool canWrite = b.flexiSupported && b.flexiWritable;
    m_flexiEnableCheck->setEnabled(canWrite);
    m_presetMaxOpt->setEnabled(canWrite);
    m_presetRecOpt->setEnabled(canWrite);
    m_presetCustomOpt->setEnabled(canWrite);
    m_startSlider->setEnabled(canWrite);
    m_startSpin->setEnabled(canWrite);
    m_stopSlider->setEnabled(canWrite);
    m_stopSpin->setEnabled(canWrite);
    m_applyFlexiBtn->setEnabled(canWrite);

    if (!b.flexiSupported) {
        m_limitCard->setHeaderBadge(QStringLiteral("Update alg-fan"), PillTone::Warning);
        m_limitPill->setStatus(QStringLiteral("Unavailable"), PillTone::Warning);
    } else if (!b.flexiWritable) {
        m_limitCard->setHeaderBadge(QStringLiteral("Read-Only"), PillTone::Warning);
        m_limitPill->setStatus(b.flexiEnabled
            ? QStringLiteral("Limited %1–%2% (RO)").arg(b.chargeStartPercent).arg(b.chargeStopPercent)
            : QStringLiteral("100% (RO)"), PillTone::Warning);
    } else {
        m_limitCard->setHeaderBadge(b.flexiEnabled ? QStringLiteral("Active") : QStringLiteral("Full 100%"),
                                    b.flexiEnabled ? PillTone::Success : PillTone::Info);
        m_limitPill->setStatus(b.flexiEnabled
            ? QStringLiteral("Active • Start < %1% / Stop %2%").arg(b.chargeStartPercent).arg(b.chargeStopPercent)
            : QStringLiteral("Disabled (100% Charge)"),
            b.flexiEnabled ? PillTone::Success : PillTone::Info);

        if (!m_flexiUiDirty && !m_startSlider->isSliderDown() && !m_stopSlider->isSliderDown()) {
            const int dispStart = (b.chargeStartPercent >= 10 && b.chargeStartPercent <= 95) ? b.chargeStartPercent : 40;
            const int dispStop = (b.chargeStopPercent >= 20 && b.chargeStopPercent <= 100 && b.chargeStopPercent > dispStart)
                ? b.chargeStopPercent : 80;
            const QSignalBlocker be(m_flexiEnableCheck);
            const QSignalBlocker b1(m_startSlider), b2(m_startSpin), b3(m_stopSlider), b4(m_stopSpin);
            const QSignalBlocker bm(m_presetMaxOpt), br(m_presetRecOpt), bc(m_presetCustomOpt);
            m_flexiEnableCheck->setChecked(b.flexiEnabled);
            m_startSlider->setValue(dispStart); m_startSpin->setValue(dispStart);
            m_stopSlider->setValue(dispStop);   m_stopSpin->setValue(dispStop);
            if (!b.flexiEnabled) m_presetMaxOpt->setChecked(true);
            else if (dispStart == 60 && dispStop == 90) m_presetRecOpt->setChecked(true);
            else m_presetCustomOpt->setChecked(true);
        }
    }

    m_limitExplanation->setText(!b.chargeLimitReason.isEmpty() ? b.chargeLimitReason : caps.batteryLimitExplanation);
}

void BatteryPage::setFlexiFeedback(const QString &msg, bool isError) {
    m_flexiFeedbackLabel->setText(msg);
    m_flexiFeedbackLabel->setStyleSheet(isError ? QStringLiteral("color: #FF5C54;") : QStringLiteral("color: #00FF53;"));
}

// ===================== SettingsPage =====================

SettingsPage::SettingsPage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    auto *cfgCard = new CardWidget(QStringLiteral("Application Preferences"), this);
    auto *form = new QFormLayout();
    form->setSpacing(10);

    m_pollSpin = new QSpinBox(cfgCard);
    m_pollSpin->setRange(500, 10000);
    m_pollSpin->setSingleStep(500);
    m_pollSpin->setSuffix(QStringLiteral(" ms"));

    m_tempUnitCombo = new QComboBox(cfgCard);
    m_tempUnitCombo->addItem(QStringLiteral("Celsius (°C)"), QStringLiteral("C"));
    m_tempUnitCombo->addItem(QStringLiteral("Fahrenheit (°F)"), QStringLiteral("F"));

    m_defaultGpuSwitchCombo = new QComboBox(cfgCard);
    m_defaultGpuSwitchCombo->addItem(QStringLiteral("Dynamic (PRIME Offload)"), QStringLiteral("dynamic"));
    m_defaultGpuSwitchCombo->addItem(QStringLiteral("Integrated GPU only (Eco)"), QStringLiteral("integrated"));
    m_defaultGpuSwitchCombo->addItem(QStringLiteral("Discrete GPU only (Launch on dGPU)"), QStringLiteral("discrete"));

    m_avoidWakeGpuCheck = new QCheckBox(QStringLiteral("Avoid waking suspended discrete GPU during telemetry polls"), cfgCard);
    m_showTrayCheck = new QCheckBox(QStringLiteral("Enable system tray icon and quick profile menu"), cfgCard);
    m_startMinCheck = new QCheckBox(QStringLiteral("Start minimized to tray"), cfgCard);

    form->addRow(QStringLiteral("Telemetry Poll Interval:"), m_pollSpin);
    form->addRow(QStringLiteral("Temperature Unit:"), m_tempUnitCombo);
    form->addRow(QStringLiteral("Default GPU Switch Mode:"), m_defaultGpuSwitchCombo);
    form->addRow(QString(), m_avoidWakeGpuCheck);
    form->addRow(QString(), m_showTrayCheck);
    form->addRow(QString(), m_startMinCheck);
    cfgCard->bodyLayout()->addLayout(form);

    auto *saveRow = new QHBoxLayout();
    auto *saveBtn = new QPushButton(QStringLiteral("Save Settings"), cfgCard);
    saveBtn->setObjectName(QStringLiteral("PrimaryButton"));
    m_saveStatusLabel = new QLabel(cfgCard);
    m_saveStatusLabel->setObjectName(QStringLiteral("MutedText"));
    saveRow->addWidget(saveBtn);
    saveRow->addWidget(m_saveStatusLabel);
    saveRow->addStretch();
    cfgCard->bodyLayout()->addLayout(saveRow);
    root->addWidget(cfgCard);

    auto *pathsCard = new CardWidget(QStringLiteral("Configuration & Log Files"), this);
    m_pathsLabel = new QLabel(pathsCard);
    m_pathsLabel->setWordWrap(true);
    m_pathsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_pathsLabel->setObjectName(QStringLiteral("MutedText"));
    pathsCard->bodyLayout()->addWidget(m_pathsLabel);
    root->addWidget(pathsCard);
    root->addStretch();

    connect(saveBtn, &QPushButton::clicked, this, [this]() {
        AppSettings s;
        s.pollIntervalMs = m_pollSpin->value();
        s.temperatureUnit = m_tempUnitCombo->currentData().toString();
        s.gpuSwitchMode = m_defaultGpuSwitchCombo->currentData().toString();
        s.avoidWakingSuspendedGpu = m_avoidWakeGpuCheck->isChecked();
        s.showTrayIcon = m_showTrayCheck->isChecked();
        s.startMinimized = m_startMinCheck->isChecked();
        m_saveStatusLabel->setText(QStringLiteral("Settings saved."));
        m_saveStatusLabel->setStyleSheet(QStringLiteral("color: #00FF53;"));
        emit settingsSaved(s);
    });
}

void SettingsPage::loadSettings(const AppSettings &settings) {
    m_pollSpin->setValue(settings.pollIntervalMs);
    const int tIdx = m_tempUnitCombo->findData(settings.temperatureUnit);
    if (tIdx >= 0) m_tempUnitCombo->setCurrentIndex(tIdx);
    const int gIdx = m_defaultGpuSwitchCombo->findData(settings.gpuSwitchMode);
    if (gIdx >= 0) m_defaultGpuSwitchCombo->setCurrentIndex(gIdx);
    m_avoidWakeGpuCheck->setChecked(settings.avoidWakingSuspendedGpu);
    m_showTrayCheck->setChecked(settings.showTrayIcon);
    m_startMinCheck->setChecked(settings.startMinimized);
}

void SettingsPage::setPaths(const QString &configPath, const QString &logPath) {
    m_pathsLabel->setText(QStringLiteral("Config File: %1\nLog File: %2").arg(configPath, logPath));
}

// ===================== DiagnosticsPage =====================

DiagnosticsPage::DiagnosticsPage(QWidget *parent) : QScrollArea(parent) {
    QVBoxLayout *root = nullptr;
    createScrollContent(this, &root);

    auto *hdrCard = new CardWidget(QStringLiteral("Hardware Compatibility & Capability Matrix"), this);
    m_summaryLabel = new QLabel(hdrCard);
    m_summaryLabel->setWordWrap(true);
    hdrCard->bodyLayout()->addWidget(m_summaryLabel);

    m_recoveryLabel = new QLabel(hdrCard);
    m_recoveryLabel->setWordWrap(true);
    m_recoveryLabel->setStyleSheet(QStringLiteral("color: #FFB800; font-size: 12px;"));
    m_recoveryLabel->setVisible(false);
    hdrCard->bodyLayout()->addWidget(m_recoveryLabel);

    m_probeTable = new QTableWidget(0, 3, hdrCard);
    m_probeTable->setHorizontalHeaderLabels({QStringLiteral("Subsystem / Interface"), QStringLiteral("Status"), QStringLiteral("Evidence / Path")});
    m_probeTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_probeTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_probeTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_probeTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_probeTable->setMinimumHeight(230);
    hdrCard->bodyLayout()->addWidget(m_probeTable);

    auto *exportRow = new QHBoxLayout();
    auto *exportBtn = new QPushButton(QStringLiteral("Export Diagnostics JSON..."), hdrCard);
    exportBtn->setObjectName(QStringLiteral("PrimaryButton"));
    connect(exportBtn, &QPushButton::clicked, this, &DiagnosticsPage::exportDiagnosticsRequested);
    auto *copyReportBtn = new QPushButton(QStringLiteral("Copy Sanitized Hardware Report"), hdrCard);
    copyReportBtn->setObjectName(QStringLiteral("SecondaryButton"));
    connect(copyReportBtn, &QPushButton::clicked, this, &DiagnosticsPage::copyReportRequested);
    exportRow->addWidget(exportBtn);
    exportRow->addWidget(copyReportBtn);
    exportRow->addStretch();
    hdrCard->bodyLayout()->addLayout(exportRow);
    root->addWidget(hdrCard);

    auto *jsonCard = new CardWidget(QStringLiteral("Raw Capabilities JSON"), this);
    m_jsonPreview = new QPlainTextEdit(jsonCard);
    m_jsonPreview->setReadOnly(true);
    m_jsonPreview->setMinimumHeight(130);
    m_jsonPreview->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 11px;"));
    jsonCard->bodyLayout()->addWidget(m_jsonPreview);
    root->addWidget(jsonCard);

    auto *logCard = new CardWidget(QStringLiteral("Application Event Log"), this);
    m_logView = new QPlainTextEdit(logCard);
    m_logView->setReadOnly(true);
    m_logView->setMinimumHeight(150);
    m_logView->setMaximumBlockCount(400);
    m_logView->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 11px;"));
    logCard->bodyLayout()->addWidget(m_logView);
    root->addWidget(logCard);
}

void DiagnosticsPage::updateDiagnostics(const HardwareCapabilities &caps, const QString &configPath, const QString &logPath) {
    m_summaryLabel->setText(QStringLiteral("Compatibility: %1 — %2\nLaptop: %3 (%4) • BIOS: %5 • EC: %6 • Kernel: %7\nConfig: %8 • Log: %9")
        .arg(caps.compatibilityTierLabel, caps.compatibilityReason,
             caps.productName.isEmpty() ? QStringLiteral("Unknown") : caps.productName,
             caps.sysVendor.isEmpty() ? QStringLiteral("Unknown") : caps.sysVendor,
             caps.biosVersion.isEmpty() ? QStringLiteral("unknown") : caps.biosVersion,
             caps.ecFirmwareRelease.isEmpty() ? QStringLiteral("unknown") : caps.ecFirmwareRelease,
             caps.kernelRelease, configPath, logPath));

    QStringList hints;
    if (!caps.rgbRecoveryHint.isEmpty()) hints << caps.rgbRecoveryHint;
    if (!caps.fanRecoveryHint.isEmpty()) hints << caps.fanRecoveryHint;
    if (!hints.isEmpty()) {
        m_recoveryLabel->setText(QStringLiteral("Kernel / DKMS Recovery Notice:\n") + hints.join(QLatin1Char('\n')));
        m_recoveryLabel->setVisible(true);
    } else {
        m_recoveryLabel->setVisible(false);
    }

    struct Row { QString name; QString state; QString detail; };
    const QList<Row> rows = {
        {QStringLiteral("Compatibility Profile"), caps.compatibilityTierLabel, caps.compatibilityReason},
        {QStringLiteral("ACPI CLV0001 / DCHU"), caps.clvDchuPresent ? QStringLiteral("Present") : QStringLiteral("Missing"),
         QStringLiteral("ACPI _DSM bridge node for KBLED/WMI")},
        {QStringLiteral("Clevo WMBB WMI"), caps.clevoWmiPresent ? QStringLiteral("Present") : QStringLiteral("Missing"),
         caps.clevoWmiDriverBound ? QStringLiteral("Driver bound") : QStringLiteral("Present in ACPI WMI")},
        {QStringLiteral("Keyboard RGB (/dev/alg_rgb)"), caps.algRgbDevicePresent ? QStringLiteral("Active") : QStringLiteral("Not loaded"),
         caps.rgbExplanation},
        {QStringLiteral("Kernel Fan WMI (alg-fan)"), caps.algFanModuleLoaded ? QStringLiteral("Loaded") : QStringLiteral("Staged"),
         QStringLiteral("WMBB ABBC0F6D 0x70/0x63/0x64 telemetry driver")},
        {QStringLiteral("Fan RPM / Manual EC"), caps.fanRpmSensorPresent ? QStringLiteral("RPM Active") : QStringLiteral("Awaiting alg_fan"),
         caps.fanSafetyExplanation},
        {QStringLiteral("Battery Charge Limit"), caps.batteryChargeLimitSupported
            ? (caps.batteryFlexiWritable ? QStringLiteral("Active (RW)") : QStringLiteral("Read-Only"))
            : QStringLiteral("Unavailable"),
         caps.batteryLimitExplanation},
        {QStringLiteral("Intel RAPL Energy"), caps.raplEnergyReadable ? QStringLiteral("Readable") : QStringLiteral("Root-only (0400)"),
         caps.raplExplanation},
        {QStringLiteral("NVIDIA Telemetry (nvidia-smi)"), caps.nvidiaSmiAvailable ? QStringLiteral("Available") : QStringLiteral("Unavailable"),
         QStringLiteral("power.draw.average/instant + runtime PM")},
        {QStringLiteral("switcheroo-control"), caps.switcherooAvailable ? QStringLiteral("Available") : QStringLiteral("Unavailable"),
         QStringLiteral("PRIME Render Offload launcher")},
        {QStringLiteral("power-profiles-daemon"), caps.powerProfilesAvailable ? QStringLiteral("Available") : QStringLiteral("Unavailable"),
         QStringLiteral("Performance / Entertainment / Quiet")},
        {QStringLiteral("LACT Daemon"), caps.lactAvailable ? QStringLiteral("Installed") : QStringLiteral("Not installed"),
         QStringLiteral("Optional external GPU control daemon")}
    };

    m_probeTable->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        m_probeTable->setItem(i, 0, new QTableWidgetItem(rows.at(i).name));
        m_probeTable->setItem(i, 1, new QTableWidgetItem(rows.at(i).state));
        m_probeTable->setItem(i, 2, new QTableWidgetItem(rows.at(i).detail));
    }

    m_jsonPreview->setPlainText(QString::fromUtf8(QJsonDocument(caps.toJson()).toJson(QJsonDocument::Indented)));
}

void DiagnosticsPage::setLogLines(const QStringList &lines) {
    m_logView->setPlainText(lines.join(QChar('\n')));
}

void DiagnosticsPage::appendLogLine(const QString &line) {
    m_logView->appendPlainText(line);
}

}  // namespace acc
