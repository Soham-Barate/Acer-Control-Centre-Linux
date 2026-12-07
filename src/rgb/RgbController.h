#pragma once

#include "core/HardwareCapabilities.h"
#include "monitoring/TelemetryModels.h"

#include <QColor>
#include <QElapsedTimer>
#include <QFile>
#include <QMutex>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace acc {

class RgbController : public QObject {
    Q_OBJECT
public:
    explicit RgbController(SystemPaths paths = SystemPaths{}, QObject *parent = nullptr);
    ~RgbController() override;

    RgbStatus status() const;

    // Verified luma-alg_rgb /dev/alg_rgb commands (CLV0001 _DSM 0x67)
    bool setAlgColor(int r, int g, int b, const QString &zoneHex = QStringLiteral("0xf0"), QString *errorOut = nullptr);
    bool setAlgBrightness(int level, QString *errorOut = nullptr);
    bool setAlgEffect(const QString &effectName, QString *errorOut = nullptr);
    bool setAlgEffect(const QString &effectName, int speedPercent, const QString &zoneHex = QString(), QString *errorOut = nullptr);
    bool setAlgPower(bool on, QString *errorOut = nullptr);
    bool resetAlg(QString *errorOut = nullptr);

    void setEffectSpeed(int speedPercent);
    void stopAnimation(bool restoreStaticColor = true);
    bool isAnimating() const;
    QString activeEffectName() const;
    int effectSpeedPercent() const;

    // Verified standard Linux sysfs kbd_backlight fallback
    bool setSysfsBrightness(int value, QString *errorOut = nullptr);

    // Pure parser, effect engine & validators for testing
    static bool parseAlgStateLine(const QString &line, RgbStatus &out);
    static QStringList supportedEffects();
    static QStringList unsupportedHardwareEffects();
    static bool isEffectSupported(const QString &effectName);
    static QStringList supportedZones();
    static bool isValidZoneHex(const QString &zoneHex);
    static double speedMultiplierForPercent(int speedPercent);
    static int tickIntervalMsForSpeed(int speedPercent);
    static void computeEffectFrame(const QString &effectName,
                                   int baseR, int baseG, int baseB,
                                   double elapsedSec, quint64 frameIndex, double zoneOffset,
                                   int &outR, int &outG, int &outB);

signals:
    void animationFrameUpdated(const QColor &color);

private slots:
    void onAnimationTick();

private:
    bool writeAlgCommandLocked(const QString &command, QString *errorOut);
    bool writeFrameCommandLocked(int r, int g, int b, const QString &zoneHex, QString *errorOut);
    void stopExternalCliAnimationIfLive() const;
    static bool parseHexRgb(const QString &hex, int &r, int &g, int &b);

    SystemPaths m_paths;
    mutable QMutex m_algMutex;

    QTimer m_animTimer;
    QElapsedTimer m_animClock;
    QFile m_animDevice;
    bool m_animating = false;
    QString m_activeEffect = QStringLiteral("none");
    QString m_activeZone = QStringLiteral("0xf0");
    int m_baseR = 0;
    int m_baseG = 184;
    int m_baseB = 255;
    QColor m_lastFrameColor = QColor(0x00, 0xB8, 0xFF);
    int m_speedPercent = 50;
    double m_accumulatedPhaseSec = 0.0;
    qint64 m_lastClockNs = 0;
    quint64 m_frameIndex = 0;
};

} // namespace acc
