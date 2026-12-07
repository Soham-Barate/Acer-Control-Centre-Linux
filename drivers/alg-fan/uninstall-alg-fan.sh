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
    /etc/udev/rules.d/90-alg-fan.rules
    /etc/modules-load.d/alg-fan.conf
    /etc/modprobe.d/alg-fan.conf
)

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[dry-run] Would unload alg_fan"
    printf '[dry-run] Would remove: %s\n' "${FILES[@]}"
    echo "[dry-run] Would remove DKMS alg-fan/${VERSION} and /usr/src/alg-fan-${VERSION}"
    exit 0
fi

rm -f "${FILES[@]}"

if [[ -d /sys/module/alg_fan ]]; then
    modprobe -r alg_fan || true
fi
dkms remove -m alg-fan -v "$VERSION" --all >/dev/null 2>&1 || true
rm -rf "/usr/src/alg-fan-${VERSION}"
udevadm control --reload-rules
echo "[alg-fan] Cleanly uninstalled."
