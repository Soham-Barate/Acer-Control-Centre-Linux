#pragma once

#include "core/HardwareCapabilities.h"
#include "monitoring/TelemetryModels.h"

#include <QString>

namespace acc {

enum class RpmScaleMode {
    ClevoTach2156220 = 0,
    DirectRaw = 1,
};

struct FanInfoTuple {
    bool valid = false;
    int dutyRaw = 0;      // 0..255
    int dutyPercent = 0;  // 0..100
    int remoteTempC = 0;
    int localTempC = 0;
};

class FanController {
public:
    static FanMetrics readStatus(const SystemPaths &paths = SystemPaths{});

    // Pure protocol & safety helpers (verified against BIOS 1.07.01RAC7 DSDT)
    static int decodeClevoRpm(quint16 raw, RpmScaleMode mode = RpmScaleMode::ClevoTach2156220);
    static void decodeCmd70(quint32 rawCmd70, quint16 &fan1Raw, quint16 &fan2Raw);
    static FanInfoTuple decodeFanInfoCmd(quint32 rawInfo);
    static quint32 packSetFanDutyArgs(int cpuDutyRaw, int gpuDutyRaw, int fan3DutyRaw = 0, int fan4DutyRaw = 0);
    static int percentToRawDuty(int percent);
    static int rawDutyToPercent(int rawDuty);

    // Thermal failsafe bounds: rejects zero-stall (<25%), boosts >=80% at >=85C,
    // and demands emergency Auto restore (0x69) at >=90C.
    static bool evaluateThermalSafety(int requestedPercent,
                                      double maxTempC,
                                      int &safePercentOut,
                                      bool &mustRestoreAutoOut,
                                      QString *reasonOut = nullptr);

    // Userspace write attempt (refuses if !caps.manualFanControlAllowed or hwmon readonly)
    static bool applyManualDutyPercent(const SystemPaths &paths,
                                       const HardwareCapabilities &caps,
                                       int cpuPercent,
                                       int gpuPercent,
                                       double maxTempC,
                                       QString *errorOut = nullptr);
    static bool restoreAutoControl(const SystemPaths &paths,
                                   const HardwareCapabilities &caps,
                                   QString *errorOut = nullptr);
};

} // namespace acc
