#include "MainWindow.h"
#include "Theme.h"
#include "battery/BatteryController.h"
#include "cooling/FanController.h"
#include "core/AppLogger.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QMutexLocker>
#include <QPainter>
#include <QPixmap>
#include <QRadialGradient>
#include <QSaveFile>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace acc {

namespace {

/// Top-left horizontal module icon button with metallic cyan top-edge highlight.
class CCModuleTabButton final : public QToolButton {
public:
    CCModuleTabButton(const QString &label, const QString &iconPath, QWidget *parent = nullptr)
        : QToolButton(parent),
          m_icon(iconPath) {
        setObjectName(QStringLiteral("ModuleNavBtn"));
        setText(label);
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        setCheckable(true);
        setFixedSize(56, 44);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRect r = rect();

        if (isChecked()) {
            QLinearGradient grad(0, 0, 0, r.height());
            grad.setColorAt(0.0, QColor(0x00, 0xCC, 0xFF, 60));
            grad.setColorAt(0.5, QColor(0x07, 0x1D, 0x2B, 200));
            grad.setColorAt(1.0, QColor(0x02, 0x05, 0x09, 240));
            p.fillRect(r, grad);
            p.fillRect(QRect(0, 0, r.width(), 2), QColor(0x00, 0xCC, 0xFF));
        } else if (underMouse()) {
            p.fillRect(r, QColor(0x0C, 0x10, 0x16));
        }

        if (!m_icon.isNull()) {
            const int iconSz = 20;
            const QRect ir((r.width() - iconSz) / 2, 6, iconSz, iconSz);
            const QPixmap basePix = m_icon.pixmap(iconSz, iconSz);
            if (isChecked()) {
                QPixmap tinted(basePix.size());
                tinted.fill(Qt::transparent);
                QPainter tp(&tinted);
                tp.drawPixmap(0, 0, basePix);
                tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
                tp.fillRect(tinted.rect(), QColor(0x00, 0xCC, 0xFF));
                tp.end();
                p.drawPixmap(ir, tinted);
            } else {
                p.setOpacity(underMouse() ? 0.95 : 0.72);
                p.drawPixmap(ir, basePix);
                p.setOpacity(1.0);
            }
        }

        QFont tf = font();
        tf.setPixelSize(9);
        tf.setWeight(isChecked() ? QFont::DemiBold : QFont::Normal);
        p.setFont(tf);
        p.setPen(isChecked() ? QColor(0x00, 0xCC, 0xFF)
                             : (underMouse() ? QColor(0xE8, 0xEE, 0xF5) : QColor(0x88, 0x94, 0xA4)));
        p.drawText(QRect(0, 27, r.width(), 15), Qt::AlignCenter, text());
    }

private:
    QIcon m_icon;
};

/// Center Power Mode tab with radial cyan bottom glow.
class CCPowerModeTab final : public QPushButton {
public:
    explicit CCPowerModeTab(const QString &text, QWidget *parent = nullptr)
        : QPushButton(text, parent) {
        setObjectName(QStringLiteral("ModeTabBtn"));
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setMinimumWidth(112);
        setFixedHeight(34);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRect r = rect();

        if (isChecked()) {
            QRadialGradient glow(QPointF(r.width() * 0.5, r.height()), r.width() * 0.55);
            glow.setColorAt(0.0, QColor(0x00, 0xCC, 0xFF, 95));
            glow.setColorAt(0.55, QColor(0x00, 0x88, 0xCC, 32));
            glow.setColorAt(1.0, Qt::transparent);
            p.fillRect(r, glow);
            p.fillRect(QRect(14, r.height() - 2, r.width() - 28, 2), QColor(0x00, 0xCC, 0xFF));
        }
        QFont f = font();
        f.setPixelSize(14);
        f.setWeight(isChecked() ? QFont::Medium : QFont::Normal);
        p.setFont(f);
        p.setPen(isChecked() ? QColor(0x00, 0xCC, 0xFF)
                             : (underMouse() ? QColor(0xD8, 0xE2, 0xEE) : QColor(0x7D, 0x88, 0x97)));
        p.drawText(r.adjusted(0, 0, 0, -4), Qt::AlignCenter, text());
    }
};

}  // namespace

MainWindow::MainWindow(const SystemPaths &paths, QWidget *parent)
    : QMainWindow(parent),
      m_paths(paths),
      m_settings(AppConfig::load()),
      m_caps(HardwareCapabilities::probe(paths)),
      m_sysMonitor(paths),
      m_gpuManager(paths),
      m_rgbController(paths),
      m_powerManager(paths),
      m_coolingManager(m_settings.historyCapacity) {
    qRegisterMetaType<SystemSnapshot>("SystemSnapshot");

    setWindowTitle(QStringLiteral("Acer Control Center — %1")
                       .arg(m_caps.productName.isEmpty() ? QStringLiteral("Linux Edition") : m_caps.productName));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app-icon.svg")));
    resize(1220, 800);
    setMinimumSize(980, 660);

    setupUi();
    setupTray();

    connect(&m_pollWatcher, &QFutureWatcher<SystemSnapshot>::finished, this, &MainWindow::onPollFinished);
    connect(&m_appsWatcher, &QFutureWatcher<QList<LaunchableApp>>::finished, this, [this]() {
        if (!m_shuttingDown) {
            m_gpuPage->setApps(m_appsWatcher.result());
        }
    });

    connect(&m_pollTimer, &QTimer::timeout, this, &MainWindow::triggerRefresh);
    m_pollTimer.start(m_settings.pollIntervalMs);

    AppLogger::instance().info(QStringLiteral("MainWindow"),
        QStringLiteral("Started Acer Control Center [%1] for %2 (BIOS %3)")
            .arg(m_caps.compatibilityTierLabel,
                 m_caps.productName.isEmpty() ? QStringLiteral("Generic Linux") : m_caps.productName,
                 m_caps.biosVersion.isEmpty() ? QStringLiteral("unknown") : m_caps.biosVersion));

    m_settingsPage->loadSettings(m_settings);
    m_settingsPage->setPaths(AppConfig::configFilePath(), AppLogger::logFilePath());
    m_diagnosticsPage->updateDiagnostics(m_caps, AppConfig::configFilePath(), AppLogger::logFilePath());
    m_diagnosticsPage->setLogLines(AppLogger::instance().recentEntries());
    connect(&AppLogger::instance(), &AppLogger::entryLogged, m_diagnosticsPage, &DiagnosticsPage::appendLogLine);

    m_appsWatcher.setFuture(QtConcurrent::run([this]() {
        return m_gpuManager.discoverLaunchableApps();
    }));

    triggerRefresh();
}

MainWindow::~MainWindow() {
    m_shuttingDown = true;
    m_pollTimer.stop();
    if (m_pollWatcher.isRunning()) {
        m_pollWatcher.waitForFinished();
    }
    if (m_appsWatcher.isRunning()) {
        m_appsWatcher.waitForFinished();
    }
    if (m_manualFanOverrideActive && m_caps.manualFanControlAllowed) {
        QString err;
        FanController::restoreAutoControl(m_paths, m_caps, &err);
    }
}

void MainWindow::setupUi() {
    setStyleSheet(buildDarkThemeQss());

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("CentralRoot"));
    setCentralWidget(central);

    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // 1. Minimal Windows Control Center Caption Bar (centered "Control Center")
    auto *titleBar = new QFrame(central);
    titleBar->setObjectName(QStringLiteral("TitleBar"));
    titleBar->setFixedHeight(28);
    auto *captionLay = new QHBoxLayout(titleBar);
    captionLay->setContentsMargins(12, 2, 12, 2);
    captionLay->setSpacing(8);

    auto *logoLbl = new QLabel(titleBar);
    logoLbl->setPixmap(QIcon(QStringLiteral(":/icons/app-icon.svg")).pixmap(15, 15));

    auto *appCaption = new QLabel(QStringLiteral("Control Center"), titleBar);
    appCaption->setObjectName(QStringLiteral("AppCaption"));
    appCaption->setAlignment(Qt::AlignCenter);

    const PillTone compatTone = m_caps.compatibilityTier == CompatibilityTier::Verified
        ? PillTone::Success
        : (m_caps.compatibilityTier == CompatibilityTier::Experimental ? PillTone::Warning : PillTone::Muted);
    m_headerCompatPill = new StatusPill(m_caps.compatibilityTierLabel, compatTone, titleBar);
    m_headerCompatPill->setToolTip(m_caps.compatibilityReason);
    m_headerAcPill = new StatusPill(QStringLiteral("Power: --"), PillTone::Muted, titleBar);
    m_headerProfilePill = new StatusPill(QStringLiteral("Balanced"), PillTone::Info, titleBar);

    captionLay->addWidget(logoLbl);
    captionLay->addStretch(1);
    captionLay->addWidget(appCaption);
    captionLay->addStretch(1);
    captionLay->addWidget(m_headerCompatPill);
    captionLay->addWidget(m_headerAcPill);
    captionLay->addWidget(m_headerProfilePill);
    outer->addWidget(titleBar);

    // 2. Top-Left Icon Strip + Horizontally Centered Power Modes (Performance | Entertainment | Quiet)
    auto *navBar = new QFrame(central);
    navBar->setObjectName(QStringLiteral("ModuleNavBar"));
    navBar->setFixedHeight(48);
    auto *navLay = new QHBoxLayout(navBar);
    navLay->setContentsMargins(10, 2, 14, 2);
    navLay->setSpacing(2);

    struct NavItem { QString shortLabel; QString iconRes; QString title; QString subtitle; };
    const QList<NavItem> navItems = {
        {QStringLiteral("System"),  QStringLiteral(":/icons/nav_system.svg"),
         QStringLiteral("System"),  QStringLiteral("System telemetry, fan control and configuration")},
        {QStringLiteral("LED"),     QStringLiteral(":/icons/nav_led.svg"),
         QStringLiteral("LED Keyboard"), QStringLiteral("4-zone lighting and keyboard effects")},
        {QStringLiteral("Battery"), QStringLiteral(":/icons/nav_battery.svg"),
         QStringLiteral("FlexiCharger"), QStringLiteral("Battery health and charge thresholds")},
        {QStringLiteral("Cooling"), QStringLiteral(":/icons/nav_cooling.svg"),
         QStringLiteral("Fan Speed Control"), QStringLiteral("Live thermal curves and fan safety")},
        {QStringLiteral("GPU"),     QStringLiteral(":/icons/nav_gpu.svg"),
         QStringLiteral("GPU Switch"), QStringLiteral("Integrated / discrete GPU telemetry and PRIME launcher")},
        {QStringLiteral("Power"),   QStringLiteral(":/icons/nav_power.svg"),
         QStringLiteral("Power Modes"), QStringLiteral("Performance / Entertainment / Quiet")},
        {QStringLiteral("Settings"), QStringLiteral(":/icons/nav_settings.svg"),
         QStringLiteral("Settings"), QStringLiteral("Polling cadence, units and system tray")},
        {QStringLiteral("Diag"),    QStringLiteral(":/icons/nav_diag.svg"),
         QStringLiteral("Diagnostics"), QStringLiteral("Compatibility probe, hardware report and event log")}
    };

    const QList<NavItem> indexedItems = {
        navItems[0], navItems[3], navItems[1], navItems[4],
        navItems[5], navItems[2], navItems[6], navItems[7]
    };

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);

    const QList<int> visualOrder = {0, 2, 5, 1, 3, 4, 6, 7};
    for (int id : visualOrder) {
        const auto &item = indexedItems.at(id);
        auto *btn = new CCModuleTabButton(item.shortLabel, item.iconRes, navBar);
        btn->setProperty("pageTitle", item.title);
        btn->setProperty("pageSubtitle", item.subtitle);
        m_navGroup->addButton(btn, id);
        navLay->addWidget(btn);
    }

    navLay->addStretch(1);

    // Horizontally centered Windows CC40 Power Mode tabs (Performance | Entertainment | Quiet)
    m_topModePerf = new CCPowerModeTab(QStringLiteral("Performance"), navBar);
    m_topModeBalanced = new CCPowerModeTab(QStringLiteral("Entertainment"), navBar);
    m_topModeQuiet = new CCPowerModeTab(QStringLiteral("Quiet"), navBar);
    connect(m_topModePerf, &QPushButton::clicked, this, [this]() { onProfileRequested(QStringLiteral("performance")); });
    connect(m_topModeBalanced, &QPushButton::clicked, this, [this]() { onProfileRequested(QStringLiteral("balanced")); });
    connect(m_topModeQuiet, &QPushButton::clicked, this, [this]() { onProfileRequested(QStringLiteral("power-saver")); });
    navLay->addWidget(m_topModePerf);
    navLay->addWidget(m_topModeBalanced);
    navLay->addWidget(m_topModeQuiet);

    navLay->addStretch(1);

    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(0);
    m_pageTitle = new QLabel(indexedItems.first().title, navBar);
    m_pageTitle->setStyleSheet(QStringLiteral("color: #DCE4EE; font-size: 13px; font-weight: 500;"));
    m_pageTitle->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_pageSubtitle = new QLabel(indexedItems.first().subtitle, navBar);
    m_pageSubtitle->setObjectName(QStringLiteral("PageSubLine"));
    m_pageSubtitle->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    titleBox->addWidget(m_pageTitle);
    titleBox->addWidget(m_pageSubtitle);
    navLay->addLayout(titleBox);
    outer->addWidget(navBar);

    m_stack = new QStackedWidget(central);
    m_overviewPage = new OverviewPage(m_stack);
    m_coolingPage = new CoolingPage(m_stack);
    m_rgbPage = new RgbPage(m_stack);
    m_gpuPage = new GpuPage(m_stack);
    m_perfPage = new PerformancePage(m_stack);
    m_batteryPage = new BatteryPage(m_stack);
    m_settingsPage = new SettingsPage(m_stack);
    m_diagnosticsPage = new DiagnosticsPage(m_stack);

    m_stack->addWidget(m_overviewPage);
    m_stack->addWidget(m_coolingPage);
    m_stack->addWidget(m_rgbPage);
    m_stack->addWidget(m_gpuPage);
    m_stack->addWidget(m_perfPage);
    m_stack->addWidget(m_batteryPage);
    m_stack->addWidget(m_settingsPage);
    m_stack->addWidget(m_diagnosticsPage);

    outer->addWidget(m_stack, 1);

    connect(m_navGroup, &QButtonGroup::idClicked, this, [this, indexedItems](int id) {
        if (id >= 0 && id < m_stack->count()) {
            m_stack->setCurrentIndex(id);
            m_pageTitle->setText(indexedItems.at(id).title);
            m_pageSubtitle->setText(indexedItems.at(id).subtitle);
        }
    });
    selectPage(0);

    connect(m_overviewPage, &OverviewPage::gpuSwitchModeSelected, this, &MainWindow::onGpuSwitchModeSelected);
    connect(m_overviewPage, &OverviewPage::screenBrightnessRequested, this, &MainWindow::onScreenBrightnessRequested);
    connect(m_overviewPage, &OverviewPage::audioVolumeRequested, this, &MainWindow::onAudioVolumeRequested);
    connect(m_overviewPage, &OverviewPage::fanAutoRequested, this, &MainWindow::onFanAutoRequested);
    connect(m_overviewPage, &OverviewPage::fanManualDutyRequested, this, &MainWindow::onFanManualDutyRequested);

    connect(m_coolingPage, &CoolingPage::fanAutoRequested, this, &MainWindow::onFanAutoRequested);
    connect(m_coolingPage, &CoolingPage::fanManualDutyRequested, this, &MainWindow::onFanManualDutyRequested);

    connect(m_gpuPage, &GpuPage::gpuSwitchModeSelected, this, &MainWindow::onGpuSwitchModeSelected);
    connect(m_gpuPage, &GpuPage::launchGpuRequested, this, &MainWindow::onLaunchGpuRequested);

    connect(m_rgbPage, &RgbPage::algColorRequested, this, &MainWindow::onAlgColorRequested);
    connect(m_rgbPage, &RgbPage::algBrightnessRequested, this, &MainWindow::onAlgBrightnessRequested);
    connect(m_rgbPage, &RgbPage::algEffectRequested, this, &MainWindow::onAlgEffectRequested);
    connect(m_rgbPage, &RgbPage::algEffectSpeedChanged, this, &MainWindow::onAlgEffectSpeedChanged);
    connect(m_rgbPage, &RgbPage::algPowerRequested, this, &MainWindow::onAlgPowerRequested);
    connect(m_rgbPage, &RgbPage::algResetRequested, this, &MainWindow::onAlgResetRequested);
    connect(m_rgbPage, &RgbPage::sysfsBrightnessRequested, this, &MainWindow::onSysfsBrightnessRequested);
    connect(&m_rgbController, &RgbController::animationFrameUpdated, m_rgbPage, &RgbPage::updateLivePreviewColor);

    connect(m_perfPage, &PerformancePage::profileSelected, this, &MainWindow::onProfileRequested);
    connect(m_batteryPage, &BatteryPage::flexiChargerRequested, this, &MainWindow::onFlexiChargerRequested);
    connect(m_settingsPage, &SettingsPage::settingsSaved, this, &MainWindow::onSettingsSaved);
    connect(m_diagnosticsPage, &DiagnosticsPage::exportDiagnosticsRequested, this, &MainWindow::onExportDiagnostics);
    connect(m_diagnosticsPage, &DiagnosticsPage::copyReportRequested, this, &MainWindow::onCopyHardwareReport);
}

void MainWindow::setupTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    m_trayIcon = new QSystemTrayIcon(QIcon(QStringLiteral(":/icons/app-icon.svg")), this);
    m_trayIcon->setToolTip(QStringLiteral("Acer Control Center"));

    auto *menu = new QMenu(this);
    auto *showAct = menu->addAction(QStringLiteral("Show / Hide Window"));
    connect(showAct, &QAction::triggered, this, [this]() {
        if (isVisible()) {
            hide();
        } else {
            showNormal();
            raise();
            activateWindow();
        }
    });
    menu->addSeparator();
    m_trayPerfAct = menu->addAction(QStringLiteral("Performance Mode"));
    m_trayBalancedAct = menu->addAction(QStringLiteral("Entertainment (Balanced)"));
    m_trayQuietAct = menu->addAction(QStringLiteral("Quiet Mode"));
    for (auto *a : {m_trayPerfAct, m_trayBalancedAct, m_trayQuietAct}) {
        a->setCheckable(true);
    }
    connect(m_trayPerfAct, &QAction::triggered, this, [this]() { onProfileRequested(QStringLiteral("performance")); });
    connect(m_trayBalancedAct, &QAction::triggered, this, [this]() { onProfileRequested(QStringLiteral("balanced")); });
    connect(m_trayQuietAct, &QAction::triggered, this, [this]() { onProfileRequested(QStringLiteral("power-saver")); });
    menu->addSeparator();
    auto *quitAct = menu->addAction(QStringLiteral("Quit"));
    connect(quitAct, &QAction::triggered, qApp, &QApplication::quit);

    m_trayIcon->setContextMenu(menu);
    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            if (isVisible()) {
                hide();
            } else {
                showNormal();
                raise();
                activateWindow();
            }
        }
    });
    m_trayIcon->setVisible(m_settings.showTrayIcon);
}

void MainWindow::updateTrayMenu(const QString &activeProfile) {
    if (!m_trayIcon) {
        return;
    }
    if (m_trayQuietAct) m_trayQuietAct->setChecked(activeProfile == QStringLiteral("power-saver"));
    if (m_trayBalancedAct) m_trayBalancedAct->setChecked(activeProfile == QStringLiteral("balanced"));
    if (m_trayPerfAct) m_trayPerfAct->setChecked(activeProfile == QStringLiteral("performance"));
}

void MainWindow::updateTopModeButtons(const QString &activeProfile) {
    m_topModePerf->setChecked(activeProfile == QStringLiteral("performance"));
    m_topModeBalanced->setChecked(activeProfile == QStringLiteral("balanced"));
    m_topModeQuiet->setChecked(activeProfile == QStringLiteral("power-saver"));
}

int MainWindow::pageCount() const {
    return m_stack->count();
}

int MainWindow::currentPageIndex() const {
    return m_stack->currentIndex();
}

void MainWindow::selectPage(int index) {
    if (index >= 0 && index < m_stack->count()) {
        if (auto *btn = m_navGroup->button(index)) {
            btn->setChecked(true);
            const QString pt = btn->property("pageTitle").toString();
            const QString ps = btn->property("pageSubtitle").toString();
            if (!pt.isEmpty() && m_pageTitle) {
                m_pageTitle->setText(pt);
            }
            if (!ps.isEmpty() && m_pageSubtitle) {
                m_pageSubtitle->setText(ps);
            }
        }
        m_stack->setCurrentIndex(index);
    }
}

SystemSnapshot MainWindow::collectSnapshotLocked() {
    QMutexLocker locker(&m_backendMutex);
    SystemSnapshot snap;
    snap.timestampMs = QDateTime::currentMSecsSinceEpoch();
    snap.cpu = m_sysMonitor.readCpu();
    snap.memory = m_sysMonitor.readMemory();
    snap.thermals = m_sysMonitor.readThermals();
    snap.battery = m_sysMonitor.readBattery();
    snap.fan = m_sysMonitor.readFan();
    snap.powerProfile = m_powerManager.query();
    snap.gpu = m_gpuManager.poll(m_settings.avoidWakingSuspendedGpu, m_settings.gpuSwitchMode,
                                 snap.powerProfile.activeProfile);
    snap.rgb = m_rgbController.status();
    snap.quickControls = m_sysMonitor.readQuickControls();
    return snap;
}

void MainWindow::triggerRefresh() {
    if (m_shuttingDown || m_pollWatcher.isRunning()) {
        return;
    }
    m_pollWatcher.setFuture(QtConcurrent::run([this]() {
        return collectSnapshotLocked();
    }));
}

void MainWindow::onPollFinished() {
    if (m_shuttingDown) {
        return;
    }
    const SystemSnapshot snap = m_pollWatcher.result();

    TempHistoryPoint pt;
    pt.timestampMs = snap.timestampMs;
    pt.hasCpu = snap.cpu.tempAvailable;
    pt.cpuTempC = snap.cpu.packageTempC;
    pt.hasGpu = snap.gpu.nvidiaAvailable && snap.gpu.tempAvailable;
    pt.gpuTempC = snap.gpu.tempC;
    for (const auto &t : snap.thermals) {
        if (t.source == QStringLiteral("nvme") && t.label.contains(QStringLiteral("Composite"), Qt::CaseInsensitive)) {
            pt.hasNvme = true;
            pt.nvmeTempC = t.tempC;
            break;
        }
    }
    if (snap.fan.cpuFanAvailable) {
        pt.hasCpuFanRpm = true;
        pt.cpuFanRpm = snap.fan.cpuFanRpm;
    } else if (snap.fan.rpmAvailable) {
        pt.hasCpuFanRpm = true;
        pt.cpuFanRpm = snap.fan.rpm;
    }
    if (snap.fan.gpuFanAvailable) {
        pt.hasGpuFanRpm = true;
        pt.gpuFanRpm = snap.fan.gpuFanRpm;
    }
    m_coolingManager.appendSample(pt);
    const auto history = m_coolingManager.history();
    const double peakTempC = peakTempFromSnapshot(snap);

    // Keepalive / thermal escalation watchdog when explicit manual fan override is armed
    if (m_manualFanOverrideActive) {
        if (!m_caps.manualFanControlAllowed || !snap.fan.manualControlSupported) {
            m_manualFanOverrideActive = false;
            m_manualFanModeName = QStringLiteral("auto");
        } else {
            QString err;
            if (!FanController::applyManualDutyPercent(m_paths, m_caps,
                                                       m_manualFanCpuPercent,
                                                       m_manualFanGpuPercent,
                                                       peakTempC, &err)) {
                m_manualFanOverrideActive = false;
                m_manualFanModeName = QStringLiteral("auto");
                m_coolingPage->setFanActionFeedback(err, true);
                AppLogger::instance().warn(QStringLiteral("FanControl"), err);
            }
        }
    }

    m_headerAcPill->setStatus(
        snap.battery.present
            ? (snap.battery.acOnline ? QStringLiteral("AC · %1%").arg(snap.battery.capacityPercent)
                                     : QStringLiteral("Bat · %1%").arg(snap.battery.capacityPercent))
            : QStringLiteral("AC Power"),
        snap.battery.acOnline ? PillTone::Success : PillTone::Info);

    m_lastActiveProfile = snap.powerProfile.activeProfile;
    const QString effectiveGpuMode =
        GpuManager::effectiveSwitchModeForProfile(snap.powerProfile.activeProfile, m_settings.gpuSwitchMode);

    m_headerProfilePill->setStatus(
        PowerProfileManager::uiLabelForProfile(snap.powerProfile.activeProfile),
        snap.powerProfile.available ? PillTone::Info : PillTone::Warning);
    updateTopModeButtons(snap.powerProfile.activeProfile);
    updateTrayMenu(snap.powerProfile.activeProfile);

    m_overviewPage->updateData(snap, history, m_caps, m_settings);
    m_overviewPage->setFanOverrideState(m_manualFanOverrideActive, m_manualFanModeName);
    m_coolingPage->updateData(snap, history, m_caps, m_settings.temperatureUnit);
    m_coolingPage->setFanOverrideState(m_manualFanOverrideActive, m_manualFanModeName, m_manualFanCpuPercent);
    m_rgbPage->updateData(snap, m_caps);
    m_gpuPage->updateData(snap, m_settings.temperatureUnit, effectiveGpuMode);
    m_perfPage->updateData(snap, m_caps);
    m_batteryPage->updateData(snap, m_caps);
}

void MainWindow::onProfileRequested(const QString &profileId) {
    QString err;
    bool ok = false;
    {
        QMutexLocker locker(&m_backendMutex);
        ok = m_powerManager.setProfile(profileId, &err);
    }
    if (ok) {
        m_lastActiveProfile = profileId;
        m_perfPage->setFeedback(QStringLiteral("Switched power profile to %1.").arg(PowerProfileManager::uiLabelForProfile(profileId)), false);
        triggerRefresh();
        QTimer::singleShot(150, this, &MainWindow::triggerRefresh);
    } else {
        m_perfPage->setFeedback(QStringLiteral("Failed to switch profile: %1").arg(err), true);
    }
}

void MainWindow::onGpuSwitchModeSelected(const QString &mode) {
    if (!GpuManager::isGpuSwitchingAllowedForProfile(m_lastActiveProfile)) {
        AppLogger::instance().warn(QStringLiteral("GpuSwitch"),
            QStringLiteral("Blocked GPU switch change to '%1': Quiet mode enforces Integrated GPU only.").arg(mode));
        m_gpuPage->appendLaunchFeedback(
            QStringLiteral("Quiet mode locks GPU Switch to Integrated GPU only. Switch to Entertainment or Performance first."), true);
        triggerRefresh();
        return;
    }
    m_settings.gpuSwitchMode = mode;
    m_settings = AppConfig::clamped(m_settings);
    QString err;
    if (!AppConfig::save(m_settings, &err)) {
        AppLogger::instance().error(QStringLiteral("GpuSwitch"), err);
    } else {
        AppLogger::instance().info(QStringLiteral("GpuSwitch"), QStringLiteral("Selected GPU switch mode: ") + mode);
    }
    m_settingsPage->loadSettings(m_settings);
    triggerRefresh();
}

void MainWindow::onScreenBrightnessRequested(int percent) {
    QString err;
    if (!m_sysMonitor.setScreenBrightnessPercent(percent, &err)) {
        AppLogger::instance().error(QStringLiteral("QuickControls"), QStringLiteral("Brightness update failed: ") + err);
    } else {
        AppLogger::instance().info(QStringLiteral("QuickControls"), QStringLiteral("Set screen brightness to %1%").arg(percent));
    }
}

void MainWindow::onAudioVolumeRequested(int percent) {
    QString err;
    if (!m_sysMonitor.setAudioVolumePercent(percent, &err)) {
        AppLogger::instance().error(QStringLiteral("QuickControls"), QStringLiteral("Volume update failed: ") + err);
    } else {
        AppLogger::instance().info(QStringLiteral("QuickControls"), QStringLiteral("Set audio sink volume to %1%").arg(percent));
    }
}

void MainWindow::onLaunchGpuRequested(const QString &commandLine) {
    QString err;
    qint64 pid = 0;
    bool ok = false;
    const QString effMode = GpuManager::effectiveSwitchModeForProfile(m_lastActiveProfile, m_settings.gpuSwitchMode);
    {
        QMutexLocker locker(&m_backendMutex);
        ok = m_gpuManager.launchWithSelectedGpu(commandLine, effMode, &err, &pid);
    }
    if (ok) {
        m_gpuPage->appendLaunchFeedback(
            QStringLiteral("Launched '%1' using '%2' mode (PID %3).").arg(commandLine, effMode).arg(pid), false);
        triggerRefresh();
    } else {
        m_gpuPage->appendLaunchFeedback(err, true);
    }
}

void MainWindow::onAlgColorRequested(int r, int g, int b, const QString &zoneHex) {
    QString err;
    const bool ok = m_rgbController.setAlgColor(r, g, b, zoneHex, &err);
    if (ok) {
        m_rgbPage->setActionFeedback(QStringLiteral("Applied color RGB(%1,%2,%3) to %4.").arg(r).arg(g).arg(b).arg(zoneHex), false);
        triggerRefresh();
    } else {
        m_rgbPage->setActionFeedback(err, true);
    }
}

void MainWindow::onAlgBrightnessRequested(int level) {
    QString err;
    const bool ok = m_rgbController.setAlgBrightness(level, &err);
    if (ok) {
        m_rgbPage->setActionFeedback(QStringLiteral("Set keyboard brightness level to %1/4.").arg(level), false);
        triggerRefresh();
    } else {
        m_rgbPage->setActionFeedback(err, true);
    }
}

void MainWindow::onAlgEffectRequested(const QString &effectName, int speedPercent, const QString &zoneHex) {
    QString err;
    const bool ok = m_rgbController.setAlgEffect(effectName, speedPercent, zoneHex, &err);
    if (ok) {
        const QString msg = effectName == QStringLiteral("none")
            ? QStringLiteral("Restored static keyboard lighting.")
            : QStringLiteral("Active keyboard effect: %1 (speed %2%).").arg(effectName).arg(speedPercent);
        m_rgbPage->setActionFeedback(msg, false);
        triggerRefresh();
    } else {
        m_rgbPage->setActionFeedback(err, true);
    }
}

void MainWindow::onAlgEffectSpeedChanged(int speedPercent) {
    m_rgbController.setEffectSpeed(speedPercent);
}

void MainWindow::onAlgPowerRequested(bool on) {
    QString err;
    const bool ok = m_rgbController.setAlgPower(on, &err);
    if (ok) {
        m_rgbPage->setActionFeedback(on ? QStringLiteral("Turned keyboard backlight ON.") : QStringLiteral("Turned keyboard backlight OFF."), false);
        triggerRefresh();
    } else {
        m_rgbPage->setActionFeedback(err, true);
    }
}

void MainWindow::onAlgResetRequested() {
    QString err;
    const bool ok = m_rgbController.resetAlg(&err);
    if (ok) {
        m_rgbPage->setActionFeedback(QStringLiteral("Reset keyboard lighting to driver defaults."), false);
        triggerRefresh();
    } else {
        m_rgbPage->setActionFeedback(err, true);
    }
}

void MainWindow::onSysfsBrightnessRequested(int value) {
    QString err;
    bool ok = false;
    {
        QMutexLocker locker(&m_backendMutex);
        ok = m_rgbController.setSysfsBrightness(value, &err);
    }
    if (ok) {
        m_rgbPage->setActionFeedback(QStringLiteral("Updated sysfs keyboard backlight brightness to %1.").arg(value), false);
        triggerRefresh();
    } else {
        m_rgbPage->setActionFeedback(err, true);
    }
}

void MainWindow::onSettingsSaved(const AppSettings &settings) {
    m_settings = AppConfig::clamped(settings);
    QString err;
    if (!AppConfig::save(m_settings, &err)) {
        AppLogger::instance().error(QStringLiteral("MainWindow"), err);
    }
    m_pollTimer.setInterval(m_settings.pollIntervalMs);
    m_coolingManager.setCapacity(m_settings.historyCapacity);
    if (m_trayIcon) {
        m_trayIcon->setVisible(m_settings.showTrayIcon);
    }
    triggerRefresh();
}

void MainWindow::onExportDiagnostics() {
    const QString dest = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Export Hardware Diagnostics JSON"),
        QDir::homePath() + QStringLiteral("/acer-control-center-diagnostics.json"),
        QStringLiteral("JSON Files (*.json)"));
    if (dest.isEmpty()) {
        return;
    }

    QJsonObject root;
    root.insert(QStringLiteral("exportedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    root.insert(QStringLiteral("capabilities"), m_caps.toJson());
    QSaveFile f(dest);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        if (f.commit()) {
            AppLogger::instance().info(QStringLiteral("Diagnostics"), QStringLiteral("Exported diagnostics to ") + dest);
            QMessageBox::information(this, QStringLiteral("Diagnostics Exported"), QStringLiteral("Saved diagnostics report to:\n") + dest);
            return;
        }
    }
    QMessageBox::warning(this, QStringLiteral("Export Failed"), QStringLiteral("Could not write diagnostics file: ") + dest);
}

void MainWindow::onCopyHardwareReport() {
    if (auto *cb = QApplication::clipboard()) {
        cb->setText(m_caps.toMarkdownReport());
        QMessageBox::information(this, QStringLiteral("Hardware Report Copied"),
            QStringLiteral("A sanitized hardware compatibility report (without serial numbers, UUIDs, or personal paths) has been copied to your clipboard."));
    }
}

double MainWindow::peakTempFromSnapshot(const SystemSnapshot &snap) const {
    double peak = snap.cpu.tempAvailable ? snap.cpu.packageTempC : 0.0;
    if (snap.gpu.nvidiaAvailable && snap.gpu.tempAvailable) {
        peak = std::max(peak, snap.gpu.tempC);
    }
    return peak;
}

void MainWindow::onFanAutoRequested() {
    QString err;
    m_caps = HardwareCapabilities::probe(m_paths);
    if (!m_caps.manualFanControlAllowed) {
        m_manualFanOverrideActive = false;
        m_manualFanModeName = QStringLiteral("auto");
        m_coolingPage->setFanActionFeedback(QStringLiteral("EC already running Firmware Auto (read-only lock)."), false);
        return;
    }

    const bool ok = FanController::restoreAutoControl(m_paths, m_caps, &err);
    m_manualFanOverrideActive = false;
    m_manualFanModeName = QStringLiteral("auto");
    m_overviewPage->setFanOverrideState(false, QStringLiteral("auto"));
    m_coolingPage->setFanOverrideState(false, QStringLiteral("auto"), m_manualFanCpuPercent);
    if (ok) {
        AppLogger::instance().info(QStringLiteral("FanControl"), QStringLiteral("Restored EC Firmware Auto fan mode (0x69)."));
        m_coolingPage->setFanActionFeedback(QStringLiteral("Restored EC Firmware Auto fan control (0x69)."), false);
        triggerRefresh();
    } else {
        AppLogger::instance().error(QStringLiteral("FanControl"), err);
        m_coolingPage->setFanActionFeedback(err, true);
    }
}

void MainWindow::onFanManualDutyRequested(int cpuPercent, int gpuPercent, const QString &modeName) {
    m_caps = HardwareCapabilities::probe(m_paths);
    QString err;
    double peakTempC = 0.0;
    {
        QMutexLocker locker(&m_backendMutex);
        const CpuMetrics cpu = m_sysMonitor.readCpu();
        peakTempC = cpu.tempAvailable ? cpu.packageTempC : 0.0;
        const GpuMetrics gpu = m_gpuManager.poll(m_settings.avoidWakingSuspendedGpu, m_settings.gpuSwitchMode);
        if (gpu.nvidiaAvailable && gpu.tempAvailable) {
            peakTempC = std::max(peakTempC, gpu.tempC);
        }
    }

    if (!FanController::applyManualDutyPercent(m_paths, m_caps, cpuPercent, gpuPercent, peakTempC, &err)) {
        m_manualFanOverrideActive = false;
        m_manualFanModeName = QStringLiteral("auto");
        m_overviewPage->setFanOverrideState(false, QStringLiteral("auto"));
        m_coolingPage->setFanOverrideState(false, QStringLiteral("auto"), cpuPercent);
        AppLogger::instance().warn(QStringLiteral("FanControl"), err);
        m_coolingPage->setFanActionFeedback(err, true);
        return;
    }

    m_manualFanOverrideActive = true;
    m_manualFanCpuPercent = cpuPercent;
    m_manualFanGpuPercent = gpuPercent;
    m_manualFanModeName = modeName;
    m_overviewPage->setFanOverrideState(true, modeName);
    m_coolingPage->setFanOverrideState(true, modeName, cpuPercent);

    const QString msg = QStringLiteral("Applied watchdog-guarded %1 fan duty (CPU %2% / GPU %3%).")
                            .arg(modeName).arg(cpuPercent).arg(gpuPercent);
    AppLogger::instance().info(QStringLiteral("FanControl"), msg);
    m_coolingPage->setFanActionFeedback(msg, false);
    triggerRefresh();
}

void MainWindow::onFlexiChargerRequested(bool enabled, int startPercent, int stopPercent) {
    QString err;
    bool ok = false;
    {
        QMutexLocker locker(&m_backendMutex);
        ok = BatteryController::applyFlexiCharger(m_paths, enabled, startPercent, stopPercent, &err);
    }
    m_caps = HardwareCapabilities::probe(m_paths);
    if (ok) {
        const QString msg = enabled
            ? QStringLiteral("FlexiCharger enabled: start charging below %1%, stop at %2%.").arg(startPercent).arg(stopPercent)
            : QStringLiteral("FlexiCharger disabled (battery charges to 100%).");
        AppLogger::instance().info(QStringLiteral("FlexiCharger"), msg);
        m_batteryPage->setFlexiFeedback(msg, false);
        triggerRefresh();
    } else {
        AppLogger::instance().warn(QStringLiteral("FlexiCharger"), err);
        m_batteryPage->setFlexiFeedback(err, true);
    }
}

} // namespace acc
