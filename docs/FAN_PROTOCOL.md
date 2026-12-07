# Acer ALG AL15G-52 Fan & EC Protocol Specification (`1.07.01RAC7` / EC `7.3`)

Reverse-engineered directly from:
1. Live decompiled ACPI DSDT (`dsdt.dsl`) on **Acer ALG AL15G-52** (`Aspire Lite AL15G-52`, Insyde BIOS `1.07.01RAC7`, EC `7.3`).
2. Windows `InsydeDCHU.dll` (`GetDCHU_Data_Integer`, `GetDCHU_Data_Buffer`, `SetDCHU_Data`), `GetProductdll.dll` (`E:\clevo\藍天程式\GetProductdll`), and Clevo ODM WMI/EC conventions.

---

## 1. Firmware Transport Layers

BIOS `1.07.01RAC7` exposes identical underlying Embedded Controller (`EC`) commands across **two** ACPI entry points:

| Transport | ACPI Path / ID | Concurrency Lock | Argument Wrapping |
|---|---|---|---|
| **ACPI WMI (`WMBB`)** | `\_SB_.WMI.WMBB(Arg0=0, Arg1=method_id, Arg2=arg)`<br>GUID: `ABBC0F6D-8EA1-11D1-00A0-C90629100000` | Acquires `^^PC00.LPCB.EC.PATM` around the full `GCMD`/`SCMD`/`CC20` call | Flat integer / buffer (`Arg2`) |
| **ACPI `_DSM` (`DCHU`)** | `\_SB_.DCHU._DSM(Arg0=UUID, Arg1=0, Arg2=func, Arg3=pkg)`<br>HID: `CLV0001`, UUID: `93f224e4-fbdc-4bbf-add6-db71bdc0afad` | `ECMD` acquires `PATM` per individual EC command | 1-element `Package` wrapping `Buffer` |

Because multi-step read commands (`0x63` Fan 1 Info, `0x70` Fan 1/2 RPM) invoke `ECMD` twice sequentially, **`\_SB_.WMI.WMBB`** (`ABBC0F6D-8EA1-11D1-00A0-C90629100000`) is the preferred Linux kernel binding (`PATM` held across the full transaction), and is currently unbound on stock CachyOS.

### EC Mailbox (`EC81`) & H2RAM (`RAM`) Regions (`dsdt.dsl:100627-100999`)
- **H2RAM `OperationRegion (RAM, SystemMemory, 0xFE0B0100, 0x0100)`**:
  - `0xCE` (`DUT1`, 8-bit) — Fan 1 duty
  - `0xCF` (`DUT2`, 8-bit) — Fan 2 duty
  - `0xD0..0xD1` (`RPM1`, 16-bit) — Fan 1 tach / RPM
  - `0xD2..0xD3` (`RPM2`, 16-bit) — Fan 2 tach / RPM
  - `0xD4..0xD5` (`RPM4`, 16-bit) — Fan 4 tach / RPM
  - `0xE0..0xE1` (`RPM3`, 16-bit) — Fan 3 tach / RPM
- **EC Mailbox `OperationRegion (EC81, EmbeddedControl, 0x00, 0xFF)`**:
  - `0xF8` (`FCMD`), `0xF9` (`FDAT`), `0xFA` (`FBUF`), `0xFB` (`FBF1`), `0xFC` (`FBF2`), `0xFD` (`FBF3`)
  - `ECMD(buf)`: writes `FDAT..FBF3`, issues `FCMD`, stalls optional microseconds (`arg[1] & 0x7F`), and when `(arg[1] & 0x80)` returns 6-byte `[FCMD, FDAT, FBUF, FBF1, FBF2, FBF3]`.

---

## 2. Verified Read-Only Commands (`GCMD` & `PK0C`)

| Command | Name | DSDT Lines | Underlying `ECMD` Sequence | Return Value Encoding |
|---|---|---|---|---|
| `0x70` | `GetFan12RPM` | `96652`, `106143` | 1. `ECMD([0x02, 0x80, 0xC0, 0x03])` → `fan1_raw = (res[2] << 8) \| res[3]`<br>2. `ECMD([0x02, 0x80, 0xC0, 0x04])` → `fan2_raw = (res[1] << 8) \| res[2]` | 32-bit `((fan2_raw << 16) \| fan1_raw)` |
| `0x63` | `Fan1Info` | `96525`, `106016` | 1. `ECMD([0x02, 0x85, 0xC0, 0x02])` → `b1 = res[4]`<br>2. `ECMD([0x02, 0x85, 0xC0, 0x03])` → `b0 = res[1]`, `b2 = res[4]` | 24-bit `(b2 << 16) \| (b1 << 8) \| b0` (`b2`: Fan 1 duty `0..255`, `b1`: remote °C, `b0`: local °C) |
| `0x64` | `Fan2Info` | `96566`, `106057` | `ECMD([0x02, 0x80, 0xC0, 0x00])` → `(res[1] << 16) \| (res[2] << 8) \| res[3]` | 24-bit `(duty2 << 16) \| (remote2 << 8) \| local2` |
| `0x6E` | `Fan3Info` | `96595`, `106086` | `ECMD([0x02, 0x80, 0xC0, 0x01])` → `(res[1] << 16) \| (res[2] << 8) \| res[3]` | 24-bit Fan 3 tuple |
| `0x0C` | `PK0C` (`CC20`) | `102311`, `103500` | Snapshots `EC.RPM1..3`, battery V/R, and `ECMD 0xC0 0x00..0x03` | 256-byte buffer (`[2..3]=RPM1`, `[4..5]=RPM2`, `[6..7]=RPM3`, `[16..24]=0xC0` bytes) |

### RPM Conversion & Live Calibration (Verified on `hwmon4`)
- Live `alg_fan` module telemetry on **Acer ALG AL15G-52** confirmed Clevo EC `7.x` tachometer period encoding in `0x70`:
  $$\text{RPM} = \begin{cases} 0 & \text{raw} = 0 \\ \lfloor 2156220 / \text{raw} \rfloor & \text{raw} > 0 \end{cases}$$
- Measured live samples on `/sys/class/hwmon/hwmon4`:
  - `cmd70 = 0x03c603c9` (`raw_fan1 = 969` -> `2225 RPM`, `raw_fan2 = 966` -> `2232 RPM`) and next sample `cmd70 = 0x03c703c6` (`966` -> `2232 RPM`, `967` -> `2229 RPM`), confirming two independent live tachometers and `2156220 / raw` scaling.
  - `cmd63 = 0x322f47` (`duty1 = 50/255`, `remote1 = 47 °C`), `cmd64 = 0x143047` (`duty2 = 20/255`, `remote2 = 48 °C`).
  - `PK0C` (`RPM1..3`) stores big-endian `be16` values (`0xc903` == swapped `0x03c9 = 969`).
- `/sys/module/alg_fan/parameters/rpm_mode` (`0` default = `2156220/raw`, `1` = direct raw) and `raw_debug` remain exposed for diagnostics.

---

## 3. Manual Fan Write Commands (`SCMD` — Locked Until Approved)

| Command | Name | DSDT Lines | Input (`ARGS`, 32-bit LE) | Underlying `ECMD` Mailbox Writes |
|---|---|---|---|---|
| `0x68` | `SetFanDuty` | `97477`, `106970` | `byte 0 = fan1_duty`, `byte 1 = fan2_duty`, `byte 2 = fan3_duty`, `byte 3 = fan4_duty` | Issues 4 calls: `ECMD([0x03, 0x00, 0xC1, 0x01..0x04, duty])` |
| `0x69` | `SetFanAutoDuty` | `97512`, `107005` | Bitmask (`bit 0 = Fan 1`, `bit 1 = Fan 2`, `bit 2 = Fan 3`, `bit 3 = Fan 4`) | For each set bit `n ∈ {1..4}`: `ECMD([0x03, 0x00, 0xC1, 0xFF, n])` |
| `0x6A` | *(Not a fan command)* | `107047` | `(arg_hi << 8) \| arg_lo` | Calls `ECMD([0x03, 0x00, 0xBA, hi, lo])` — **quarantined** (reason why blind `0x68..0x6A` scans caused EC lockups on AL15G-53) |

> [!IMPORTANT]
> Note carefully: calling `SCMD 0x68` with `ARGS = 0x00000000` writes **0% duty to all 4 fan channels**, stalling the fans! That is a second major reason experimental writes without duty validation are dangerous.

---

## 4. Mandatory Multi-Layer Safety Architecture

1. **Default Read-Only Kernel Module (`alg_fan.ko`):**
   - `experimental_fan_write` module parameter defaults to `false` (`0`, permissions `0444`).
   - When `false`, **zero `SCMD 0x68/0x69` ACPI calls can execute**, and `pwm1`/`pwm2`/`pwm1_enable` are strictly `0444` (read-only).
2. **Minimum Duty Floor & Rejection of Zero-Stall:**
   - When writes are explicitly unlocked (`experimental_fan_write=1`), allowed manual duties are clamped/validated to **`25%–100%` (`64..255` raw)**; `0%` fan-stop is rejected with `-EINVAL`.
3. **In-Kernel Heartbeat Watchdog (`15 seconds`):**
   - Any manual duty write arms a kernel `delayed_work` timer. If userspace crashes, freezes, or exits without refreshing within 15 seconds, the kernel module automatically invokes `SCMD 0x69 (0x0F)` to restore Firmware Auto mode.
4. **Module Removal & Reboot/Shutdown Hook:**
   - `alg_fan_remove()` and `alg_fan_shutdown()` automatically restore `SCMD 0x69 (0x0F)` whenever manual override was active.
5. **Userspace Thermal Failsafe & Lock (`FanController` / `CoolingManager`):**
   - `CoolingManager::isManualFanControlAllowed()` defaults to `false`.
   - At `>= 85 °C` (`Warm -> High` threshold), userspace enforces a minimum **`80%` (`204/255`)** floor on any manual fan setting.
   - At `>= 90 °C`, userspace immediately invokes **Emergency Revert to Firmware Auto (`0x69`)** and suspends manual control until temperatures drop back safely.
