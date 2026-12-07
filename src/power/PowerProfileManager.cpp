#include "PowerProfileManager.h"
#include "core/AppLogger.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace acc {

namespace {

QString readTrimmed(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

} // namespace

PowerProfileManager::PowerProfileManager(SystemPaths paths) : m_paths(std::move(paths)) {}

bool PowerProfileManager::isValidProfile(const QString &profile) {
    return profile == QStringLiteral("power-saver")
           || profile == QStringLiteral("balanced")
           || profile == QStringLiteral("performance");
}

QString PowerProfileManager::uiLabelForProfile(const QString &profile) {
    if (profile == QStringLiteral("power-saver")) {
        return QStringLiteral("Quiet");
    }
    if (profile == QStringLiteral("balanced")) {
        return QStringLiteral("Balanced");
    }
    if (profile == QStringLiteral("performance")) {
        return QStringLiteral("Performance");
    }
    return profile;
}

QString PowerProfileManager::profileForUiLabel(const QString &label) {
    if (label.compare(QStringLiteral("Quiet"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("power-saver");
    }
    if (label.compare(QStringLiteral("Balanced"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("balanced");
    }
    if (label.compare(QStringLiteral("Performance"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("performance");
    }
    return label;
}

PowerProfileState PowerProfileManager::parsePowerProfilesCtlList(const QString &output) {
    PowerProfileState st;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString trimmed = raw.trimmed();
        if (trimmed.endsWith(QLatin1Char(':')) && !trimmed.contains(QStringLiteral("CpuDriver"))
            && !trimmed.contains(QStringLiteral("PlatformDriver")) && !trimmed.contains(QStringLiteral("Degraded"))) {
            const bool active = trimmed.startsWith(QLatin1Char('*'));
            QString name = trimmed;
            if (active) {
                name = name.mid(1).trimmed();
            }
            name.chop(1); // trailing ':'
            if (isValidProfile(name)) {
                st.availableProfiles.append(name);
                if (active) {
                    st.activeProfile = name;
                }
            }
        } else if (trimmed.startsWith(QStringLiteral("Degraded:"))) {
            const QString val = trimmed.mid(9).trimmed();
            if (val != QStringLiteral("no") && !val.isEmpty()) {
                st.performanceDegraded = val;
            }
        }
    }
    st.available = !st.availableProfiles.isEmpty();
    if (st.available) {
        st.backend = QStringLiteral("powerprofilesctl");
    }
    return st;
}

PowerProfileState PowerProfileManager::query() {
    PowerProfileState st;

    const QString acpiProfilePath = m_paths.acpiPath() + QStringLiteral("/platform_profile");
    if (QFileInfo::exists(acpiProfilePath)) {
        st.acpiPlatformProfileAvailable = true;
        st.acpiPlatformProfile = readTrimmed(acpiProfilePath);
    }

    // Prefer native D-Bus query to net.hadess.PowerProfiles
    QDBusInterface iface(
        QStringLiteral("net.hadess.PowerProfiles"),
        QStringLiteral("/net/hadess/PowerProfiles"),
        QStringLiteral("net.hadess.PowerProfiles"),
        QDBusConnection::systemBus());

    if (iface.isValid()) {
        const QVariant activeVar = iface.property("ActiveProfile");
        const QVariant degradedVar = iface.property("PerformanceDegraded");
        if (activeVar.isValid() && !activeVar.toString().isEmpty()) {
            st.available = true;
            st.backend = QStringLiteral("D-Bus (power-profiles-daemon)");
            st.activeProfile = activeVar.toString();
            st.performanceDegraded = degradedVar.toString();
            st.availableProfiles = {
                QStringLiteral("power-saver"),
                QStringLiteral("balanced"),
                QStringLiteral("performance")
            };
            return st;
        }
    }

    // Fallback to powerprofilesctl list
    const QString exe = QStandardPaths::findExecutable(QStringLiteral("powerprofilesctl"));
    if (exe.isEmpty()) {
        st.errorMessage = QStringLiteral("powerprofilesctl / power-profiles-daemon not found.");
        return st;
    }
    QProcess proc;
    proc.start(exe, {QStringLiteral("list")});
    if (!proc.waitForFinished(2000) || proc.exitCode() != 0) {
        st.errorMessage = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (st.errorMessage.isEmpty()) {
            st.errorMessage = QStringLiteral("Failed to query power-profiles-daemon.");
        }
        return st;
    }

    PowerProfileState parsed = parsePowerProfilesCtlList(QString::fromUtf8(proc.readAllStandardOutput()));
    parsed.acpiPlatformProfileAvailable = st.acpiPlatformProfileAvailable;
    parsed.acpiPlatformProfile = st.acpiPlatformProfile;
    return parsed;
}

bool PowerProfileManager::setProfile(const QString &profile, QString *errorOut) {
    if (!isValidProfile(profile)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unsupported power profile: ") + profile;
        }
        return false;
    }

    QDBusInterface iface(
        QStringLiteral("net.hadess.PowerProfiles"),
        QStringLiteral("/net/hadess/PowerProfiles"),
        QStringLiteral("net.hadess.PowerProfiles"),
        QDBusConnection::systemBus());

    if (iface.isValid()) {
        if (iface.setProperty("ActiveProfile", profile)) {
            AppLogger::instance().info(QStringLiteral("PowerProfileManager"),
                                       QStringLiteral("Switched power profile via D-Bus to '%1'").arg(profile));
            return true;
        }
    }

    const QString exe = QStandardPaths::findExecutable(QStringLiteral("powerprofilesctl"));
    if (exe.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("powerprofilesctl executable not found.");
        }
        return false;
    }

    QProcess proc;
    proc.start(exe, {QStringLiteral("set"), profile});
    if (!proc.waitForFinished(2500) || proc.exitCode() != 0) {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (errorOut) {
            *errorOut = err.isEmpty() ? QStringLiteral("powerprofilesctl set failed") : err;
        }
        AppLogger::instance().error(QStringLiteral("PowerProfileManager"), *errorOut);
        return false;
    }

    AppLogger::instance().info(QStringLiteral("PowerProfileManager"),
                               QStringLiteral("Switched power profile via CLI to '%1'").arg(profile));
    return true;
}

} // namespace acc
