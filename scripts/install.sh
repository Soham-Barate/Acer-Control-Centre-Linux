#!/usr/bin/env bash
set -euo pipefail

DRY_RUN=0
MODE="user"
for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY_RUN=1 ;;
        --user) MODE="user" ;;
        --system) MODE="system" ;;
        -h|--help)
            echo "Usage: $0 [--user|--system] [--dry-run]"
            echo "  --user     Install to ~/.local (default, no root required)"
            echo "  --system   Install to /usr/local (run with sudo)"
            echo "  --dry-run  Preview actions without modifying files"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$PROJECT_DIR/build"

if [[ "$MODE" == "system" ]]; then
    PREFIX="/usr/local"
    BIN_DIR="/usr/local/bin"
    APP_DIR="/usr/local/share/applications"
    ICON_DIR="/usr/local/share/icons/hicolor/scalable/apps"
    if [[ "$DRY_RUN" -eq 0 && "${EUID:-$(id -u)}" -ne 0 ]]; then
        echo "System-wide installation requires root: sudo $0 --system" >&2
        exit 1
    fi
else
    PREFIX="${HOME}/.local"
    BIN_DIR="${HOME}/.local/bin"
    APP_DIR="${HOME}/.local/share/applications"
    ICON_DIR="${HOME}/.local/share/icons/hicolor/scalable/apps"
fi

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[dry-run] Would configure & build $PROJECT_DIR in $BUILD_DIR (qmake6 PREFIX=$PREFIX)"
    echo "[dry-run] Would run test suite: $BUILD_DIR/tests/acer-cc-tests"
    echo "[dry-run] Would install:"
    echo "  Binary:  $BIN_DIR/acer-control-center"
    echo "  Icon:    $ICON_DIR/acer-control-center.svg"
    echo "  Desktop: $APP_DIR/acer-control-center.desktop"
    exit 0
fi

if ! command -v qmake6 >/dev/null 2>&1; then
    echo "Error: qmake6 not found. Install qt6-base and qt6-svg first." >&2
    exit 1
fi

echo "[1/4] Building Acer Control Center (Qt6 / C++20)..."
mkdir -p "$BUILD_DIR"
pushd "$BUILD_DIR" >/dev/null
qmake6 "PREFIX=$PREFIX" "$PROJECT_DIR/AcerControlCenter.pro"
make -j"$(nproc)"
popd >/dev/null

echo "[2/4] Running test suite..."
QT_QPA_PLATFORM=offscreen "$BUILD_DIR/tests/acer-cc-tests"

echo "[3/4] Installing binary, icon, and desktop entry ($MODE mode -> $PREFIX)..."
mkdir -p "$BIN_DIR" "$APP_DIR" "$ICON_DIR"
install -m 755 "$BUILD_DIR/src/app/acer-control-center" "$BIN_DIR/acer-control-center"
install -m 644 "$PROJECT_DIR/assets/acer-control-center.svg" "$ICON_DIR/acer-control-center.svg"
if [[ "$MODE" == "user" ]]; then
    sed "s|^Exec=acer-control-center|Exec=$BIN_DIR/acer-control-center|" \
        "$PROJECT_DIR/assets/acer-control-center.desktop" > "$APP_DIR/acer-control-center.desktop"
else
    install -m 644 "$PROJECT_DIR/assets/acer-control-center.desktop" "$APP_DIR/acer-control-center.desktop"
fi
chmod 644 "$APP_DIR/acer-control-center.desktop"

echo "[4/4] Refreshing desktop caches (if available)..."
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$APP_DIR" || true
if [[ "$MODE" == "user" ]]; then
    command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -f -t "${HOME}/.local/share/icons/hicolor" >/dev/null 2>&1 || true
else
    command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -f -t /usr/local/share/icons/hicolor >/dev/null 2>&1 || true
fi

echo "Done! Launch with: $BIN_DIR/acer-control-center"
