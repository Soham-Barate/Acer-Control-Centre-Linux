#include "Widgets.h"

#include <QApplication>
#include <QConicalGradient>
#include <QFont>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QtMath>

namespace {

void drawSlantedMeterTicks(QPainter &p, const QRectF &r, int segments, qreal ratio,
                           const QColor &activeColor, const QColor &inactiveColor) {
    const int count = qMax(8, segments);
    const qreal slant = 3.5;
    const qreal usableW = qMax(10.0, r.width() - slant);
    const qreal step = usableW / qreal(count);
    const qreal barW = qMax(1.8, step * 0.54);
    const int litCount = qRound(qBound(0.0, ratio, 1.0) * count);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    for (int i = 0; i < count; ++i) {
        const qreal x = r.left() + i * step;
        QPolygonF poly;
        poly << QPointF(x + slant, r.top())
             << QPointF(x + slant + barW, r.top())
             << QPointF(x + barW, r.bottom())
             << QPointF(x, r.bottom());
        p.setBrush(i < litCount ? activeColor : inactiveColor);
        p.drawPolygon(poly);
    }
    p.restore();
}

void drawOpenRingTickBase(QPainter &p, const QPointF &center, qreal radius, int ticks = 36) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // 270-degree sweep clockwise starting from 180 deg (left / 9 o'clock) -> 180 -> 90 -> 0 -> -90 (bottom)
    // Wait: in Qt screen coords (0=right, 90=down, 180=left, 270=up):
    // Clockwise from 180 deg (left) spans 180 -> 270 (up) -> 360 (right) -> 450 (down).
    for (int i = 0; i <= ticks; ++i) {
        const qreal deg = 180.0 + (270.0 * i) / qreal(ticks);
        const qreal rad = qDegreesToRadians(deg);
        const bool major = (i % 6 == 0);
        const qreal rOut = radius;
        const qreal rIn = radius - (major ? 7.0 : 4.0);
        p.setPen(QPen(major ? QColor(0x5B, 0x67, 0x77) : QColor(0x28, 0x30, 0x3C), major ? 1.5 : 1.0));
        p.drawLine(QPointF(center.x() + rIn * qCos(rad), center.y() + rIn * qSin(rad)),
                   QPointF(center.x() + rOut * qCos(rad), center.y() + rOut * qSin(rad)));
    }
    p.setPen(QPen(QColor(0x1E, 0x24, 0x2E), 3.0, Qt::SolidLine, Qt::FlatCap));
    const qreal trackR = radius - 9.0;
    p.drawArc(QRectF(center.x() - trackR, center.y() - trackR, trackR * 2.0, trackR * 2.0),
              180 * 16, -270 * 16);
    p.restore();
}

}  // namespace

// ===================== StatusPill =====================

StatusPill::StatusPill(const QString &text, PillTone tone, QWidget *parent)
    : QLabel(text, parent) {
    setAlignment(Qt::AlignCenter);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    setFixedHeight(22);
    setStatus(text, tone);
}

void StatusPill::setStatus(const QString &text, PillTone tone) {
    setText(text);
    QString fg = QStringLiteral("#B8C2CF");
    QString bg = QStringLiteral("#06080B");
    QString bd = QStringLiteral("#46505E");
    switch (tone) {
    case PillTone::Info:
        fg = QStringLiteral("#00CCFF");
        bg = QStringLiteral("#03151E");
        bd = QStringLiteral("#009FCC");
        break;
    case PillTone::Success:
        fg = QStringLiteral("#00FF53");
        bg = QStringLiteral("#04190C");
        bd = QStringLiteral("#189E46");
        break;
    case PillTone::Warning:
        fg = QStringLiteral("#FFB800");
        bg = QStringLiteral("#1B1303");
        bd = QStringLiteral("#B88400");
        break;
    case PillTone::Danger:
        fg = QStringLiteral("#FF5C54");
        bg = QStringLiteral("#1D0605");
        bd = QStringLiteral("#BD2C24");
        break;
    case PillTone::Muted:
    default:
        break;
    }
    setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background-color: %2; border: 1px solid %3; "
        "border-radius: 0px; padding: 2px 8px; font-size: 11px; font-weight: 500; }")
        .arg(fg, bg, bd));
}

// ===================== CardWidget =====================

CardWidget::CardWidget(const QString &title, QWidget *parent)
    : QFrame(parent) {
    setAttribute(Qt::WA_StyledBackground, false);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 4, 12, 10);
    outer->setSpacing(8);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 2);
    header->setSpacing(8);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setFixedSize(16, 16);
    m_iconLabel->setVisible(false);

    m_titleLabel = new QLabel(title, this);
    m_titleLabel->setObjectName(QStringLiteral("CardTitle"));
    m_titleLabel->setFixedHeight(22);
    m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    m_badge = new StatusPill(QString(), PillTone::Muted, this);
    m_badge->setVisible(false);

    header->addWidget(m_iconLabel);
    header->addWidget(m_titleLabel);
    header->addStretch();
    header->addWidget(m_badge);

    m_body = new QVBoxLayout();
    m_body->setContentsMargins(0, 2, 0, 0);
    m_body->setSpacing(8);
    m_body->setAlignment(Qt::AlignTop);

    outer->addLayout(header, 0);
    outer->addLayout(m_body, 1);
}

void CardWidget::setTitle(const QString &title) {
    m_titleLabel->setText(title);
}

void CardWidget::setHeaderIcon(const QString &resourcePath) {
    if (resourcePath.isEmpty()) {
        m_iconLabel->setVisible(false);
        return;
    }
    const QIcon ic(resourcePath);
    const QPixmap pix = ic.pixmap(16, 16);
    if (!pix.isNull()) {
        m_iconLabel->setPixmap(pix);
        m_iconLabel->setVisible(true);
    }
}

void CardWidget::setHeaderBadge(const QString &text, PillTone tone) {
    if (text.isEmpty()) {
        m_badge->setVisible(false);
    } else {
        m_badge->setStatus(text, tone);
        m_badge->setVisible(true);
    }
}

void CardWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const QRectF r = rect();
    p.fillRect(r, QColor(0x00, 0x00, 0x00));

    const qreal dividerY = 29.0;
    p.setPen(QPen(QColor(0x9A, 0xA3, 0xAE), 1.0, Qt::SolidLine));
    p.drawLine(QPointF(0.5, dividerY), QPointF(r.width() - 0.5, dividerY));

    QPen dotPen(QColor(0x70, 0x70, 0x70), 1.0, Qt::DotLine);
    p.setPen(dotPen);
    p.drawLine(QPointF(0.5, dividerY + 1.0), QPointF(0.5, r.height() - 0.5));
    p.drawLine(QPointF(r.width() - 0.5, dividerY + 1.0), QPointF(r.width() - 0.5, r.height() - 0.5));
    p.drawLine(QPointF(0.5, r.height() - 0.5), QPointF(r.width() - 0.5, r.height() - 0.5));
}

// ===================== SegmentedMeterBar =====================

SegmentedMeterBar::SegmentedMeterBar(QWidget *parent)
    : QWidget(parent) {
    setFixedHeight(13);
    setMinimumWidth(110);
}

void SegmentedMeterBar::setValue(int percent, const QColor &fillColor) {
    m_percent = qBound(0, percent, 100);
    m_fillColor = fillColor;
    update();
}

void SegmentedMeterBar::setSegmentCount(int count) {
    m_segments = qMax(8, count);
    update();
}

void SegmentedMeterBar::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const QRectF r = QRectF(rect()).adjusted(0.0, 2.0, 0.0, -2.0);
    drawSlantedMeterTicks(p, r, m_segments, m_percent / 100.0,
                          m_fillColor, QColor(0x1E, 0x24, 0x2E));
}

// ===================== HatchedSliderWidget =====================

HatchedSliderWidget::HatchedSliderWidget(int minVal, int maxVal, QWidget *parent)
    : QWidget(parent),
      m_min(minVal),
      m_max(qMax(minVal + 1, maxVal)),
      m_value(minVal),
      m_leftLabel(QString::number(minVal)),
      m_rightLabel(QString::number(maxVal)) {
    setFixedHeight(32);
    setMinimumWidth(140);
    setCursor(Qt::PointingHandCursor);
}

void HatchedSliderWidget::setRange(int minVal, int maxVal) {
    m_min = minVal;
    m_max = qMax(minVal + 1, maxVal);
    m_value = qBound(m_min, m_value, m_max);
    m_leftLabel = QString::number(m_min);
    m_rightLabel = QString::number(m_max);
    update();
}

void HatchedSliderWidget::setValue(int val) {
    const int clamped = qBound(m_min, val, m_max);
    if (clamped != m_value) {
        m_value = clamped;
        update();
    }
}

void HatchedSliderWidget::setAccentColor(const QColor &color) {
    m_accent = color;
    update();
}

void HatchedSliderWidget::setEdgeLabels(const QString &leftText, const QString &rightText) {
    m_leftLabel = leftText;
    m_rightLabel = rightText;
    update();
}

QRectF HatchedSliderWidget::trackRect() const {
    return QRectF(8.0, 2.0, qMax(40.0, width() - 16.0), 10.0);
}

void HatchedSliderWidget::updateValueFromPos(int x) {
    const QRectF tr = trackRect();
    const qreal ratio = qBound(0.0, (x - tr.left()) / tr.width(), 1.0);
    const int newVal = m_min + qRound(ratio * (m_max - m_min));
    if (newVal != m_value) {
        m_value = newVal;
        update();
        emit valueChanged(m_value);
    }
}

void HatchedSliderWidget::mousePressEvent(QMouseEvent *event) {
    if (!isEnabled() || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    m_dragging = true;
    updateValueFromPos(qRound(event->position().x()));
}

void HatchedSliderWidget::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging && isEnabled()) {
        updateValueFromPos(qRound(event->position().x()));
    }
}

void HatchedSliderWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (m_dragging) {
        m_dragging = false;
        update();
        emit sliderReleased();
    }
    QWidget::mouseReleaseEvent(event);
}

void HatchedSliderWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF tr = trackRect();
    const qreal ratio = (m_max > m_min) ? qreal(m_value - m_min) / qreal(m_max - m_min) : 0.0;
    const QColor activeColor = isEnabled() ? m_accent : QColor(0x46, 0x50, 0x5E);
    const QColor inactiveColor = isEnabled() ? QColor(0x1E, 0x24, 0x2E) : QColor(0x13, 0x17, 0x1E);
    const int segCount = qBound(24, qRound(tr.width() / 7.5), 60);
    drawSlantedMeterTicks(p, tr, segCount, ratio, activeColor, inactiveColor);

    // Pentagon pointer handle below track
    const qreal hx = tr.left() + ratio * tr.width();
    const qreal hy = tr.bottom() + 2.0;
    QPolygonF thumb;
    thumb << QPointF(hx, hy)
          << QPointF(hx + 5.0, hy + 4.5)
          << QPointF(hx + 5.0, hy + 11.0)
          << QPointF(hx - 5.0, hy + 11.0)
          << QPointF(hx - 5.0, hy + 4.5);
    p.setBrush(QColor(0x05, 0x08, 0x0D));
    p.setPen(QPen(isEnabled() ? QColor(0xF4, 0xF7, 0xFB) : QColor(0x5A, 0x64, 0x72), 1.4));
    p.drawPolygon(thumb);

    QFont sf = font();
    sf.setPixelSize(10);
    p.setFont(sf);
    p.setPen(isEnabled() ? QColor(0x9A, 0xA3, 0xAE) : QColor(0x46, 0x4E, 0x5B));
    p.drawText(QRectF(tr.left(), tr.bottom() + 4.0, 52.0, 14.0), Qt::AlignLeft | Qt::AlignVCenter, m_leftLabel);
    p.drawText(QRectF(tr.right() - 52.0, tr.bottom() + 4.0, 52.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, m_rightLabel);
}

// ===================== HeroDualArcDial =====================

HeroDualArcDial::HeroDualArcDial(QWidget *parent)
    : QWidget(parent),
      m_clockIcon(QStringLiteral(":/icons/ic_clock.svg")),
      m_tempIcon(QStringLiteral(":/icons/ic_temperature.svg")) {
    setMinimumSize(390, 310);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
}

void HeroDualArcDial::setTargetMode(TargetMode mode) {
    if (m_mode != mode) {
        m_mode = mode;
        update();
    }
}

void HeroDualArcDial::setTelemetry(double clockMHz, double maxClockMHz, double tempC,
                                   const QString &clockSubtitle, const QString &tempSubtitle) {
    m_clockMHz = qMax(0.0, clockMHz);
    m_maxClockMHz = qMax(1000.0, maxClockMHz);
    m_tempC = qBound(0.0, tempC, 110.0);
    m_clockSubtitle = clockSubtitle;
    m_tempSubtitle = tempSubtitle;
    update();
}

void HeroDualArcDial::mouseMoveEvent(QMouseEvent *event) {
    const bool over = m_centerHitRect.contains(event->position());
    if (over != m_hoverCenter) {
        m_hoverCenter = over;
        update();
    }
}

void HeroDualArcDial::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_centerHitRect.contains(event->position())) {
        m_mode = (m_mode == TargetMode::Cpu) ? TargetMode::Gpu : TargetMode::Cpu;
        update();
        emit targetModeToggled(m_mode);
        return;
    }
    QWidget::mousePressEvent(event);
}

void HeroDualArcDial::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal w = width();
    const qreal h = height();
    const qreal cx = w * 0.5;
    const qreal cy = h * 0.50;
    const qreal dialW = qMin(w * 0.78, h * 0.92 * (696.0 / 390.0));
    const qreal dialH = dialW * (390.0 / 696.0);
    const qreal R_arc = dialW * (334.0 / 696.0);
    const qreal hubRadius = dialH * 0.175;

    // 1. Subtle radial cyan/violet flare rays around center hub
    p.save();
    for (int i = 0; i < 72; ++i) {
        const qreal a = qDegreesToRadians(i * 5.0);
        const qreal r0 = hubRadius * 1.04;
        const qreal r1 = dialH * 0.44;
        QColor rayCol = (i % 2 == 0) ? QColor(0x00, 0xCC, 0xFF, 28) : QColor(0x6D, 0x4C, 0xFF, 18);
        p.setPen(QPen(rayCol, 1.0));
        p.drawLine(QPointF(cx + r0 * qCos(a), cy + r0 * qSin(a)),
                   QPointF(cx + r1 * qCos(a), cy + r1 * qSin(a)));
    }
    p.restore();

    // 2. Left 0..7 (x1000 MHz) semicircular-segment scale (146.4 deg bottom-left -> 213.8 deg top-left)
    const qreal scaleStartDeg = 146.4;
    const qreal scaleEndDeg = 213.8;
    const qreal scaleSpan = scaleEndDeg - scaleStartDeg;
    const QRectF outerArcBox(cx - R_arc, cy - R_arc, R_arc * 2.0, R_arc * 2.0);
    p.setPen(QPen(QColor(0x3B, 0x45, 0x54), 1.6, Qt::SolidLine, Qt::FlatCap));
    p.drawArc(outerArcBox, qRound((360.0 - scaleStartDeg) * 16.0), qRound(-scaleSpan * 16.0));

    QFont scaleFont = font();
    scaleFont.setPixelSize(13);
    scaleFont.setWeight(QFont::Medium);
    p.setFont(scaleFont);

    const int subTicks = 35; // 7 major steps * 5 subdivisions
    for (int i = 0; i <= subTicks; ++i) {
        const qreal deg = scaleStartDeg + (scaleSpan * i) / qreal(subTicks);
        const qreal rad = qDegreesToRadians(deg);
        const bool major = (i % 5 == 0);
        const qreal rOuter = R_arc;
        const qreal rInner = R_arc - (major ? 12.0 : 6.0);
        p.setPen(QPen(major ? QColor(0xD8, 0xE2, 0xEE) : QColor(0x62, 0x6E, 0x7E), major ? 1.8 : 1.0));
        p.drawLine(QPointF(cx + rInner * qCos(rad), cy + rInner * qSin(rad)),
                   QPointF(cx + rOuter * qCos(rad), cy + rOuter * qSin(rad)));
        if (major) {
            const int digit = i / 5;
            const qreal rText = R_arc - 25.0;
            const QPointF pt(cx + rText * qCos(rad), cy + rText * qSin(rad));
            p.setPen(QColor(0xE8, 0xEE, 0xF5));
            p.drawText(QRectF(pt.x() - 12.0, pt.y() - 10.0, 24.0, 20.0), Qt::AlignCenter, QString::number(digit));
        }
    }

    QFont smallFont = font();
    smallFont.setPixelSize(10);
    p.setFont(smallFont);
    p.setPen(QColor(0x9A, 0xA3, 0xAE));
    p.drawText(QRectF(cx - dialW * 0.44, cy + dialH * 0.515, 72.0, 14.0),
               Qt::AlignCenter, QStringLiteral("x1000 MHz"));

    // 3. Active cyan progress sweep + crisp starburst needle
    const qreal clockRatio = qBound(0.0, m_clockMHz / 7000.0, 1.0);
    const qreal needleDeg = scaleStartDeg + clockRatio * scaleSpan;
    if (clockRatio > 0.01) {
        const qreal sweepR = R_arc - 4.0;
        QRectF sweepBox(cx - sweepR, cy - sweepR, sweepR * 2.0, sweepR * 2.0);
        p.setPen(QPen(QColor(0x00, 0xCC, 0xFF, 220), 3.0, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(sweepBox, qRound((360.0 - scaleStartDeg) * 16.0), qRound(-(scaleSpan * clockRatio) * 16.0));
    }

    // Needle rays + glowing pointer line
    p.save();
    const qreal needleRad = qDegreesToRadians(needleDeg);
    const qreal tipR = R_arc - 6.0;
    const qreal startR = hubRadius + 2.0;
    for (int f = -4; f <= 4; ++f) {
        if (f == 0) continue;
        const qreal a = qDegreesToRadians(needleDeg + f * 1.9);
        const qreal len = tipR * (1.0 - qAbs(f) * 0.10);
        p.setPen(QPen(QColor(0x00, 0xCC, 0xFF, 80 - qAbs(f) * 14), 1.0));
        p.drawLine(QPointF(cx + startR * qCos(a), cy + startR * qSin(a)),
                   QPointF(cx + len * qCos(a), cy + len * qSin(a)));
    }
    p.setPen(QPen(QColor(0x00, 0xCC, 0xFF), 2.8, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(cx + startR * qCos(needleRad), cy + startR * qSin(needleRad)),
               QPointF(cx + tipR * qCos(needleRad), cy + tipR * qSin(needleRad)));
    p.setPen(QPen(QColor(0xE8, 0xFB, 0xFF), 1.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(cx + (startR + 8.0) * qCos(needleRad), cy + (startR + 8.0) * qSin(needleRad)),
               QPointF(cx + tipR * qCos(needleRad), cy + tipR * qSin(needleRad)));
    p.restore();

    // 4. Right thermal spectrum arc (+33.6 deg green bottom .. -33.6 deg red top)
    p.save();
    const qreal tempR = R_arc - 2.0;
    QRectF tempBox(cx - tempR, cy - tempR, tempR * 2.0, tempR * 2.0);
    const qreal ySpan = tempR * qSin(qDegreesToRadians(33.6));
    QLinearGradient thermalGrad(QPointF(cx, cy - ySpan), QPointF(cx, cy + ySpan));
    thermalGrad.setColorAt(0.00, QColor(0xFF, 0x2A, 0x22));
    thermalGrad.setColorAt(0.48, QColor(0xFF, 0xB8, 0x00));
    thermalGrad.setColorAt(0.75, QColor(0x8A, 0xF0, 0x00));
    thermalGrad.setColorAt(1.00, QColor(0x00, 0xFF, 0x53));
    p.setPen(QPen(QBrush(thermalGrad), 4.5, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(tempBox, qRound(-33.6 * 16.0), qRound(67.2 * 16.0));
    p.restore();

    // Thermal marker triangle pointing onto the right arc
    const qreal tempRatio = qBound(0.0, (m_tempC - 25.0) / 75.0, 1.0);
    const qreal tempDeg = 33.6 - tempRatio * 67.2;
    const qreal tempRad = qDegreesToRadians(tempDeg);
    const QPointF tipPt(cx + (tempR - 5.0) * qCos(tempRad), cy + (tempR - 5.0) * qSin(tempRad));
    const QPointF perp(-qSin(tempRad), qCos(tempRad));
    const QPointF dir(qCos(tempRad), qSin(tempRad));
    QPolygonF tri;
    tri << tipPt
        << (tipPt - dir * 10.0 + perp * 4.5)
        << (tipPt - dir * 10.0 - perp * 4.5);
    const QColor markerColor = m_tempC >= 85.0 ? QColor(0xFF, 0x3B, 0x30)
                             : (m_tempC >= 70.0 ? QColor(0xFF, 0xB8, 0x00) : QColor(0x00, 0xFF, 0x53));
    p.setBrush(markerColor);
    p.setPen(QPen(QColor(0xFF, 0xFF, 0xFF), 0.8));
    p.drawPolygon(tri);

    QFont tickFont = font();
    tickFont.setPixelSize(11);
    p.setFont(tickFont);
    p.setPen(QColor(0xF4, 0xF7, 0xFB));
    p.drawText(QRectF(cx + dialW * 0.25, cy - 18.0, 56.0, 18.0),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("%1 °C").arg(qRound(m_tempC)));

    // 5. Center CPU / GPU orb with radial cyan-violet glow ring
    m_centerHitRect = QRectF(cx - hubRadius, cy - hubRadius, hubRadius * 2.0, hubRadius * 2.0);
    QRadialGradient orbGlow(QPointF(cx, cy), hubRadius * 1.45);
    orbGlow.setColorAt(0.65, QColor(0x00, 0xCC, 0xFF, m_hoverCenter ? 160 : 95));
    orbGlow.setColorAt(0.84, QColor(0x7B, 0x4F, 0xFF, 55));
    orbGlow.setColorAt(1.0, Qt::transparent);
    p.setBrush(orbGlow);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(cx, cy), hubRadius * 1.45, hubRadius * 1.45);

    p.setBrush(m_hoverCenter ? QColor(0x06, 0x1D, 0x2B) : QColor(0x02, 0x05, 0x09));
    p.setPen(QPen(QColor(0x00, 0xCC, 0xFF, m_hoverCenter ? 255 : 220), 1.8));
    p.drawEllipse(m_centerHitRect);

    QFont hubFont = font();
    hubFont.setPixelSize(qMax(17, qRound(hubRadius * 0.45)));
    hubFont.setWeight(QFont::DemiBold);
    p.setFont(hubFont);
    p.setPen(QColor(0xF4, 0xF7, 0xFB));
    p.drawText(m_centerHitRect, Qt::AlignCenter,
               m_mode == TargetMode::Cpu ? QStringLiteral("CPU") : QStringLiteral("GPU"));

    // 6. Flanking Clock speed / Temperature icon badges outside R_arc
    const qreal leftX = qMax(2.0, cx - R_arc - 66.0);
    if (!m_clockIcon.isNull()) {
        m_clockIcon.paint(&p, QRect(qRound(leftX), qRound(cy - 10.0), 18, 18));
    }
    p.setFont(smallFont);
    p.setPen(QColor(0xB8, 0xC2, 0xCF));
    p.drawText(QRectF(leftX + 22.0, cy - 10.0, 66.0, 20.0), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Clock speed"));

    const qreal rightX = cx + dialW * 0.25;
    if (!m_tempIcon.isNull()) {
        m_tempIcon.paint(&p, QRect(qRound(rightX), qRound(cy + 3.0), 16, 16));
    }
    p.drawText(QRectF(rightX + 20.0, cy + 3.0, 76.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Temperature"));
}

// ===================== RingGaugeWidget =====================

RingGaugeWidget::RingGaugeWidget(const QString &title, QWidget *parent)
    : QWidget(parent),
      m_title(title) {
    setMinimumSize(116, 132);
}

void RingGaugeWidget::setValue(int percent, const QString &centerText, const QString &subtitle, const QColor &accent) {
    m_percent = qBound(0, percent, 100);
    m_centerText = centerText;
    m_subtitle = subtitle;
    m_accent = accent;
    update();
}

void RingGaugeWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal dia = qMin(width() - 20.0, height() - 40.0);
    const qreal cx = width() * 0.5;
    const qreal cy = 6.0 + dia * 0.5;
    const QRectF ringRect(cx - dia * 0.5, cy - dia * 0.5, dia, dia);

    drawOpenRingTickBase(p, QPointF(cx, cy), dia * 0.5, 30);

    const qreal span = 270.0 * (m_percent / 100.0);
    if (m_percent > 0) {
        const qreal trackR = dia * 0.5 - 9.0;
        const QRectF arcRect(cx - trackR, cy - trackR, trackR * 2.0, trackR * 2.0);
        p.setPen(QPen(m_accent, 3.6, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(arcRect, 180 * 16, qRound(-span * 16.0));
    }

    // Crisp pointer tip on ring
    const qreal needleRad = qDegreesToRadians(180.0 + span);
    p.setPen(QPen(QColor(0xF4, 0xF7, 0xFB, 185), 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(cx + (dia * 0.25) * qCos(needleRad), cy + (dia * 0.25) * qSin(needleRad)),
               QPointF(cx + (dia * 0.45) * qCos(needleRad), cy + (dia * 0.45) * qSin(needleRad)));

    QFont valFont = font();
    valFont.setPixelSize(qMax(15, qRound(dia * 0.23)));
    valFont.setWeight(QFont::Light);
    p.setFont(valFont);
    p.setPen(QColor(0xF4, 0xF7, 0xFB));
    p.drawText(ringRect.adjusted(0, -4, 0, -4), Qt::AlignCenter, m_centerText);

    QFont titleFont = font();
    titleFont.setPixelSize(11);
    p.setFont(titleFont);
    p.setPen(QColor(0xB8, 0xC2, 0xCF));
    p.drawText(QRectF(4.0, ringRect.bottom() + 2.0, width() - 8.0, 15.0), Qt::AlignCenter, m_title);

    QFont subFont = font();
    subFont.setPixelSize(10);
    p.setFont(subFont);
    p.setPen(QColor(0x84, 0x90, 0xA0));
    p.drawText(QRectF(4.0, ringRect.bottom() + 17.0, width() - 8.0, 15.0), Qt::AlignCenter, m_subtitle);
}

// ===================== ArcGaugeWidget =====================

ArcGaugeWidget::ArcGaugeWidget(const QString &title, QWidget *parent)
    : QWidget(parent),
      m_title(title) {
    setMinimumSize(156, 156);
}

void ArcGaugeWidget::setValue(int percent, const QString &primaryText, const QString &subtitle, const QColor &accent) {
    m_percent = qBound(0, percent, 100);
    m_primaryText = primaryText;
    m_subtitle = subtitle;
    m_accent = accent;
    update();
}

void ArcGaugeWidget::setValue(double value, double maxValue, const QString &primaryText, const QString &subtitle,
                              const QColor &accent) {
    const int pct = (maxValue > 0.0) ? qRound((value / maxValue) * 100.0) : 0;
    setValue(pct, primaryText, subtitle, accent);
}

void ArcGaugeWidget::setUnavailable(const QString &subtitle) {
    setValue(0, QStringLiteral("N/A"), subtitle, QColor(0x52, 0x5B, 0x68));
}

void ArcGaugeWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal dia = qMin(width() - 28.0, height() - 48.0);
    const qreal cx = width() * 0.5;
    const qreal cy = 8.0 + dia * 0.5;
    const QRectF ringRect(cx - dia * 0.5, cy - dia * 0.5, dia, dia);

    drawOpenRingTickBase(p, QPointF(cx, cy), dia * 0.5, 36);

    if (m_percent > 0) {
        const qreal trackR = dia * 0.5 - 9.0;
        const QRectF arcRect(cx - trackR, cy - trackR, trackR * 2.0, trackR * 2.0);
        const qreal span = 270.0 * (m_percent / 100.0);
        p.setPen(QPen(m_accent, 5.0, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(arcRect, 180 * 16, qRound(-span * 16.0));
    }

    QFont valFont = font();
    valFont.setPixelSize(qMax(16, qRound(dia * 0.21)));
    valFont.setWeight(QFont::Light);
    p.setFont(valFont);
    p.setPen(QColor(0xF4, 0xF7, 0xFB));
    p.drawText(ringRect.adjusted(0, -4, 0, -4), Qt::AlignCenter, m_primaryText);

    QFont titleFont = font();
    titleFont.setPixelSize(11);
    p.setFont(titleFont);
    p.setPen(QColor(0xB8, 0xC2, 0xCF));
    p.drawText(QRectF(4.0, ringRect.bottom() + 4.0, width() - 8.0, 16.0), Qt::AlignCenter, m_title);

    QFont subFont = font();
    subFont.setPixelSize(10);
    p.setFont(subFont);
    p.setPen(QColor(0x00, 0xCC, 0xFF));
    p.drawText(QRectF(4.0, ringRect.bottom() + 21.0, width() - 8.0, 16.0), Qt::AlignCenter, m_subtitle);
}

// ===================== MetricTileWidget =====================

MetricTileWidget::MetricTileWidget(const QString &title, QWidget *parent)
    : QFrame(parent) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 8, 10, 8);
    lay->setSpacing(4);

    m_titleLabel = new QLabel(title, this);
    m_titleLabel->setStyleSheet(QStringLiteral("font-size: 11px; color: #8490A0;"));

    m_valueLabel = new QLabel(QStringLiteral("--"), this);
    m_valueLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 300; color: #F4F7FB;"));

    m_subLabel = new QLabel(this);
    m_subLabel->setStyleSheet(QStringLiteral("font-size: 11px; color: #00CCFF;"));
    m_subLabel->setWordWrap(true);

    m_bar = new SegmentedMeterBar(this);
    m_bar->setSegmentCount(22);
    m_bar->setVisible(false);

    lay->addWidget(m_titleLabel);
    lay->addWidget(m_valueLabel);
    lay->addWidget(m_bar);
    lay->addWidget(m_subLabel);
}

void MetricTileWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0x04, 0x05, 0x07));
    p.setPen(QPen(QColor(0x3B, 0x44, 0x52), 1.0, Qt::DotLine));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

void MetricTileWidget::setMetric(const QString &primaryValue, const QString &secondaryLine,
                                 int barPercent, const QColor &accent) {
    m_valueLabel->setText(primaryValue);
    m_subLabel->setText(secondaryLine);
    if (barPercent >= 0) {
        m_bar->setVisible(true);
        m_bar->setValue(barPercent, accent);
    } else {
        m_bar->setVisible(false);
    }
}

// ===================== TelemetryChartWidget =====================

TelemetryChartWidget::TelemetryChartWidget(QWidget *parent)
    : QWidget(parent) {
    setMinimumHeight(135);
}

void TelemetryChartWidget::setSeries(const QList<Series> &series, double minY, double maxY, const QString &unit) {
    m_series = series;
    m_minY = minY;
    m_maxY = qMax(minY + 1.0, maxY);
    m_unit = unit;
    update();
}

void TelemetryChartWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(68.0, 20.0, -10.0, -18.0);
    p.fillRect(rect(), QColor(0x00, 0x00, 0x00));

    QFont axFont = font();
    axFont.setPixelSize(10);
    p.setFont(axFont);

    const int steps = 3;
    for (int i = 0; i <= steps; ++i) {
        const qreal frac = qreal(i) / steps;
        const qreal y = r.bottom() - frac * r.height();
        const double val = m_minY + frac * (m_maxY - m_minY);
        p.setPen(QPen(QColor(0x1C, 0x22, 0x2B), 1.0, Qt::DotLine));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(QColor(0x84, 0x90, 0xA0));
        p.drawText(QRectF(2.0, y - 8.0, 62.0, 16.0), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1%2").arg(qRound(val)).arg(m_unit));
    }

    qreal lx = r.right();
    for (int s = m_series.size() - 1; s >= 0; --s) {
        const auto &ser = m_series.at(s);
        if (ser.label.isEmpty()) continue;
        const int tw = fontMetrics().horizontalAdvance(ser.label) + 14;
        lx -= tw;
        p.setPen(ser.color);
        p.drawText(QRectF(lx, 2.0, tw, 15.0), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("■ %1").arg(ser.label));
        lx -= 8.0;
    }

    int maxPts = 0;
    for (const auto &s : m_series) {
        maxPts = qMax(maxPts, s.values.size());
    }
    if (maxPts < 2) {
        p.setPen(QColor(0x84, 0x90, 0xA0));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("Collecting live telemetry history..."));
        return;
    }

    for (const auto &ser : m_series) {
        if (ser.values.size() < 2) continue;
        QPainterPath path;
        const int n = ser.values.size();
        for (int i = 0; i < n; ++i) {
            const qreal x = r.left() + (qreal(i) / (n - 1)) * r.width();
            const qreal v = qBound(m_minY, ser.values.at(i), m_maxY);
            const qreal y = r.bottom() - ((v - m_minY) / (m_maxY - m_minY)) * r.height();
            if (i == 0) path.moveTo(x, y);
            else path.lineTo(x, y);
        }
        p.setPen(QPen(ser.color, 2.0));
        p.drawPath(path);
    }
}
