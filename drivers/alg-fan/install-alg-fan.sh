#!/usr/bin/env bash
set -euo pipefail

ENABLE_FAN_WRITE=0
DRY_RUN=0
for arg in "$@"; do
    case "$arg" in
        --enable-fan-write) ENABLE_FAN_WRITE=1 ;;
        --dry-run) DRY_RUN=1 ;;
        -h|--help)
            echo "Usage: sudo bash $0 [--enable-fan-write] [--dry-run]"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

if [[ "$DRY_RUN" -eq 0 && "${EUID:-$(id -u)}" -ne 0 ]]; then
    echo "Run with sudo: sudo bash $0 [--enable-fan-write] [--dry-run]" >&2
    exit 1
fi

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
VERSION="1.0.0"
SRC_DIR="/usr/src/alg-fan-${VERSION}"
KREL="$(uname -r)"
TARGET_USER="${SUDO_USER:-}"

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[dry-run] Would stage DKMS module alg-fan/${VERSION} into $SRC_DIR and build for kernel $KREL"
    echo "[dry-run] Would install /etc/udev/rules.d/90-alg-fan.rules and /etc/modules-load.d/alg-fan.conf"
    if [[ "$ENABLE_FAN_WRITE" -eq 1 ]]; then
        echo "[dry-run] Would write /etc/modprobe.d/alg-fan.conf (experimental_fan_write=1)"
    else
        echo "[dry-run] Read-only fan mode (experimental_fan_write=0)"
    fi
    exit 0
fi

if ! command -v dkms >/dev/null 2>&1; then
    echo "[alg-fan] Error: 'dkms' is not installed. Install dkms and kernel headers first." >&2
    exit 1
fi

if [[ ! -d "/lib/modules/${KREL}/build" ]]; then
    echo "[alg-fan] Error: Kernel headers not found at /lib/modules/${KREL}/build." >&2
    exit 1
fi

echo "[alg-fan] Staging DKMS module into $SRC_DIR..."
if [[ -d /sys/module/alg_fan ]]; then
    modprobe -r alg_fan || true
fi
dkms remove -m alg-fan -v "$VERSION" --all >/dev/null 2>&1 || true
make -C "$ROOT/kernel" clean >/dev/null 2>&1 || true
rm -rf "$SRC_DIR"
install -d "$SRC_DIR"
cp -a "$ROOT/kernel" "$ROOT/include" "$ROOT/dkms.conf" "$ROOT/README.md" "$SRC_DIR/"

dkms add -m alg-fan -v "$VERSION"

build_ok=0
for mod_dir in /lib/modules/*/build; do
    [[ -d "$mod_dir" ]] || continue
    kver="$(basename "$(dirname "$mod_dir")")"
    echo "[alg-fan] Building DKMS module for kernel $kver..."
    if dkms build -m alg-fan -v "$VERSION" -k "$kver" && dkms install --force -m alg-fan -v "$VERSION" -k "$kver"; then
        if [[ "$kver" == "$KREL" ]]; then
            build_ok=1
        fi
    else
        echo "[alg-fan] Warning: DKMS build failed for kernel $kver." >&2
        log_file="/var/lib/dkms/alg-fan/${VERSION}/${kver}/$(uname -m)/log/make.log"
        if [[ -f "$log_file" ]]; then
            echo "--- Tail of $log_file ---" >&2
            tail -n 30 "$log_file" >&2
        fi
        if [[ "$kver" == "$KREL" ]]; then
            dkms remove -m alg-fan -v "$VERSION" --all >/dev/null 2>&1 || true
            rm -rf "$SRC_DIR"
            echo "[alg-fan] Aborting: failed to build for running kernel $KREL." >&2
            exit 1
        fi
    fi
done

if [[ "$build_ok" -ne 1 ]]; then
    echo "[alg-fan] Error: running kernel $KREL module was not installed." >&2
    exit 1
fi

groupadd -f alg-rgb
if [[ -n "$TARGET_USER" && "$TARGET_USER" != "root" ]]; then
    usermod -aG alg-rgb "$TARGET_USER"
fi

install -Dm644 "$ROOT/udev/90-alg-fan.rules" /etc/udev/rules.d/90-alg-fan.rules
install -Dm644 "$ROOT/modules-load/alg-fan.conf" /etc/modules-load.d/alg-fan.conf

if [[ "$ENABLE_FAN_WRITE" -eq 1 ]]; then
    install -d /etc/modprobe.d
    echo "options alg_fan experimental_fan_write=1" > /etc/modprobe.d/alg-fan.conf
    echo "[alg-fan] Enabled watchdog-guarded manual fan control (experimental_fan_write=1)."
else
    rm -f /etc/modprobe.d/alg-fan.conf
fi

udevadm control --reload-rules
if ! modprobe alg_fan; then
    echo "[alg-fan] Note: alg_fan did not bind (check DMI compatibility or 'dmesg | tail -n 30')." >&2
    exit 1
fi
udevadm trigger --subsystem-match=hwmon --action=change >/dev/null 2>&1 || true

HWMON_DIR="$(grep -l '^alg_fan$' /sys/class/hwmon/hwmon*/name | head -n1 | xargs -r dirname || true)"
if [[ -n "$HWMON_DIR" ]]; then
    chgrp -f alg-rgb "$HWMON_DIR"/pwm* "$HWMON_DIR"/flexicharger_config "$HWMON_DIR"/charge_control_* 2>/dev/null || true
    echo "[alg-fan] Registered hwmon at: $HWMON_DIR"
    cat "$HWMON_DIR/state" || true
    cat "$HWMON_DIR/flexicharger_state" || true
fi
echo "[alg-fan] Installed and loaded."
