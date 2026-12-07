#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

namespace acc {

struct CoreTempReading {
    QString label;
    double tempC = 0.0;
    double critC = 100.0;
};

struct CpuMetrics {
    bool available = false;
    QString modelName;
    double utilizationPercent = 0.0;
    double avgFreqMHz = 0.0;
    double maxFreqMHz = 0.0;
    bool tempAvailable = false;
    double packageTempC = 0.0;
    QList<CoreTempReading> coreTemps;
    bool powerAvailable = false;
    double powerWatts = 0.0;
    QString powerUnavailableReason;
    QString governor;
    QString epp;
    QStringList availableEpps;
    int coreCount = 0;
};

struct MemoryMetrics {
    bool available = false;
    double totalGiB = 0.0;
    double usedGiB = 0.0;
    double availableGiB = 0.0;
    double usedPercent = 0.0;
    double swapTotalGiB = 0.0;
    double swapUsedGiB = 0.0;

    bool storageAvailable = false;
    double storageTotalGiB = 0.0;
    double storageUsedGiB = 0.0;
    double storageUsedPercent = 0.0;
};

struct ThermalSensorReading {
    QString source;
    QString label;
    double tempC = 0.0;
    bool hasCrit = false;
    double critC = 0.0;
};

struct BatteryMetrics {
    bool present = false;
    QString status = QStringLiteral("Unknown");
    int capacityPercent = 0;
    bool acOnline = false;
    double voltageV = 0.0;
    double currentA = 0.0;
    double powerW = 0.0;
    double chargeNowMah = 0.0;
    double chargeFullMah = 0.0;
    double chargeDesignMah = 0.0;
    double healthPercent = 0.0;
    int cycleCount = 0;
    QString manufacturer;
    QString modelName;
    QString technology;
    bool chargeLimitSupported = false;
    bool flexiSupported = false;
    bool flexiWritable = false;
    bool flexiEnabled = false;
    int chargeStartPercent = 40;
    int chargeStopPercent = 80;
    QString flexiBackend = QStringLiteral("Unavailable");
    QString chargeLimitReason;
};

struct FanMetrics {
    bool rpmAvailable = false;
    int rpm = 0;
    int fanCount = 0;
    bool cpuFanAvailable = false;
    int cpuFanRpm = 0;
    int cpuDutyPercent = -1;
    bool gpuFanAvailable = false;
    int gpuFanRpm = 0;
    int gpuDutyPercent = -1;
    QString sensorName;
    QString backendName;
    QString modeLabel = QStringLiteral("Auto (BIOS EC)");
    QString hwmonPath;
    QString rawDebugLine;
    bool manualControlSupported = false;
    QString statusMessage;
};

struct GpuProcessInfo {
    int pid = 0;
    QString name;
    int usedMemoryMiB = 0;
};

struct SwitcherooDevice {
    int index = 0;
    QString name;
    bool isDefault = false;
    bool isDiscrete = false;
    QString environment;
};

struct GpuMetrics {
    QString igpuName = QStringLiteral("Integrated Graphics");
    QString igpuPci;
    QString igpuDisplayMode;

    bool dgpuPresent = false;
    QString dgpuPci;
    QString runtimePmStatus = QStringLiteral("unknown");
    bool skippedDueToSuspend = false;

    bool nvidiaAvailable = false;
    QString nvidiaStatusMessage;
    QString name;
    QString driverVersion;
    QString cudaVersion;
    double tempC = 0.0;
    bool tempAvailable = false;
    int utilizationGpuPercent = 0;
    int utilizationMemPercent = 0;
    int memoryUsedMiB = 0;
    int memoryTotalMiB = 0;
    int clockGraphicsMHz = 0;
    int clockMaxGraphicsMHz = 0;
    int clockMemoryMHz = 0;
    bool powerAvailable = false;
    double powerAvgWatts = 0.0;
    double powerInstantWatts = 0.0;
    double powerDefaultLimitW = 0.0;
    double powerMaxLimitW = 0.0;
    QString pstate;
    bool fanSpeedAvailable = false;
    int fanSpeedPercent = 0;
    QList<GpuProcessInfo> processes;

    bool switcherooAvailable = false;
    QList<SwitcherooDevice> switcherooDevices;

    bool muxSwitchSupported = false;
    bool supergfxAvailable = false;
    QString activeSwitchMode = QStringLiteral("dynamic");
    QString muxExplanation;

    bool lactAvailable = false;
    QString lactStatus = QStringLiteral("Not installed");
};

struct PowerProfileState {
    bool available = false;
    QString backend = QStringLiteral("unavailable");
    QString activeProfile = QStringLiteral("unknown");
    QStringList availableProfiles;
    QString performanceDegraded;
    bool acpiPlatformProfileAvailable = false;
    QString acpiPlatformProfile;
    QString errorMessage;
};

struct RgbStatus {
    bool available = false;
    bool algRgbMode = false;
    bool algRgbPresent = false;
    bool algRgbReadable = false;
    bool algRgbWritable = false;
    bool algRgbModuleLoaded = false;

    bool powerOn = true;
    QString colorHex = QStringLiteral("#ffffff");
    QString effectName = QStringLiteral("none");
    QString zoneHex = QStringLiteral("0xf0");
    QString driverVersion;
    int effectSpeedPercent = 50;
    bool softwareAnimationActive = false;
    QString liveFrameHex;

    QString sysfsBacklightPath;
    int brightness = 0;
    int maxBrightness = 0;
    QString backendName = QStringLiteral("None");
    QString statusMessage;
};

struct QuickControlsState {
    bool brightnessAvailable = false;
    int brightnessPercent = 0;
    bool volumeAvailable = false;
    int volumePercent = 0;
    bool nightLightAvailable = false;
    bool nightLightActive = false;
    int nightLightTempK = 6500;
};

struct SystemSnapshot {
    qint64 timestampMs = 0;
    CpuMetrics cpu;
    MemoryMetrics memory;
    QList<ThermalSensorReading> thermals;
    BatteryMetrics battery;
    FanMetrics fan;
    GpuMetrics gpu;
    PowerProfileState powerProfile;
    RgbStatus rgb;
    QuickControlsState quickControls;
};

} // namespace acc

Q_DECLARE_METATYPE(acc::SystemSnapshot)
