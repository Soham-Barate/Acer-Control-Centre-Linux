#pragma once

#include <QColor>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QList>
#include <QRectF>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>

enum class PillTone {
    Info,
    Success,
    Warning,
    Danger,
    Muted
};

class StatusPill : public QLabel {
    Q_OBJECT
public:
    explicit StatusPill(const QString &text = QString(), PillTone tone = PillTone::Muted, QWidget *parent = nullptr);
    void setStatus(const QString &text, PillTone tone);
};

/// Rectangular cockpit panel: pure black canvas, hairline solid divider under title,
/// and 1px dotted perimeter along the left, right, and bottom edges (0px corner radius).
class CardWidget : public QFrame {
    Q_OBJECT
public:
    explicit CardWidget(const QString &title = QString(), QWidget *parent = nullptr);
    QVBoxLayout *bodyLayout() const { return m_body; }
    void setTitle(const QString &title);
    void setHeaderIcon(const QString &resourcePath);
    void setHeaderBadge(const QString &text, PillTone tone = PillTone::Info);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QLabel *m_iconLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    StatusPill *m_badge = nullptr;
    QVBoxLayout *m_body = nullptr;
};

/// 45-degree slanted diagonal tick meter bar.
class SegmentedMeterBar : public QWidget {
    Q_OBJECT
public:
    explicit SegmentedMeterBar(QWidget *parent = nullptr);
    void setValue(int percent, const QColor &fillColor = QColor(0x00, 0xCC, 0xFF));
    void setFraction(double fraction, const QColor &fillColor = QColor(0x00, 0xCC, 0xFF)) {
        setValue(qRound(fraction * 100.0), fillColor);
    }
    void setSegmentCount(int count);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_percent = 0;
    int m_segments = 34;
    QColor m_fillColor = QColor(0x00, 0xCC, 0xFF);
};

/// Interactive diagonal-hatch slider with hollow pentagon pointer and scale labels.
class HatchedSliderWidget : public QWidget {
    Q_OBJECT
public:
    explicit HatchedSliderWidget(int minVal = 0, int maxVal = 100, QWidget *parent = nullptr);

    void setRange(int minVal, int maxVal);
    void setValue(int val);
    int value() const { return m_value; }
    bool isSliderDown() const { return m_dragging; }
    void setAccentColor(const QColor &color);
    void setEdgeLabels(const QString &leftText, const QString &rightText);

signals:
    void valueChanged(int value);
    void sliderReleased();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateValueFromPos(int x);
    QRectF trackRect() const;

    int m_min = 0;
    int m_max = 100;
    int m_value = 0;
    bool m_dragging = false;
    QColor m_accent = QColor(0x00, 0xCC, 0xFF);
    QString m_leftLabel;
    QString m_rightLabel;
};

/// Radial dual-arc CPU/GPU speedometer rendered with high-DPI vector geometry.
class HeroDualArcDial : public QWidget {
    Q_OBJECT
public:
    explicit HeroDualArcDial(QWidget *parent = nullptr);

    enum class TargetMode { Cpu = 0, Gpu = 1 };
    TargetMode targetMode() const { return m_mode; }
    void setTargetMode(TargetMode mode);

    void setTelemetry(double clockMHz, double maxClockMHz, double tempC,
                      const QString &clockSubtitle, const QString &tempSubtitle);

signals:
    void targetModeToggled(TargetMode newMode);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    TargetMode m_mode = TargetMode::Cpu;
    double m_clockMHz = 0.0;
    double m_maxClockMHz = 5000.0;
    double m_tempC = 0.0;
    QString m_clockSubtitle;
    QString m_tempSubtitle;
    bool m_hoverCenter = false;
    QRectF m_centerHitRect;

    QIcon m_clockIcon;
    QIcon m_tempIcon;
};

/// 270-degree open ring gauge for Memory / Storage.
class RingGaugeWidget : public QWidget {
    Q_OBJECT
public:
    explicit RingGaugeWidget(const QString &title = QString(), QWidget *parent = nullptr);
    void setValue(int percent, const QString &centerText, const QString &subtitle,
                  const QColor &accent = QColor(0x00, 0xCC, 0xFF));
    void setReading(double percent, const QString &centerText, const QString &subtitle,
                    const QColor &accent = QColor(0x00, 0xCC, 0xFF)) {
        setValue(qRound(percent), centerText, subtitle, accent);
    }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    QString m_centerText = QStringLiteral("--");
    QString m_subtitle;
    int m_percent = 0;
    QColor m_accent = QColor(0x00, 0xCC, 0xFF);
};

class ArcGaugeWidget : public QWidget {
    Q_OBJECT
public:
    explicit ArcGaugeWidget(const QString &title, QWidget *parent = nullptr);
    void setValue(int percent, const QString &primaryText, const QString &subtitle,
                  const QColor &accent = QColor(0x00, 0xCC, 0xFF));
    void setValue(double value, double maxValue, const QString &primaryText, const QString &subtitle,
                  const QColor &accent = QColor(0x00, 0xCC, 0xFF));
    void setUnavailable(const QString &subtitle = QStringLiteral("Unavailable"));

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    int m_percent = 0;
    QString m_primaryText = QStringLiteral("--");
    QString m_subtitle;
    QColor m_accent = QColor(0x00, 0xCC, 0xFF);
};

class MetricTileWidget : public QFrame {
    Q_OBJECT
public:
    explicit MetricTileWidget(const QString &title, QWidget *parent = nullptr);
    void setMetric(const QString &primaryValue, const QString &secondaryLine = QString(),
                   int barPercent = -1, const QColor &accent = QColor(0x00, 0xCC, 0xFF));

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QLabel *m_titleLabel = nullptr;
    QLabel *m_valueLabel = nullptr;
    QLabel *m_subLabel = nullptr;
    SegmentedMeterBar *m_bar = nullptr;
};

class TelemetryChartWidget : public QWidget {
    Q_OBJECT
public:
    struct Series {
        QString label;
        QColor color;
        QList<double> values;
    };

    explicit TelemetryChartWidget(QWidget *parent = nullptr);
    void setSeries(const QList<Series> &series, double minY, double maxY, const QString &unit);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QList<Series> m_series;
    double m_minY = 0.0;
    double m_maxY = 100.0;
    QString m_unit = QStringLiteral("°C");
};
