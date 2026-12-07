#pragma once

#include "Pages.h"
#include "cooling/CoolingManager.h"
#include "core/AppConfig.h"
#include "core/HardwareCapabilities.h"
#include "gpu/GpuManager.h"
#include "monitoring/SystemMonitor.h"
#include "power/PowerProfileManager.h"
#include "rgb/RgbController.h"

#include <QButtonGroup>
#include <QFutureWatcher>
#include <QLabel>
#include <QMainWindow>
#include <QMutex>
#include <QPushButton>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>

namespace acc {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const SystemPaths &paths = SystemPaths{}, QWidget *parent = nullptr);
    ~MainWindow() override;

    int pageCount() const;
    int currentPageIndex() const;
    void selectPage(int index);
    const HardwareCapabilities &capabilities() const { return m_caps; }

public slots:
    void triggerRefresh();

private slots:
    void onPollFinished();
    void onProfileRequested(const QString &profileId);
    void onGpuSwitchModeSelected(const QString &mode);
    void onScreenBrightnessRequested(int percent);
    void onAudioVolumeRequested(int percent);
    void onLaunchGpuRequested(const QString &commandLine);
    void onAlgColorRequested(int r, int g, int b, const QString &zoneHex);
    void onAlgBrightnessRequested(int level);
    void onAlgEffectRequested(const QString &effectName, int speedPercent, const QString &zoneHex);
    void onAlgEffectSpeedChanged(int speedPercent);
    void onAlgPowerRequested(bool on);
    void onAlgResetRequested();
    void onSysfsBrightnessRequested(int value);
    void onSettingsSaved(const AppSettings &settings);
    void onExportDiagnostics();
    void onCopyHardwareReport();
    void onFanAutoRequested();
    void onFanManualDutyRequested(int cpuPercent, int gpuPercent, const QString &modeName);
    void onFlexiChargerRequested(bool enabled, int startPercent, int stopPercent);

private:
    void setupUi();
    void setupTray();
    void updateTrayMenu(const QString &activeProfile);
    void updateTopModeButtons(const QString &activeProfile);
    double peakTempFromSnapshot(const SystemSnapshot &snap) const;
    SystemSnapshot collectSnapshotLocked();

    SystemPaths m_paths;
    AppSettings m_settings;
    HardwareCapabilities m_caps;

    QMutex m_backendMutex;
    SystemMonitor m_sysMonitor;
    GpuManager m_gpuManager;
    RgbController m_rgbController;
    PowerProfileManager m_powerManager;
    CoolingManager m_coolingManager;

    QTimer m_pollTimer;
    QFutureWatcher<SystemSnapshot> m_pollWatcher;
    QFutureWatcher<QList<LaunchableApp>> m_appsWatcher;
    bool m_shuttingDown = false;
    bool m_manualFanOverrideActive = false;
    int m_manualFanCpuPercent = 50;
    int m_manualFanGpuPercent = 50;
    QString m_manualFanModeName = QStringLiteral("auto");
    QString m_lastActiveProfile = QStringLiteral("balanced");

    QButtonGroup *m_navGroup = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_pageTitle = nullptr;
    QLabel *m_pageSubtitle = nullptr;
    QPushButton *m_topModePerf = nullptr;
    QPushButton *m_topModeBalanced = nullptr;
    QPushButton *m_topModeQuiet = nullptr;
    StatusPill *m_headerCompatPill = nullptr;
    StatusPill *m_headerAcPill = nullptr;
    StatusPill *m_headerProfilePill = nullptr;

    OverviewPage *m_overviewPage = nullptr;
    CoolingPage *m_coolingPage = nullptr;
    RgbPage *m_rgbPage = nullptr;
    GpuPage *m_gpuPage = nullptr;
    PerformancePage *m_perfPage = nullptr;
    BatteryPage *m_batteryPage = nullptr;
    SettingsPage *m_settingsPage = nullptr;
    DiagnosticsPage *m_diagnosticsPage = nullptr;

    QSystemTrayIcon *m_trayIcon = nullptr;
    QAction *m_trayQuietAct = nullptr;
    QAction *m_trayBalancedAct = nullptr;
    QAction *m_trayPerfAct = nullptr;
};

} // namespace acc
