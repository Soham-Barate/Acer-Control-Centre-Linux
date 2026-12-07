#!/usr/bin/env bash
set -euo pipefail

echo "=== Acer Control Centre Diagnostics ==="
echo "Date:   $(date -Is)"
echo "Kernel: $(uname -r)"

for f in sys_vendor product_name product_family board_name bios_version ec_firmware_release; do
    val="$(cat "/sys/class/dmi/id/$f" 2>/dev/null || echo "(unavailable)")"
    printf "%-20s %s\n" "${f}:" "$val"
done

echo ""
echo "--- ACPI / WMI ---"
ls -d /sys/bus/acpi/devices/CLV* 2>/dev/null || echo "No CLV* ACPI devices found"
ls -d /sys/bus/wmi/devices/ABBC0F6D* 2>/dev/null || echo "No ABBC0F6D WMI device found"

echo ""
echo "--- Kernel Modules & DKMS ---"
if command -v dkms >/dev/null 2>&1; then
    dkms status 2>/dev/null | grep -E "alg-rgb|alg-fan" || echo "No alg-rgb / alg-fan DKMS entries"
else
    echo "dkms not installed"
fi
lsmod | grep -E "alg_rgb|alg_fan" || echo "Neither alg_rgb nor alg_fan is currently loaded"

echo ""
echo "--- Device Nodes & Permissions ---"
ls -la /dev/alg_rgb 2>/dev/null || echo "/dev/alg_rgb not present"
for hm in /sys/class/hwmon/hwmon*; do
    [[ -f "$hm/name" ]] || continue
    if [[ "$(cat "$hm/name")" == "alg_fan" ]]; then
        echo "alg_fan hwmon: $hm"
        cat "$hm/state" 2>/dev/null || true
        cat "$hm/flexicharger_state" 2>/dev/null || true
    fi
done

echo ""
echo "--- Desktop / Runtime Tools ---"
for cmd in acer-control-center alg-rgb qmake6 nvidia-smi switcherooctl powerprofilesctl wpctl; do
    p="$(command -v "$cmd" 2>/dev/null || echo "missing")"
    printf "%-22s %s\n" "${cmd}:" "$p"
done

echo ""
echo "--- Recovery Hints ---"
if [[ ! -d "/lib/modules/$(uname -r)/build" ]]; then
    echo "* Missing kernel headers for $(uname -r): install linux-cachyos-headers (or linux-headers)."
fi
if [[ -d /sys/bus/acpi/devices/CLV0001:00 && ! -e /dev/alg_rgb ]]; then
    echo "* CLV0001:00 detected but /dev/alg_rgb missing: run 'sudo dkms autoinstall && sudo modprobe alg_rgb'."
fi
if ls -d /sys/bus/wmi/devices/ABBC0F6D* >/dev/null 2>&1 && [[ ! -d /sys/module/alg_fan ]]; then
    echo "* WMBB WMI detected but alg_fan not loaded: run 'sudo dkms autoinstall && sudo modprobe alg_fan'."
fi
