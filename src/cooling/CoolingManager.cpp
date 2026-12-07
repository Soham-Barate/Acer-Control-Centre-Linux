#include "CoolingManager.h"

#include <algorithm>

namespace acc {

CoolingManager::CoolingManager(int capacity)
    : m_capacity(std::clamp(capacity, 30, 600)) {}

void CoolingManager::setCapacity(int capacity) {
    m_capacity = std::clamp(capacity, 30, 600);
    while (m_history.size() > m_capacity) {
        m_history.removeFirst();
    }
}

void CoolingManager::appendSample(const TempHistoryPoint &point) {
    m_history.append(point);
    while (m_history.size() > m_capacity) {
        m_history.removeFirst();
    }
}

QList<TempHistoryPoint> CoolingManager::history() const {
    return m_history;
}

void CoolingManager::clear() {
    m_history.clear();
}

QString CoolingManager::thermalStatusLabel(double maxTempC) {
    if (maxTempC < 55.0) {
        return QStringLiteral("Cool");
    }
    if (maxTempC < 72.0) {
        return QStringLiteral("Nominal");
    }
    if (maxTempC < 85.0) {
        return QStringLiteral("Warm");
    }
    if (maxTempC < 95.0) {
        return QStringLiteral("High");
    }
    return QStringLiteral("Critical");
}

bool CoolingManager::isManualFanControlAllowed() {
    // Hard safety requirement: manual fan control remains disabled until the exact EC protocol
    // is verified for Insyde BIOS 1.07.01RAC7 on Acer ALG AL15G-52.
    return false;
}

} // namespace acc
