# Acer Control Centre Linux

A native **C++20 / Qt6** hardware control center and DKMS kernel driver suite for **Acer ALG** laptops on **CachyOS / Arch Linux (KDE Plasma 6 / Wayland)**.

> **Hardware Compatibility Status:**
> - **Verified:** Acer ALG **AL15G-52** (`Aspire Lite AL15G-52`, Insyde BIOS `1.07.01RAC7`, EC `7.3`)
> - **Experimental:** Other Acer ALG / Clevo ACPI models (read-only telemetry & standard Linux controls; unverified EC/WMI writes locked)
> - **Unsupported:** Non-Acer laptops gracefully use generic Linux telemetry (CPU, RAM, GPU, Power Profiles, Battery) without loading Acer-specific writes

---

## Screenshots

| System Overview | LED Keyboard |
|---|---|
| ![System Overview](docs/screenshots/01_overview.png) | ![LED Keyboard](docs/screenshots/03_rgb.png) |

| Cooling & Watchdog | Battery FlexiCharger |
|---|---|
| ![Cooling](docs/screenshots/02_cooling.png) | ![Battery](docs/screenshots/06_battery.png) |

*(Additional views: [GPU Manager](docs/screenshots/04_gpu.png), [Power Modes](docs/screenshots/05_performance.png), [Settings](docs/screenshots/07_settings.png), [Diagnostics](docs/screenshots/08_diagnostics.png).)*

---

## Why This Project Exists

Acer's Windows Control Center relies on proprietary Windows services (`DCHUService.exe`, `AcpiBridge.sys`, `KBLED.dll`). On Linux, Acer ALG laptops lack native OEM fan RPM monitoring, 4-zone keyboard RGB control, and battery FlexiCharger charge thresholds out of the box.

**Acer Control Centre Linux** provides:
- A fast, non-blocking **Qt6 / C++20** desktop cockpit designed for KDE Plasma 6 Wayland (never runs as `root`).
- **DKMS kernel modules** (`alg_rgb` and `alg_fan`) that automatically rebuild across CachyOS Clang (`LLVM=1`) and standard Arch GCC kernel updates.
- **Strict hardware safety:** manual fan writes remain safety-locked by default (`experimental_fan_write=0`), unverified ACPI commands (`0x68..0x6A` on `_DSM` and `0x6A` on `WMBB`) are quarantined, and experimental models stay read-only.

---

## Feature Inventory

### A. Verified & Working (on AL15G-52, BIOS `1.07.01RAC7`, EC `7.3`)
- **CPU, Memory & Storage Telemetry:** `/proc/stat`, `cpufreq`/`intel_pstate` EPP, `coretemp`/`nvme`/`acpitz` `hwmon`, `/proc/meminfo`, root filesystem usage.
- **Keyboard Backlight (`alg_rgb` DKMS):** ACPI `CLV0001` (`\_SB.DCHU` `_DSM 0x67`) via `/dev/alg_rgb` — 4-zone RGB color control (`0xf0`..`0xf3`, `0xf6`), 5-step brightness (`0..4`), power on/off/reset, sleep/resume persistence, and smooth software-frame effects (`flash`, `breath`, `cycle`, `wave`, `tempo`, `dance`, `random`).
- **Dual-Fan RPM Telemetry (`alg_fan` DKMS):** Read-only WMI `ABBC0F6D-8EA1-11D1-00A0-C90629100000` (`0x70`, `0x63`, `0x64`) exposing CPU & GPU fan RPM via `hwmon`.
- **Battery & FlexiCharger Charge Limits (`alg_fan` DKMS):** Battery telemetry (`BAT*`/`AC*`) and bounded charge thresholds (`10% <= start < stop <= 100%`, e.g. `40%–80%`, `60%–90%`) via WMBB `0x76` / `0x77`.
- **GPU Telemetry & PRIME Launcher:** `nvidia-smi` (`power.draw.average`/`instant`), D3cold runtime PM sleep guard, `switcheroo-control`, Integrated / Dynamic / Discrete PRIME app launcher.
- **Power Profiles & Quick Controls:** `power-profiles-daemon` (`Performance` / `Entertainment` / `Quiet`), KDE Screen Brightness D-Bus, PipeWire `wpctl` volume, KWin Night Light status.
- **Hardware Compatibility & Sanitized Reports:** Automatic `Verified` / `Experimental` / `Unsupported` detection and one-click sanitized Markdown export (`--diagnose`).

### B. Implemented Behind Safety Locks / Experimental Guards
- **Manual Fan Duty Control (`WMBB 0x68` / `0x69`):** Watchdog-guarded (`15 s` heartbeat auto-revert, `25%` minimum duty floor, `>= 85 °C` boost, `>= 90 °C` auto-revert), **disabled by default (`experimental_fan_write=0`)** until explicitly enabled by the user.
- **Other Acer ALG Models:** Read-only telemetry and standard Linux interfaces work; WMI/EC writes are automatically disabled on unverified DMI/BIOS combinations.

### C. Known Hardware Limitations
- **Per-Key RGB (`048D:8910` USB HID):** Not present on AL15G-52 hardware (zone-based `_DSM 0x67` only); honestly marked unsupported in UI.
- **Hardware Display MUX:** Internal `eDP-1` is wired directly to the iGPU on AL15G-52; Linux uses Optimus PRIME Render Offload.
- **Intel RAPL Package Power:** Kernel CVE-2020-8694 restricts `energy_uj` to `0400 root:root`; gracefully reported without running the GUI as root.

---

## Installation

### Option 1: Arch Linux / CachyOS (AUR Package — Ready for Publication)
Once published to the AUR, reinstallations on a fresh CachyOS system require only:

```bash
paru -S acer-control-centre
```

To build and install the AUR package locally from this repository right now:

```bash
# Prerequisites
sudo pacman -S --needed base-devel qt6-base qt6-svg dkms linux-cachyos-headers

# Build and install from packaging/arch/
git clone https://github.com/Soham-Barate/Acer-Control-Centre-Linux.git
cd Acer-Control-Centre-Linux/packaging/arch
# (For local testing before v1.0.0 tag is fetched, create a local tarball or use Option 2 below)
```

### Option 2: Manual Installation from Source / GitHub Release

```bash
# 1. Install build & runtime dependencies (CachyOS / Arch)
sudo pacman -S --needed base-devel qt6-base qt6-svg dkms linux-cachyos-headers

# 2. Clone the repository
git clone https://github.com/Soham-Barate/Acer-Control-Centre-Linux.git
cd Acer-Control-Centre-Linux

# 3. Build, test, and install the Qt6 desktop application (~/.local/bin)
./scripts/install.sh

# 4. Install the optional RGB keyboard DKMS driver (recommended on Acer ALG)
sudo bash drivers/alg-rgb/install-alg-rgb.sh

# 5. Install the optional Fan RPM & FlexiCharger DKMS driver (read-only fans by default)
sudo bash drivers/alg-fan/install-alg-fan.sh
```

> **Tip:** Log out and back in once after driver installation so `alg-rgb` group membership applies to your desktop session.

### Fresh CachyOS Reinstall Checklist
1. Install base dependencies: `sudo pacman -S --needed qt6-base qt6-svg dkms linux-cachyos-headers power-profiles-daemon switcheroo-control`
2. Install via `paru -S acer-control-centre` (once AUR is published) or `./scripts/install.sh` + driver scripts above.
3. Enable boot-time RGB restore: `sudo systemctl enable --now alg-rgb-restore.service`
4. Verify everything is healthy:
   ```bash
   acer-control-center --diagnose
   ./scripts/diagnose.sh
   ```

---

## Updating & Kernel Upgrade Resilience

- **Application updates:** Re-run `paru -Syu` (AUR) or `git pull && ./scripts/install.sh`. User settings in `~/.config/acer-control-center/config.json` are preserved.
- **Kernel updates:** DKMS automatically rebuilds `alg_rgb` and `alg_fan` for newly installed kernels (auto-detecting `LLVM=1` on Clang-built CachyOS kernels and GCC on standard Arch kernels).
- If a kernel upgrade fails to build a module, the GUI continues running safely and reports the exact recovery step in **Diagnostics**. Run:
  ```bash
  ./scripts/diagnose.sh
  sudo dkms autoinstall
  sudo modprobe alg_rgb alg_fan
  ```

---

## Uninstallation

Preview what will be removed before deleting anything:

```bash
./scripts/uninstall.sh --dry-run
```

Uninstall the desktop application (preserves `~/.config/acer-control-center/` and logs):

```bash
./scripts/uninstall.sh
# Add --purge to also remove user config & logs:
./scripts/uninstall.sh --purge
```

Uninstall the DKMS kernel drivers (if installed manually):

```bash
sudo bash drivers/alg-rgb/uninstall-alg-rgb.sh
sudo bash drivers/alg-fan/uninstall-alg-fan.sh
```

---

## Submitting Hardware Compatibility Reports

Own another Acer ALG model? Help validate support safely:

1. Run `acer-control-center --diagnose` (or click **Copy Sanitized Hardware Report** in the **Diagnostics** tab).
2. Open a [Hardware Compatibility Report](https://github.com/Soham-Barate/Acer-Control-Centre-Linux/issues/new?template=hardware_report.yml) on GitHub.
3. Never include serial numbers, UUIDs, or personal paths (the built-in generator strips all sensitive fields).

---

## Documentation & License

- [Hardware Compatibility Matrix](docs/COMPATIBILITY_MATRIX.md)
- [Safety Architecture](docs/SAFETY.md)
- [Troubleshooting & Recovery](docs/TROUBLESHOOTING.md)
- [Fan & EC Protocol](docs/FAN_PROTOCOL.md)
- [Reverse Engineering Notes](docs/REVERSE_ENGINEERING.md)
- [Contributing](CONTRIBUTING.md) · [Security Policy](SECURITY.md) · [Changelog](CHANGELOG.md)
- **License:** Userspace application (`GPL-2.0-or-later`), kernel drivers (`GPL-2.0-only`). See [LICENSE](LICENSE).
