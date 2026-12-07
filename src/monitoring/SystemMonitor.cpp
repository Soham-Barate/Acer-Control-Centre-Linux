#include "SystemMonitor.h"
#include "battery/BatteryController.h"
#include "cooling/FanController.h"
#include "core/AppLogger.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTextStream>
#include <algorithm>

namespace acc {

namespace {

QString readTextFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

QString readTrimmedLine(const QString &path) {
    return readTextFile(path).trimmed();
}

bool readDoubleFromFile(const QString &path, double &out) {
    const QString s = readTrimmedLine(path);
    if (s.isEmpty()) {
        return false;
    }
    bool ok = false;
    const double val = s.toDouble(&ok);
    if (ok) {
        out = val;
    }
    return ok;
}

bool readIntFromFile(const QString &path, int &out) {
    const QString s = readTrimmedLine(path);
    if (s.isEmpty()) {
        return false;
    }
    bool ok = false;
    const int val = s.toInt(&ok);
    if (ok) {
        out = val;
    }
    return ok;
}

} // namespace

SystemMonitor::SystemMonitor(SystemPaths paths) : m_paths(std::move(paths)) {}

bool SystemMonitor::parseProcStatCpuLine(const QString &line, quint64 &totalTicks, quint64 &idleTicks) {
    if (!line.startsWith(QStringLiteral("cpu "))) {
        return false;
    }
    const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.size() < 5) {
        return false;
    }
    quint64 total = 0;
    quint64 idle = 0;
    for (int i = 1; i < parts.size(); ++i) {
        bool ok = false;
        const quint64 v = parts.at(i).toULongLong(&ok);
        if (!ok) {
            return false;
        }
        total += v;
        if (i == 4 || i == 5) { // idle + iowait
            idle += v;
        }
    }
    totalTicks = total;
    idleTicks = idle;
    return true;
}

MemoryMetrics SystemMonitor::parseProcMeminfo(const QString &content) {
    MemoryMetrics mem;
    if (content.isEmpty()) {
        return mem;
    }
    double memTotalKb = 0.0;
    double memAvailKb = 0.0;
    double memFreeKb = 0.0;
    double swapTotalKb = 0.0;
    double swapFreeKb = 0.0;
    bool hasTotal = false;
    bool hasAvail = false;

    const QStringList lines = content.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0) {
            continue;
        }
        const QString key = line.left(colon).trimmed();
        const QString rest = line.mid(colon + 1).trimmed();
        const QString numStr = rest.section(QLatin1Char(' '), 0, 0);
        bool ok = false;
        const double kb = numStr.toDouble(&ok);
        if (!ok) {
            continue;
        }
        if (key == QStringLiteral("MemTotal")) {
            memTotalKb = kb;
            hasTotal = true;
        } else if (key == QStringLiteral("MemAvailable")) {
            memAvailKb = kb;
            hasAvail = true;
        } else if (key == QStringLiteral("MemFree")) {
            memFreeKb = kb;
        } else if (key == QStringLiteral("SwapTotal")) {
            swapTotalKb = kb;
        } else if (key == QStringLiteral("SwapFree")) {
            swapFreeKb = kb;
        }
    }

    if (!hasTotal || memTotalKb <= 0.0) {
        return mem;
    }
    if (!hasAvail) {
        memAvailKb = memFreeKb;
    }

    constexpr double kKbPerGiB = 1024.0 * 1024.0;
    const double usedKb = std::max(0.0, memTotalKb - memAvailKb);
    mem.available = true;
    mem.totalGiB = memTotalKb / kKbPerGiB;
    mem.availableGiB = memAvailKb / kKbPerGiB;
    mem.usedGiB = usedKb / kKbPerGiB;
    mem.usedPercent = std::clamp((usedKb / memTotalKb) * 100.0, 0.0, 100.0);
    mem.swapTotalGiB = swapTotalKb / kKbPerGiB;
    mem.swapUsedGiB = std::max(0.0, swapTotalKb - swapFreeKb) / kKbPerGiB;
    return mem;
}

CpuMetrics SystemMonitor::readCpu() {
    CpuMetrics cpu;

    // 0. CPU model name from /proc/cpuinfo
    const QString cpuinfoText = readTextFile(m_paths.procCpuinfoPath());
    if (!cpuinfoText.isEmpty()) {
        for (const QString &line : cpuinfoText.split(QLatin1Char('\n'))) {
            if (line.startsWith(QStringLiteral("model name"))) {
                const int colon = line.indexOf(QLatin1Char(':'));
                if (colon > 0) {
                    cpu.modelName = line.mid(colon + 1).trimmed();
                    break;
                }
            }
        }
    }

    // 1. CPU utilization from /proc/stat
    const QString statText = readTextFile(m_paths.procStatPath());
    if (!statText.isEmpty()) {
        const QString firstLine = statText.section(QLatin1Char('\n'), 0, 0);
        quint64 total = 0;
        quint64 idle = 0;
        if (parseProcStatCpuLine(firstLine, total, idle)) {
            cpu.available = true;
            if (m_hasPrevCpu && total > m_prevTotalTicks) {
                const quint64 deltaTotal = total - m_prevTotalTicks;
                const quint64 deltaIdle = idle >= m_prevIdleTicks ? (idle - m_prevIdleTicks) : 0;
                const double busy = static_cast<double>(deltaTotal - std::min(deltaTotal, deltaIdle));
                cpu.utilizationPercent = std::clamp((busy / static_cast<double>(deltaTotal)) * 100.0, 0.0, 100.0);
            }
            m_prevTotalTicks = total;
            m_prevIdleTicks = idle;
            m_hasPrevCpu = true;
        }
    }

    // 2. CPU frequencies & governor/EPP
    const QDir cpuDir(m_paths.cpuPath());
    const QStringList cpuEntries = cpuDir.entryList(QStringList{QStringLiteral("cpu[0-9]*")}, QDir::Dirs);
    double sumKhz = 0.0;
    double maxKhz = 0.0;
    int freqCount = 0;
    int cores = 0;
    static const QRegularExpression cpuRe(QStringLiteral("^cpu\\d+$"));
    for (const QString &entry : cpuEntries) {
        if (!cpuRe.match(entry).hasMatch()) {
            continue;
        }
        ++cores;
        const QString cpufreq = cpuDir.filePath(entry + QStringLiteral("/cpufreq"));
        double curKhz = 0.0;
        if (readDoubleFromFile(cpufreq + QStringLiteral("/scaling_cur_freq"), curKhz)) {
            sumKhz += curKhz;
            maxKhz = std::max(maxKhz, curKhz);
            ++freqCount;
        }
        if (cpu.governor.isEmpty()) {
            cpu.governor = readTrimmedLine(cpufreq + QStringLiteral("/scaling_governor"));
        }
        if (cpu.epp.isEmpty()) {
            cpu.epp = readTrimmedLine(cpufreq + QStringLiteral("/energy_performance_preference"));
        }
        if (cpu.availableEpps.isEmpty()) {
            const QString epps = readTrimmedLine(cpufreq + QStringLiteral("/energy_performance_available_preferences"));
            if (!epps.isEmpty()) {
                cpu.availableEpps = epps.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            }
        }
    }
    cpu.coreCount = cores;
    if (freqCount > 0) {
        cpu.avgFreqMHz = (sumKhz / static_cast<double>(freqCount)) / 1000.0;
        cpu.maxFreqMHz = maxKhz / 1000.0;
        cpu.available = true;
    }

    // 3. CPU temperature from hwmon coretemp (dynamic lookup)
    const QDir hwmonDir(m_paths.hwmonPath());
    const QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hm : hwmons) {
        const QString base = hwmonDir.filePath(hm);
        if (readTrimmedLine(base + QStringLiteral("/name")) != QStringLiteral("coretemp")) {
            continue;
        }
        const QDir d(base);
        const QStringList inputs = d.entryList(QStringList{QStringLiteral("temp*_input")}, QDir::Files);
        for (const QString &inp : inputs) {
            const QString prefix = inp.left(inp.indexOf(QLatin1Char('_')));
            double millic = 0.0;
            if (!readDoubleFromFile(d.filePath(inp), millic)) {
                continue;
            }
            const double tempC = millic / 1000.0;
            QString label = readTrimmedLine(d.filePath(prefix + QStringLiteral("_label")));
            if (label.isEmpty()) {
                label = prefix;
            }
            double critMilli = 100000.0;
            readDoubleFromFile(d.filePath(prefix + QStringLiteral("_crit")), critMilli);

            if (label.contains(QStringLiteral("Package"), Qt::CaseInsensitive)) {
                cpu.packageTempC = tempC;
                cpu.tempAvailable = true;
            } else {
                cpu.coreTemps.append(CoreTempReading{label, tempC, critMilli / 1000.0});
            }
        }
        if (!cpu.tempAvailable && !cpu.coreTemps.isEmpty()) {
            cpu.packageTempC = cpu.coreTemps.first().tempC;
            cpu.tempAvailable = true;
        }
        break;
    }

    // Fallback to x86_pkg_temp or TCPU thermal zone if coretemp unavailable
    if (!cpu.tempAvailable) {
        const QDir tzDir(m_paths.thermalPath());
        const QStringList zones = tzDir.entryList(QStringList{QStringLiteral("thermal_zone*")}, QDir::Dirs);
        for (const QString &z : zones) {
            const QString base = tzDir.filePath(z);
            const QString type = readTrimmedLine(base + QStringLiteral("/type"));
            if (type == QStringLiteral("x86_pkg_temp") || type == QStringLiteral("TCPU")) {
                double millic = 0.0;
                if (readDoubleFromFile(base + QStringLiteral("/temp"), millic)) {
                    cpu.packageTempC = millic / 1000.0;
                    cpu.tempAvailable = true;
                    break;
                }
            }
        }
    }

    // 4. CPU Package power via RAPL (only if readable by user)
    const QString raplPath = m_paths.powercapPath() + QStringLiteral("/intel-rapl:0/energy_uj");
    if (QFileInfo::exists(raplPath)) {
        QFile f(raplPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            bool ok = false;
            const quint64 energyUj = QString::fromUtf8(f.readAll()).trimmed().toULongLong(&ok);
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            if (ok) {
                if (m_hasPrevRapl && nowMs > m_prevRaplTimeMs && energyUj >= m_prevRaplEnergyUj) {
                    const double dtSec = static_cast<double>(nowMs - m_prevRaplTimeMs) / 1000.0;
                    const double dJ = static_cast<double>(energyUj - m_prevRaplEnergyUj) / 1e6;
                    cpu.powerWatts = dJ / dtSec;
                    cpu.powerAvailable = true;
                } else {
                    cpu.powerUnavailableReason = QStringLiteral("Sampling initial RAPL energy delta...");
                }
                m_prevRaplEnergyUj = energyUj;
                m_prevRaplTimeMs = nowMs;
                m_hasPrevRapl = true;
            }
        } else {
            cpu.powerUnavailableReason = QStringLiteral("Restricted (root-only intel-rapl energy_uj)");
        }
    } else {
        cpu.powerUnavailableReason = QStringLiteral("RAPL interface unavailable");
    }

    return cpu;
}

MemoryMetrics SystemMonitor::readMemory() const {
    MemoryMetrics mem = parseProcMeminfo(readTextFile(m_paths.procMeminfoPath()));
    const QStorageInfo root = QStorageInfo::root();
    if (root.isValid() && root.isReady() && root.bytesTotal() > 0) {
        constexpr double kBytesPerGiB = 1024.0 * 1024.0 * 1024.0;
        const qint64 totalB = root.bytesTotal();
        const qint64 availB = root.bytesAvailable();
        const qint64 usedB = std::max<qint64>(0, totalB - availB);
        mem.storageAvailable = true;
        mem.storageTotalGiB = static_cast<double>(totalB) / kBytesPerGiB;
        mem.storageUsedGiB = static_cast<double>(usedB) / kBytesPerGiB;
        mem.storageUsedPercent = std::clamp((static_cast<double>(usedB) / static_cast<double>(totalB)) * 100.0, 0.0, 100.0);
    }
    return mem;
}

QList<ThermalSensorReading> SystemMonitor::readThermals() const {
    QList<ThermalSensorReading> readings;
    const QDir hwmonDir(m_paths.hwmonPath());
    const QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hm : hwmons) {
        const QString base = hwmonDir.filePath(hm);
        const QString name = readTrimmedLine(base + QStringLiteral("/name"));
        const QDir d(base);
        const QStringList inputs = d.entryList(QStringList{QStringLiteral("temp*_input")}, QDir::Files);
        for (const QString &inp : inputs) {
            const QString prefix = inp.left(inp.indexOf(QLatin1Char('_')));
            double millic = 0.0;
            if (!readDoubleFromFile(d.filePath(inp), millic)) {
                continue;
            }
            QString label = readTrimmedLine(d.filePath(prefix + QStringLiteral("_label")));
            if (label.isEmpty()) {
                label = name.isEmpty() ? prefix : name;
            }
            double critMilli = 0.0;
            const bool hasCrit = readDoubleFromFile(d.filePath(prefix + QStringLiteral("_crit")), critMilli);
            readings.append(ThermalSensorReading{
                name.isEmpty() ? hm : name,
                label,
                millic / 1000.0,
                hasCrit,
                critMilli / 1000.0
            });
        }
    }
    return readings;
}

BatteryMetrics SystemMonitor::readBattery() const {
    BatteryMetrics bat;
    const QDir psDir(m_paths.powerSupplyPath());
    const QStringList batNames = psDir.entryList(QStringList{QStringLiteral("BAT*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    const QString batDir = batNames.isEmpty() ? QString() : psDir.filePath(batNames.first());
    if (batDir.isEmpty() || !QFileInfo::exists(batDir)) {
        bat.chargeLimitReason = QStringLiteral("No battery power_supply device found.");
        return bat;
    }

    bat.present = true;
    bat.status = readTrimmedLine(batDir + QStringLiteral("/status"));
    if (bat.status.isEmpty()) {
        bat.status = QStringLiteral("Unknown");
    }
    readIntFromFile(batDir + QStringLiteral("/capacity"), bat.capacityPercent);
    readIntFromFile(batDir + QStringLiteral("/cycle_count"), bat.cycleCount);
    bat.manufacturer = readTrimmedLine(batDir + QStringLiteral("/manufacturer"));
    bat.modelName = readTrimmedLine(batDir + QStringLiteral("/model_name"));
    bat.technology = readTrimmedLine(batDir + QStringLiteral("/technology"));

    int acOnlineInt = 0;
    const QStringList acNames = psDir.entryList(QStringList{QStringLiteral("AC*"), QStringLiteral("ADP*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &acName : acNames) {
        if (readIntFromFile(psDir.filePath(acName + QStringLiteral("/online")), acOnlineInt)) {
            bat.acOnline = (acOnlineInt == 1);
            break;
        }
    }

    double uV = 0.0;
    if (readDoubleFromFile(batDir + QStringLiteral("/voltage_now"), uV)) {
        bat.voltageV = uV / 1e6;
    }
    double uA = 0.0;
    if (readDoubleFromFile(batDir + QStringLiteral("/current_now"), uA)) {
        bat.currentA = uA / 1e6;
        bat.powerW = bat.voltageV * bat.currentA;
    } else {
        double uW = 0.0;
        if (readDoubleFromFile(batDir + QStringLiteral("/power_now"), uW)) {
            bat.powerW = uW / 1e6;
        }
    }

    double uAhNow = 0.0, uAhFull = 0.0, uAhDesign = 0.0;
    if (readDoubleFromFile(batDir + QStringLiteral("/charge_now"), uAhNow)) {
        bat.chargeNowMah = uAhNow / 1000.0;
    }
    if (readDoubleFromFile(batDir + QStringLiteral("/charge_full"), uAhFull)) {
        bat.chargeFullMah = uAhFull / 1000.0;
    }
    if (readDoubleFromFile(batDir + QStringLiteral("/charge_full_design"), uAhDesign)) {
        bat.chargeDesignMah = uAhDesign / 1000.0;
    }
    if (bat.chargeDesignMah > 0.0 && bat.chargeFullMah > 0.0) {
        bat.healthPercent = std::clamp((bat.chargeFullMah / bat.chargeDesignMah) * 100.0, 0.0, 100.0);
    }

    BatteryController::populateFlexiStatus(m_paths, bat);
    return bat;
}

FanMetrics SystemMonitor::readFan() const {
    return FanController::readStatus(m_paths);
}

QuickControlsState SystemMonitor::readQuickControls() const {
    QuickControlsState qc;

    // 1. Screen brightness via KDE PowerDevil D-Bus (falls back to sysfs read-only)
    QDBusInterface brightIface(
        QStringLiteral("org.kde.Solid.PowerManagement"),
        QStringLiteral("/org/kde/Solid/PowerManagement/Actions/BrightnessControl"),
        QStringLiteral("org.kde.Solid.PowerManagement.Actions.BrightnessControl"),
        QDBusConnection::sessionBus());
    if (brightIface.isValid()) {
        QDBusReply<int> cur = brightIface.call(QStringLiteral("brightness"));
        QDBusReply<int> maxB = brightIface.call(QStringLiteral("brightnessMax"));
        if (cur.isValid() && maxB.isValid() && maxB.value() > 0) {
            qc.brightnessAvailable = true;
            qc.brightnessPercent = std::clamp(qRound((static_cast<double>(cur.value()) / maxB.value()) * 100.0), 0, 100);
        }
    }
    if (!qc.brightnessAvailable) {
        const QDir blDir(m_paths.backlightPath());
        const QStringList blEntries = blDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &bl : blEntries) {
            double cur = 0.0, maxB = 0.0;
            const QString blPath = blDir.filePath(bl);
            if (readDoubleFromFile(blPath + QStringLiteral("/brightness"), cur)
                && readDoubleFromFile(blPath + QStringLiteral("/max_brightness"), maxB) && maxB > 0.0) {
                qc.brightnessPercent = std::clamp(qRound((cur / maxB) * 100.0), 0, 100);
                break;
            }
        }
    }

    // 2. Audio volume via PipeWire wpctl
    const QString wpctl = QStandardPaths::findExecutable(QStringLiteral("wpctl"));
    if (!wpctl.isEmpty()) {
        QProcess proc;
        proc.start(wpctl, {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@")});
        if (proc.waitForFinished(800) && proc.exitCode() == 0) {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            static const QRegularExpression volRe(QStringLiteral("Volume:\\s+([0-9.]+)"));
            const auto m = volRe.match(out);
            if (m.hasMatch()) {
                bool ok = false;
                const double v = m.captured(1).toDouble(&ok);
                if (ok) {
                    qc.volumeAvailable = true;
                    qc.volumePercent = std::clamp(qRound(v * 100.0), 0, 150);
                }
            }
        }
    }

    // 3. KWin NightLight status (Blue light filter)
    QDBusInterface nlIface(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/org/kde/KWin/NightLight"),
        QStringLiteral("org.kde.KWin.NightLight"),
        QDBusConnection::sessionBus());
    if (nlIface.isValid()) {
        const QVariant running = nlIface.property("running");
        const QVariant temp = nlIface.property("currentTemperature");
        if (running.isValid()) {
            qc.nightLightAvailable = true;
            qc.nightLightActive = running.toBool();
            if (temp.isValid()) {
                qc.nightLightTempK = temp.toInt();
            }
        }
    }

    return qc;
}

bool SystemMonitor::setScreenBrightnessPercent(int percent, QString *errorOut) const {
    const int clampedPct = std::clamp(percent, 1, 100);
    QDBusInterface brightIface(
        QStringLiteral("org.kde.Solid.PowerManagement"),
        QStringLiteral("/org/kde/Solid/PowerManagement/Actions/BrightnessControl"),
        QStringLiteral("org.kde.Solid.PowerManagement.Actions.BrightnessControl"),
        QDBusConnection::sessionBus());
    if (!brightIface.isValid()) {
        if (errorOut) *errorOut = QStringLiteral("KDE BrightnessControl D-Bus interface unavailable.");
        return false;
    }
    QDBusReply<int> maxB = brightIface.call(QStringLiteral("brightnessMax"));
    if (!maxB.isValid() || maxB.value() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Failed to read max display brightness.");
        return false;
    }
    const int target = std::clamp(qRound((clampedPct / 100.0) * maxB.value()), 1, maxB.value());
    brightIface.call(QStringLiteral("setBrightness"), target);
    AppLogger::instance().info(QStringLiteral("SystemMonitor"), QStringLiteral("Set screen brightness to %1%").arg(clampedPct));
    return true;
}

bool SystemMonitor::setAudioVolumePercent(int percent, QString *errorOut) const {
    const int clampedPct = std::clamp(percent, 0, 100);
    const QString wpctl = QStandardPaths::findExecutable(QStringLiteral("wpctl"));
    if (wpctl.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("wpctl not found.");
        return false;
    }
    QProcess proc;
    const QString arg = QStringLiteral("%1%").arg(clampedPct);
    proc.start(wpctl, {QStringLiteral("set-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@"), arg});
    if (!proc.waitForFinished(1000) || proc.exitCode() != 0) {
        if (errorOut) *errorOut = QStringLiteral("Failed to set audio volume via wpctl.");
        return false;
    }
    return true;
}

} // namespace acc
