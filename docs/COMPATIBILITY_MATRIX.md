# Hardware & Feature Compatibility Matrix

## 1. Laptop Model Compatibility

| Model | DMI / Firmware | Compatibility Tier | Enabled Capabilities |
|---|---|---|---|
| **Acer ALG AL15G-52** (`Aspire Lite AL15G-52`) | Insyde BIOS `1.07.01RAC7`, EC `7.3` | **Verified** | Full telemetry, `alg_rgb` zone RGB (`_DSM 0x67`), `alg_fan` RPM telemetry, `FlexiCharger` (`0x76`/`0x77`), PRIME GPU switcher, Power Profiles |
| **Acer ALG AL15G-52** (other BIOS/EC revisions) | Other BIOS / EC versions | **Experimental** | Standard Linux telemetry + `alg_rgb` (if `CLV0001` present); `alg_fan` defaults to read-only until verified |
| **Other Acer ALG models** (e.g. `AL15G-53`, `AL16G-*`) | Unverified BIOS / EC | **Experimental** | Standard Linux telemetry + `power-profiles-daemon` + PRIME GPU; EC/WMI writes disabled by default (`alg_fan` forces read-only) |
| **Non-Acer / Generic Linux Laptops** | Any | **Unsupported** | Graceful fallback: CPU, RAM, NVMe, GPU, Battery, and Power Profile monitoring only; Acer drivers do not bind |

> Want your Acer ALG model added to **Verified**? Run `acer-control-center --diagnose` and submit a Hardware Compatibility Report!

---

## 2. Feature Matrix (Verified on AL15G-52, BIOS `1.07.01RAC7`, EC `7.3`)

| Feature | Linux Backend | Verification Status | Default State |
|---|---|---|---|
| **CPU & Thermal Telemetry** | `/proc/stat`, `cpufreq`, `hwmon` (`coretemp`, `nvme`, `acpitz`) | **Verified** | Active |
| **CPU Package Power (RAPL)** | `/sys/class/powercap/intel-rapl:0/energy_uj` (`0400 root:root`) | **Verified restricted** | Graceful message (no root GUI) |
| **Memory & Storage Rings** | `/proc/meminfo`, `QStorageInfo::root()` | **Verified** | Active |
| **Screen Brightness & Volume** | KDE `Solid.PowerManagement` D-Bus, PipeWire `wpctl`, KWin `NightLight` | **Verified** | Active |
| **Keyboard Zone RGB & Effects** | `alg_rgb` DKMS (`/dev/alg_rgb`, `CLV0001 _DSM 0x67`) + software animation loop | **Verified** | Active when `alg_rgb` installed |
| **Per-Key RGB (`048D:8910`)** | Absent on AL15G-52 | **Verified absent** | Disabled & honestly labeled |
| **Dual-Fan RPM Telemetry** | `alg_fan` DKMS (`WMBB ABBC0F6D`, `0x70`/`0x63`/`0x64` -> `hwmon`) | **Verified** | Active (read-only) |
| **Manual Fan Duty (`0x68`/`0x69`)** | `alg_fan` `experimental_fan_write=1` + 15 s watchdog + 25% min floor | **Implemented & Watchdog-Guarded** | **Safety-Locked (`0` by default)** |
| **GPU Telemetry & PRIME** | `nvidia-smi` (`power.draw.average`), D3cold PM guard, `switcheroo-control` | **Verified** | Active |
| **Hardware Display MUX** | `eDP-1` wired to iGPU (`card1`); no MUX on dGPU | **Verified absent** | PRIME Render Offload |
| **Performance Profiles** | `power-profiles-daemon` D-Bus + CPU EPP | **Verified** | Active |
| **Battery & FlexiCharger** | `/sys/class/power_supply/BAT*` + `alg_fan` WMBB `0x76`/`0x77` | **Verified** | Active when `alg_fan` installed |
