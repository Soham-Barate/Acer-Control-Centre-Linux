# `alg_fan` — Native Linux WMI Fan & FlexiCharger Driver (Acer ALG AL15G-52)

Minimal DKMS kernel module verified against **Acer ALG AL15G-52** (`Insyde 1.07.01RAC7`, `EC 7.3`) decompiled ACPI DSDT (`\_SB_.WMI.WMBB`, GUID `ABBC0F6D-8EA1-11D1-00A0-C90629100000`).

## Safety & Capabilities
- **Fan Telemetry (`0x70`, `0x63`, `0x64`):** Always active read-only (`fan1_input`, `fan2_input`, `pwm1`, `pwm2`, `state`, `raw_debug`).
- **Manual Fan Control (`0x68` / `0x69`):** Read-only (`experimental_fan_write=0`) by default. Pass `--enable-fan-write` to `install-alg-fan.sh` (or `modprobe alg_fan experimental_fan_write=1`) to unlock watchdog-guarded (`15s` auto-revert, `25%` min floor) fan PWM writes.
- **Battery FlexiCharger (`0x77` read / `0x76` write):** Bounded `10 <= start < stop <= 100` (`flexicharger_state`, `flexicharger_config`, `charge_control_enable`, `charge_control_start_threshold`, `charge_control_end_threshold`). Enabled cleanly via `alg-rgb` udev permissions.

## Build Check (Non-Root)
```bash
make -C drivers/alg-fan/kernel KDIR=/lib/modules/$(uname -r)/build LLVM=1
```

## Install (Requires `sudo`)
```bash
# Safe Read-Only Fans + FlexiCharger Battery Limit:
sudo bash drivers/alg-fan/install-alg-fan.sh

# Or also enable watchdog-guarded Manual Fan Control:
sudo bash drivers/alg-fan/install-alg-fan.sh --enable-fan-write
```

## Verify on Live Hardware
```bash
cat /sys/class/hwmon/hwmon*/flexicharger_state
cat /sys/class/hwmon/hwmon*/raw_debug
```
