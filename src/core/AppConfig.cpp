#include "AppConfig.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace acc {

QString AppConfig::configDirPath() {
    const QByteArray xdg = qgetenv("XDG_CONFIG_HOME");
    if (!xdg.isEmpty()) {
        return QDir(QString::fromLocal8Bit(xdg)).filePath(QStringLiteral("acer-control-center"));
    }
    const QString home = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (!home.isEmpty()) {
        return QDir(home).filePath(QStringLiteral("acer-control-center"));
    }
    return QDir::homePath() + QStringLiteral("/.config/acer-control-center");
}

QString AppConfig::configFilePath() {
    return QDir(configDirPath()).filePath(QStringLiteral("config.json"));
}

AppSettings AppConfig::clamped(AppSettings settings) {
    settings.pollIntervalMs = std::clamp(settings.pollIntervalMs, 500, 30000);
    settings.historyCapacity = std::clamp(settings.historyCapacity, 30, 600);
    if (settings.temperatureUnit != QStringLiteral("F")) {
        settings.temperatureUnit = QStringLiteral("C");
    }
    if (settings.gpuSwitchMode != QStringLiteral("integrated")
        && settings.gpuSwitchMode != QStringLiteral("dynamic")
        && settings.gpuSwitchMode != QStringLiteral("discrete")) {
        settings.gpuSwitchMode = QStringLiteral("dynamic");
    }
    return settings;
}

AppSettings AppConfig::load() {
    AppSettings defaults;
    QFile file(configFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return defaults;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return defaults;
    }

    const QJsonObject obj = doc.object();
    AppSettings s;
    s.pollIntervalMs = obj.value(QStringLiteral("pollIntervalMs")).toInt(defaults.pollIntervalMs);
    s.avoidWakingSuspendedGpu = obj.value(QStringLiteral("avoidWakingSuspendedGpu")).toBool(defaults.avoidWakingSuspendedGpu);
    s.temperatureUnit = obj.value(QStringLiteral("temperatureUnit")).toString(defaults.temperatureUnit);
    s.gpuSwitchMode = obj.value(QStringLiteral("gpuSwitchMode")).toString(defaults.gpuSwitchMode);
    s.showTrayIcon = obj.value(QStringLiteral("showTrayIcon")).toBool(defaults.showTrayIcon);
    s.startMinimized = obj.value(QStringLiteral("startMinimized")).toBool(defaults.startMinimized);
    s.historyCapacity = obj.value(QStringLiteral("historyCapacity")).toInt(defaults.historyCapacity);
    return clamped(s);
}

bool AppConfig::save(const AppSettings &settings, QString *errorOut) {
    const AppSettings clean = clamped(settings);
    QDir dir(configDirPath());
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to create config directory: ") + configDirPath();
        }
        return false;
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("pollIntervalMs"), clean.pollIntervalMs);
    obj.insert(QStringLiteral("avoidWakingSuspendedGpu"), clean.avoidWakingSuspendedGpu);
    obj.insert(QStringLiteral("temperatureUnit"), clean.temperatureUnit);
    obj.insert(QStringLiteral("gpuSwitchMode"), clean.gpuSwitchMode);
    obj.insert(QStringLiteral("showTrayIcon"), clean.showTrayIcon);
    obj.insert(QStringLiteral("startMinimized"), clean.startMinimized);
    obj.insert(QStringLiteral("historyCapacity"), clean.historyCapacity);

    QSaveFile file(configFilePath());
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open config file for writing: ") + file.errorString();
        }
        return false;
    }

    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to commit config file: ") + file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace acc
