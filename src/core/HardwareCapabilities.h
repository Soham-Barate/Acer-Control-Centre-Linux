#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace acc {

enum class CompatibilityTier {
    Verified,
    Experimental,
    Unsupported
};

struct SystemPaths {
    QString sysRoot = QStringLiteral("/sys");
    QString procRoot = QStringLiteral("/proc");
    QString devRoot = QStringLiteral("/dev");

    QString dmiPath() const { return sysRoot + QStringLiteral("/class/dmi/id"); }
    QString hwmonPath() const { return sysRoot + QStringLiteral("/class/hwmon"); }
    QString thermalPath() const { return sysRoot + QStringLiteral("/class/thermal"); }
    QString powerSupplyPath() const { return sysRoot + QStringLiteral("/class/power_supply"); }
    QString powercapPath() const { return sysRoot + QStringLiteral("/class/powercap"); }
    QString acpiPath() const { return sysRoot + QStringLiteral("/firmware/acpi"); }
    QString acpiDevicesPath() const { return sysRoot + QStringLiteral("/bus/acpi/devices"); }
    QString wmiDevicesPath() const { return sysRoot + QStringLiteral("/bus/wmi/devices"); }
    QString ledsPath() const { return sysRoot + QStringLiteral("/class/leds"); }
    QString backlightPath() const { return sysRoot + QStringLiteral("/class/backlight"); }
    QString drmPath() const { return sysRoot + QStringLiteral("/class/drm"); }
    QString cpuPath() const { return sysRoot + QStringLiteral("/devices/system/cpu"); }
    QString pciDevicesPath() const { return sysRoot + QStringLiteral("/bus/pci/devices"); }
    QString procStatPath() const { return procRoot + QStringLiteral("/stat"); }
    QString procMeminfoPath() const { return procRoot + QStringLiteral("/meminfo"); }
    QString procCpuinfoPath() const { return procRoot + QStringLiteral("/cpuinfo"); }
    QString algRgbDevicePath() const { return devRoot + QStringLiteral("/alg_rgb"); }
};

struct HardwareCapabilities {
    QString sysVendor;
    QString productName;
    QString productFamily;
    QString boardName;
    QString biosVendor;
    QString biosVersion;
    QString ecFirmwareRelease;
    QString kernelRelease;
    QString qtVersion;
    QString desktopSession;

    QString cpuModel;
    QString igpuPci;
    QString igpuVendorId;
    QString igpuLabel;
    bool dgpuPresent = false;
    QString dgpuPci;
    QString dgpuVendorId;
    QString dgpuLabel;

    CompatibilityTier compatibilityTier = CompatibilityTier::Unsupported;
    QString compatibilityTierLabel = QStringLiteral("Unsupported");
    QString compatibilityReason;

    bool isAcerAlg = false;
    bool isVerifiedAl15g52 = false;
    bool acpiPlatformProfileSupported = false;
    QStringList acpiPlatformProfileChoices;

    QStringList acpiClvDevices;
    QStringList hwmonChips;
    bool clvDchuPresent = false;
    bool clvDchpPresent = false;
    bool clevoWmiPresent = false;
    bool clevoWmiDriverBound = false;

    bool fanRpmSensorPresent = false;
    bool fanPwmControlPresent = false;
    bool algFanModuleLoaded = false;
    bool manualFanControlAllowed = false;
    QString fanSafetyExplanation;
    QString fanRecoveryHint;

    bool batteryPresent = false;
    QString batterySysfsName;
    bool batteryChargeLimitSupported = false;
    bool batteryFlexiWritable = false;
    QString batteryLimitExplanation;

    bool algRgbDevicePresent = false;
    bool algRgbModuleLoaded = false;
    QString sysfsKbdBacklightPath;
    QString rgbExplanation;
    QString rgbRecoveryHint;

    bool raplEnergyReadable = false;
    QString raplExplanation;

    bool nvidiaSmiAvailable = false;
    bool switcherooAvailable = false;
    bool powerProfilesAvailable = false;
    bool lactAvailable = false;

    static bool isEffectivelyWritable(const QString &path);
    static HardwareCapabilities probe(const SystemPaths &paths = SystemPaths{});
    QJsonObject toJson() const;
    QString toMarkdownReport() const;
};

} // namespace acc
