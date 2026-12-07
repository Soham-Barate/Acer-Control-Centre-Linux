#pragma once

#include "Widgets.h"
#include "cooling/CoolingManager.h"
#include "core/AppConfig.h"
#include "core/HardwareCapabilities.h"
#include "gpu/GpuManager.h"
#include "monitoring/TelemetryModels.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QWidget>

namespace acc {

class OverviewPage : public QScrollArea {
    Q_OBJECT
public:
    explicit OverviewPage(QWidget *parent = nullptr);
    void updateData(const SystemSnapshot &snap, const QList<TempHistoryPoint> &history,
                    const HardwareCapabilities &caps, const AppSettings &settings);
    void setFanOverrideState(bool manualActive, const QString &modeName);

signals:
    void gpuSwitchModeSelected(const QString &mode);
    void screenBrightnessRequested(int percent);
    void audioVolumeRequested(int percent);
    void fanAutoRequested();
    void fanManualDutyRequested(int cpuPercent, int gpuPercent, const QString &modeName);

private:
    void refreshHeroDial(const SystemSnapshot &snap, const QString &tempUnit);
    void setConfigControlMode(int modeIndex);

    // Hardware subtitle strip
    QLabel *m_cpuModelLine = nullptr;
    QLabel *m_gpuModelLine = nullptr;
    QString m_cachedCpuName;
    QString m_cachedDgpuName;

    // Left hero: Large numeric CPU/GPU MHz & °C + slanted usage bars
    QLabel *m_cpuClockHero = nullptr;
    QLabel *m_cpuTempHero = nullptr;
    QLabel *m_gpuClockHero = nullptr;
    QLabel *m_gpuTempHero = nullptr;
    QLabel *m_cpuLoadText = nullptr;
    SegmentedMeterBar *m_cpuBar = nullptr;
    QLabel *m_cpuMetaLabel = nullptr;

    QLabel *m_gpuLoadText = nullptr;
    SegmentedMeterBar *m_gpuBar = nullptr;
    QLabel *m_gpuMetaLabel = nullptr;

    // Center hero dial
    HeroDualArcDial *m_heroDial = nullptr;
    bool m_heroShowGpu = false;
    SystemSnapshot m_lastSnap;
    QString m_lastTempUnit = QStringLiteral("C");

    // Right hero: Fan speed control (CC40 checkboxes next to huge RPM numbers + slanted bars)
    StatusPill *m_fanPill = nullptr;
    QRadioButton *m_fanAutoRadio = nullptr;
    QRadioButton *m_fanNoiselessRadio = nullptr;
    QRadioButton *m_fanMaxRadio = nullptr;
    QRadioButton *m_fanCustomRadio = nullptr;
    QLabel *m_cpuFanRpmLabel = nullptr;
    QLabel *m_cpuFanDutyBadge = nullptr;
    SegmentedMeterBar *m_cpuFanBar = nullptr;
    QLabel *m_gpuFanRpmLabel = nullptr;
    QLabel *m_gpuFanDutyBadge = nullptr;
    SegmentedMeterBar *m_gpuFanBar = nullptr;
    QLabel *m_fanNoteLabel = nullptr;

    // Bottom Strip pager (< / > between 3-box Overview strip and live Thermal Timeline)
    QStackedWidget *m_bottomStack = nullptr;
    QPushButton *m_prevStripBtn = nullptr;
    QPushButton *m_nextStripBtn = nullptr;
    QLabel *m_pageDotsLabel = nullptr;

    RingGaugeWidget *m_ramRing = nullptr;
    RingGaugeWidget *m_storageRing = nullptr;

    QRadioButton *m_gpuIgpuRadio = nullptr;
    QRadioButton *m_gpuDynamicRadio = nullptr;
    QRadioButton *m_gpuDgpuRadio = nullptr;
    QLabel *m_gpuSwitchNoteLabel = nullptr;

    // CC40 icon-switched Configuration slider + battery summary
    int m_activeConfigMode = 1;  // 0=Blue Light, 1=Brightness, 2=Volume
    QToolButton *m_cfgBlueBtn = nullptr;
    QToolButton *m_cfgBrightBtn = nullptr;
    QToolButton *m_cfgVolBtn = nullptr;
    QLabel *m_cfgActiveTitle = nullptr;
    QLabel *m_cfgActiveValue = nullptr;
    HatchedSliderWidget *m_cfgSlider = nullptr;
    int m_cachedBrightPct = 50;
    int m_cachedVolPct = 50;
    QString m_cachedNightText = QStringLiteral("Off (6500 K)");
    QLabel *m_batterySummaryLabel = nullptr;

    TelemetryChartWidget *m_tempChart = nullptr;
};

class CoolingPage : public QScrollArea {
    Q_OBJECT
public:
    explicit CoolingPage(QWidget *parent = nullptr);
    void updateData(const SystemSnapshot &snap, const QList<TempHistoryPoint> &history,
                    const HardwareCapabilities &caps, const QString &tempUnit);
    void setFanOverrideState(bool manualActive, const QString &modeName, int targetPercent);
    void setFanActionFeedback(const QString &msg, bool isError);

signals:
    void fanAutoRequested();
    void fanManualDutyRequested(int cpuPercent, int gpuPercent, const QString &modeName);

private:
    void refreshCustomSliderPreview(bool unlocked);

    StatusPill *m_thermalPill = nullptr;
    QLabel *m_cpuTempLabel = nullptr;
    QLabel *m_gpuTempLabel = nullptr;
    QLabel *m_fanRpmLabel = nullptr;
    QLabel *m_coolingStatusLabel = nullptr;
    ArcGaugeWidget *m_cpuFanGauge = nullptr;
    ArcGaugeWidget *m_gpuFanGauge = nullptr;
    TelemetryChartWidget *m_historyChart = nullptr;
    TelemetryChartWidget *m_fanHistoryChart = nullptr;
    QTableWidget *m_sensorTable = nullptr;
    CardWidget *m_safetyCard = nullptr;
    QLabel *m_fanSafetyReason = nullptr;
    QRadioButton *m_modeAuto = nullptr;
    QRadioButton *m_modeNoiseless = nullptr;
    QRadioButton *m_modeMax = nullptr;
    QRadioButton *m_modeCustom = nullptr;
    HatchedSliderWidget *m_lockedFanSlider = nullptr;
    QLabel *m_fanDutyPreviewLabel = nullptr;
    QLabel *m_fanFeedbackLabel = nullptr;
    bool m_lastManualUnlocked = false;
    bool m_manualActive = false;
    QString m_activeModeName = QStringLiteral("auto");
};

class RgbPage : public QScrollArea {
    Q_OBJECT
public:
    explicit RgbPage(QWidget *parent = nullptr);
    void updateData(const SystemSnapshot &snap, const HardwareCapabilities &caps);
    void setActionFeedback(const QString &msg, bool isError);
    void updateLivePreviewColor(const QColor &color);

signals:
    void algColorRequested(int r, int g, int b, const QString &zoneHex);
    void algBrightnessRequested(int level);
    void algEffectRequested(const QString &effectName, int speedPercent, const QString &zoneHex);
    void algEffectSpeedChanged(int speedPercent);
    void algPowerRequested(bool on);
    void algResetRequested();
    void sysfsBrightnessRequested(int value);

private:
    StatusPill *m_rgbPill = nullptr;
    QLabel *m_backendLabel = nullptr;
    QLabel *m_stateLabel = nullptr;
    QLabel *m_detailsLabel = nullptr;
    QLabel *m_liveFrameDot = nullptr;
    QLabel *m_chassisPreviewLabel = nullptr;

    QComboBox *m_zoneCombo = nullptr;
    QList<QPushButton *> m_zoneSectionBtns;
    QPushButton *m_pickColorBtn = nullptr;
    QPushButton *m_applyColorBtn = nullptr;
    QLabel *m_selectedColorPreview = nullptr;
    QList<QPushButton *> m_swatchButtons;

    HatchedSliderWidget *m_algBrightnessSlider = nullptr;
    QLabel *m_algBrightnessLabel = nullptr;
    HatchedSliderWidget *m_speedSlider = nullptr;
    QLabel *m_speedLabel = nullptr;

    QList<QPushButton *> m_effectButtons;
    QPushButton *m_reactiveUnsupportedBtn = nullptr;
    QPushButton *m_powerOnBtn = nullptr;
    QPushButton *m_powerOffBtn = nullptr;
    QPushButton *m_resetBtn = nullptr;

    QFrame *m_sysfsFrame = nullptr;
    HatchedSliderWidget *m_sysfsSlider = nullptr;
    QLabel *m_sysfsValLabel = nullptr;
    QPushButton *m_sysfsApplyBtn = nullptr;

    QColor m_selectedColor = QColor(0x00, 0xCC, 0xFF);
    QString m_activeZoneHex = QStringLiteral("0xf0");
    QLabel *m_feedbackLabel = nullptr;
};

class GpuPage : public QScrollArea {
    Q_OBJECT
public:
    explicit GpuPage(QWidget *parent = nullptr);
    void setApps(const QList<LaunchableApp> &apps);
    void updateData(const SystemSnapshot &snap, const QString &tempUnit, const QString &activeSwitchMode);
    void appendLaunchFeedback(const QString &msg, bool isError);

signals:
    void launchGpuRequested(const QString &commandLine);
    void gpuSwitchModeSelected(const QString &mode);

private:
    QLabel *m_igpuSummary = nullptr;
    CardWidget *m_dgpuCard = nullptr;
    QLabel *m_dgpuHeader = nullptr;
    StatusPill *m_dgpuPill = nullptr;
    MetricTileWidget *m_dgpuTempTile = nullptr;
    MetricTileWidget *m_dgpuUtilTile = nullptr;
    MetricTileWidget *m_dgpuVramTile = nullptr;
    MetricTileWidget *m_dgpuPowerTile = nullptr;
    QLabel *m_dgpuSpecsLabel = nullptr;
    QLabel *m_muxStatusLabel = nullptr;
    QRadioButton *m_switchIgpu = nullptr;
    QRadioButton *m_switchDynamic = nullptr;
    QRadioButton *m_switchDgpu = nullptr;
    QLabel *m_switcherooLabel = nullptr;
    QLabel *m_lactLabel = nullptr;
    QTableWidget *m_procTable = nullptr;
    QComboBox *m_appCombo = nullptr;
    QLineEdit *m_customCmdEdit = nullptr;
    QPushButton *m_launchBtn = nullptr;
    QLabel *m_launchStatus = nullptr;
    QList<LaunchableApp> m_apps;
};

class PerformancePage : public QScrollArea {
    Q_OBJECT
public:
    explicit PerformancePage(QWidget *parent = nullptr);
    void updateData(const SystemSnapshot &snap, const HardwareCapabilities &caps);
    void setFeedback(const QString &msg, bool isError);

signals:
    void profileSelected(const QString &profileId);

private:
    StatusPill *m_activePill = nullptr;
    QPushButton *m_perfCard = nullptr;
    QPushButton *m_balancedCard = nullptr;
    QPushButton *m_quietCard = nullptr;
    QLabel *m_backendInfoLabel = nullptr;
    QLabel *m_cpuPolicyLabel = nullptr;
    QLabel *m_platformLimitLabel = nullptr;
    QLabel *m_feedbackLabel = nullptr;
};

class BatteryPage : public QScrollArea {
    Q_OBJECT
public:
    explicit BatteryPage(QWidget *parent = nullptr);
    void updateData(const SystemSnapshot &snap, const HardwareCapabilities &caps);
    void setFlexiFeedback(const QString &msg, bool isError);

signals:
    void flexiChargerRequested(bool enabled, int startPercent, int stopPercent);

private:
    QLabel *m_batteryArtLabel = nullptr;
    QLabel *m_batteryPercentHero = nullptr;
    QLabel *m_batteryStateSub = nullptr;
    MetricTileWidget *m_healthTile = nullptr;
    MetricTileWidget *m_powerTile = nullptr;
    MetricTileWidget *m_cyclesTile = nullptr;
    QLabel *m_detailsLabel = nullptr;

    CardWidget *m_limitCard = nullptr;
    StatusPill *m_limitPill = nullptr;
    QLabel *m_limitExplanation = nullptr;
    QRadioButton *m_presetMaxOpt = nullptr;
    QRadioButton *m_presetRecOpt = nullptr;
    QRadioButton *m_presetCustomOpt = nullptr;
    QCheckBox *m_flexiEnableCheck = nullptr;
    HatchedSliderWidget *m_startSlider = nullptr;
    QSpinBox *m_startSpin = nullptr;
    HatchedSliderWidget *m_stopSlider = nullptr;
    QSpinBox *m_stopSpin = nullptr;
    QPushButton *m_applyFlexiBtn = nullptr;
    QLabel *m_flexiFeedbackLabel = nullptr;
    bool m_flexiUiDirty = false;
};

class SettingsPage : public QScrollArea {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget *parent = nullptr);
    void loadSettings(const AppSettings &settings);
    void setPaths(const QString &configPath, const QString &logPath);

signals:
    void settingsSaved(const AppSettings &settings);

private:
    QSpinBox *m_pollSpin = nullptr;
    QComboBox *m_tempUnitCombo = nullptr;
    QComboBox *m_defaultGpuSwitchCombo = nullptr;
    QCheckBox *m_avoidWakeGpuCheck = nullptr;
    QCheckBox *m_showTrayCheck = nullptr;
    QCheckBox *m_startMinCheck = nullptr;
    QLabel *m_pathsLabel = nullptr;
    QLabel *m_saveStatusLabel = nullptr;
};

class DiagnosticsPage : public QScrollArea {
    Q_OBJECT
public:
    explicit DiagnosticsPage(QWidget *parent = nullptr);
    void updateDiagnostics(const HardwareCapabilities &caps, const QString &configPath, const QString &logPath);
    void setLogLines(const QStringList &lines);
    void appendLogLine(const QString &line);

signals:
    void exportDiagnosticsRequested();
    void copyReportRequested();

private:
    QTableWidget *m_probeTable = nullptr;
    QPlainTextEdit *m_jsonPreview = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QLabel *m_recoveryLabel = nullptr;
    QPlainTextEdit *m_logView = nullptr;
};

}  // namespace acc
