#pragma once

#include "core/HardwareCapabilities.h"
#include "monitoring/TelemetryModels.h"

#include <QString>

namespace acc {

class BatteryController {
public:
    static void populateFlexiStatus(const SystemPaths &paths, BatteryMetrics &batOut);

    static bool applyFlexiCharger(const SystemPaths &paths,
                                  bool enabled,
                                  int startPercent,
                                  int stopPercent,
                                  QString *errorOut = nullptr);

    // Pure ACPI WMI 0x76 / 0x77 protocol helpers (verified in BIOS 1.07.01RAC7 DSDT)
    static void decodeCmd77(quint32 rawCmd77,
                            bool &enabledOut,
                            int &startPercentOut,
                            int &stopPercentOut);
    static quint32 packSetThresholdsArg(int startPercent, int stopPercent);
    static quint32 packSetEnableArg(bool enabled);
    static bool validateThresholds(int startPercent, int stopPercent, QString *errorOut = nullptr);
    static bool parseFlexiStateLine(const QString &line,
                                    bool &supportedOut,
                                    bool &enabledOut,
                                    int &startOut,
                                    int &stopOut,
                                    bool &writableOut);
};

} // namespace acc
