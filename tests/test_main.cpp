#include <QtTest>

#include "battery/BatteryController.h"
#include "cooling/CoolingManager.h"
#include "cooling/FanController.h"
#include "core/AppConfig.h"
#include "core/AppLogger.h"
#include "core/HardwareCapabilities.h"
#include "gpu/GpuManager.h"
#include "monitoring/SystemMonitor.h"
#include "power/PowerProfileManager.h"
#include "rgb/RgbController.h"
#include "ui/MainWindow.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <unistd.h>

using namespace acc;

namespace {

void writeFile(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
    QCOMPARE(f.write(data), data.size());
    f.close();
}

} // namespace

class AcerControlCenterTests : public QObject {
    Q_OBJECT

private slots:
    void testConfigRoundTripAndClamping() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        qputenv("XDG_CONFIG_HOME", tmp.path().toUtf8());

        AppSettings s;
        s.pollIntervalMs = 100; // below min 500
        s.historyCapacity = 9999; // above max 600
        s.temperatureUnit = QStringLiteral("Invalid");
        s.gpuSwitchMode = QStringLiteral("bogus");
        s.avoidWakingSuspendedGpu = false;
        s.showTrayIcon = false;
        s.startMinimized = true;

        QString err;
        QVERIFY2(AppConfig::save(s, &err), qPrintable(err));
        AppSettings loaded = AppConfig::load();
        QCOMPARE(loaded.pollIntervalMs, 500);
        QCOMPARE(loaded.historyCapacity, 600);
        QCOMPARE(loaded.temperatureUnit, QStringLiteral("C"));
        QCOMPARE(loaded.gpuSwitchMode, QStringLiteral("dynamic"));
        QCOMPARE(loaded.avoidWakingSuspendedGpu, false);
        QCOMPARE(loaded.showTrayIcon, false);
        QCOMPARE(loaded.startMinimized, true);

        loaded.gpuSwitchMode = QStringLiteral("integrated");
        QVERIFY2(AppConfig::save(loaded, &err), qPrintable(err));
        QCOMPARE(AppConfig::load().gpuSwitchMode, QStringLiteral("integrated"));
    }

    void testProcStatAndMeminfoParsers() {
        quint64 tot1 = 0, idle1 = 0, tot2 = 0, idle2 = 0;
        QVERIFY(SystemMonitor::parseProcStatCpuLine(QStringLiteral("cpu  1000 0 200 8800 0 0 0 0 0 0"), tot1, idle1));
        QCOMPARE(tot1, quint64(10000));
        QCOMPARE(idle1, quint64(8800));

        QVERIFY(SystemMonitor::parseProcStatCpuLine(QStringLiteral("cpu  1200 0 300 9500 0 0 0 0 0 0"), tot2, idle2));
        QCOMPARE(tot2, quint64(11000));
        QCOMPARE(idle2, quint64(9500));

        QVERIFY(!SystemMonitor::parseProcStatCpuLine(QStringLiteral("cpu0 10 20 30"), tot1, idle1));

        const QString meminfo = QStringLiteral(
            "MemTotal:       16384000 kB\n"
            "MemFree:         2000000 kB\n"
            "MemAvailable:    8192000 kB\n"
            "SwapTotal:       4194304 kB\n"
            "SwapFree:        4194304 kB\n");
        const MemoryMetrics m = SystemMonitor::parseProcMeminfo(meminfo);
        QVERIFY(m.available);
        QVERIFY(qAbs(m.usedPercent - 50.0) < 0.1);
        QVERIFY(m.totalGiB > 15.0 && m.totalGiB < 16.0);
    }

    void testNvidiaAndSwitcherooParsers() {
        const QString csv = QStringLiteral(
            "NVIDIA GeForce RTX 3050 6GB Laptop GPU, 620.73.04, 53.72, 12, 4, 512, 6144, 1492, 2100, 7001, 14.81, 15.10, 60.00, 75.00, P0, [N/A]");
        GpuMetrics g;
        QVERIFY(GpuManager::parseNvidiaSmiCsv(csv, g));
        QVERIFY(g.nvidiaAvailable);
        QCOMPARE(g.driverVersion, QStringLiteral("620.73.04"));
        QVERIFY(qAbs(g.tempC - 53.72) < 0.01);
        QCOMPARE(g.utilizationGpuPercent, 12);
        QCOMPARE(g.memoryUsedMiB, 512);
        QCOMPARE(g.memoryTotalMiB, 6144);
        QVERIFY(g.powerAvailable);
        QVERIFY(qAbs(g.powerAvgWatts - 14.81) < 0.01);
        QVERIFY(!g.fanSpeedAvailable);
        QCOMPARE(g.pstate, QStringLiteral("P0"));

        const QString procsCsv = QStringLiteral("1234, /usr/bin/blender, 450\n");
        const auto procs = GpuManager::parseNvidiaComputeAppsCsv(procsCsv);
        QCOMPARE(procs.size(), 1);
        QCOMPARE(procs.first().pid, 1234);
        QCOMPARE(procs.first().usedMemoryMiB, 450);

        const QString pmon = QStringLiteral(
            "# gpu        pid  type    sm   mem   enc   dec   jpg   ofa   command\n"
            "    0       4321     G     5     2     -     -     -     -   vkcube\n");
        const auto pmonProcs = GpuManager::parseNvidiaPmonOutput(pmon);
        QCOMPARE(pmonProcs.size(), 1);
        QCOMPARE(pmonProcs.first().pid, 4321);
        QCOMPARE(pmonProcs.first().name, QStringLiteral("vkcube"));

        const QString swOut = QStringLiteral(
            "Device: 0\n"
            "  Name:        Intel Corporation Alder Lake-P GT1 [UHD Graphics]\n"
            "  Default:     yes\n"
            "  Discrete:    no\n"
            "  Environment: DRI_PRIME=pci-0000_00_02_0\n\n"
            "Device: 1\n"
            "  Name:        NVIDIA GeForce RTX 3050\n"
            "  Default:     no\n"
            "  Discrete:    yes\n"
            "  Environment: __NV_PRIME_RENDER_OFFLOAD=1\n");
        const auto devs = GpuManager::parseSwitcherooOutput(swOut);
        QCOMPARE(devs.size(), 2);
        QCOMPARE(devs[1].isDiscrete, true);
        QCOMPARE(GpuManager::sanitizeDesktopExec(QStringLiteral("/usr/bin/vkcube %U")), QStringLiteral("/usr/bin/vkcube"));
    }

    void testPowerProfileParserAndMapping() {
        const QString out = QStringLiteral(
            "  performance:\n"
            "    CpuDriver: intel_pstate\n"
            "* balanced:\n"
            "    CpuDriver: intel_pstate\n"
            "  power-saver:\n"
            "    CpuDriver: intel_pstate\n");
        const PowerProfileState st = PowerProfileManager::parsePowerProfilesCtlList(out);
        QVERIFY(st.available);
        QCOMPARE(st.activeProfile, QStringLiteral("balanced"));
        QCOMPARE(st.availableProfiles.size(), 3);
        QCOMPARE(PowerProfileManager::uiLabelForProfile(QStringLiteral("power-saver")), QStringLiteral("Quiet"));
        QCOMPARE(PowerProfileManager::profileForUiLabel(QStringLiteral("Performance")), QStringLiteral("performance"));
        QVERIFY(PowerProfileManager::isValidProfile(QStringLiteral("balanced")));
        QVERIFY(!PowerProfileManager::isValidProfile(QStringLiteral("extreme-fake")));
    }

    void testCoolingSafetyInvariant() {
        QVERIFY(!CoolingManager::isManualFanControlAllowed());
        QCOMPARE(CoolingManager::thermalStatusLabel(45.0), QStringLiteral("Cool"));
        QCOMPARE(CoolingManager::thermalStatusLabel(65.0), QStringLiteral("Nominal"));
        QCOMPARE(CoolingManager::thermalStatusLabel(78.0), QStringLiteral("Warm"));
        QCOMPARE(CoolingManager::thermalStatusLabel(89.0), QStringLiteral("High"));
        QCOMPARE(CoolingManager::thermalStatusLabel(97.0), QStringLiteral("Critical"));

        CoolingManager cm(30);
        for (int i = 0; i < 40; ++i) {
            cm.appendSample(TempHistoryPoint{i * 1000, 50.0 + i, true, 45.0, true, 40.0, true});
        }
        QCOMPARE(cm.history().size(), 30);
    }

    void testFanProtocolParsingAndSafety() {
        // 1. 0x70 GetFan12RPM packing & Clevo tach conversion vs DirectRaw
        quint16 f1Raw = 0, f2Raw = 0;
        const quint32 cmd70Packed = (quint32(829U) << 16) | quint32(880U);
        FanController::decodeCmd70(cmd70Packed, f1Raw, f2Raw);
        QCOMPARE(f1Raw, quint16(880));
        QCOMPARE(f2Raw, quint16(829));
        QCOMPARE(FanController::decodeClevoRpm(f1Raw, RpmScaleMode::ClevoTach2156220), 2450);
        QCOMPARE(FanController::decodeClevoRpm(f2Raw, RpmScaleMode::ClevoTach2156220), 2600);
        QCOMPARE(FanController::decodeClevoRpm(0, RpmScaleMode::ClevoTach2156220), 0);
        QCOMPARE(FanController::decodeClevoRpm(0xFFFF, RpmScaleMode::ClevoTach2156220), 0);
        QCOMPARE(FanController::decodeClevoRpm(100, RpmScaleMode::ClevoTach2156220), 0);
        QCOMPARE(FanController::decodeClevoRpm(3200, RpmScaleMode::DirectRaw), 3200);
        QCOMPARE(FanController::decodeClevoRpm(15000, RpmScaleMode::DirectRaw), 0);

        // 2. 0x63 / 0x64 FanInfo unpacking: (duty<<16) | (remoteTemp<<8) | localTemp
        const quint32 rawInfo = (0x80U << 16) | (55U << 8) | 44U;
        const FanInfoTuple info = FanController::decodeFanInfoCmd(rawInfo);
        QVERIFY(info.valid);
        QCOMPARE(info.localTempC, 44);
        QCOMPARE(info.remoteTempC, 55);
        QCOMPARE(info.dutyRaw, 128);
        QCOMPARE(info.dutyPercent, 50);
        QVERIFY(!FanController::decodeFanInfoCmd(0xFFFFFFFFU).valid);

        // 3. 0x68 SetFanDuty packing & duty conversions
        QCOMPARE(FanController::packSetFanDutyArgs(0x66, 0x80, 0, 0), quint32(0x00008066U));
        QCOMPARE(FanController::percentToRawDuty(50), 128);
        QCOMPARE(FanController::percentToRawDuty(100), 255);
        QCOMPARE(FanController::rawDutyToPercent(128), 50);

        // 4. Thermal safety bounds (<25% stall guard, >=85C 80% floor, >=90C emergency auto restore)
        int safePct = 0;
        bool restoreAuto = false;
        QString reason;
        QVERIFY(!FanController::evaluateThermalSafety(0, 50.0, safePct, restoreAuto, &reason));
        QVERIFY(!FanController::evaluateThermalSafety(20, 50.0, safePct, restoreAuto, &reason));
        QVERIFY(!restoreAuto);

        QVERIFY(FanController::evaluateThermalSafety(40, 86.0, safePct, restoreAuto, &reason));
        QCOMPARE(safePct, 80);
        QVERIFY(!restoreAuto);

        QVERIFY(!FanController::evaluateThermalSafety(90, 91.0, safePct, restoreAuto, &reason));
        QVERIFY(restoreAuto);

        // 5. Mock read-only alg_fan hwmon backend + write-lock verification
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();

        SystemPaths paths;
        paths.sysRoot = root + QStringLiteral("/sys");
        paths.procRoot = root + QStringLiteral("/proc");
        paths.devRoot = root + QStringLiteral("/dev");

        QDir().mkpath(paths.sysRoot + QStringLiteral("/module/alg_fan"));
        const QString hmBase = paths.hwmonPath() + QStringLiteral("/hwmon5");
        writeFile(hmBase + QStringLiteral("/name"), "alg_fan\n");
        writeFile(hmBase + QStringLiteral("/fan1_input"), "2450\n");
        writeFile(hmBase + QStringLiteral("/fan2_input"), "2600\n");
        writeFile(hmBase + QStringLiteral("/pwm1"), "115\n");
        writeFile(hmBase + QStringLiteral("/pwm2"), "120\n");
        writeFile(hmBase + QStringLiteral("/pwm1_enable"), "2\n");
        writeFile(hmBase + QStringLiteral("/raw_debug"),
                  "cmd70=0x033d0370 raw1=880 raw2=829 mode=0\n");

        const QString pwm1Path = hmBase + QStringLiteral("/pwm1");
        const QString pwm2Path = hmBase + QStringLiteral("/pwm2");
        QFile::setPermissions(pwm1Path, QFileDevice::ReadOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        QFile::setPermissions(pwm2Path, QFileDevice::ReadOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);

        const HardwareCapabilities caps = HardwareCapabilities::probe(paths);
        QVERIFY(caps.algFanModuleLoaded);
        QVERIFY(caps.fanRpmSensorPresent);
        QVERIFY(caps.fanPwmControlPresent);
        QVERIFY(!caps.manualFanControlAllowed);

        SystemMonitor mon(paths);
        const FanMetrics fan = mon.readFan();
        QVERIFY(fan.rpmAvailable);
        QVERIFY(fan.cpuFanAvailable);
        QVERIFY(fan.gpuFanAvailable);
        QCOMPARE(fan.fanCount, 2);
        QCOMPARE(fan.cpuFanRpm, 2450);
        QCOMPARE(fan.gpuFanRpm, 2600);
        QCOMPARE(fan.rpm, 2600);
        QCOMPARE(fan.cpuDutyPercent, 45);
        QCOMPARE(fan.gpuDutyPercent, 47);
        QCOMPARE(fan.backendName, QStringLiteral("alg-fan WMI (ABBC0F6D)"));
        QVERIFY(!fan.manualControlSupported);

        QString err;
        QVERIFY(!FanController::applyManualDutyPercent(paths, caps, 60, 60, 60.0, &err));
        QVERIFY(!FanController::restoreAutoControl(paths, caps, &err));

        CoolingManager cm(10);
        cm.appendSample(TempHistoryPoint{1000, 58.0, true, 52.0, true, 41.0, true,
                                         fan.cpuFanRpm, fan.cpuFanAvailable, fan.gpuFanRpm, fan.gpuFanAvailable});
        QCOMPARE(cm.history().last().cpuFanRpm, 2450);
        QCOMPARE(cm.history().last().gpuFanRpm, 2600);

        // 6. Explicitly unlocked writable mock alg_fan path -> thermal clamps & emergency Auto restore
        QFile::setPermissions(pwm1Path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QFile::setPermissions(pwm2Path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        const HardwareCapabilities unlockedCaps = HardwareCapabilities::probe(paths);
        QVERIFY(unlockedCaps.manualFanControlAllowed);

        auto readFileTrimmed = [](const QString &p) -> QString {
            QFile f(p);
            return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        };

        // Stall duty <25% still rejected even when unlocked
        QVERIFY(!FanController::applyManualDutyPercent(paths, unlockedCaps, 15, 50, 50.0, &err));

        // Nominal manual write (60% -> raw 153)
        QVERIFY(FanController::applyManualDutyPercent(paths, unlockedCaps, 60, 70, 55.0, &err));
        QCOMPARE(readFileTrimmed(pwm1Path), QStringLiteral("153"));
        QCOMPARE(readFileTrimmed(pwm2Path), QStringLiteral("179"));

        // >=85C forces >=80% floor (40% requested -> boosted to 80% = raw 204)
        QVERIFY(FanController::applyManualDutyPercent(paths, unlockedCaps, 40, 40, 86.0, &err));
        QCOMPARE(readFileTrimmed(pwm1Path), QStringLiteral("204"));
        QCOMPARE(readFileTrimmed(pwm2Path), QStringLiteral("204"));

        // >=90C emergency auto restore writes pwm1_enable = 2 and refuses manual lock
        QVERIFY(!FanController::applyManualDutyPercent(paths, unlockedCaps, 90, 90, 91.0, &err));
        QCOMPARE(readFileTrimmed(hmBase + QStringLiteral("/pwm1_enable")), QStringLiteral("2"));

        // Restore Auto explicitly
        writeFile(hmBase + QStringLiteral("/pwm1_enable"), "1\n");
        QVERIFY(FanController::restoreAutoControl(paths, unlockedCaps, &err));
        QCOMPARE(readFileTrimmed(hmBase + QStringLiteral("/pwm1_enable")), QStringLiteral("2"));
    }

    void testBatteryFlexiChargerProtocol() {
        bool en = false;
        int startPct = 0, stopPct = 0;
        BatteryController::decodeCmd77((quint32(80U) << 16) | (quint32(40U) << 8) | 1U, en, startPct, stopPct);
        QVERIFY(en);
        QCOMPARE(startPct, 40);
        QCOMPARE(stopPct, 80);

        QCOMPARE(BatteryController::packSetThresholdsArg(40, 80), quint32(0x06005028U));
        QCOMPARE(BatteryController::packSetEnableArg(true), quint32(0x05000001U));
        QCOMPARE(BatteryController::packSetEnableArg(false), quint32(0x05000000U));

        QString err;
        QVERIFY(BatteryController::validateThresholds(40, 80, &err));
        QVERIFY(!BatteryController::validateThresholds(80, 80, &err));
        QVERIFY(!BatteryController::validateThresholds(85, 80, &err));
        QVERIFY(!BatteryController::validateThresholds(5, 80, &err));
        QVERIFY(!BatteryController::validateThresholds(40, 105, &err));

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        SystemPaths paths;
        paths.sysRoot = root + QStringLiteral("/sys");
        paths.procRoot = root + QStringLiteral("/proc");
        paths.devRoot = root + QStringLiteral("/dev");

        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/status"), "Charging\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/capacity"), "62\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/AC/online"), "1\n");

        const QString hmBase = paths.hwmonPath() + QStringLiteral("/hwmon4");
        const QString cfgPath = hmBase + QStringLiteral("/flexicharger_config");
        writeFile(hmBase + QStringLiteral("/name"), "alg_fan\n");
        writeFile(hmBase + QStringLiteral("/flexicharger_state"),
                  "supported=1;enabled=1;start=40;stop=80;raw=0x502801;writable=1\n");
        writeFile(cfgPath, "1 40 80\n");

        const HardwareCapabilities caps = HardwareCapabilities::probe(paths);
        QVERIFY(caps.batteryChargeLimitSupported);
        QVERIFY(caps.batteryFlexiWritable);

        SystemMonitor mon(paths);
        const BatteryMetrics bat = mon.readBattery();
        QVERIFY(bat.present);
        QVERIFY(bat.chargeLimitSupported);
        QVERIFY(bat.flexiSupported);
        QVERIFY(bat.flexiWritable);
        QVERIFY(bat.flexiEnabled);
        QCOMPARE(bat.chargeStartPercent, 40);
        QCOMPARE(bat.chargeStopPercent, 80);

        QVERIFY(BatteryController::applyFlexiCharger(paths, true, 40, 80, &err));
        QFile f(cfgPath);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        QCOMPARE(QString::fromUtf8(f.readAll()).trimmed(), QStringLiteral("1 40 80"));
        f.close();

        QVERIFY(!BatteryController::applyFlexiCharger(paths, true, 85, 80, &err));

        QFile::setPermissions(cfgPath, QFileDevice::ReadOwner);
        QVERIFY(!HardwareCapabilities::probe(paths).batteryFlexiWritable);
        QFile::setPermissions(cfgPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

    void testMockSysfsHardwareAndSafetyBoundaries() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();

        SystemPaths paths;
        paths.sysRoot = root + QStringLiteral("/sys");
        paths.procRoot = root + QStringLiteral("/proc");
        paths.devRoot = root + QStringLiteral("/dev");

        // DMI
        writeFile(paths.dmiPath() + QStringLiteral("/sys_vendor"), "Acer\n");
        writeFile(paths.dmiPath() + QStringLiteral("/product_name"), "Acer ALG AL15G-52\n");
        writeFile(paths.dmiPath() + QStringLiteral("/board_name"), "Aspire Lite AL15G-52\n");
        writeFile(paths.dmiPath() + QStringLiteral("/bios_version"), "1.07.01RAC7\n");
        writeFile(paths.dmiPath() + QStringLiteral("/ec_firmware_release"), "7.3\n");

        // ACPI CLV0001 + WMI
        QDir().mkpath(paths.acpiDevicesPath() + QStringLiteral("/CLV0001:00"));
        QDir().mkpath(paths.wmiDevicesPath() + QStringLiteral("/ABBC0F6D-8EA1-11D1-00A0-C90629100000-1"));

        // procfs
        writeFile(paths.procStatPath(), "cpu  1000 0 200 8800 0 0 0 0 0 0\n");
        writeFile(paths.procMeminfoPath(), "MemTotal: 16000000 kB\nMemAvailable: 8000000 kB\n");

        // hwmon coretemp & nvme (NO fan*_input / pwm*)
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon0/name"), "coretemp\n");
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon0/temp1_label"), "Package id 0\n");
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon0/temp1_input"), "58000\n");
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon0/temp1_crit"), "100000\n");
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon1/name"), "nvme\n");
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon1/temp1_label"), "Composite\n");
        writeFile(paths.hwmonPath() + QStringLiteral("/hwmon1/temp1_input"), "41000\n");

        // Battery & AC
        writeFile(paths.powerSupplyPath() + QStringLiteral("/AC/online"), "1\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/status"), "Not charging\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/capacity"), "96\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/voltage_now"), "16790000\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/current_now"), "0\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/charge_full"), "2823000\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/charge_full_design"), "3410000\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/cycle_count"), "12\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/manufacturer"), "Notebook\n");
        writeFile(paths.powerSupplyPath() + QStringLiteral("/BAT0/model_name"), "BAT\n");

        // CPUfreq
        writeFile(paths.cpuPath() + QStringLiteral("/cpu0/cpufreq/scaling_cur_freq"), "2400000\n");
        writeFile(paths.cpuPath() + QStringLiteral("/cpu0/cpufreq/scaling_governor"), "powersave\n");
        writeFile(paths.cpuPath() + QStringLiteral("/cpu0/cpufreq/energy_performance_preference"), "balance_performance\n");

        // Unreadable RAPL (0000 permission test)
        const QString raplPath = paths.powercapPath() + QStringLiteral("/intel-rapl:0/energy_uj");
        writeFile(raplPath, "123456\n");
        QFile::setPermissions(raplPath, QFileDevice::Permission(0));

        // Probe capabilities
        const HardwareCapabilities caps = HardwareCapabilities::probe(paths);
        QVERIFY(caps.isAcerAlg);
        QVERIFY(caps.isVerifiedAl15g52);
        QCOMPARE(caps.compatibilityTier, CompatibilityTier::Verified);
        QCOMPARE(caps.compatibilityTierLabel, QStringLiteral("Verified"));
        QVERIFY(caps.clvDchuPresent);
        QVERIFY(caps.clevoWmiPresent);
        QVERIFY(!caps.fanRpmSensorPresent);
        QVERIFY(!caps.manualFanControlAllowed);
        QVERIFY(!caps.batteryChargeLimitSupported);
        QVERIFY(!caps.algRgbDevicePresent);
        const QString mdReport = caps.toMarkdownReport();
        QVERIFY(mdReport.contains(QStringLiteral("Compatibility Tier:** Verified")));
        QVERIFY(mdReport.contains(QStringLiteral("AL15G-52")));

        // Monitor reads
        SystemMonitor mon(paths);
        const CpuMetrics cpu = mon.readCpu();
        QVERIFY(cpu.available);
        QVERIFY(cpu.tempAvailable);
        QCOMPARE(cpu.packageTempC, 58.0);
        QCOMPARE(cpu.avgFreqMHz, 2400.0);
        QCOMPARE(cpu.governor, QStringLiteral("powersave"));
        if (geteuid() != 0) {
            QVERIFY(!cpu.powerAvailable);
        }

        const BatteryMetrics bat = mon.readBattery();
        QVERIFY(bat.present);
        QCOMPARE(bat.capacityPercent, 96);
        QVERIFY(bat.acOnline);
        QVERIFY(bat.healthPercent > 82.0 && bat.healthPercent < 83.0);
        QVERIFY(!bat.chargeLimitSupported);

        const FanMetrics fan = mon.readFan();
        QVERIFY(!fan.rpmAvailable);
        QVERIFY(!fan.manualControlSupported);

        // Mock sysfs keyboard backlight RGB test
        writeFile(paths.ledsPath() + QStringLiteral("/clevo::kbd_backlight/brightness"), "2\n");
        writeFile(paths.ledsPath() + QStringLiteral("/clevo::kbd_backlight/max_brightness"), "5\n");
        RgbController rgb(paths);
        const RgbStatus r1 = rgb.status();
        QVERIFY(r1.available);
        QCOMPARE(r1.brightness, 2);
        QCOMPARE(r1.maxBrightness, 5);

        QString rgbErr;
        QVERIFY(rgb.setSysfsBrightness(4, &rgbErr));
        QCOMPARE(rgb.status().brightness, 4);
        QVERIFY(!rgb.setSysfsBrightness(99, &rgbErr)); // Out-of-range must be rejected!

        // Restore permissions on raplPath so QTemporaryDir cleans up cleanly
        QFile::setPermissions(raplPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

    void testMissingSensorsAndErrorRecovery() {
        QTemporaryDir emptyTmp;
        QVERIFY(emptyTmp.isValid());
        SystemPaths emptyPaths;
        emptyPaths.sysRoot = emptyTmp.path() + QStringLiteral("/sys");
        emptyPaths.procRoot = emptyTmp.path() + QStringLiteral("/proc");
        emptyPaths.devRoot = emptyTmp.path() + QStringLiteral("/dev");

        const HardwareCapabilities caps = HardwareCapabilities::probe(emptyPaths);
        QVERIFY(!caps.fanRpmSensorPresent);
        QVERIFY(!caps.manualFanControlAllowed);
        QVERIFY(!caps.batteryPresent);

        SystemMonitor mon(emptyPaths);
        QVERIFY(!mon.readCpu().available);
        QVERIFY(!mon.readMemory().available);
        QVERIFY(!mon.readBattery().present);
        QVERIFY(mon.readThermals().isEmpty());
        QVERIFY(!mon.readFan().rpmAvailable);

        RgbController rgb(emptyPaths);
        QVERIFY(!rgb.status().available);
        QString err;
        QVERIFY(!rgb.setSysfsBrightness(1, &err));

        GpuManager gpu(emptyPaths);
        QVERIFY(!gpu.launchWithPrime(QString(), &err));
        QVERIFY(!gpu.launchWithPrime(QStringLiteral("/nonexistent/binary/xyz123"), &err));
        QVERIFY(!gpu.launchWithSelectedGpu(QString(), QStringLiteral("dynamic"), &err));
        QVERIFY(!gpu.launchWithSelectedGpu(QStringLiteral("/nonexistent/binary/xyz123"), QStringLiteral("integrated"), &err));
    }

    void testAlgRgbMockProtocol() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();

        SystemPaths paths;
        paths.sysRoot = root + QStringLiteral("/sys");
        paths.procRoot = root + QStringLiteral("/proc");
        paths.devRoot = root + QStringLiteral("/dev");

        writeFile(paths.algRgbDevicePath(), "");
        writeFile(paths.sysRoot + QStringLiteral("/class/misc/alg_rgb/state"),
                  "version=1.0.0;power=on;color=#00b8ff;brightness=3;effect=wave;zone=0xf0\n");

        RgbController rgb(paths);
        const RgbStatus st = rgb.status();
        QVERIFY(st.available);
        QVERIFY(st.algRgbMode);
        QVERIFY(st.algRgbPresent);
        QVERIFY(st.algRgbWritable);
        QVERIFY(st.powerOn);
        QCOMPARE(st.colorHex, QStringLiteral("#00b8ff"));
        QCOMPARE(st.brightness, 3);
        QCOMPARE(st.effectName, QStringLiteral("wave"));
        QCOMPARE(st.zoneHex, QStringLiteral("0xf0"));
        QCOMPARE(st.driverVersion, QStringLiteral("1.0.0"));

        QString err;
        auto readDev = [&]() -> QString {
            QFile f(paths.algRgbDevicePath());
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };

        QVERIFY(rgb.setAlgColor(10, 200, 255, QStringLiteral("0xf0"), &err));
        QVERIFY(readDev().startsWith(QStringLiteral("color 10 200 255 0xf0")));

        QVERIFY(!rgb.setAlgColor(10, 20, 30, QStringLiteral("0xff"), &err)); // Invalid zone rejected
        QVERIFY(rgb.setAlgColor(300, -5, 42, QStringLiteral("0xf0"), &err)); // Clamps RGB to 0..255
        QVERIFY(readDev().startsWith(QStringLiteral("color 255 0 42 0xf0")));

        QVERIFY(rgb.setAlgBrightness(4, &err));
        QVERIFY(!rgb.setAlgBrightness(5, &err));
        QVERIFY(!rgb.setAlgBrightness(-1, &err));

        QVERIFY(rgb.setAlgEffect(QStringLiteral("cycle"), 80, QStringLiteral("0xf0"), &err));
        QVERIFY(rgb.isAnimating());
        QCOMPARE(rgb.activeEffectName(), QStringLiteral("cycle"));
        QCOMPARE(rgb.effectSpeedPercent(), 80);
        QVERIFY(readDev().startsWith(QStringLiteral("frame ")));

        QVERIFY(rgb.setAlgEffect(QStringLiteral("flash"), 60, QStringLiteral("0xf0"), &err));
        QVERIFY(rgb.isAnimating());
        QCOMPARE(rgb.activeEffectName(), QStringLiteral("flash"));
        QVERIFY(rgb.status().softwareAnimationActive);

        rgb.setEffectSpeed(25);
        QCOMPARE(rgb.effectSpeedPercent(), 25);

        QVERIFY(rgb.setAlgEffect(QStringLiteral("none"), 50, QStringLiteral("0xf0"), &err));
        QVERIFY(!rgb.isAnimating());
        QCOMPARE(rgb.activeEffectName(), QStringLiteral("none"));

        QVERIFY(!rgb.setAlgEffect(QStringLiteral("reactive"), &err)); // Unsupported hardware effect rejected
        QVERIFY(!rgb.setAlgEffect(QStringLiteral("rainbow_fake"), &err));

        // Pure math verification for Flash / Breath / Cycle / Speed curves
        int r = -1, g = -1, b = -1;
        RgbController::computeEffectFrame(QStringLiteral("flash"), 0, 184, 255, 0.05, 0, 0.0, r, g, b);
        QCOMPARE(r, 0); QCOMPARE(g, 184); QCOMPARE(b, 255);
        RgbController::computeEffectFrame(QStringLiteral("flash"), 0, 184, 255, 0.35, 1, 0.0, r, g, b);
        QCOMPARE(r, 0); QCOMPARE(g, 0); QCOMPARE(b, 0);

        RgbController::computeEffectFrame(QStringLiteral("breath"), 200, 100, 50, 0.0, 0, 0.0, r, g, b);
        QVERIFY(r > 80);
        RgbController::computeEffectFrame(QStringLiteral("breath"), 200, 100, 50, 2.25, 10, 0.0, r, g, b);
        QVERIFY(r < 50);

        QVERIFY(RgbController::speedMultiplierForPercent(1) < RgbController::speedMultiplierForPercent(50));
        QVERIFY(RgbController::speedMultiplierForPercent(100) > RgbController::speedMultiplierForPercent(50));

        QVERIFY(rgb.setAlgPower(false, &err));
        QVERIFY(!rgb.isAnimating());
        QVERIFY(rgb.setAlgPower(true, &err));
        QVERIFY(rgb.resetAlg(&err));
    }

    void testCompatibilityTiersAndGenericHardware() {
        // 1. Experimental Acer ALG model (e.g. AL15G-53 or unknown BIOS)
        QTemporaryDir expTmp;
        QVERIFY(expTmp.isValid());
        SystemPaths expPaths;
        expPaths.sysRoot = expTmp.path() + QStringLiteral("/sys");
        expPaths.procRoot = expTmp.path() + QStringLiteral("/proc");
        expPaths.devRoot = expTmp.path() + QStringLiteral("/dev");

        writeFile(expPaths.dmiPath() + QStringLiteral("/sys_vendor"), "Acer\n");
        writeFile(expPaths.dmiPath() + QStringLiteral("/product_name"), "Acer ALG AL15G-53\n");
        writeFile(expPaths.dmiPath() + QStringLiteral("/bios_version"), "1.02.00TEST\n");
        writeFile(expPaths.dmiPath() + QStringLiteral("/ec_firmware_release"), "8.0\n");
        writeFile(expPaths.procCpuinfoPath(), "processor\t: 0\nmodel name\t: Intel(R) Core(TM) i7-13620H\n");
        writeFile(expPaths.pciDevicesPath() + QStringLiteral("/0000:00:02.0/class"), "0x030000\n");
        writeFile(expPaths.pciDevicesPath() + QStringLiteral("/0000:00:02.0/vendor"), "0x8086\n");
        writeFile(expPaths.pciDevicesPath() + QStringLiteral("/0000:00:02.0/device"), "0xa7a0\n");
        writeFile(expPaths.powerSupplyPath() + QStringLiteral("/BAT1/status"), "Discharging\n");
        writeFile(expPaths.powerSupplyPath() + QStringLiteral("/BAT1/capacity"), "74\n");
        writeFile(expPaths.powerSupplyPath() + QStringLiteral("/ADP1/online"), "0\n");

        const HardwareCapabilities expCaps = HardwareCapabilities::probe(expPaths);
        QVERIFY(expCaps.isAcerAlg);
        QVERIFY(!expCaps.isVerifiedAl15g52);
        QCOMPARE(expCaps.compatibilityTier, CompatibilityTier::Experimental);
        QCOMPARE(expCaps.compatibilityTierLabel, QStringLiteral("Experimental"));
        QCOMPARE(expCaps.cpuModel, QStringLiteral("Intel(R) Core(TM) i7-13620H"));
        QVERIFY(!expCaps.dgpuPresent);
        QCOMPARE(expCaps.batterySysfsName, QStringLiteral("BAT1"));
        QVERIFY(!expCaps.manualFanControlAllowed);

        SystemMonitor expMon(expPaths);
        QCOMPARE(expMon.readCpu().modelName, QStringLiteral("Intel(R) Core(TM) i7-13620H"));
        const BatteryMetrics bat1 = expMon.readBattery();
        QVERIFY(bat1.present);
        QCOMPARE(bat1.capacityPercent, 74);
        QVERIFY(!bat1.acOnline);

        // 2. Unsupported non-Acer hardware must disable Acer-specific controls safely
        QTemporaryDir unsupTmp;
        QVERIFY(unsupTmp.isValid());
        SystemPaths unsupPaths;
        unsupPaths.sysRoot = unsupTmp.path() + QStringLiteral("/sys");
        unsupPaths.procRoot = unsupTmp.path() + QStringLiteral("/proc");
        unsupPaths.devRoot = unsupTmp.path() + QStringLiteral("/dev");
        writeFile(unsupPaths.dmiPath() + QStringLiteral("/sys_vendor"), "GenericVendor\n");
        writeFile(unsupPaths.dmiPath() + QStringLiteral("/product_name"), "Workstation X1\n");

        const HardwareCapabilities unsupCaps = HardwareCapabilities::probe(unsupPaths);
        QCOMPARE(unsupCaps.compatibilityTier, CompatibilityTier::Unsupported);
        QCOMPARE(unsupCaps.compatibilityTierLabel, QStringLiteral("Unsupported"));
        QVERIFY(!unsupCaps.isAcerAlg);
        QVERIFY(!unsupCaps.manualFanControlAllowed);
        QVERIFY(!unsupCaps.algRgbDevicePresent);
    }

    void testLiveHardwareAudit() {
        // Non-destructive read-only probe of host hardware when running on bare-metal Linux.
        // In container/chroot CI environments, DMI/battery sysfs may be absent.
        const HardwareCapabilities caps = HardwareCapabilities::probe();
        QVERIFY(!caps.fanSafetyExplanation.isEmpty());
        QVERIFY(!caps.compatibilityTierLabel.isEmpty());

        SystemMonitor mon;
        const MemoryMetrics mem = mon.readMemory();
        QVERIFY(mem.available);
        QVERIFY(mem.totalGiB > 0.5);

        if (caps.batteryPresent) {
            const BatteryMetrics bat = mon.readBattery();
            QVERIFY(bat.present);
        }

        if (caps.algFanModuleLoaded) {
            QVERIFY(caps.fanRpmSensorPresent);
            const FanMetrics fan = mon.readFan();
            QVERIFY(fan.rpmAvailable);
            QVERIFY(fan.cpuFanAvailable || fan.gpuFanAvailable);
            QVERIFY(fan.cpuFanRpm >= 0 && fan.gpuFanRpm >= 0); // Fans may legitimately idle at 0 RPM when cool
        }
    }

    void testUiStartupAndNavigation() {
        QTemporaryDir emptyTmp;
        QVERIFY(emptyTmp.isValid());
        qputenv("XDG_CONFIG_HOME", (emptyTmp.path() + QStringLiteral("/cfg")).toUtf8());
        qputenv("XDG_STATE_HOME", (emptyTmp.path() + QStringLiteral("/state")).toUtf8());

        SystemPaths mockPaths;
        mockPaths.sysRoot = emptyTmp.path() + QStringLiteral("/sys");
        mockPaths.procRoot = emptyTmp.path() + QStringLiteral("/proc");
        mockPaths.devRoot = emptyTmp.path() + QStringLiteral("/dev");
        writeFile(mockPaths.procStatPath(), "cpu  100 0 50 850 0 0 0 0 0 0\n");
        writeFile(mockPaths.procMeminfoPath(), "MemTotal: 16000000 kB\nMemAvailable: 9000000 kB\n");

        MainWindow win(mockPaths);
        QCOMPARE(win.pageCount(), 8);
        for (int i = 0; i < win.pageCount(); ++i) {
            win.selectPage(i);
            QCOMPARE(win.currentPageIndex(), i);
        }
        QTest::qWait(150);
    }

    void testQuietGpuSwitchLockAndTelemetry() {
        // Policy checks
        QVERIFY(!GpuManager::isGpuSwitchingAllowedForProfile(QStringLiteral("power-saver")));
        QVERIFY(GpuManager::isGpuSwitchingAllowedForProfile(QStringLiteral("balanced")));
        QVERIFY(GpuManager::isGpuSwitchingAllowedForProfile(QStringLiteral("performance")));

        QCOMPARE(GpuManager::effectiveSwitchModeForProfile(QStringLiteral("power-saver"), QStringLiteral("dynamic")),
                 QStringLiteral("integrated"));
        QCOMPARE(GpuManager::effectiveSwitchModeForProfile(QStringLiteral("power-saver"), QStringLiteral("discrete")),
                 QStringLiteral("integrated"));
        QCOMPARE(GpuManager::effectiveSwitchModeForProfile(QStringLiteral("balanced"), QStringLiteral("dynamic")),
                 QStringLiteral("dynamic"));
        QCOMPARE(GpuManager::effectiveSwitchModeForProfile(QStringLiteral("performance"), QStringLiteral("discrete")),
                 QStringLiteral("discrete"));

        // Poll in Quiet mode forces Integrated and disables nvidiaAvailable
        SystemPaths mockPaths;
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        mockPaths.sysRoot = tmp.path() + QStringLiteral("/sys");
        GpuManager gm(mockPaths);
        const GpuMetrics quietGpu = gm.poll(false, QStringLiteral("discrete"), QStringLiteral("power-saver"));
        QCOMPARE(quietGpu.activeSwitchMode, QStringLiteral("integrated"));
        QVERIFY(!quietGpu.nvidiaAvailable);
        QVERIFY(quietGpu.nvidiaStatusMessage.contains(QStringLiteral("Quiet")));

        // UI checks on OverviewPage & GpuPage
        OverviewPage ov;
        GpuPage gp;
        HardwareCapabilities caps;
        AppSettings settings;
        settings.gpuSwitchMode = QStringLiteral("dynamic");

        SystemSnapshot snap;
        snap.powerProfile.available = true;
        snap.powerProfile.activeProfile = QStringLiteral("power-saver");
        snap.gpu.nvidiaAvailable = true;
        snap.gpu.clockGraphicsMHz = 1200;
        snap.gpu.tempAvailable = true;
        snap.gpu.tempC = 55.0;
        ov.updateData(snap, {}, caps, settings);
        gp.updateData(snap, QStringLiteral("C"), QStringLiteral("dynamic"));

        const auto ovRadios = ov.findChildren<QRadioButton *>();
        int disabledGpuRadios = 0;
        for (auto *r : ovRadios) {
            if (r->text().contains(QStringLiteral("Integrated GPU"))
                || r->text().contains(QStringLiteral("Dynamic"))
                || r->text().contains(QStringLiteral("Discrete GPU"))) {
                QVERIFY(!r->isEnabled());
                if (r->text().contains(QStringLiteral("Integrated GPU"))) QVERIFY(r->isChecked());
                ++disabledGpuRadios;
            }
        }
        QCOMPARE(disabledGpuRadios, 3);

        bool sawDisabledHeroText = false;
        for (auto *lbl : ov.findChildren<QLabel *>()) {
            if (lbl->text() == QStringLiteral("Disabled")) sawDisabledHeroText = true;
        }
        QVERIFY(sawDisabledHeroText);

        // Switching to Entertainment or Performance unlocks GPU switch and renders clock/temp
        snap.powerProfile.activeProfile = QStringLiteral("balanced");
        ov.updateData(snap, {}, caps, settings);
        gp.updateData(snap, QStringLiteral("C"), QStringLiteral("dynamic"));
        bool sawClock1200 = false;
        bool sawTemp55 = false;
        for (auto *lbl : ov.findChildren<QLabel *>()) {
            if (lbl->text() == QStringLiteral("1200")) sawClock1200 = true;
            if (lbl->text() == QStringLiteral("55")) sawTemp55 = true;
        }
        QVERIFY(sawClock1200);
        QVERIFY(sawTemp55);
        for (auto *r : ovRadios) {
            if (r->text().contains(QStringLiteral("Dynamic"))) {
                QVERIFY(r->isEnabled());
                QVERIFY(r->isChecked());
            }
        }
    }
};

QTEST_MAIN(AcerControlCenterTests)
#include "test_main.moc"
