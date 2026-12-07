#include "RgbController.h"
#include "core/AppLogger.h"
#include "core/HardwareCapabilities.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <cmath>

namespace acc {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool readIntFile(const QString &path, int &out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    bool ok = false;
    const int v = QString::fromUtf8(f.readAll()).trimmed().toInt(&ok);
    if (ok) {
        out = v;
    }
    return ok;
}

QString readTextTrimmed(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

double rgbHue(int r, int g, int b) {
    const double rf = std::clamp(r, 0, 255) / 255.0;
    const double gf = std::clamp(g, 0, 255) / 255.0;
    const double bf = std::clamp(b, 0, 255) / 255.0;
    const double maxV = std::max({rf, gf, bf});
    const double minV = std::min({rf, gf, bf});
    const double delta = maxV - minV;
    if (delta <= 1e-9) {
        return 196.0; // Default cyan-blue hue for achromatic white/grey base colors so cycle/wave shimmer cleanly
    }
    double hue = 0.0;
    if (maxV == rf) {
        hue = 60.0 * std::fmod((gf - bf) / delta, 6.0);
    } else if (maxV == gf) {
        hue = 60.0 * (((bf - rf) / delta) + 2.0);
    } else {
        hue = 60.0 * (((rf - gf) / delta) + 4.0);
    }
    if (hue < 0.0) {
        hue += 360.0;
    }
    return hue;
}

void hsvToRgb(double hueDeg, double value, int &outR, int &outG, int &outB) {
    double h = std::fmod(hueDeg, 360.0);
    if (h < 0.0) {
        h += 360.0;
    }
    const double v = std::clamp(value, 0.0, 1.0);
    const double section = h / 60.0;
    const double x = v * (1.0 - std::fabs(std::fmod(section, 2.0) - 1.0));
    double rf = 0.0;
    double gf = 0.0;
    double bf = 0.0;
    if (section < 1.0) {
        rf = v; gf = x;
    } else if (section < 2.0) {
        rf = x; gf = v;
    } else if (section < 3.0) {
        gf = v; bf = x;
    } else if (section < 4.0) {
        gf = x; bf = v;
    } else if (section < 5.0) {
        rf = x; bf = v;
    } else {
        rf = v; bf = x;
    }
    outR = std::clamp(static_cast<int>(std::lround(rf * 255.0)), 0, 255);
    outG = std::clamp(static_cast<int>(std::lround(gf * 255.0)), 0, 255);
    outB = std::clamp(static_cast<int>(std::lround(bf * 255.0)), 0, 255);
}

} // namespace

RgbController::RgbController(SystemPaths paths, QObject *parent)
    : QObject(parent),
      m_paths(std::move(paths)) {
    m_animTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_animTimer, &QTimer::timeout, this, &RgbController::onAnimationTick);
}

RgbController::~RgbController() {
    stopAnimation(true);
}

QStringList RgbController::supportedEffects() {
    return {
        QStringLiteral("none"),
        QStringLiteral("flash"),
        QStringLiteral("breath"),
        QStringLiteral("cycle"),
        QStringLiteral("wave"),
        QStringLiteral("tempo"),
        QStringLiteral("dance"),
        QStringLiteral("random")
    };
}

QStringList RgbController::unsupportedHardwareEffects() {
    return {
        QStringLiteral("reactive"),
        QStringLiteral("per-key-rain")
    };
}

bool RgbController::isEffectSupported(const QString &effectName) {
    const QString eff = effectName.trimmed().toLower();
    return supportedEffects().contains(eff) || eff == QStringLiteral("static");
}

QStringList RgbController::supportedZones() {
    return {
        QStringLiteral("0xf0"), // Main / Left
        QStringLiteral("0xf1"), // Mid
        QStringLiteral("0xf2"), // Right
        QStringLiteral("0xf3"), // Light Bar
        QStringLiteral("0xf6")  // Logo
    };
}

bool RgbController::isValidZoneHex(const QString &zoneHex) {
    return supportedZones().contains(zoneHex.trimmed().toLower());
}

double RgbController::speedMultiplierForPercent(int speedPercent) {
    const int clamped = std::clamp(speedPercent, 1, 100);
    // 50% -> 1.0x, 1% -> 0.40x (slow), 100% -> 2.40x (fast)
    if (clamped <= 50) {
        return 0.40 + (clamped - 1) * (0.60 / 49.0);
    }
    return 1.0 + (clamped - 50) * (1.40 / 50.0);
}

int RgbController::tickIntervalMsForSpeed(int speedPercent) {
    // Keep ACPI _DSM writes efficient (~11-16 Hz) while varying phase speed smoothly.
    const int clamped = std::clamp(speedPercent, 1, 100);
    return std::clamp(120 - (clamped * 60) / 100, 60, 120);
}

void RgbController::computeEffectFrame(const QString &effectName,
                                         int baseR, int baseG, int baseB,
                                         double elapsedSec, quint64 frameIndex, double zoneOffset,
                                         int &outR, int &outG, int &outB) {
    static constexpr std::array<std::array<int, 3>, 8> kPalette = {{
        {{255, 59, 48}},  {{255, 127, 0}},
        {{255, 214, 10}}, {{0, 255, 70}},
        {{0, 255, 200}},  {{0, 127, 200}},
        {{124, 77, 255}}, {{255, 0, 200}}
    }};

    const QString eff = effectName.trimmed().toLower();
    const int br = std::clamp(baseR, 0, 255);
    const int bg = std::clamp(baseG, 0, 255);
    const int bb = std::clamp(baseB, 0, 255);
    const double t = std::max(0.0, elapsedSec);
    const double hue = rgbHue(br, bg, bb);

    if (eff == QStringLiteral("flash")) {
        if (std::fmod(t, 0.6) < 0.3) {
            outR = br;
            outG = bg;
            outB = bb;
        } else {
            outR = 0;
            outG = 0;
            outB = 0;
        }
        return;
    }

    if (eff == QStringLiteral("tempo")) {
        const double phase = std::fmod(t, 0.5) / 0.5;
        const double value = 0.12 + 0.88 * (1.0 - phase) * (1.0 - phase);
        outR = std::clamp(static_cast<int>(std::lround(br * value)), 0, 255);
        outG = std::clamp(static_cast<int>(std::lround(bg * value)), 0, 255);
        outB = std::clamp(static_cast<int>(std::lround(bb * value)), 0, 255);
        return;
    }

    if (eff == QStringLiteral("breath")) {
        const double value = 0.08 + 0.92 * (0.5 + 0.5 * std::sin(2.0 * kPi * t / 3.0));
        outR = std::clamp(static_cast<int>(std::lround(br * value)), 0, 255);
        outG = std::clamp(static_cast<int>(std::lround(bg * value)), 0, 255);
        outB = std::clamp(static_cast<int>(std::lround(bb * value)), 0, 255);
        return;
    }

    if (eff == QStringLiteral("wave")) {
        const double tw = t - zoneOffset;
        const double value = 0.25 + 0.75 * (0.5 + 0.5 * std::sin(2.0 * kPi * tw / 2.0));
        hsvToRgb(hue + tw * 60.0, value, outR, outG, outB);
        return;
    }

    if (eff == QStringLiteral("cycle")) {
        const double tc = t - zoneOffset * 0.5;
        hsvToRgb(hue + tc * 45.0, 1.0, outR, outG, outB);
        return;
    }

    if (eff == QStringLiteral("dance")) {
        const double td = t - zoneOffset * 0.5;
        const double value = 0.45 + 0.55 * (0.5 + 0.5 * std::sin(2.0 * kPi * td / 0.5));
        hsvToRgb(hue + 120.0 * std::floor(td / 0.25), value, outR, outG, outB);
        return;
    }

    if (eff == QStringLiteral("random")) {
        // Quantize to ~0.35s steps so random jumps stay visible rather than flickering excessively
        const quint64 step = static_cast<quint64>(std::floor(t / 0.35)) + frameIndex / 4;
        quint32 seed = static_cast<quint32>(step * 2654435761u) ^ static_cast<quint32>(zoneOffset * 10000.0);
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        const auto &c = kPalette.at(seed % kPalette.size());
        outR = c[0];
        outG = c[1];
        outB = c[2];
        return;
    }

    outR = br;
    outG = bg;
    outB = bb;
}

bool RgbController::parseHexRgb(const QString &hex, int &r, int &g, int &b) {
    const QColor c(hex.trimmed());
    if (!c.isValid()) {
        return false;
    }
    r = c.red();
    g = c.green();
    b = c.blue();
    return true;
}

bool RgbController::parseAlgStateLine(const QString &line, RgbStatus &out) {
    const QString trimmed = line.trimmed();
    if (!trimmed.contains(QStringLiteral("power=")) || !trimmed.contains(QStringLiteral("brightness="))) {
        return false;
    }
    out.algRgbMode = true;
    out.maxBrightness = 4;
    const QStringList pairs = trimmed.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &pair : pairs) {
        const int eq = pair.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString k = pair.left(eq).trimmed().toLower();
        const QString v = pair.mid(eq + 1).trimmed();
        if (k == QStringLiteral("version")) {
            out.driverVersion = v;
        } else if (k == QStringLiteral("power")) {
            out.powerOn = (v.compare(QStringLiteral("on"), Qt::CaseInsensitive) == 0);
        } else if (k == QStringLiteral("color")) {
            out.colorHex = v.toLower();
        } else if (k == QStringLiteral("brightness")) {
            bool ok = false;
            const int b = v.toInt(&ok);
            if (ok) {
                out.brightness = std::clamp(b, 0, 4);
            }
        } else if (k == QStringLiteral("effect")) {
            out.effectName = v.toLower();
        } else if (k == QStringLiteral("zone")) {
            out.zoneHex = v.toLower();
        }
    }
    return true;
}

RgbStatus RgbController::status() const {
    RgbStatus st;
    const QString devPath = m_paths.algRgbDevicePath();
    const QFileInfo devInfo(devPath);
    st.algRgbPresent = devInfo.exists();
    st.algRgbModuleLoaded = QFileInfo::exists(m_paths.sysRoot + QStringLiteral("/module/alg_rgb"));

    if (st.algRgbPresent) {
        st.algRgbReadable = devInfo.isReadable();
        st.algRgbWritable = HardwareCapabilities::isEffectivelyWritable(devPath);
        st.backendName = QStringLiteral("alg-rgb (/dev/alg_rgb · CLV0001 _DSM 0x67)");

        const QString sysStatePath = m_paths.sysRoot + QStringLiteral("/class/misc/alg_rgb/state");
        QString stateText = readTextTrimmed(sysStatePath);
        if (stateText.isEmpty() && st.algRgbReadable) {
            stateText = readTextTrimmed(devPath);
        }

        if (parseAlgStateLine(stateText, st)) {
            st.available = st.algRgbWritable;
            {
                QMutexLocker locker(&m_algMutex);
                st.effectSpeedPercent = m_speedPercent;
                if (m_animating && m_activeEffect != QStringLiteral("none")) {
                    st.effectName = m_activeEffect;
                    st.softwareAnimationActive = true;
                    st.liveFrameHex = m_lastFrameColor.name(QColor::HexRgb);
                    st.powerOn = true;
                } else {
                    st.liveFrameHex = st.colorHex;
                }
            }
            st.statusMessage = st.available
                ? QStringLiteral("alg-rgb v%1 active (power=%2, color=%3, brightness=%4/4, effect=%5%6)")
                      .arg(st.driverVersion.isEmpty() ? QStringLiteral("1.0") : st.driverVersion,
                           st.powerOn ? QStringLiteral("on") : QStringLiteral("off"),
                           st.colorHex, QString::number(st.brightness), st.effectName,
                           st.softwareAnimationActive
                               ? QStringLiteral(" · software-frames @%1% speed").arg(st.effectSpeedPercent)
                               : QString())
                : QStringLiteral("alg-rgb detected, but /dev/alg_rgb is not writable by current user (check alg-rgb group/udev).");
            return st;
        }

        st.available = false;
        st.statusMessage = QStringLiteral(
            "/dev/alg_rgb present (readable=%1, writable=%2), but did not return recognized alg_rgb state."
        ).arg(st.algRgbReadable ? QStringLiteral("yes") : QStringLiteral("no"),
              st.algRgbWritable ? QStringLiteral("yes") : QStringLiteral("no"));
        return st;
    }

    const QDir ledsDir(m_paths.ledsPath());
    const QStringList entries = ledsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        if (entry.contains(QStringLiteral("kbd_backlight"), Qt::CaseInsensitive)
            || entry.contains(QStringLiteral("rgb"), Qt::CaseInsensitive)) {
            const QString ledPath = ledsDir.filePath(entry);
            int cur = 0;
            int maxB = 0;
            if (readIntFile(ledPath + QStringLiteral("/max_brightness"), maxB) && maxB > 0) {
                readIntFile(ledPath + QStringLiteral("/brightness"), cur);
                st.sysfsBacklightPath = ledPath;
                st.brightness = std::clamp(cur, 0, maxB);
                st.maxBrightness = maxB;
                st.available = HardwareCapabilities::isEffectivelyWritable(ledPath + QStringLiteral("/brightness"));
                st.backendName = QStringLiteral("Linux sysfs (%1)").arg(entry);
                st.statusMessage = st.available
                    ? QStringLiteral("Sysfs keyboard backlight active (0-%1)").arg(maxB)
                    : QStringLiteral("Sysfs keyboard backlight detected (read-only permissions)");
                return st;
            }
        }
    }

    st.available = false;
    st.backendName = QStringLiteral("Unavailable (Driver Not Loaded)");
    st.statusMessage = QStringLiteral(
        "/dev/alg_rgb is not loaded yet. Verified CLV0001 _DSM 0x67 driver sources are staged in "
        "drivers/alg-rgb/ — run sudo bash drivers/alg-rgb/install-alg-rgb.sh to enable hardware RGB."
    );
    return st;
}

void RgbController::stopExternalCliAnimationIfLive() const {
    if (m_paths.devRoot != QStringLiteral("/dev")) {
        return;
    }
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString lockPath = !runtimeDir.isEmpty()
        ? (runtimeDir + QStringLiteral("/alg-rgb-animation.lock"))
        : QStringLiteral("/tmp/alg-rgb-animation.lock-%1").arg(qEnvironmentVariable("USER"));
    if (!QFileInfo::exists(lockPath)) {
        return;
    }
    const QString exe = QStandardPaths::findExecutable(QStringLiteral("alg-rgb"));
    if (!exe.isEmpty()) {
        QProcess::execute(exe, {QStringLiteral("stop")});
    }
}

bool RgbController::writeAlgCommandLocked(const QString &command, QString *errorOut) {
    const QString devPath = m_paths.algRgbDevicePath();
    const QFileInfo devInfo(devPath);
    if (!devInfo.exists()) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb interface is not active.");
        }
        return false;
    }
    if (!HardwareCapabilities::isEffectivelyWritable(devPath)) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb is not writable by current user.");
        }
        return false;
    }

    QFile f(devPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Unbuffered)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open /dev/alg_rgb: ") + f.errorString();
        }
        AppLogger::instance().error(QStringLiteral("RgbController"), *errorOut);
        return false;
    }

    const QByteArray payload = (command.trimmed() + QLatin1Char('\n')).toUtf8();
    if (f.write(payload) != payload.size()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to write command '%1' to /dev/alg_rgb: %2")
                .arg(command, f.errorString());
        }
        AppLogger::instance().error(QStringLiteral("RgbController"), *errorOut);
        return false;
    }
    f.flush();
    AppLogger::instance().info(QStringLiteral("RgbController"), QStringLiteral("Sent alg-rgb command: ") + command.trimmed());
    return true;
}

bool RgbController::writeFrameCommandLocked(int r, int g, int b, const QString &zoneHex, QString *errorOut) {
    const int cr = std::clamp(r, 0, 255);
    const int cg = std::clamp(g, 0, 255);
    const int cb = std::clamp(b, 0, 255);
    const QByteArray payload = QStringLiteral("frame %1 %2 %3 %4\n")
                                   .arg(cr).arg(cg).arg(cb).arg(zoneHex).toUtf8();

    const QString devPath = m_paths.algRgbDevicePath();
    if (!m_animDevice.isOpen() || m_animDevice.fileName() != devPath) {
        m_animDevice.close();
        m_animDevice.setFileName(devPath);
        if (!m_animDevice.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) {
            if (errorOut) {
                *errorOut = QStringLiteral("Failed to open /dev/alg_rgb for frame streaming: ") + m_animDevice.errorString();
            }
            return false;
        }
    }

    if (m_animDevice.write(payload) != payload.size()) {
        m_animDevice.close();
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to write RGB frame to /dev/alg_rgb: ") + m_animDevice.errorString();
        }
        return false;
    }
    return true;
}

bool RgbController::setAlgColor(int r, int g, int b, const QString &zoneHex, QString *errorOut) {
    const int cr = std::clamp(r, 0, 255);
    const int cg = std::clamp(g, 0, 255);
    const int cb = std::clamp(b, 0, 255);
    const QString z = zoneHex.trimmed().toLower();
    if (!isValidZoneHex(z)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unsupported zone hex: ") + zoneHex;
        }
        return false;
    }

    const RgbStatus st = status();
    if (!st.algRgbPresent || !st.algRgbMode) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb interface is not active.");
        }
        return false;
    }
    if (!st.algRgbWritable) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb is not writable by current user.");
        }
        return false;
    }

    stopExternalCliAnimationIfLive();

    QMutexLocker locker(&m_algMutex);
    m_baseR = cr;
    m_baseG = cg;
    m_baseB = cb;
    m_activeZone = z;
    if (!m_animating) {
        m_lastFrameColor = QColor(cr, cg, cb);
    }
    return writeAlgCommandLocked(QStringLiteral("color %1 %2 %3 %4").arg(cr).arg(cg).arg(cb).arg(z), errorOut);
}

bool RgbController::setAlgBrightness(int level, QString *errorOut) {
    if (level < 0 || level > 4) {
        if (errorOut) {
            *errorOut = QStringLiteral("alg-rgb brightness level must be 0..4.");
        }
        return false;
    }
    const RgbStatus st = status();
    if (!st.algRgbPresent || !st.algRgbMode || !st.algRgbWritable) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb is not writable or inactive.");
        }
        return false;
    }
    QMutexLocker locker(&m_algMutex);
    return writeAlgCommandLocked(QStringLiteral("brightness %1").arg(level), errorOut);
}

bool RgbController::setAlgEffect(const QString &effectName, QString *errorOut) {
    return setAlgEffect(effectName, m_speedPercent, QString(), errorOut);
}

bool RgbController::setAlgEffect(const QString &effectName, int speedPercent, const QString &zoneHex, QString *errorOut) {
    QString eff = effectName.trimmed().toLower();
    if (eff == QStringLiteral("static")) {
        eff = QStringLiteral("none");
    }
    if (!supportedEffects().contains(eff)) {
        if (errorOut) {
            *errorOut = unsupportedHardwareEffects().contains(eff)
                ? QStringLiteral("Effect '%1' requires per-key ITE HID (048D:8910), which is absent on this hardware.").arg(effectName)
                : QStringLiteral("Unsupported alg-rgb effect: ") + effectName;
        }
        return false;
    }

    const RgbStatus st = status();
    if (!st.algRgbPresent || !st.algRgbMode) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb interface is not active.");
        }
        return false;
    }
    if (!st.algRgbWritable) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb is not writable by current user.");
        }
        return false;
    }

    const QString chosenZone = (!zoneHex.trimmed().isEmpty() && isValidZoneHex(zoneHex))
        ? zoneHex.trimmed().toLower()
        : (isValidZoneHex(st.zoneHex) ? st.zoneHex.toLower() : QStringLiteral("0xf0"));

    stopExternalCliAnimationIfLive();

    if (eff == QStringLiteral("none")) {
        stopAnimation(false);
        QMutexLocker locker(&m_algMutex);
        m_activeEffect = QStringLiteral("none");
        m_activeZone = chosenZone;
        if (parseHexRgb(st.colorHex, m_baseR, m_baseG, m_baseB)) {
            if (m_baseR == 0 && m_baseG == 0 && m_baseB == 0) {
                m_baseR = 0; m_baseG = 184; m_baseB = 255;
            }
        }
        m_lastFrameColor = QColor(m_baseR, m_baseG, m_baseB);
        if (!writeAlgCommandLocked(QStringLiteral("color %1 %2 %3 %4")
                                       .arg(m_baseR).arg(m_baseG).arg(m_baseB).arg(chosenZone),
                                   errorOut)) {
            return false;
        }
        return true;
    }

    // Read base color and ensure visible power & brightness before streaming software frames.
    int br = m_baseR, bg = m_baseG, bb = m_baseB;
    if (parseHexRgb(st.colorHex, br, bg, bb)) {
        if (br == 0 && bg == 0 && bb == 0) {
            // Black cannot flash/breathe visibly; seed bright Acer cyan.
            br = 0;
            bg = 184;
            bb = 255;
        }
    }

    const bool needSeedColorWrite = (!st.powerOn || st.brightness == 0 || st.colorHex == QStringLiteral("#000000"));
    if (needSeedColorWrite) {
        QMutexLocker locker(&m_algMutex);
        if (st.brightness == 0) {
            writeAlgCommandLocked(QStringLiteral("brightness 3"), nullptr);
        }
        if (!writeAlgCommandLocked(QStringLiteral("color %1 %2 %3 %4").arg(br).arg(bg).arg(bb).arg(chosenZone), errorOut)) {
            return false;
        }
    }

    QColor firstColor;
    {
        QMutexLocker locker(&m_algMutex);
        m_animDevice.close();
        m_baseR = br;
        m_baseG = bg;
        m_baseB = bb;
        m_activeZone = chosenZone;
        m_activeEffect = eff;
        m_speedPercent = std::clamp(speedPercent, 1, 100);
        m_accumulatedPhaseSec = 0.0;
        m_frameIndex = 0;
        m_animClock.restart();
        m_lastClockNs = m_animClock.nsecsElapsed();

        int fr = br, fg = bg, fb = bb;
        computeEffectFrame(eff, m_baseR, m_baseG, m_baseB, 0.0, 0, 0.0, fr, fg, fb);
        if (!writeFrameCommandLocked(fr, fg, fb, m_activeZone, errorOut)) {
            m_animating = false;
            m_activeEffect = QStringLiteral("none");
            return false;
        }
        m_animating = true;
        m_lastFrameColor = QColor(fr, fg, fb);
        firstColor = m_lastFrameColor;
    }

    m_animTimer.start(tickIntervalMsForSpeed(m_speedPercent));
    emit animationFrameUpdated(firstColor);
    AppLogger::instance().info(
        QStringLiteral("RgbController"),
        QStringLiteral("Started CLV0001 software-frame effect '%1' (zone=%2, speed=%3%, base=#%4%5%6)")
            .arg(eff, chosenZone)
            .arg(m_speedPercent)
            .arg(br, 2, 16, QLatin1Char('0'))
            .arg(bg, 2, 16, QLatin1Char('0'))
            .arg(bb, 2, 16, QLatin1Char('0')));
    return true;
}

void RgbController::setEffectSpeed(int speedPercent) {
    const int clamped = std::clamp(speedPercent, 1, 100);
    bool wasAnimating = false;
    {
        QMutexLocker locker(&m_algMutex);
        if (m_animating) {
            const qint64 nowNs = m_animClock.nsecsElapsed();
            const double dt = std::max(0.0, (nowNs - m_lastClockNs) / 1e9);
            m_accumulatedPhaseSec += dt * speedMultiplierForPercent(m_speedPercent);
            m_lastClockNs = nowNs;
            wasAnimating = true;
        }
        m_speedPercent = clamped;
    }
    if (wasAnimating) {
        m_animTimer.setInterval(tickIntervalMsForSpeed(clamped));
    }
}

void RgbController::stopAnimation(bool restoreStaticColor) {
    m_animTimer.stop();
    QMutexLocker locker(&m_algMutex);
    const bool wasAnimating = m_animating;
    m_animating = false;
    m_activeEffect = QStringLiteral("none");

    if (wasAnimating && restoreStaticColor) {
        QString err;
        writeFrameCommandLocked(m_baseR, m_baseG, m_baseB, m_activeZone, &err);
        m_lastFrameColor = QColor(m_baseR, m_baseG, m_baseB);
    }
    m_animDevice.close();
}

bool RgbController::isAnimating() const {
    QMutexLocker locker(&m_algMutex);
    return m_animating;
}

QString RgbController::activeEffectName() const {
    QMutexLocker locker(&m_algMutex);
    return m_animating ? m_activeEffect : QStringLiteral("none");
}

int RgbController::effectSpeedPercent() const {
    QMutexLocker locker(&m_algMutex);
    return m_speedPercent;
}

void RgbController::onAnimationTick() {
    QColor frameColor;
    bool ok = false;
    {
        QMutexLocker locker(&m_algMutex);
        if (!m_animating || m_activeEffect == QStringLiteral("none")) {
            return;
        }
        const qint64 nowNs = m_animClock.nsecsElapsed();
        const double dt = std::max(0.0, (nowNs - m_lastClockNs) / 1e9);
        m_lastClockNs = nowNs;
        m_accumulatedPhaseSec += dt * speedMultiplierForPercent(m_speedPercent);
        m_frameIndex++;

        int fr = m_baseR, fg = m_baseG, fb = m_baseB;
        computeEffectFrame(m_activeEffect, m_baseR, m_baseG, m_baseB,
                           m_accumulatedPhaseSec, m_frameIndex, 0.0,
                           fr, fg, fb);

        QString err;
        const bool sameAsLast = (fr == m_lastFrameColor.red() && fg == m_lastFrameColor.green() && fb == m_lastFrameColor.blue());
        ok = sameAsLast ? true : writeFrameCommandLocked(fr, fg, fb, m_activeZone, &err);
        if (!ok) {
            AppLogger::instance().warn(QStringLiteral("RgbController"), QStringLiteral("Stopping RGB animation: ") + err);
            m_animating = false;
            m_activeEffect = QStringLiteral("none");
            m_animDevice.close();
        } else {
            m_lastFrameColor = QColor(fr, fg, fb);
            frameColor = m_lastFrameColor;
        }
    }

    if (!ok) {
        m_animTimer.stop();
    } else {
        emit animationFrameUpdated(frameColor);
    }
}

bool RgbController::setAlgPower(bool on, QString *errorOut) {
    stopExternalCliAnimationIfLive();
    if (!on) {
        stopAnimation(false);
    }
    const RgbStatus st = status();
    if (!st.algRgbPresent || !st.algRgbMode || !st.algRgbWritable) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb is not writable or inactive.");
        }
        return false;
    }
    QMutexLocker locker(&m_algMutex);
    return writeAlgCommandLocked(on ? QStringLiteral("on") : QStringLiteral("off"), errorOut);
}

bool RgbController::resetAlg(QString *errorOut) {
    stopExternalCliAnimationIfLive();
    stopAnimation(false);
    const RgbStatus st = status();
    if (!st.algRgbPresent || !st.algRgbMode || !st.algRgbWritable) {
        if (errorOut) {
            *errorOut = QStringLiteral("/dev/alg_rgb is not writable or inactive.");
        }
        return false;
    }
    QMutexLocker locker(&m_algMutex);
    m_baseR = 255;
    m_baseG = 255;
    m_baseB = 255;
    m_activeZone = QStringLiteral("0xf0");
    m_lastFrameColor = QColor(255, 255, 255);
    return writeAlgCommandLocked(QStringLiteral("reset"), errorOut);
}

bool RgbController::setSysfsBrightness(int value, QString *errorOut) {
    const RgbStatus st = status();
    if (st.sysfsBacklightPath.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("No writable sysfs keyboard backlight device is available.");
        }
        return false;
    }
    if (value < 0 || value > st.maxBrightness) {
        if (errorOut) {
            *errorOut = QStringLiteral("Brightness value %1 out of range [0, %2].").arg(value).arg(st.maxBrightness);
        }
        return false;
    }
    QFile f(st.sysfsBacklightPath + QStringLiteral("/brightness"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to write sysfs brightness: ") + f.errorString();
        }
        AppLogger::instance().warn(QStringLiteral("RgbController"), *errorOut);
        return false;
    }
    const QByteArray payload = QByteArray::number(value) + '\n';
    if (f.write(payload) != payload.size()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Incomplete write to sysfs brightness: ") + f.errorString();
        }
        return false;
    }
    AppLogger::instance().info(QStringLiteral("RgbController"), QStringLiteral("Set sysfs keyboard brightness to %1").arg(value));
    return true;
}

} // namespace acc
