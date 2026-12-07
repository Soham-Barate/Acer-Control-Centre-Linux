#pragma once

#include "TelemetryModels.h"
#include "core/HardwareCapabilities.h"

namespace acc {

class SystemMonitor {
public:
    explicit SystemMonitor(SystemPaths paths = SystemPaths{});

    CpuMetrics readCpu();
    MemoryMetrics readMemory() const;
    QList<ThermalSensorReading> readThermals() const;
    BatteryMetrics readBattery() const;
    FanMetrics readFan() const;
    QuickControlsState readQuickControls() const;

    bool setScreenBrightnessPercent(int percent, QString *errorOut = nullptr) const;
    bool setAudioVolumePercent(int percent, QString *errorOut = nullptr) const;

    // Pure parsing helpers exposed for unit testing
    static bool parseProcStatCpuLine(const QString &line, quint64 &totalTicks, quint64 &idleTicks);
    static MemoryMetrics parseProcMeminfo(const QString &content);

private:
    SystemPaths m_paths;
    bool m_hasPrevCpu = false;
    quint64 m_prevTotalTicks = 0;
    quint64 m_prevIdleTicks = 0;

    bool m_hasPrevRapl = false;
    quint64 m_prevRaplEnergyUj = 0;
    qint64 m_prevRaplTimeMs = 0;
};

} // namespace acc
