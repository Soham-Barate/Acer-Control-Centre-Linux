#include "GpuManager.h"
#include "core/AppLogger.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

namespace acc {

namespace {

QString readTrimmed(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

bool isNaValue(const QString &s) {
    const QString t = s.trimmed();
    return t.isEmpty() || t == QStringLiteral("[N/A]") || t == QStringLiteral("N/A")
           || t == QStringLiteral("[Not Supported]") || t == QStringLiteral("-");
}

bool parseFlexibleDouble(const QString &s, double &out) {
    if (isNaValue(s)) {
        return false;
    }
    QString clean = s.trimmed();
    clean.remove(QRegularExpression(QStringLiteral("[^0-9.\\-]")));
    bool ok = false;
    const double v = clean.toDouble(&ok);
    if (ok) {
        out = v;
    }
    return ok;
}

bool parseFlexibleInt(const QString &s, int &out) {
    double v = 0.0;
    if (!parseFlexibleDouble(s, v)) {
        return false;
    }
    out = static_cast<int>(qRound(v));
    return true;
}

} // namespace

GpuManager::GpuManager(SystemPaths paths) : m_paths(std::move(paths)) {}

bool GpuManager::runCommand(const QString &program, const QStringList &args, int timeoutMs, QString &stdoutOut, QString &stderrOut) {
    const QString exe = QStandardPaths::findExecutable(program);
    if (exe.isEmpty()) {
        stderrOut = QStringLiteral("Executable not found: ") + program;
        return false;
    }
    QProcess proc;
    proc.start(exe, args);
    if (!proc.waitForStarted(1000)) {
        stderrOut = proc.errorString();
        return false;
    }
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        stderrOut = QStringLiteral("Command timed out: ") + program;
        return false;
    }
    stdoutOut = QString::fromUtf8(proc.readAllStandardOutput());
    stderrOut = QString::fromUtf8(proc.readAllStandardError());
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

QString GpuManager::findPciGpuSlot(const QString &vendorHex, QString *vendorOut) const {
    const QDir pciDir(m_paths.pciDevicesPath());
    const QStringList entries = pciDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &slot : entries) {
        const QString base = pciDir.filePath(slot);
        const QString cls = readTrimmed(base + QStringLiteral("/class"));
        if (!cls.startsWith(QStringLiteral("0x03"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString vendor = readTrimmed(base + QStringLiteral("/vendor")).toLower();
        if (vendor == vendorHex.toLower()) {
            if (vendorOut) *vendorOut = vendor;
            return slot;
        }
    }
    return {};
}

QString GpuManager::readRuntimePmStatus(const QString &dgpuPci) const {
    if (dgpuPci.isEmpty()) {
        return QStringLiteral("unavailable");
    }
    const QString path = m_paths.pciDevicesPath() + QLatin1Char('/') + dgpuPci + QStringLiteral("/power/runtime_status");
    const QString status = readTrimmed(path);
    return status.isEmpty() ? QStringLiteral("unknown") : status;
}

QString GpuManager::readDisplayMode() const {
    const QDir drmDir(m_paths.drmPath());
    const QStringList entries = drmDir.entryList(QStringList{QStringLiteral("card*-eDP-*")}, QDir::Dirs);
    for (const QString &e : entries) {
        const QString modes = readTrimmed(drmDir.filePath(e) + QStringLiteral("/modes"));
        if (!modes.isEmpty()) {
            return modes.section(QLatin1Char('\n'), 0, 0).trimmed();
        }
    }
    return {};
}

bool GpuManager::detectMuxSupported() const {
    if (!QStandardPaths::findExecutable(QStringLiteral("supergfxctl")).isEmpty()) {
        return true;
    }
    // Check if an eDP connector is exposed directly on NVIDIA DRM card (0x10de)
    const QDir drmDir(m_paths.drmPath());
    const QStringList cards = drmDir.entryList(QStringList{QStringLiteral("card[0-9]*")}, QDir::Dirs);
    for (const QString &c : cards) {
        if (c.contains(QLatin1Char('-'))) {
            continue;
        }
        const QString vendor = readTrimmed(drmDir.filePath(c) + QStringLiteral("/device/vendor"));
        if (vendor == QStringLiteral("0x10de")) {
            const QStringList conns = drmDir.entryList(QStringList{c + QStringLiteral("-eDP-*")}, QDir::Dirs);
            if (!conns.isEmpty()) {
                return true;
            }
        }
    }
    return false;
}

bool GpuManager::parseNvidiaSmiCsv(const QString &line, GpuMetrics &out) {
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    const QStringList cols = trimmed.split(QLatin1Char(','));
    if (cols.size() < 15) {
        return false;
    }

    out.nvidiaAvailable = true;
    out.name = cols.at(0).trimmed();
    out.driverVersion = cols.at(1).trimmed();
    out.tempAvailable = parseFlexibleDouble(cols.at(2), out.tempC);
    parseFlexibleInt(cols.at(3), out.utilizationGpuPercent);
    parseFlexibleInt(cols.at(4), out.utilizationMemPercent);
    parseFlexibleInt(cols.at(5), out.memoryUsedMiB);
    parseFlexibleInt(cols.at(6), out.memoryTotalMiB);
    parseFlexibleInt(cols.at(7), out.clockGraphicsMHz);
    parseFlexibleInt(cols.at(8), out.clockMaxGraphicsMHz);
    parseFlexibleInt(cols.at(9), out.clockMemoryMHz);

    const bool hasAvg = parseFlexibleDouble(cols.at(10), out.powerAvgWatts);
    const bool hasInst = parseFlexibleDouble(cols.at(11), out.powerInstantWatts);
    out.powerAvailable = hasAvg || hasInst;
    parseFlexibleDouble(cols.at(12), out.powerDefaultLimitW);
    parseFlexibleDouble(cols.at(13), out.powerMaxLimitW);
    out.pstate = cols.at(14).trimmed();

    if (cols.size() >= 16) {
        out.fanSpeedAvailable = parseFlexibleInt(cols.at(15), out.fanSpeedPercent);
    }
    out.nvidiaStatusMessage = QStringLiteral("Active (%1)").arg(out.pstate);
    return true;
}

QList<GpuProcessInfo> GpuManager::parseNvidiaComputeAppsCsv(const QString &output) {
    QList<GpuProcessInfo> list;
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList cols = line.split(QLatin1Char(','));
        if (cols.size() < 3) {
            continue;
        }
        int pid = 0;
        int mem = 0;
        if (parseFlexibleInt(cols.at(0), pid) && pid > 0) {
            parseFlexibleInt(cols.at(2), mem);
            list.append(GpuProcessInfo{pid, cols.at(1).trimmed(), mem});
        }
    }
    return list;
}

QList<GpuProcessInfo> GpuManager::parseNvidiaPmonOutput(const QString &output) {
    QList<GpuProcessInfo> list;
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QStringList cols = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (cols.size() < 10) {
            continue;
        }
        int pid = 0;
        if (!parseFlexibleInt(cols.at(1), pid) || pid <= 0) {
            continue;
        }
        const QString cmd = cols.mid(9).join(QLatin1Char(' '));
        list.append(GpuProcessInfo{pid, cmd, 0});
    }
    return list;
}

QList<SwitcherooDevice> GpuManager::parseSwitcherooOutput(const QString &output) {
    QList<SwitcherooDevice> devices;
    SwitcherooDevice current;
    bool inDevice = false;

    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QStringLiteral("Device:"))) {
            if (inDevice) {
                devices.append(current);
            }
            current = SwitcherooDevice{};
            current.index = line.mid(7).trimmed().toInt();
            inDevice = true;
        } else if (inDevice && line.startsWith(QStringLiteral("Name:"))) {
            current.name = line.mid(5).trimmed();
        } else if (inDevice && line.startsWith(QStringLiteral("Default:"))) {
            current.isDefault = line.mid(8).trimmed().compare(QStringLiteral("yes"), Qt::CaseInsensitive) == 0;
        } else if (inDevice && line.startsWith(QStringLiteral("Discrete:"))) {
            current.isDiscrete = line.mid(9).trimmed().compare(QStringLiteral("yes"), Qt::CaseInsensitive) == 0;
        } else if (inDevice && line.startsWith(QStringLiteral("Environment:"))) {
            current.environment = line.mid(12).trimmed();
        }
    }
    if (inDevice) {
        devices.append(current);
    }
    return devices;
}

bool GpuManager::isGpuSwitchingAllowedForProfile(const QString &activeProfile) {
    return activeProfile != QStringLiteral("power-saver");
}

QString GpuManager::effectiveSwitchModeForProfile(const QString &activeProfile, const QString &savedSwitchMode) {
    if (!isGpuSwitchingAllowedForProfile(activeProfile)) {
        return QStringLiteral("integrated");
    }
    if (savedSwitchMode == QStringLiteral("integrated")
        || savedSwitchMode == QStringLiteral("dynamic")
        || savedSwitchMode == QStringLiteral("discrete")) {
        return savedSwitchMode;
    }
    return QStringLiteral("dynamic");
}

GpuMetrics GpuManager::poll(bool avoidWakingSuspendedGpu, const QString &activeSwitchMode, const QString &activeProfile) {
    GpuMetrics gpu;
    const bool quietLocked = !isGpuSwitchingAllowedForProfile(activeProfile);
    const QString effMode = effectiveSwitchModeForProfile(activeProfile, activeSwitchMode);

    QString igpuSlot = findPciGpuSlot(QStringLiteral("0x8086"));
    QString igpuVendor = QStringLiteral("0x8086");
    if (igpuSlot.isEmpty()) {
        igpuSlot = findPciGpuSlot(QStringLiteral("0x1002"));
        if (!igpuSlot.isEmpty()) igpuVendor = QStringLiteral("0x1002");
    }
    gpu.igpuPci = igpuSlot.isEmpty() ? QStringLiteral("0000:00:02.0") : igpuSlot;
    gpu.igpuName = (igpuVendor == QStringLiteral("0x1002"))
        ? QStringLiteral("AMD Radeon Integrated Graphics")
        : QStringLiteral("Intel Integrated Graphics");

    gpu.dgpuPci = findPciGpuSlot(QStringLiteral("0x10de"));
    gpu.dgpuPresent = !gpu.dgpuPci.isEmpty();

    gpu.igpuDisplayMode = readDisplayMode();
    gpu.runtimePmStatus = readRuntimePmStatus(gpu.dgpuPci);
    gpu.activeSwitchMode = effMode;
    gpu.supergfxAvailable = !QStandardPaths::findExecutable(QStringLiteral("supergfxctl")).isEmpty();
    gpu.muxSwitchSupported = detectMuxSupported();
    gpu.muxExplanation = gpu.muxSwitchSupported
        ? QStringLiteral("Hardware MUX / supergfxctl detected.")
        : QStringLiteral("Internal eDP panel is wired to the integrated GPU; discrete NVIDIA GPU runs via Optimus PRIME offload (no hardware MUX).");

    if (!m_switcherooQueried) {
        QString swOut, swErr;
        if (runCommand(QStringLiteral("switcherooctl"), {QStringLiteral("list")}, 1500, swOut, swErr)) {
            m_cachedSwitcheroo = parseSwitcherooOutput(swOut);
            gpu.switcherooAvailable = !m_cachedSwitcheroo.isEmpty();
        }
        m_switcherooQueried = true;
    } else {
        gpu.switcherooAvailable = !m_cachedSwitcheroo.isEmpty();
    }
    gpu.switcherooDevices = m_cachedSwitcheroo;
    for (const auto &dev : gpu.switcherooDevices) {
        if (!dev.isDiscrete && !dev.name.isEmpty()) {
            gpu.igpuName = dev.name;
            break;
        }
    }

    gpu.lactAvailable = !QStandardPaths::findExecutable(QStringLiteral("lact")).isEmpty();
    gpu.lactStatus = gpu.lactAvailable ? QStringLiteral("Installed") : QStringLiteral("Not installed");

    // In Quiet mode (or when Integrated GPU only is selected), disable dGPU telemetry cleanly
    if (quietLocked || effMode == QStringLiteral("integrated")) {
        gpu.skippedDueToSuspend = true;
        gpu.nvidiaAvailable = false;
        gpu.name = gpu.dgpuPresent ? QStringLiteral("NVIDIA Discrete GPU (Paused)") : QStringLiteral("Integrated GPU Only");
        gpu.nvidiaStatusMessage = quietLocked
            ? QStringLiteral("Disabled in Quiet mode — locked to Integrated GPU only")
            : QStringLiteral("Integrated GPU only selected — NVIDIA polling paused");
        return gpu;
    }

    const bool activePerfOrEnt = (activeProfile == QStringLiteral("performance") || activeProfile == QStringLiteral("balanced"));
    if (avoidWakingSuspendedGpu && !activePerfOrEnt && gpu.runtimePmStatus == QStringLiteral("suspended")) {
        gpu.skippedDueToSuspend = true;
        gpu.nvidiaAvailable = false;
        gpu.name = QStringLiteral("NVIDIA Discrete GPU");
        gpu.nvidiaStatusMessage = QStringLiteral("Suspended (D3cold) — polling paused to preserve battery");
        return gpu;
    }

    QString out, err;
    const QStringList args{
        QStringLiteral("--query-gpu=name,driver_version,temperature.gpu,utilization.gpu,utilization.memory,"
                       "memory.used,memory.total,clocks.current.graphics,clocks.max.graphics,"
                       "clocks.current.memory,power.draw.average,power.draw.instant,"
                       "power.default_limit,power.max_limit,pstate,fan.speed"),
        QStringLiteral("--format=csv,noheader,nounits")
    };
    if (!runCommand(QStringLiteral("nvidia-smi"), args, 2500, out, err)) {
        gpu.nvidiaAvailable = false;
        gpu.nvidiaStatusMessage = err.isEmpty() ? QStringLiteral("nvidia-smi unavailable") : err.trimmed();
        return gpu;
    }

    const QString firstLine = out.section(QLatin1Char('\n'), 0, 0);
    if (!parseNvidiaSmiCsv(firstLine, gpu)) {
        gpu.nvidiaAvailable = false;
        gpu.nvidiaStatusMessage = QStringLiteral("Failed to parse nvidia-smi output");
        return gpu;
    }

    QString procOut, procErr;
    if (runCommand(QStringLiteral("nvidia-smi"),
                   {QStringLiteral("--query-compute-apps=pid,process_name,used_memory"),
                    QStringLiteral("--format=csv,noheader,nounits")},
                   1500, procOut, procErr)) {
        gpu.processes = parseNvidiaComputeAppsCsv(procOut);
    }

    QString pmonOut, pmonErr;
    if (runCommand(QStringLiteral("nvidia-smi"), {QStringLiteral("pmon"), QStringLiteral("-c"), QStringLiteral("1")}, 1500, pmonOut, pmonErr)) {
        const auto pmonList = parseNvidiaPmonOutput(pmonOut);
        for (const auto &p : pmonList) {
            const bool exists = std::any_of(gpu.processes.begin(), gpu.processes.end(), [&](const GpuProcessInfo &existing) {
                return existing.pid == p.pid;
            });
            if (!exists) {
                gpu.processes.append(p);
            }
        }
    }

    return gpu;
}

bool GpuManager::launchWithPrime(const QString &commandLine, QString *errorOut, qint64 *pidOut) {
    return launchWithSelectedGpu(commandLine, QStringLiteral("dynamic"), errorOut, pidOut);
}

bool GpuManager::launchWithSelectedGpu(const QString &commandLine, const QString &switchMode, QString *errorOut, qint64 *pidOut) {
    const QStringList parts = QProcess::splitCommand(commandLine.trimmed());
    if (parts.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Command is empty.");
        }
        return false;
    }

    const QString program = parts.first();
    const QStringList args = parts.mid(1);
    if (QStandardPaths::findExecutable(program).isEmpty() && !QFileInfo::exists(program)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Executable not found: ") + program;
        }
        return false;
    }

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (switchMode == QStringLiteral("integrated")) {
        QString igpuSlot = findPciGpuSlot(QStringLiteral("0x8086"));
        bool isAmd = false;
        if (igpuSlot.isEmpty()) {
            igpuSlot = findPciGpuSlot(QStringLiteral("0x1002"));
            isAmd = !igpuSlot.isEmpty();
        }
        if (igpuSlot.isEmpty()) igpuSlot = QStringLiteral("0000:00:02.0");
        QString driPrime = QStringLiteral("pci-") + igpuSlot;
        driPrime.replace(QLatin1Char(':'), QLatin1Char('_')).replace(QLatin1Char('.'), QLatin1Char('_'));
        env.insert(QStringLiteral("DRI_PRIME"), driPrime);
        env.insert(QStringLiteral("VK_LOADER_DRIVERS_SELECT"), isAmd ? QStringLiteral("*radeon*,*amd*") : QStringLiteral("*intel*"));
    } else {
        env.insert(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"), QStringLiteral("1"));
        env.insert(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"), QStringLiteral("nvidia"));
        env.insert(QStringLiteral("__VK_LAYER_NV_optimus"), QStringLiteral("NVIDIA_only"));
        env.insert(QStringLiteral("VK_LOADER_DRIVERS_SELECT"), QStringLiteral("*nvidia*"));
    }
    proc.setProcessEnvironment(env);
    proc.setProgram(program);
    proc.setArguments(args);

    qint64 pid = 0;
    if (!proc.startDetached(&pid)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to launch process: ") + proc.errorString();
        }
        AppLogger::instance().error(QStringLiteral("GpuManager"), QStringLiteral("GPU launch failed for %1").arg(program));
        return false;
    }
    if (pidOut) {
        *pidOut = pid;
    }
    AppLogger::instance().info(QStringLiteral("GpuManager"),
        QStringLiteral("Launched '%1' on %2 (PID %3)")
            .arg(commandLine, switchMode == QStringLiteral("integrated") ? QStringLiteral("Integrated GPU") : QStringLiteral("Discrete NVIDIA GPU"))
            .arg(pid));
    return true;
}

QString GpuManager::sanitizeDesktopExec(const QString &execLine) {
    QString cleaned = execLine.trimmed();
    static const QRegularExpression fieldCodes(QStringLiteral("\\s+%[fFuUdDnNickvm]"));
    cleaned.remove(fieldCodes);
    static const QRegularExpression envPrefix(QStringLiteral("^env\\s+"));
    cleaned.remove(envPrefix);
    return cleaned.trimmed();
}

QList<LaunchableApp> GpuManager::discoverLaunchableApps() const {
    QList<LaunchableApp> apps;
    const QStringList dirs{
        QDir::homePath() + QStringLiteral("/.local/share/applications"),
        QStringLiteral("/usr/share/applications")
    };

    for (const QString &dirPath : dirs) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList(QStringList{QStringLiteral("*.desktop")}, QDir::Files);
        for (const QString &fn : files) {
            QFile f(dir.filePath(fn));
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            bool inEntry = false;
            bool noDisplay = false;
            bool terminal = false;
            QString name;
            QString exec;
            QString icon;

            const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
            for (const QString &raw : lines) {
                const QString line = raw.trimmed();
                if (line.startsWith(QLatin1Char('['))) {
                    if (inEntry) {
                        break;
                    }
                    inEntry = (line == QStringLiteral("[Desktop Entry]"));
                    continue;
                }
                if (!inEntry || line.startsWith(QLatin1Char('#'))) {
                    continue;
                }
                const int eq = line.indexOf(QLatin1Char('='));
                if (eq <= 0) {
                    continue;
                }
                const QString key = line.left(eq).trimmed();
                const QString val = line.mid(eq + 1).trimmed();
                if (key == QStringLiteral("Name") && name.isEmpty()) {
                    name = val;
                } else if (key == QStringLiteral("Exec") && exec.isEmpty()) {
                    exec = sanitizeDesktopExec(val);
                } else if (key == QStringLiteral("Icon") && icon.isEmpty()) {
                    icon = val;
                } else if (key == QStringLiteral("NoDisplay") && val.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) {
                    noDisplay = true;
                } else if (key == QStringLiteral("Hidden") && val.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) {
                    noDisplay = true;
                } else if (key == QStringLiteral("Terminal") && val.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) {
                    terminal = true;
                }
            }

            if (!noDisplay && !terminal && !name.isEmpty() && !exec.isEmpty()) {
                apps.append(LaunchableApp{name, exec, icon, fn, terminal});
            }
        }
    }

    std::sort(apps.begin(), apps.end(), [](const LaunchableApp &a, const LaunchableApp &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return apps;
}

} // namespace acc
