#pragma once

#include "core/HardwareCapabilities.h"
#include "monitoring/TelemetryModels.h"

#include <QList>
#include <QString>

namespace acc {

struct LaunchableApp {
    QString name;
    QString exec;
    QString iconName;
    QString desktopFile;
    bool terminal = false;
};

class GpuManager {
public:
    explicit GpuManager(SystemPaths paths = SystemPaths{});

    GpuMetrics poll(bool avoidWakingSuspendedGpu,
                    const QString &activeSwitchMode = QStringLiteral("dynamic"),
                    const QString &activeProfile = QString());
    bool launchWithPrime(const QString &commandLine, QString *errorOut = nullptr, qint64 *pidOut = nullptr);
    bool launchWithSelectedGpu(const QString &commandLine, const QString &switchMode, QString *errorOut = nullptr, qint64 *pidOut = nullptr);
    QList<LaunchableApp> discoverLaunchableApps() const;

    static bool isGpuSwitchingAllowedForProfile(const QString &activeProfile);
    static QString effectiveSwitchModeForProfile(const QString &activeProfile, const QString &savedSwitchMode);

    // Pure parsers exposed for testing
    static bool parseNvidiaSmiCsv(const QString &line, GpuMetrics &out);
    static QList<GpuProcessInfo> parseNvidiaComputeAppsCsv(const QString &output);
    static QList<GpuProcessInfo> parseNvidiaPmonOutput(const QString &output);
    static QList<SwitcherooDevice> parseSwitcherooOutput(const QString &output);
    static QString sanitizeDesktopExec(const QString &execLine);

private:
    QString findPciGpuSlot(const QString &vendorHex, QString *vendorOut = nullptr) const;
    QString readRuntimePmStatus(const QString &dgpuPci) const;
    QString readDisplayMode() const;
    bool detectMuxSupported() const;
    static bool runCommand(const QString &program, const QStringList &args, int timeoutMs, QString &stdoutOut, QString &stderrOut);

    SystemPaths m_paths;
    QList<SwitcherooDevice> m_cachedSwitcheroo;
    bool m_switcherooQueried = false;
};

} // namespace acc
