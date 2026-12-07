# Safety Architecture & Non-Negotiable Guarantees

## 1. Fan RPM Monitoring & Manual Fan Safety Architecture
- Live DSDT decompilation (`1.07.01RAC7`, EC `7.3`, detailed in [`FAN_PROTOCOL.md`](FAN_PROTOCOL.md)) verified `\_SB_.WMI.WMBB` (`ABBC0F6D-8EA1-11D1-00A0-C90629100000`) commands:
  - Read-only telemetry: `0x70` (`GetFan12RPM`), `0x63` (`Fan1Info`), `0x64` (`Fan2Info`), `0x6E` (`Fan3Info`), `0x0C` (`PK0C` telemetry block).
  - Write commands: `0x68` (`SetFanDuty`, 4 packed bytes) and `0x69` (`SetFanAutoDuty`). Command `0x6A` is non-fan (`ECMD 0xBA`), confirming why unguarded `0x68..0x6A` probes are unsafe.
- **Two-Stage Gate:**
  1. `drivers/alg-fan/` installs in **strictly read-only telemetry mode by default** (`experimental_fan_write=0`), exposing `fan1_input`, `fan2_input`, `pwm1`, `pwm2`, `pwm1_enable`, `rpm_mode`, and `raw_debug` under `hwmon` without issuing any EC writes.
  2. Manual fan writes (`0x68`/`0x69`) remain **locked** in both kernel (`experimental_fan_write=0`) and userspace (`CoolingManager::isManualFanControlAllowed() == false`, `FanController::applyManualDutyPercent` refuses writes unless `experimental_fan_write=1` + writable `pwm*` nodes are explicitly enabled). When explicitly unlocked, the kernel enforces a **15-second dead-man watchdog**, a **25% (`PWM >= 64`) minimum non-zero duty floor**, **>= 80% cooling floor at >= 85 °C**, and **automatic `0x69` Firmware Auto revert at >= 90 °C** and on module unload.

## 2. FlexiCharger Battery Charge Limits (`0x76` / `0x77`)
- Live DSDT `1.07.01RAC7` confirmed `\_SB_.WMI.WMBB` `GCMD 0x77` reads `(BTCP << 16) | (BSCP << 8) | (BAEE >> 1)` and `SCMD 0x76` commits custom start (`BSCP`) & stop (`BTCP`) thresholds + enable flag (`BAEE << 1`) via `ECMD 0xCB` + `Notify(BAT0, 0x80)`.
- `drivers/alg-fan/` exposes strictly bounds-checked FlexiCharger sysfs controls (`10% <= start <= 95%`, `20% <= stop <= 100%`, `start < stop`), rejecting out-of-range or inverted values in-kernel with `-EINVAL` and mirroring validation in `BatteryController::validateThresholds`.

## 3. Safe Keyboard Backlight Enablement (`alg-rgb`)
- `CLV0001` `_DSM` function `0x67` (`[G, R, B, zone]`) was cross-verified between Windows `KBLED.dll`/`DCHUService.exe` and `luma-alg_rgb`.
- Sources in `drivers/alg-rgb/` enforce bounds checking in-kernel and build against CachyOS Clang kernel `7.3.6-3-cachyos` using `LLVM=1`.
- The GUI (`RgbController`) validates all ranges (`RGB 0..255`, brightness `0..4`, zones `0xf0..0xf6`, documented effects) and never touches unprivileged users' hardware when `/dev/alg_rgb` is absent or read-only.

## 4. Least-Privilege Execution
- The GUI runs strictly as the desktop user — **never as `root`**.
- Screen brightness uses KDE D-Bus (`org.kde.Solid.PowerManagement`), audio volume uses PipeWire (`wpctl`), power profiles use `power-profiles-daemon`, and app launching uses `QProcess::splitCommand` + `QProcess::startDetached` (no shell injection).
- System driver staging (`drivers/alg-rgb/install-alg-rgb.sh`) and optional `DSDT` extraction require explicit user `sudo` execution.
