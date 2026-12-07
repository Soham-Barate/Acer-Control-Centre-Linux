#!/usr/bin/env bash
set -euo pipefail

DRY_RUN=0
for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY_RUN=1 ;;
        -h|--help)
            echo "Usage: sudo bash $0 [--dry-run]"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

if [[ "$DRY_RUN" -eq 0 && "${EUID:-$(id -u)}" -ne 0 ]]; then
    echo "Run with sudo: sudo bash $0" >&2
    exit 1
fi

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
VERSION="1.0.0"
SRC_DIR="/usr/src/alg-rgb-${VERSION}"
KREL="$(uname -r)"
TARGET_USER="${SUDO_USER:-}"

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[dry-run] Would build CLI and install /usr/local/bin/alg-rgb"
    echo "[dry-run] Would stage DKMS module alg-rgb/${VERSION} into $SRC_DIR and build for kernel $KREL"
    echo "[dry-run] Would install /etc/udev/rules.d/70-alg-rgb.rules, /etc/modules-load.d/alg_rgb.conf, /etc/systemd/system/alg-rgb-restore.service, /usr/lib/systemd/system-sleep/alg-rgb"
    exit 0
fi

if ! command -v dkms >/dev/null 2>&1; then
    echo "[alg-rgb] Error: 'dkms' is not installed. Install dkms and kernel headers first (e.g. sudo pacman -S dkms linux-cachyos-headers)." >&2
    exit 1
fi

if [[ ! -d "/lib/modules/${KREL}/build" ]]; then
    echo "[alg-rgb] Error: Kernel headers not found at /lib/modules/${KREL}/build." >&2
    echo "[alg-rgb] Install headers for your running kernel (e.g. linux-cachyos-headers or linux-headers) and retry." >&2
    exit 1
fi

echo "[alg-rgb] Building alg-rgb CLI..."
make -C "$ROOT/cli" clean all
make -C "$ROOT/cli" PREFIX=/usr/local install

echo "[alg-rgb] Staging DKMS source into $SRC_DIR..."
if [[ -d /sys/module/alg_rgb ]]; then
    modprobe -r alg_rgb || true
fi
dkms remove -m alg-rgb -v "$VERSION" --all >/dev/null 2>&1 || true
make -C "$ROOT/kernel" clean >/dev/null 2>&1 || true
rm -rf "$SRC_DIR"
install -d "$SRC_DIR"
cp -a "$ROOT/kernel" "$ROOT/include" "$ROOT/dkms.conf" "$ROOT/LICENSE" "$ROOT/README.md" "$SRC_DIR/"

dkms add -m alg-rgb -v "$VERSION"

build_ok=0
for mod_dir in /lib/modules/*/build; do
    [[ -d "$mod_dir" ]] || continue
    kver="$(basename "$(dirname "$mod_dir")")"
    echo "[alg-rgb] Building DKMS module for kernel $kver..."
    if dkms build -m alg-rgb -v "$VERSION" -k "$kver" && dkms install --force -m alg-rgb -v "$VERSION" -k "$kver"; then
        if [[ "$kver" == "$KREL" ]]; then
            build_ok=1
        fi
    else
        echo "[alg-rgb] Warning: DKMS build failed for kernel $kver." >&2
        log_file="/var/lib/dkms/alg-rgb/${VERSION}/${kver}/$(uname -m)/log/make.log"
        if [[ -f "$log_file" ]]; then
            echo "--- Tail of $log_file ---" >&2
            tail -n 30 "$log_file" >&2
        fi
        if [[ "$kver" == "$KREL" ]]; then
            dkms remove -m alg-rgb -v "$VERSION" --all >/dev/null 2>&1 || true
            rm -rf "$SRC_DIR"
            echo "[alg-rgb] Aborting: failed to build for running kernel $KREL." >&2
            exit 1
        fi
    fi
done

if [[ "$build_ok" -ne 1 ]]; then
    echo "[alg-rgb] Error: running kernel $KREL module was not installed." >&2
    exit 1
fi

groupadd -f alg-rgb
if [[ -n "$TARGET_USER" && "$TARGET_USER" != "root" ]]; then
    usermod -aG alg-rgb "$TARGET_USER"
fi

install -d -m 2775 -g alg-rgb /var/lib/alg-rgb
install -Dm644 "$ROOT/udev/70-alg-rgb.rules" /etc/udev/rules.d/70-alg-rgb.rules
install -Dm644 "$ROOT/modules-load/alg_rgb.conf" /etc/modules-load.d/alg_rgb.conf
sed 's|/usr/bin/alg-rgb|/usr/local/bin/alg-rgb|g' \
    "$ROOT/systemd/alg-rgb-restore.service" > /etc/systemd/system/alg-rgb-restore.service
chmod 644 /etc/systemd/system/alg-rgb-restore.service
sed 's|/usr/bin/alg-rgb|/usr/local/bin/alg-rgb|g' \
    "$ROOT/systemd/alg-rgb-sleep" > /usr/lib/systemd/system-sleep/alg-rgb
chmod 755 /usr/lib/systemd/system-sleep/alg-rgb

systemctl daemon-reload
systemctl enable alg-rgb-restore.service >/dev/null 2>&1 || true
udevadm control --reload-rules
if ! modprobe alg_rgb; then
    echo "[alg-rgb] Error: alg_rgb failed to load. Check 'dmesg | tail -n 30'." >&2
    exit 1
fi
udevadm trigger --subsystem-match=misc --action=add >/dev/null 2>&1 || true

ls -la /dev/alg_rgb /sys/class/misc/alg_rgb/ 2>/dev/null || true
echo "[alg-rgb] Installed and loaded successfully."
