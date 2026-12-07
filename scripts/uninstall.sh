#!/usr/bin/env bash
set -euo pipefail

DRY_RUN=0
PURGE=0
MODE="user"
for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY_RUN=1 ;;
        --purge) PURGE=1 ;;
        --user) MODE="user" ;;
        --system) MODE="system" ;;
        -h|--help)
            echo "Usage: $0 [--user|--system] [--dry-run] [--purge]"
            echo "  --user     Uninstall from ~/.local (default)"
            echo "  --system   Uninstall from /usr/local (run with sudo)"
            echo "  --dry-run  Show files that would be removed without deleting anything"
            echo "  --purge    Also remove user config & state files owned by acer-control-center"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

if [[ "$MODE" == "system" ]]; then
    if [[ "$DRY_RUN" -eq 0 && "${EUID:-$(id -u)}" -ne 0 ]]; then
        echo "System-wide uninstallation requires root: sudo $0 --system" >&2
        exit 1
    fi
    FILES=(
        /usr/local/bin/acer-control-center
        /usr/local/share/applications/acer-control-center.desktop
        /usr/local/share/icons/hicolor/scalable/apps/acer-control-center.svg
    )
    APP_DIR="/usr/local/share/applications"
else
    FILES=(
        "${HOME}/.local/bin/acer-control-center"
        "${HOME}/.local/share/applications/acer-control-center.desktop"
        "${HOME}/.local/share/icons/hicolor/scalable/apps/acer-control-center.svg"
    )
    APP_DIR="${HOME}/.local/share/applications"
fi

CFG_FILE="${XDG_CONFIG_HOME:-$HOME/.config}/acer-control-center/config.json"
CFG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/acer-control-center"
LOG_FILE="${XDG_STATE_HOME:-$HOME/.local/state}/acer-control-center/app.log"
LOG_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/acer-control-center"

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[dry-run] Files belonging to acer-control-center that would be removed:"
    for f in "${FILES[@]}"; do
        if [[ -e "$f" ]]; then
            echo "  [exists] $f"
        else
            echo "  [absent] $f"
        fi
    done
    if [[ "$PURGE" -eq 1 ]]; then
        echo "[dry-run] User data (--purge) that would be removed:"
        echo "  $CFG_FILE"
        echo "  $LOG_FILE"
    else
        echo "[dry-run] User config & logs would be preserved."
    fi
    exit 0
fi

for f in "${FILES[@]}"; do
    rm -f "$f"
done
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$APP_DIR" || true

echo "Removed application binary, desktop entry, and icon."

if [[ "$PURGE" -eq 1 ]]; then
    rm -f "$CFG_FILE" "$LOG_FILE"
    rmdir "$CFG_DIR" 2>/dev/null || true
    rmdir "$LOG_DIR" 2>/dev/null || true
    echo "Removed user configuration and log files."
else
    echo "User config and logs preserved:"
    echo "  Config: $CFG_DIR"
    echo "  Logs:   $LOG_DIR"
fi
