#pragma once

#include <QList>
#include <QString>

namespace acc {

struct TempHistoryPoint {
    qint64 timestampMs = 0;
    double cpuTempC = 0.0;
    bool hasCpu = false;
    double gpuTempC = 0.0;
    bool hasGpu = false;
    double nvmeTempC = 0.0;
    bool hasNvme = false;
    int cpuFanRpm = 0;
    bool hasCpuFanRpm = false;
    int gpuFanRpm = 0;
    bool hasGpuFanRpm = false;
};

class CoolingManager {
public:
    explicit CoolingManager(int capacity = 120);

    void setCapacity(int capacity);
    void appendSample(const TempHistoryPoint &point);
    QList<TempHistoryPoint> history() const;
    void clear();

    static QString thermalStatusLabel(double maxTempC);
    static bool isManualFanControlAllowed();

private:
    int m_capacity;
    QList<TempHistoryPoint> m_history;
};

} // namespace acc
