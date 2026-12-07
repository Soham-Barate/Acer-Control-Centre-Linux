#pragma once

#include <QString>

namespace acc {

struct AppSettings {
    int pollIntervalMs = 2000;
    bool avoidWakingSuspendedGpu = true;
    QString temperatureUnit = QStringLiteral("C");
    QString gpuSwitchMode = QStringLiteral("dynamic"); // "integrated", "dynamic", "discrete"
    bool showTrayIcon = true;
    bool startMinimized = false;
    int historyCapacity = 120;
};

class AppConfig {
public:
    static QString configDirPath();
    static QString configFilePath();

    static AppSettings load();
    static bool save(const AppSettings &settings, QString *errorOut = nullptr);
    static AppSettings clamped(AppSettings settings);
};

} // namespace acc
