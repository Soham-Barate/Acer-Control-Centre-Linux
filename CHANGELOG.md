# Changelog

All notable changes to **Acer Control Centre Linux** are documented in this file.

## [1.0.3] - 2026-12-07

### Fixed
- Pass `safe.directory` to `git archive` inside GitHub Actions `archlinux:base-devel` CI and release containers.

## [1.0.2] - 2026-12-07

### Fixed
- Enforce write permission-bit checks in `HardwareCapabilities::isEffectivelyWritable()` so read-only (`0444`) sysfs nodes remain accurately detected even when running as UID 0 (e.g., containers or `sudo --diagnose`).

## [1.0.1] - 2026-12-07

### Fixed
- Track `drivers/alg-rgb/kernel/alg_rgb.c` and `drivers/alg-rgb/kernel/Makefile` in Git by removing the legacy nested `drivers/alg-rgb/kernel/.gitignore`.
- Dynamically read `pkgver` in GitHub Actions CI and sync DKMS `PACKAGE_VERSION` inside `packaging/arch/PKGBUILD`.

## [1.0.0] - 2026-12-07

### Added
- Native C++20 / Qt6 desktop application (`acer-control-center`) with 8 sections: System Overview, LED Keyboard, FlexiCharger Battery, Cooling, GPU Manager, Power Modes, Settings, and Diagnostics.
- Hardware compatibility abstraction (`HardwareCapabilities`) classifying `Verified` (`Acer ALG AL15G-52`, Insyde `1.07.01RAC7`, EC `7.3`), `Experimental` (other Acer ALG / Clevo ACPI models), and `Unsupported` systems with graceful fallback.
- Privacy-safe hardware report export (`--diagnose` CLI flag and **Copy Sanitized Hardware Report** button in Diagnostics).
- Original vector SVG icon set (`assets/icons/`) and pure `QPainter` high-DPI gauges (`HeroDualArcDial`, `SegmentedMeterBar`, `HatchedSliderWidget`, `RingGaugeWidget`, `ArcGaugeWidget`).
- DKMS kernel modules (`alg_rgb` for `CLV0001` `_DSM 0x67` RGB zones, `alg_fan` for WMBB `ABBC0F6D` fan RPM telemetry and FlexiCharger `0x76`/`0x77`) with automatic Clang (`LLVM=1`) vs GCC kernel detection and DMI model guards.
- Split Arch Linux / AUR packaging (`packaging/arch/PKGBUILD`, `.SRCINFO`, `sysusers.d`, `tmpfiles.d`, `.install`) and GitHub Actions Arch Linux CI & release workflows.
- Dry-run-capable installation, uninstallation, and diagnostic recovery scripts (`scripts/install.sh`, `scripts/uninstall.sh`, `scripts/diagnose.sh`).
