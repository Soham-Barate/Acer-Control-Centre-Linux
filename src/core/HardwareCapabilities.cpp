#include "HardwareCapabilities.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QStandardPaths>
#include <QSysInfo>

namespace acc {

namespace {

QString readTrimmed(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

QString parseCpuModel(const QString &procCpuinfoPath) {
    QFile f(procCpuinfoPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    const QString text = QString::fromUtf8(f.readAll());
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("model name"))) {
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon > 0) {
                return line.mid(colon + 1).trimmed();
            }
        }
    }
    return {};
}

QString findBatteryDir(const SystemPaths &paths, QString &nameOut) {
    const QDir psDir(paths.powerSupplyPath());
    const QStringList entries = psDir.entryList(QStringList{QStringLiteral("BAT*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    if (!entries.isEmpty()) {
        nameOut = entries.first();
        return psDir.filePath(nameOut);
    }
    nameOut.clear();
    return {};
}

} // namespace

bool HardwareCapabilities::isEffectivelyWritable(const QString &path) {
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isWritable()) {
        return false;
    }
    return (fi.permissions()
            & (QFileDevice::WriteOwner | QFileDevice::WriteGroup | QFileDevice::WriteOther))
           != 0;
}

HardwareCapabilities HardwareCapabilities::probe(const SystemPaths &paths) {
    HardwareCapabilities caps;
    caps.sysVendor = readTrimmed(paths.dmiPath() + QStringLiteral("/sys_vendor"));
    caps.productName = readTrimmed(paths.dmiPath() + QStringLiteral("/product_name"));
    caps.productFamily = readTrimmed(paths.dmiPath() + QStringLiteral("/product_family"));
    caps.boardName = readTrimmed(paths.dmiPath() + QStringLiteral("/board_name"));
    caps.biosVendor = readTrimmed(paths.dmiPath() + QStringLiteral("/bios_vendor"));
    caps.biosVersion = readTrimmed(paths.dmiPath() + QStringLiteral("/bios_version"));
    caps.ecFirmwareRelease = readTrimmed(paths.dmiPath() + QStringLiteral("/ec_firmware_release"));
    caps.kernelRelease = QSysInfo::kernelVersion();
    caps.qtVersion = QString::fromLatin1(qVersion());

    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    const QString sessionType = qEnvironmentVariable("XDG_SESSION_TYPE");
    if (!desktop.isEmpty() || !sessionType.isEmpty()) {
        caps.desktopSession = QStringLiteral("%1 (%2)")
            .arg(desktop.isEmpty() ? QStringLiteral("Unknown") : desktop,
                 sessionType.isEmpty() ? QStringLiteral("unknown") : sessionType);
    }

    caps.cpuModel = parseCpuModel(paths.procCpuinfoPath());

    // Detect display PCI GPUs generically
    const QDir pciDir(paths.pciDevicesPath());
    const QStringList pciDevs = pciDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &slot : pciDevs) {
        const QString base = pciDir.filePath(slot);
        const QString cls = readTrimmed(base + QStringLiteral("/class"));
        if (!cls.startsWith(QStringLiteral("0x03"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString vendor = readTrimmed(base + QStringLiteral("/vendor")).toLower();
        const QString device = readTrimmed(base + QStringLiteral("/device")).toLower();
        if (vendor == QStringLiteral("0x10de")) {
            caps.dgpuPresent = true;
            caps.dgpuPci = slot;
            caps.dgpuVendorId = vendor;
            caps.dgpuLabel = QStringLiteral("NVIDIA GPU (%1:%2)").arg(vendor, device);
        } else if (vendor == QStringLiteral("0x8086") || vendor == QStringLiteral("0x1002")) {
            if (caps.igpuPci.isEmpty()) {
                caps.igpuPci = slot;
                caps.igpuVendorId = vendor;
                caps.igpuLabel = (vendor == QStringLiteral("0x8086"))
                    ? QStringLiteral("Intel Integrated Graphics (%1:%2)").arg(vendor, device)
                    : QStringLiteral("AMD Integrated Graphics (%1:%2)").arg(vendor, device);
            }
        }
    }

    const bool isAcerVendor = caps.sysVendor.contains(QStringLiteral("Acer"), Qt::CaseInsensitive);
    const bool matchesAl15g52 = caps.productName.contains(QStringLiteral("AL15G-52"), Qt::CaseInsensitive)
                                || caps.boardName.contains(QStringLiteral("AL15G-52"), Qt::CaseInsensitive);
    const bool matchesAlgFamily = matchesAl15g52
                                  || caps.productName.contains(QStringLiteral("Acer ALG"), Qt::CaseInsensitive)
                                  || caps.productFamily.contains(QStringLiteral("Acer ALG"), Qt::CaseInsensitive)
                                  || caps.productName.contains(QStringLiteral("AL15G"), Qt::CaseInsensitive)
                                  || caps.productName.contains(QStringLiteral("AL16G"), Qt::CaseInsensitive)
                                  || caps.boardName.contains(QStringLiteral("AL15G"), Qt::CaseInsensitive);

    caps.isAcerAlg = matchesAlgFamily;
    const bool verifiedBios = caps.biosVersion.contains(QStringLiteral("RAC7"), Qt::CaseInsensitive);
    const bool verifiedEc = caps.ecFirmwareRelease.isEmpty() || caps.ecFirmwareRelease == QStringLiteral("7.3");
    caps.isVerifiedAl15g52 = isAcerVendor && matchesAl15g52 && verifiedBios && verifiedEc;

    const QString platformProfilePath = paths.acpiPath() + QStringLiteral("/platform_profile");
    const QString platformChoicesPath = paths.acpiPath() + QStringLiteral("/platform_profile_choices");
    if (QFileInfo::exists(platformProfilePath)) {
        caps.acpiPlatformProfileSupported = true;
        const QString choices = readTrimmed(platformChoicesPath);
        if (!choices.isEmpty()) {
            caps.acpiPlatformProfileChoices = choices.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        }
    }

    const QDir acpiDir(paths.acpiDevicesPath());
    const QStringList acpiEntries = acpiDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &e : acpiEntries) {
        if (e.startsWith(QStringLiteral("CLV"), Qt::CaseInsensitive)) {
            caps.acpiClvDevices.append(e);
        }
    }
    caps.clvDchuPresent = QFileInfo::exists(paths.acpiDevicesPath() + QStringLiteral("/CLV0001:00"));
    caps.clvDchpPresent = QFileInfo::exists(paths.acpiDevicesPath() + QStringLiteral("/CLV0002:00"));

    const QDir wmiDir(paths.wmiDevicesPath());
    const QStringList wmiEntries = wmiDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : wmiEntries) {
        if (entry.startsWith(QStringLiteral("ABBC0F6D-8EA1-11D1-00A0-C90629100000"), Qt::CaseInsensitive)) {
            caps.clevoWmiPresent = true;
            if (QFileInfo::exists(wmiDir.filePath(entry) + QStringLiteral("/driver"))) {
                caps.clevoWmiDriverBound = true;
            }
        }
    }

    // Compatibility classification
    if (caps.isVerifiedAl15g52) {
        caps.compatibilityTier = CompatibilityTier::Verified;
        caps.compatibilityTierLabel = QStringLiteral("Verified");
        caps.compatibilityReason = QStringLiteral(
            "Verified target: %1 (BIOS %2, EC %3). Hardware interfaces match tested AL15G-52 profile.")
            .arg(caps.productName, caps.biosVersion,
                 caps.ecFirmwareRelease.isEmpty() ? QStringLiteral("7.3") : caps.ecFirmwareRelease);
    } else if (isAcerVendor && (matchesAlgFamily || caps.clvDchuPresent || caps.clevoWmiPresent)) {
        caps.compatibilityTier = CompatibilityTier::Experimental;
        caps.compatibilityTierLabel = QStringLiteral("Experimental");
        caps.compatibilityReason = QStringLiteral(
            "Experimental Acer ALG / Clevo ACPI platform (%1, BIOS %2, EC %3). "
            "Read-only telemetry and standard Linux controls are enabled; unverified EC/WMI writes remain locked until hardware validation.")
            .arg(caps.productName.isEmpty() ? QStringLiteral("Unknown Acer") : caps.productName,
                 caps.biosVersion.isEmpty() ? QStringLiteral("unknown") : caps.biosVersion,
                 caps.ecFirmwareRelease.isEmpty() ? QStringLiteral("unknown") : caps.ecFirmwareRelease);
    } else {
        caps.compatibilityTier = CompatibilityTier::Unsupported;
        caps.compatibilityTierLabel = QStringLiteral("Unsupported");
        caps.compatibilityReason = QStringLiteral(
            "Unsupported or non-Acer hardware (%1 / %2). Generic Linux telemetry (CPU, RAM, GPU, Power Profiles, Battery) "
            "operates normally; Acer ALG firmware controls are disabled.")
            .arg(caps.sysVendor.isEmpty() ? QStringLiteral("Unknown Vendor") : caps.sysVendor,
                 caps.productName.isEmpty() ? QStringLiteral("Unknown Model") : caps.productName);
    }

    // Scan hwmon for trustworthy fan RPM / PWM interfaces (including alg_fan WMI driver)
    caps.algFanModuleLoaded = QFileInfo::exists(paths.sysRoot + QStringLiteral("/module/alg_fan"));
    bool algFanWritable = false;
    const QDir hwmonDir(paths.hwmonPath());
    const QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &hm : hwmons) {
        const QString hmPath = hwmonDir.filePath(hm);
        const QDir d(hmPath);
        const QString chipName = readTrimmed(hmPath + QStringLiteral("/name"));
        if (!chipName.isEmpty()) {
            caps.hwmonChips.append(QStringLiteral("%1 (%2)").arg(hm, chipName));
        }
        const QStringList files = d.entryList(QDir::Files);
        for (const QString &f : files) {
            if (f.startsWith(QStringLiteral("fan")) && f.endsWith(QStringLiteral("_input"))) {
                caps.fanRpmSensorPresent = true;
            }
            if (f.startsWith(QStringLiteral("pwm")) && !f.endsWith(QStringLiteral("_enable"))) {
                caps.fanPwmControlPresent = true;
                if (chipName == QStringLiteral("alg_fan") && isEffectivelyWritable(d.filePath(f))) {
                    algFanWritable = true;
                }
            }
        }
    }

    // Hard safety policy: manual writes remain disabled unless alg_fan was explicitly unlocked by admin
    caps.manualFanControlAllowed = caps.algFanModuleLoaded && algFanWritable;
    if (!caps.fanRpmSensorPresent && !caps.fanPwmControlPresent) {
        if (caps.clevoWmiPresent && !caps.algFanModuleLoaded) {
            caps.fanRecoveryHint = QStringLiteral(
                "Clevo WMBB interface detected but kernel module 'alg_fan' is not loaded. "
                "If this followed a kernel update, run: sudo dkms autoinstall && sudo modprobe alg_fan");
        }
        caps.fanSafetyExplanation = QStringLiteral(
            "Read-only lock: No hwmon fan*_input active (BIOS %1 / EC %2). "
            "Install acer-control-centre-dkms (or drivers/alg-fan/) for read-only fan telemetry; "
            "manual fan writes remain safety-locked by default.")
            .arg(caps.biosVersion.isEmpty() ? QStringLiteral("unknown") : caps.biosVersion,
                 caps.ecFirmwareRelease.isEmpty() ? QStringLiteral("unknown") : caps.ecFirmwareRelease);
    } else if (!caps.manualFanControlAllowed) {
        caps.fanSafetyExplanation = QStringLiteral(
            "Read-Only Telemetry Active: Live CPU/GPU fan RPM exposed via hwmon; "
            "manual fan duty writes (0x68/0x69) remain safety-locked by default.");
    } else {
        caps.fanSafetyExplanation = QStringLiteral(
            "Watchdog-Guarded Manual Fan Control Active: Minimum 25% floor, >=85°C boost, >=90°C auto-revert (0x69).");
    }

    // Battery & FlexiCharger charge threshold detection
    QString batName;
    const QString batDir = findBatteryDir(paths, batName);
    caps.batteryPresent = !batDir.isEmpty();
    caps.batterySysfsName = batName;
    if (caps.batteryPresent) {
        caps.batteryChargeLimitSupported =
            QFileInfo::exists(batDir + QStringLiteral("/charge_control_end_threshold"))
            || QFileInfo::exists(batDir + QStringLiteral("/charge_control_start_threshold"))
            || QFileInfo::exists(batDir + QStringLiteral("/conservation_mode"));
        if (caps.batteryChargeLimitSupported) {
            caps.batteryFlexiWritable = isEffectivelyWritable(batDir + QStringLiteral("/charge_control_end_threshold"))
                                     || isEffectivelyWritable(batDir + QStringLiteral("/conservation_mode"));
        }
    }
    for (const QString &hm : hwmons) {
        const QString hmPath = hwmonDir.filePath(hm);
        if (readTrimmed(hmPath + QStringLiteral("/name")) != QStringLiteral("alg_fan")) {
            continue;
        }
        const QString flexiState = readTrimmed(hmPath + QStringLiteral("/flexicharger_state"));
        const QString flexiCfg = hmPath + QStringLiteral("/flexicharger_config");
        if (flexiState.contains(QStringLiteral("supported=1"))) {
            caps.batteryChargeLimitSupported = true;
            caps.batteryFlexiWritable = flexiState.contains(QStringLiteral("writable=1"))
                                     && isEffectivelyWritable(flexiCfg);
        }
        break;
    }

    if (caps.batteryChargeLimitSupported) {
        caps.batteryLimitExplanation = caps.batteryFlexiWritable
            ? QStringLiteral("Battery charge limit active (BIOS %1).").arg(caps.biosVersion.isEmpty() ? QStringLiteral("unknown") : caps.biosVersion)
            : QStringLiteral("Battery charge limit detected (Read-Only): check alg-rgb group membership or kernel module permissions.");
    } else if (!caps.batteryPresent) {
        caps.batteryLimitExplanation = QStringLiteral("No battery power_supply interface detected.");
    } else {
        caps.batteryLimitExplanation = QStringLiteral(
            "No FlexiCharger or sysfs charge_control_* node active. Install acer-control-centre-dkms (or alg-fan) if supported on your model.");
    }

    // Keyboard RGB detection: /dev/alg_rgb or standard sysfs kbd_backlight
    caps.algRgbDevicePresent = QFileInfo::exists(paths.algRgbDevicePath());
    caps.algRgbModuleLoaded = QFileInfo::exists(paths.sysRoot + QStringLiteral("/module/alg_rgb"));

    const QDir ledsDir(paths.ledsPath());
    const QStringList ledEntries = ledsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &led : ledEntries) {
        if (led.contains(QStringLiteral("kbd_backlight"), Qt::CaseInsensitive)
            || led.contains(QStringLiteral("rgb"), Qt::CaseInsensitive)) {
            caps.sysfsKbdBacklightPath = ledsDir.filePath(led);
            break;
        }
    }

    if (!caps.algRgbDevicePresent && caps.sysfsKbdBacklightPath.isEmpty()) {
        if (caps.clvDchuPresent && !caps.algRgbModuleLoaded) {
            caps.rgbRecoveryHint = QStringLiteral(
                "ACPI CLV0001:00 is present but kernel module 'alg_rgb' is not loaded. "
                "After a kernel upgrade, run: sudo dkms autoinstall && sudo modprobe alg_rgb");
        }
        caps.rgbExplanation = QStringLiteral(
            "Unavailable: /dev/alg_rgb is not active and no /sys/class/leds/*kbd_backlight* device is exposed.");
    } else if (caps.algRgbDevicePresent) {
        caps.rgbExplanation = QStringLiteral("/dev/alg_rgb detected. Only verified _DSM 0x67 operations are exposed.");
    } else {
        caps.rgbExplanation = QStringLiteral("Standard Linux sysfs kbd_backlight detected.");
    }

    // Intel RAPL readability check
    const QString raplEnergyPath = paths.powercapPath() + QStringLiteral("/intel-rapl:0/energy_uj");
    if (QFileInfo::exists(raplEnergyPath)) {
        QFile f(raplEnergyPath);
        caps.raplEnergyReadable = f.open(QIODevice::ReadOnly);
        if (!caps.raplEnergyReadable) {
            caps.raplExplanation = QStringLiteral("Restricted: intel-rapl:0/energy_uj requires root (kernel CVE-2020-8694 protection).");
        }
    } else {
        caps.raplExplanation = QStringLiteral("intel-rapl:0/energy_uj not found.");
    }

    // External tools
    caps.nvidiaSmiAvailable = !QStandardPaths::findExecutable(QStringLiteral("nvidia-smi")).isEmpty();
    caps.switcherooAvailable = !QStandardPaths::findExecutable(QStringLiteral("switcherooctl")).isEmpty();
    caps.powerProfilesAvailable = !QStandardPaths::findExecutable(QStringLiteral("powerprofilesctl")).isEmpty();
    caps.lactAvailable = !QStandardPaths::findExecutable(QStringLiteral("lact")).isEmpty();

    return caps;
}

QJsonObject HardwareCapabilities::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("sysVendor"), sysVendor);
    obj.insert(QStringLiteral("productName"), productName);
    obj.insert(QStringLiteral("productFamily"), productFamily);
    obj.insert(QStringLiteral("boardName"), boardName);
    obj.insert(QStringLiteral("biosVendor"), biosVendor);
    obj.insert(QStringLiteral("biosVersion"), biosVersion);
    obj.insert(QStringLiteral("ecFirmwareRelease"), ecFirmwareRelease);
    obj.insert(QStringLiteral("kernelRelease"), kernelRelease);
    obj.insert(QStringLiteral("qtVersion"), qtVersion);
    obj.insert(QStringLiteral("desktopSession"), desktopSession);
    obj.insert(QStringLiteral("cpuModel"), cpuModel);
    obj.insert(QStringLiteral("igpuPci"), igpuPci);
    obj.insert(QStringLiteral("igpuLabel"), igpuLabel);
    obj.insert(QStringLiteral("dgpuPresent"), dgpuPresent);
    obj.insert(QStringLiteral("dgpuPci"), dgpuPci);
    obj.insert(QStringLiteral("dgpuLabel"), dgpuLabel);
    obj.insert(QStringLiteral("compatibilityTier"), compatibilityTierLabel);
    obj.insert(QStringLiteral("compatibilityReason"), compatibilityReason);
    obj.insert(QStringLiteral("isAcerAlg"), isAcerAlg);
    obj.insert(QStringLiteral("isVerifiedAl15g52"), isVerifiedAl15g52);
    obj.insert(QStringLiteral("acpiPlatformProfileSupported"), acpiPlatformProfileSupported);
    obj.insert(QStringLiteral("acpiPlatformProfileChoices"), QJsonArray::fromStringList(acpiPlatformProfileChoices));
    obj.insert(QStringLiteral("acpiClvDevices"), QJsonArray::fromStringList(acpiClvDevices));
    obj.insert(QStringLiteral("hwmonChips"), QJsonArray::fromStringList(hwmonChips));
    obj.insert(QStringLiteral("clvDchuPresent"), clvDchuPresent);
    obj.insert(QStringLiteral("clvDchpPresent"), clvDchpPresent);
    obj.insert(QStringLiteral("clevoWmiPresent"), clevoWmiPresent);
    obj.insert(QStringLiteral("clevoWmiDriverBound"), clevoWmiDriverBound);
    obj.insert(QStringLiteral("fanRpmSensorPresent"), fanRpmSensorPresent);
    obj.insert(QStringLiteral("fanPwmControlPresent"), fanPwmControlPresent);
    obj.insert(QStringLiteral("algFanModuleLoaded"), algFanModuleLoaded);
    obj.insert(QStringLiteral("manualFanControlAllowed"), manualFanControlAllowed);
    obj.insert(QStringLiteral("fanSafetyExplanation"), fanSafetyExplanation);
    obj.insert(QStringLiteral("fanRecoveryHint"), fanRecoveryHint);
    obj.insert(QStringLiteral("batteryPresent"), batteryPresent);
    obj.insert(QStringLiteral("batterySysfsName"), batterySysfsName);
    obj.insert(QStringLiteral("batteryChargeLimitSupported"), batteryChargeLimitSupported);
    obj.insert(QStringLiteral("batteryFlexiWritable"), batteryFlexiWritable);
    obj.insert(QStringLiteral("batteryLimitExplanation"), batteryLimitExplanation);
    obj.insert(QStringLiteral("algRgbDevicePresent"), algRgbDevicePresent);
    obj.insert(QStringLiteral("algRgbModuleLoaded"), algRgbModuleLoaded);
    obj.insert(QStringLiteral("sysfsKbdBacklightPath"), sysfsKbdBacklightPath);
    obj.insert(QStringLiteral("rgbExplanation"), rgbExplanation);
    obj.insert(QStringLiteral("rgbRecoveryHint"), rgbRecoveryHint);
    obj.insert(QStringLiteral("raplEnergyReadable"), raplEnergyReadable);
    obj.insert(QStringLiteral("raplExplanation"), raplExplanation);
    obj.insert(QStringLiteral("nvidiaSmiAvailable"), nvidiaSmiAvailable);
    obj.insert(QStringLiteral("switcherooAvailable"), switcherooAvailable);
    obj.insert(QStringLiteral("powerProfilesAvailable"), powerProfilesAvailable);
    obj.insert(QStringLiteral("lactAvailable"), lactAvailable);
    return obj;
}

QString HardwareCapabilities::toMarkdownReport() const {
    auto safeVal = [](const QString &v) {
        return v.trimmed().isEmpty() ? QStringLiteral("(unavailable)") : v.trimmed();
    };
    QStringList lines;
    lines << QStringLiteral("### Hardware Compatibility Report (Sanitized)")
          << QString()
          << QStringLiteral("- **Compatibility Tier:** %1").arg(compatibilityTierLabel)
          << QStringLiteral("- **System Vendor:** %1").arg(safeVal(sysVendor))
          << QStringLiteral("- **Product Name:** %1").arg(safeVal(productName))
          << QStringLiteral("- **Product Family:** %1").arg(safeVal(productFamily))
          << QStringLiteral("- **Board Name:** %1").arg(safeVal(boardName))
          << QStringLiteral("- **BIOS Vendor / Version:** %1 / %2").arg(safeVal(biosVendor), safeVal(biosVersion))
          << QStringLiteral("- **EC Firmware Release:** %1").arg(safeVal(ecFirmwareRelease))
          << QStringLiteral("- **Kernel Release:** %1").arg(safeVal(kernelRelease))
          << QStringLiteral("- **Qt / Desktop Session:** Qt %1 · %2").arg(safeVal(qtVersion), safeVal(desktopSession))
          << QStringLiteral("- **CPU:** %1").arg(safeVal(cpuModel))
          << QStringLiteral("- **iGPU:** %1 (%2)").arg(safeVal(igpuLabel), safeVal(igpuPci))
          << QStringLiteral("- **dGPU:** %1").arg(dgpuPresent ? QStringLiteral("%1 (%2)").arg(dgpuLabel, dgpuPci) : QStringLiteral("None detected"))
          << QStringLiteral("- **ACPI CLV Devices:** %1").arg(acpiClvDevices.isEmpty() ? QStringLiteral("None") : acpiClvDevices.join(QStringLiteral(", ")))
          << QStringLiteral("- **Clevo WMBB WMI (ABBC0F6D):** %1").arg(clevoWmiPresent ? (clevoWmiDriverBound ? QStringLiteral("Present (Driver Bound)") : QStringLiteral("Present (Unbound)")) : QStringLiteral("Not detected"))
          << QStringLiteral("- **hwmon Chips:** %1").arg(hwmonChips.isEmpty() ? QStringLiteral("None") : hwmonChips.join(QStringLiteral(", ")))
          << QStringLiteral("- **alg_rgb Module / Device:** module=%1, /dev/alg_rgb=%2").arg(algRgbModuleLoaded ? QStringLiteral("loaded") : QStringLiteral("not loaded"), algRgbDevicePresent ? QStringLiteral("present") : QStringLiteral("absent"))
          << QStringLiteral("- **alg_fan Module / Manual Lock:** module=%1, manual_write=%2").arg(algFanModuleLoaded ? QStringLiteral("loaded") : QStringLiteral("not loaded"), manualFanControlAllowed ? QStringLiteral("unlocked") : QStringLiteral("locked"))
          << QStringLiteral("- **Battery (%1):** present=%2, charge_limit=%3, writable=%4").arg(safeVal(batterySysfsName), batteryPresent ? QStringLiteral("yes") : QStringLiteral("no"), batteryChargeLimitSupported ? QStringLiteral("yes") : QStringLiteral("no"), batteryFlexiWritable ? QStringLiteral("yes") : QStringLiteral("no"))
          << QStringLiteral("- **Tools:** nvidia-smi=%1, switcherooctl=%2, powerprofilesctl=%3")
                 .arg(nvidiaSmiAvailable ? QStringLiteral("yes") : QStringLiteral("no"),
                      switcherooAvailable ? QStringLiteral("yes") : QStringLiteral("no"),
                      powerProfilesAvailable ? QStringLiteral("yes") : QStringLiteral("no"));
    return lines.join(QLatin1Char('\n'));
}

} // namespace acc
