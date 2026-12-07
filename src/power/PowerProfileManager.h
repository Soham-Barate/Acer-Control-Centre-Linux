#pragma once

#include "core/HardwareCapabilities.h"
#include "monitoring/TelemetryModels.h"

#include <QString>

namespace acc {

class PowerProfileManager {
public:
    explicit PowerProfileManager(SystemPaths paths = SystemPaths{});

    PowerProfileState query();
    bool setProfile(const QString &profile, QString *errorOut = nullptr);

    static QString uiLabelForProfile(const QString &profile);
    static QString profileForUiLabel(const QString &label);
    static bool isValidProfile(const QString &profile);
    static PowerProfileState parsePowerProfilesCtlList(const QString &output);

private:
    SystemPaths m_paths;
};

} // namespace acc
