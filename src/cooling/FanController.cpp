#include "FanController.h"
#include "core/HardwareCapabilities.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace acc {

namespace {

constexpr quint32 kClevoTachNumerator = 2156220U;
constexpr int kMinSafeDutyPercent = 25;
constexpr double kBoostFloorTempC = 85.0;
constexpr double kEmergencyAutoTempC = 90.0;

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
            *errorOut = QStringLiteral("Cannot open %1 for writing: %2").arg(path, f.errorString());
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

int FanController::decodeClevoRpm(quint16 raw, RpmScaleMode mode) {
    if (raw == 0 || raw == 0xFFFF) {
        return 0;
    }
    if (mode == RpmScaleMode::DirectRaw) {
        return (raw > 12000) ? 0 : static_cast<int>(raw);
    }
    if (raw < 150) {
        return 0;
    }
    const quint32 rpm = kClevoTachNumerator / raw;
    if (rpm > 12000U) {
        return 0;
    }
    return static_cast<int>(rpm);
}

void FanController::decodeCmd70(quint32 rawCmd70, quint16 &fan1Raw, quint16 &fan2Raw) {
    fan1Raw = static_cast<quint16>(rawCmd70 & 0xFFFFU);
    fan2Raw = static_cast<quint16>((rawCmd70 >> 16) & 0xFFFFU);
}

FanInfoTuple FanController::decodeFanInfoCmd(quint32 rawInfo) {
    FanInfoTuple info;
    if (rawInfo == 0xFFFFFFFFU) {
        return info;
    }
    info.valid = true;
    info.localTempC = static_cast<int>(rawInfo & 0xFFU);
    info.remoteTempC = static_cast<int>((rawInfo >> 8) & 0xFFU);
    info.dutyRaw = static_cast<int>((rawInfo >> 16) & 0xFFU);
    info.dutyPercent = rawDutyToPercent(info.dutyRaw);
    return info;
}

quint32 FanController::packSetFanDutyArgs(int cpuDutyRaw, int gpuDutyRaw, int fan3DutyRaw, int fan4DutyRaw) {
    const quint32 d1 = static_cast<quint32>(std::clamp(cpuDutyRaw, 0, 255));
    const quint32 d2 = static_cast<quint32>(std::clamp(gpuDutyRaw, 0, 255));
    const quint32 d3 = static_cast<quint32>(std::clamp(fan3DutyRaw, 0, 255));
    const quint32 d4 = static_cast<quint32>(std::clamp(fan4DutyRaw, 0, 255));
    return d1 | (d2 << 8) | (d3 << 16) | (d4 << 24);
}

int FanController::percentToRawDuty(int percent) {
    const int p = std::clamp(percent, 0, 100);
    return std::clamp(qRound((p / 100.0) * 255.0), 0, 255);
}

int FanController::rawDutyToPercent(int rawDuty) {
    const int d = std::clamp(rawDuty, 0, 255);
    return std::clamp(qRound((d / 255.0) * 100.0), 0, 100);
}

bool FanController::evaluateThermalSafety(int requestedPercent,
                                          double maxTempC,
                                          int &safePercentOut,
                                          bool &mustRestoreAutoOut,
                                          QString *reasonOut) {
    mustRestoreAutoOut = false;

    if (requestedPercent < 0 || requestedPercent > 100) {
        safePercentOut = 0;
        if (reasonOut) {
            *reasonOut = QStringLiteral("Fan duty percentage must be between %1% and 100%.").arg(kMinSafeDutyPercent);
        }
        return false;
    }

    if (maxTempC >= kEmergencyAutoTempC) {
        mustRestoreAutoOut = true;
        safePercentOut = 100;
        if (reasonOut) {
            *reasonOut = QStringLiteral("Critical temperature (>= 90 °C): forcing emergency restore to Firmware Auto (0x69).");
        }
        return false;
    }

    if (requestedPercent < kMinSafeDutyPercent) {
        safePercentOut = 0;
        if (reasonOut) {
            *reasonOut = QStringLiteral("Safety floor violation: manual duty below %1% is rejected to prevent fan stall.").arg(kMinSafeDutyPercent);
        }
        return false;
    }

    safePercentOut = requestedPercent;
    if (maxTempC >= kBoostFloorTempC && safePercentOut < 80) {
        safePercentOut = 80;
        if (reasonOut) {
            *reasonOut = QStringLiteral("Thermal protection (>= 85 °C): raised requested manual duty to 80% minimum floor.");
        }
        return true;
    }

    if (reasonOut) {
        *reasonOut = QStringLiteral("Manual duty %1% within safe thermal operating bounds.").arg(safePercentOut);
    }
    return true;
}

FanMetrics FanController::readStatus(const SystemPaths &paths) {
    FanMetrics fan;
    fan.manualControlSupported = false;
    fan.modeLabel = QStringLiteral("Auto (BIOS EC)");
    fan.backendName = QStringLiteral("Unavailable");

    const QDir hwmonDir(paths.hwmonPath());
    const QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

    QString chosenBase = findAlgFanHwmonDir(paths);
    if (chosenBase.isEmpty()) {
        // Fallback: scan generic hwmon devices with fan*_input
        for (const QString &hm : hwmons) {
            const QString base = hwmonDir.filePath(hm);
            const QDir d(base);
            if (!d.entryList(QStringList{QStringLiteral("fan*_input")}, QDir::Files).isEmpty()) {
                chosenBase = base;
                break;
            }
        }
    }

    if (!chosenBase.isEmpty()) {
        const QDir d(chosenBase);
        const QString name = readTrimmed(d.filePath(QStringLiteral("name")));
        fan.hwmonPath = chosenBase;
        fan.sensorName = name.isEmpty() ? QStringLiteral("hwmon") : name;
        fan.backendName = (name == QStringLiteral("alg_fan"))
            ? QStringLiteral("alg-fan WMI (ABBC0F6D)")
            : QStringLiteral("hwmon (%1)").arg(fan.sensorName);

        int f1 = 0;
        if (readInt(d.filePath(QStringLiteral("fan1_input")), f1)) {
            fan.rpmAvailable = true;
            fan.cpuFanAvailable = true;
            fan.cpuFanRpm = std::max(0, f1);
            fan.rpm = fan.cpuFanRpm;
            fan.fanCount = 1;
        }

        int f2 = 0;
        if (readInt(d.filePath(QStringLiteral("fan2_input")), f2)) {
            fan.rpmAvailable = true;
            fan.gpuFanAvailable = true;
            fan.gpuFanRpm = std::max(0, f2);
            fan.rpm = std::max(fan.rpm, fan.gpuFanRpm);
            fan.fanCount = 2;
        }

        int pwm1 = -1;
        if (readInt(d.filePath(QStringLiteral("pwm1")), pwm1)) {
            fan.cpuDutyPercent = rawDutyToPercent(pwm1);
        }
        int pwm2 = -1;
        if (readInt(d.filePath(QStringLiteral("pwm2")), pwm2)) {
            fan.gpuDutyPercent = rawDutyToPercent(pwm2);
        }

        int en1 = 2;
        if (readInt(d.filePath(QStringLiteral("pwm1_enable")), en1) && en1 == 1) {
            fan.modeLabel = QStringLiteral("Manual (Watchdog)");
        } else {
            fan.modeLabel = QStringLiteral("Auto (BIOS EC)");
        }

        fan.manualControlSupported = HardwareCapabilities::isEffectivelyWritable(d.filePath(QStringLiteral("pwm1")));

        const QString rawDbg = readTrimmed(d.filePath(QStringLiteral("raw_debug")));
        if (!rawDbg.isEmpty()) {
            fan.rawDebugLine = rawDbg.section(QLatin1Char('\n'), 0, 0);
        }
    }

    if (!fan.rpmAvailable) {
        fan.statusMessage = QStringLiteral(
            "No hwmon fan*_input node loaded. Protocol mapped in docs/FAN_PROTOCOL.md; "
            "stage drivers/alg-fan/ (read-only WMI) to unlock live CPU/GPU RPM telemetry.");
    } else if (fan.manualControlSupported) {
        fan.statusMessage = QStringLiteral(
            "Live dual-fan RPM active via %1; watchdog-guarded manual duty unlocked.").arg(fan.backendName);
    } else {
        fan.statusMessage = QStringLiteral(
            "Live RPM monitoring active via %1 (Read-only telemetry; EC controls fan curve automatically).")
            .arg(fan.backendName);
    }

    return fan;
}

bool FanController::applyManualDutyPercent(const SystemPaths &paths,
                                           const HardwareCapabilities &caps,
                                           int cpuPercent,
                                           int gpuPercent,
                                           double maxTempC,
                                           QString *errorOut) {
    if (!caps.manualFanControlAllowed) {
        if (errorOut) {
            *errorOut = QStringLiteral("Manual fan control is safety-locked (awaiting explicit user unlock / kernel experimental_fan_write=1).");
        }
        return false;
    }

    int safeCpuPct = 0;
    bool restoreAutoCpu = false;
    QString safetyReason;
    if (!evaluateThermalSafety(cpuPercent, maxTempC, safeCpuPct, restoreAutoCpu, &safetyReason)) {
        if (restoreAutoCpu) {
            restoreAutoControl(paths, caps, nullptr);
        }
        if (errorOut) *errorOut = safetyReason;
        return false;
    }

    int safeGpuPct = 0;
    bool restoreAutoGpu = false;
    if (!evaluateThermalSafety(gpuPercent, maxTempC, safeGpuPct, restoreAutoGpu, &safetyReason)) {
        if (restoreAutoGpu) {
            restoreAutoControl(paths, caps, nullptr);
        }
        if (errorOut) *errorOut = safetyReason;
        return false;
    }

    const QString base = findAlgFanHwmonDir(paths);
    if (base.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("alg_fan hwmon device not found.");
        return false;
    }

    const int rawCpu = percentToRawDuty(safeCpuPct);
    const int rawGpu = percentToRawDuty(safeGpuPct);
    if (!writeText(base + QStringLiteral("/pwm1"), QByteArray::number(rawCpu) + '\n', errorOut)) {
        return false;
    }
    if (QFileInfo::exists(base + QStringLiteral("/pwm2"))) {
        if (!writeText(base + QStringLiteral("/pwm2"), QByteArray::number(rawGpu) + '\n', errorOut)) {
            return false;
        }
    }
    return true;
}

bool FanController::restoreAutoControl(const SystemPaths &paths,
                                       const HardwareCapabilities &caps,
                                       QString *errorOut) {
    if (!caps.manualFanControlAllowed) {
        if (errorOut) {
            *errorOut = QStringLiteral("Manual fan writes are disabled (already in Firmware Auto).");
        }
        return false;
    }
    const QString base = findAlgFanHwmonDir(paths);
    if (base.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("alg_fan hwmon device not found.");
        return false;
    }
    const bool ok1 = writeText(base + QStringLiteral("/pwm1_enable"), QByteArrayLiteral("2\n"), errorOut);
    if (!ok1) return false;
    if (QFileInfo::exists(base + QStringLiteral("/pwm2_enable"))) {
        return writeText(base + QStringLiteral("/pwm2_enable"), QByteArrayLiteral("2\n"), errorOut);
    }
    return true;
}

} // namespace acc
