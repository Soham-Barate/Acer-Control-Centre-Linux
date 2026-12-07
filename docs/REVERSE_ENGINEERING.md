# Hardware & Software Reverse Engineering Report (REA)

**Target System:**
- **Manufacturer / Model:** Acer ALG AL15G-52 (`product_name`: `Acer ALG AL15G-52`, `board_name`: `Aspire Lite AL15G-52`)
- **CPU / iGPU:** Intel Core i5-12450H / Intel UHD Graphics (Alder Lake-P, `0x8086:0x46a3`)
- **dGPU:** NVIDIA GeForce RTX 3050 6GB Laptop GPU (`0x10de:0x25ac`, Driver `620.73.04`)
- **Firmware:** Insyde Corp. BIOS `1.07.01RAC7`, EC Firmware Release `7.3`
- **OS:** CachyOS Linux (`7.3.6-3-cachyos`), KDE Plasma 6, Wayland

---

## 1. Analyzed Artifacts

Inspected vendor Windows installation packages as a private reverse-engineering reference (no proprietary binaries or resources are redistributed in this repository):

1. `CC40.exe` + `manual/1/manual.pdf` — Windows Control Center Style 1 layout & specifications (System dial, Fan speed control, Memory/Storage rings, GPU Switch, Configuration Brightness/Volume/Blue-light filter, LED Keyboard)
2. `KBLED.dll`, `ControlGPU.exe`, `DataAddress.dll`, `FnKey.exe`, `powerlife.dll`
3. `DCHUService.exe`, `InsydeDCHU.dll`, `AcpiBridge.sys`, `AcpiBridge1.sys`, `acpibridge.inf`, `acpibridge1.inf`
4. `GetProductdll.dll`, `LaunchFnkey.exe`, `CClnk.exe`, `HKKbdFltr.sys`, `HKMouFltr.sys`
5. Open-source hardware research checked against this laptop's exact ACPI interface: `chiragkoyande/luma-alg_rgb` and `24kaushik/alg-cli`

---

## 2. Observed Findings

### 2.1 ODM Architecture & Control Center Style 1 UI
- `GetProductdll.dll` (`E:\clevo\藍天程式\GetProductdll\...`) and `HKKbdFltr.inf` (`Clevo.keyboardMouseFilter_6h6z29zh29qx0`) confirm **Acer ALG AL15G-52** uses a **Clevo ODM / Insyde Software** platform.
- `CC40/manual/1/manual.pdf` documents Style 1 dark obsidian + electric cyan layout: top `Performance | Entertainment | Quiet` selector, interactive CPU/GPU dual-arc dial, FAN speed control (`Auto` / `Noiseless` / `Max` / `Custom`), Memory/Storage ring gauges, GPU Switch, Brightness/Volume/Blue light filter sliders, and LED Keyboard pages.

### 2.2 Insyde `DCHUService.exe` & `_DSM` Command Dispatch Table
Reverse engineering `InsydeDCHU.dll` + `DCHUService.exe` (`ExecuteWMI`) established:
- Windows communicates through `\_SB_.DCHU` (`CLV0001`) using ACPI `_DSM` UUID `93f224e4-fbdc-4bbf-add6-db71bdc0afad`.
- `DCHUService.exe` `ExecuteWMI` maps WMI command codes (`WMI_CMD`), including:
  - `0x63` (`Fan1Info`), `0x64` (`Fan2Info`)
  - `0x67` (`SetKBLED` — 4-byte `[G, R, B, zone]` packet for keyboard zone lighting & effects)
  - `0x68` (`SetFanDuty`), `0x69` (`SetFanAutoDuty`), `0x70` (`GetFan12RPM`)
  - `0x77` (`GetChargingStatus`), `0x79` (`SystemControlFunction`), `0x7a` (`BiosSpecialFeature`)

### 2.3 Keyboard RGB (`CLV0001` `_DSM` function `0x67`)
- Confirmed on Acer ALG AL15G-52 via `luma-alg_rgb` and our Windows `KBLED.dll`/`DCHUService.exe` cross-check:
  - Transport: `\_SB.DCHU` (`CLV0001`) `_DSM` UUID `93f224e4-fbdc-4bbf-add6-db71bdc0afad`, command `0x67` with 4-byte `[G, R, B, zone]`.
  - Zones supported: `0xF0`–`0xF6`. Brightness levels `0..4` map to `{0x00, 0x2F, 0x5F, 0x8F, 0xBF}`.
  - Per-key ITE USB HID (`048D:8910`) is absent on AL15G-52 (zone-RGB only).
  - CachyOS `7.3.6-3-cachyos` kernel is Clang-built (`23.1.5`); compiling `alg_rgb.ko` (`321K`) succeeds cleanly when passing `LLVM=1` (fixed in [`drivers/alg-rgb/dkms.conf`](../drivers/alg-rgb/dkms.conf)).
  - Staged cleanly in [`drivers/alg-rgb/`](../drivers/alg-rgb/) for optional user-authorized installation (`sudo bash drivers/alg-rgb/install-alg-rgb.sh`).

### 2.4 Hybrid Display / GPU Switch Topology
- Inspected Linux DRM connectors in `/sys/class/drm`: `eDP-1` is wired directly to `card1` (`0x8086` Intel UHD Graphics). `card2` (`0x10de` RTX 3050) exposes only `card2-DP-2` (no hardware MUX on the internal panel).
- Therefore, GPU switching on Linux operates via **Hybrid PRIME Render Offload** (`switcheroo-control` / `__NV_PRIME_RENDER_OFFLOAD=1`), plus eco polling policy (`Integrated` mode avoids waking D3cold dGPU).

### 2.5 Live `DSDT` / `WMBB` / EC `7.3` Verification (`1.07.01RAC7`)
The live system ACPI DSDT (`1.07.01RAC7`) was extracted and decompiled (`iasl -d`), revealing the complete Embedded Controller (`\_SB.PC00.LPCB.EC`) and WMI (`\_SB.WMI.WMBB` / `\_SB.DCHU._DSM`) implementation:
- Both `WMBB` (`ABBC0F6D-8EA1-11D1-00A0-C90629100000`) and `DCHU._DSM` (`CLV0001`, UUID `93f224e4-...`) execute identical ACPI control methods (`GCMD`, `SCMD`, `CC20`, `CC30`). **`WMBB` is preferred** for fan commands because `WMBB` acquires mutex `^^PC00.LPCB.EC.PATM` around multi-step `ECMD` calls (`0x70`, `0x63`).
- **Fan RPM & Info (`0x70`, `0x63`, `0x64`, `0x6E`, `0x0C`):**
  - `0x70` (`ECMD 0xC0 0x03/0x04`): returns `(fan2_raw << 16) | fan1_raw` (`fan1` CPU, `fan2` GPU; Clevo tach divisor `2156220 / raw` vs raw RPM selectable in `alg-fan` `rpm_mode` until live hardware sample confirmation).
  - `0x63` / `0x64` (`ECMD 0xC0 0x02/0x03`, `0x00`): returns `(duty_raw << 16) | (remote_temp << 8) | local_temp`.
  - `0x0C` (`PK0C`): 256-byte live telemetry snapshot containing `RPM1`/`RPM2`/`RPM3` and temperatures.
- **Manual Fan Duty (`0x68`, `0x69`) & `0x6A` Safety Note:**
  - `0x68` (`SCMD 0x68`, packed `[fan4:8 | fan3:8 | fan2:8 | fan1:8]`): writes `ECMD 0xC1 0x01..0x04` per fan byte.
  - `0x69` (`SCMD 0x69`, bitmask): restores Firmware Automatic Fan Control (`ECMD 0xC1 0xFF`).
  - `0x6A` on this DSDT executes unrelated `ECMD 0xBA` (`BFUC`/`BFLG`), explaining `luma-alg_rgb`'s quarantine note on `0x68..0x6A`.
  - Full register maps, mutex traces, and thermal watchdog guarantees are documented in [`FAN_PROTOCOL.md`](FAN_PROTOCOL.md).
- **Battery FlexiCharger (`0x76`, `0x77`):**
  - DSDT maps FlexiCharger read/write controls via `0x76` / `0x77` (`BSCP`, `BTCP`, `BAEE`). Intentionally kept disabled/locked in Linux UI for battery longevity/safety.
- **Keyboard RGB Effects (`0x67` + `0xCA`):**
  - Hardware controller accepts 4-byte `_DSM 0x67` color/zone packets (`[G, R, B, zone]`) and brightness levels (`0..4`), plus `0xCA` brightness/reset paths; Windows `CC40.exe` / `KBLED.dll` drives dynamic animations (`cycle`, `breath`, `wave`, `tempo`, `dance`, `random`, `flash`) in software. `RgbController` implements a real ~24 FPS `0xCA` software-frame animation engine with speed slider (`1..100%`).

---

## 3. Summary of Capabilities
- **Active & Verified Live:** `coretemp` / `nvme` / `acpitz` `hwmon`, `/proc/stat`, `/proc/meminfo`, `QStorageInfo::root()`, `nvidia-smi` (`power.draw.average`/`instant`), `runtime_status` D3cold check, `switcheroo-control`, `power-profiles-daemon`, `BAT0`/`AC`, KDE `Solid.PowerManagement` Brightness D-Bus, PipeWire `wpctl` Volume, KWin `NightLight`, `RgbController` `/dev/alg_rgb` (`0x67`/`0xCA` static zones, brightness, power, reset, and smooth software-frame effects), and read-only dual-fan telemetry via `alg_fan` (`ABBC0F6D-...` `WMBB` `0x70`/`0x63`/`0x64` -> `hwmon4`: `2232 RPM` / `2229 RPM` confirmed with `2156220 / raw` tach scaling).
- **Implemented & Safety Locked:** Manual fan duty writes (`0x68`/`0x69` UI/backend/kernel paths wired & watchdog-guarded behind `experimental_fan_write=1`, disabled by default with `experimental_fan_write=0`) and FlexiCharger battery limit writes (`0x76`/`0x77`).
