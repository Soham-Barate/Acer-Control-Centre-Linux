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

VERSION="1.0.0"
FILES=(
    /etc/systemd/system/alg-rgb-restore.service
    /usr/lib/systemd/system-sleep/alg-rgb
    /etc/udev/rules.d/70-alg-rgb.rules
    /etc/modules-load.d/alg_rgb.conf
    /usr/local/bin/alg-rgb
)

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[dry-run] Would disable alg-rgb-restore.service and unload alg_rgb"
    printf '[dry-run] Would remove: %s\n' "${FILES[@]}"
    echo "[dry-run] Would remove DKMS alg-rgb/${VERSION} and /usr/src/alg-rgb-${VERSION}"
    exit 0
fi

systemctl disable --now alg-rgb-restore.service >/dev/null 2>&1 || true
rm -f "${FILES[@]}"

if [[ -d /sys/module/alg_rgb ]]; then
    modprobe -r alg_rgb || true
fi
dkms remove -m alg-rgb -v "$VERSION" --all >/dev/null 2>&1 || true
rm -rf "/usr/src/alg-rgb-${VERSION}"
systemctl daemon-reload
udevadm control --reload-rules
echo "[alg-rgb] Cleanly uninstalled."
