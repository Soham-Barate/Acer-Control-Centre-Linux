#include "BatteryController.h"
#include "core/HardwareCapabilities.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace acc {

namespace {

constexpr int kMinStartPct = 10;
constexpr int kMaxStartPct = 95;
constexpr int kMinStopPct = 20;
constexpr int kMaxStopPct = 100;

QString readTrimmed(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

bool readInt(const QString &path, int &out) {
    const QString s = readTrimmed(path);
    if (s.isEmpty()) {
        return false;
    }
    bool ok = false;
    const int val = s.toInt(&ok);
    if (!ok) {
        return false;
    }
    out = val;
    return true;
}

bool writeText(const QString &path, const QByteArray &data, QString *errorOut) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot write %1: %2 (run sudo bash drivers/alg-fan/install-alg-fan.sh or check alg-rgb group membership)")
                            .arg(path, f.errorString());
        }
        return false;
    }
    if (f.write(data) != data.size()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Short write to %1").arg(path);
        }
        return false;
    }
    return true;
}

QString findAlgFanHwmonDir(const SystemPaths &paths) {
    const QDir hwmonDir(paths.hwmonPath());
    const QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &hm : hwmons) {
        const QString base = hwmonDir.filePath(hm);
        if (readTrimmed(base + QStringLiteral("/name")) == QStringLiteral("alg_fan")) {
            return base;
        }
    }
    return {};
}

} // namespace

void BatteryController::decodeCmd77(quint32 rawCmd77,
                                    bool &enabledOut,
                                    int &startPercentOut,
                                    int &stopPercentOut) {
    enabledOut = (rawCmd77 & 0x01U) != 0U;
    startPercentOut = static_cast<int>((rawCmd77 >> 8) & 0xFFU);
    stopPercentOut = static_cast<int>((rawCmd77 >> 16) & 0xFFU);
}

quint32 BatteryController::packSetThresholdsArg(int startPercent, int stopPercent) {
    const quint32 start = static_cast<quint32>(std::clamp(startPercent, kMinStartPct, kMaxStartPct));
    const quint32 stop = static_cast<quint32>(std::clamp(stopPercent, kMinStopPct, kMaxStopPct));
    return (0x06U << 24) | ((stop & 0xFFU) << 8) | (start & 0xFFU);
}

quint32 BatteryController::packSetEnableArg(bool enabled) {
    return (0x05U << 24) | (enabled ? 1U : 0U);
}

bool BatteryController::validateThresholds(int startPercent, int stopPercent, QString *errorOut) {
    if (startPercent < kMinStartPct || startPercent > kMaxStartPct) {
        if (errorOut) {
            *errorOut = QStringLiteral("Start threshold must be between %1% and %2%.")
                            .arg(kMinStartPct).arg(kMaxStartPct);
        }
        return false;
    }
    if (stopPercent < kMinStopPct || stopPercent > kMaxStopPct) {
        if (errorOut) {
            *errorOut = QStringLiteral("Stop threshold must be between %1% and %2%.")
                            .arg(kMinStopPct).arg(kMaxStopPct);
        }
        return false;
    }
    if (startPercent >= stopPercent) {
        if (errorOut) {
            *errorOut = QStringLiteral("Start threshold (%1%) must be strictly below Stop threshold (%2%).")
                            .arg(startPercent).arg(stopPercent);
        }
        return false;
    }
    return true;
}

bool BatteryController::parseFlexiStateLine(const QString &line,
                                            bool &supportedOut,
                                            bool &enabledOut,
                                            int &startOut,
                                            int &stopOut,
                                            bool &writableOut) {
    supportedOut = false;
    enabledOut = false;
    startOut = 40;
    stopOut = 80;
    writableOut = false;

    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    const QStringList parts = trimmed.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    bool sawAny = false;
    for (const QString &part : parts) {
        const int eq = part.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString k = part.left(eq).trimmed();
        const QString v = part.mid(eq + 1).trimmed();
        if (k == QStringLiteral("supported")) {
            supportedOut = (v == QStringLiteral("1") || v == QStringLiteral("true"));
            sawAny = true;
        } else if (k == QStringLiteral("enabled")) {
            enabledOut = (v == QStringLiteral("1") || v == QStringLiteral("true"));
            sawAny = true;
        } else if (k == QStringLiteral("start")) {
            bool ok = false;
            const int s = v.toInt(&ok);
            if (ok) startOut = s;
        } else if (k == QStringLiteral("stop")) {
            bool ok = false;
            const int e = v.toInt(&ok);
            if (ok) stopOut = e;
        } else if (k == QStringLiteral("writable")) {
            writableOut = (v == QStringLiteral("1") || v == QStringLiteral("true"));
        }
    }
    if (startOut == 0 && stopOut == 0) {
        startOut = 40;
        stopOut = 80;
    }
    return sawAny;
}

void BatteryController::populateFlexiStatus(const SystemPaths &paths, BatteryMetrics &batOut) {
    // 1. Check alg_fan hwmon FlexiCharger WMI bridge (0x77/0x76)
    const QString algDir = findAlgFanHwmonDir(paths);
    if (!algDir.isEmpty()) {
        const QString stateStr = readTrimmed(algDir + QStringLiteral("/flexicharger_state"));
        const QString cfgPath = algDir + QStringLiteral("/flexicharger_config");
        bool supported = false, enabled = false, modWritable = false;
        int startPct = 40, stopPct = 80;
        if (parseFlexiStateLine(stateStr, supported, enabled, startPct, stopPct, modWritable) && supported) {
            batOut.chargeLimitSupported = true;
            batOut.flexiSupported = true;
            batOut.flexiEnabled = enabled;
            batOut.chargeStartPercent = std::clamp(startPct, 0, 100);
            batOut.chargeStopPercent = std::clamp(stopPct, 0, 100);
            batOut.flexiBackend = QStringLiteral("alg-fan WMI (0x76/0x77)");
            batOut.flexiWritable = modWritable && HardwareCapabilities::isEffectivelyWritable(cfgPath);
            batOut.chargeLimitReason = batOut.flexiWritable
                ? QStringLiteral("Active via alg-fan WMI FlexiCharger (SCMD 0x76 / GCMD 0x77).")
                : QStringLiteral("Detected via alg-fan WMI, but %1 is read-only for current user (check alg-rgb group / modprobe param).")
                      .arg(cfgPath);
            return;
        }
    }

    // 2. Standard Linux power_supply BAT* charge threshold fallback
    const QDir psDir(paths.powerSupplyPath());
    const QStringList batNames = psDir.entryList(QStringList{QStringLiteral("BAT*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    const QString batDir = batNames.isEmpty() ? QString() : psDir.filePath(batNames.first());
    const QString endPath = batDir.isEmpty() ? QString() : (batDir + QStringLiteral("/charge_control_end_threshold"));
    const QString startPath = batDir.isEmpty() ? QString() : (batDir + QStringLiteral("/charge_control_start_threshold"));
    const QString consPath = batDir.isEmpty() ? QString() : (batDir + QStringLiteral("/conservation_mode"));
    if (!batDir.isEmpty() && (QFileInfo::exists(endPath) || QFileInfo::exists(consPath))) {
        batOut.chargeLimitSupported = true;
        batOut.flexiSupported = true;
        batOut.flexiBackend = QStringLiteral("sysfs %1").arg(batNames.first());
        int s = 40, e = 80;
        if (readInt(startPath, s)) batOut.chargeStartPercent = s;
        if (readInt(endPath, e)) {
            batOut.chargeStopPercent = e;
            batOut.flexiEnabled = (e < 100);
        }
        batOut.flexiWritable = HardwareCapabilities::isEffectivelyWritable(endPath)
                            || HardwareCapabilities::isEffectivelyWritable(consPath);
        batOut.chargeLimitReason = QStringLiteral("Standard Linux battery charge threshold exposed.");
        return;
    }

    // 3. Not yet exposed by loaded kernel driver
    batOut.chargeLimitSupported = false;
    batOut.flexiSupported = false;
    batOut.flexiWritable = false;
    batOut.flexiBackend = QStringLiteral("Unavailable");
    batOut.chargeLimitReason = !algDir.isEmpty()
        ? QStringLiteral("Loaded alg-fan module predates FlexiCharger (0x76/0x77) support. Update DKMS with: sudo bash drivers/alg-fan/install-alg-fan.sh")
        : QStringLiteral("No FlexiCharger or BAT0 charge_control_* node loaded. Install alg-fan DKMS (sudo bash drivers/alg-fan/install-alg-fan.sh) to unlock WMBB 0x76/0x77 custom start/stop thresholds.");
}

bool BatteryController::applyFlexiCharger(const SystemPaths &paths,
                                          bool enabled,
                                          int startPercent,
                                          int stopPercent,
                                          QString *errorOut) {
    if (!validateThresholds(startPercent, stopPercent, errorOut)) {
        return false;
    }

    const QString algDir = findAlgFanHwmonDir(paths);
    if (!algDir.isEmpty()) {
        const QString cfgPath = algDir + QStringLiteral("/flexicharger_config");
        if (QFileInfo::exists(cfgPath)) {
            const QByteArray payload = QStringLiteral("%1 %2 %3\n")
                .arg(enabled ? 1 : 0)
                .arg(startPercent)
                .arg(stopPercent)
                .toUtf8();
            return writeText(cfgPath, payload, errorOut);
        }
    }

    const QDir psDir(paths.powerSupplyPath());
    const QStringList batNames = psDir.entryList(QStringList{QStringLiteral("BAT*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    const QString batDir = batNames.isEmpty() ? QString() : psDir.filePath(batNames.first());
    const QString startPath = batDir.isEmpty() ? QString() : (batDir + QStringLiteral("/charge_control_start_threshold"));
    const QString endPath = batDir.isEmpty() ? QString() : (batDir + QStringLiteral("/charge_control_end_threshold"));
    if (!batDir.isEmpty() && QFileInfo::exists(endPath)) {
        const int targetStart = enabled ? startPercent : 95;
        const int targetStop = enabled ? stopPercent : 100;
        if (QFileInfo::exists(startPath)) {
            if (!writeText(startPath, QByteArray::number(targetStart) + '\n', errorOut)) {
                return false;
            }
        }
        return writeText(endPath, QByteArray::number(targetStop) + '\n', errorOut);
    }

    if (errorOut) {
        *errorOut = QStringLiteral("FlexiCharger interface unavailable. Run: sudo bash drivers/alg-fan/install-alg-fan.sh");
    }
    return false;
}

} // namespace acc
