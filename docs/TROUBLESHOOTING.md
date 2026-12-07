# Troubleshooting & Failure Recovery Guide

## 1. Quick Diagnostics

Run the built-in diagnostic commands first:

```bash
acer-control-center --diagnose
./scripts/diagnose.sh
```

---

## 2. Recovery After a CachyOS / Arch Kernel Update

If `alg_rgb` or `alg_fan` stops working after a kernel update:

1. **Check whether kernel headers and DKMS modules are built for the running kernel:**
   ```bash
   uname -r
   ls -d "/lib/modules/$(uname -r)/build"
   dkms status
   ```
2. **If headers are missing**, install the matching headers package:
   ```bash
   # CachyOS default kernel:
   sudo pacman -S --needed linux-cachyos-headers
   # Standard Arch kernel:
   sudo pacman -S --needed linux-headers
   ```
3. **Rebuild and reload the DKMS modules:**
   ```bash
   sudo dkms autoinstall
   sudo modprobe alg_rgb
   sudo modprobe alg_fan
   ```
4. **Inspect kernel logs if a module failed to build or bind:**
   ```bash
   dmesg | grep -E "alg_rgb|alg_fan|alg-rgb|alg-fan"
   cat /var/lib/dkms/alg-rgb/*/build/make.log 2>/dev/null || true
   cat /var/lib/dkms/alg-fan/*/build/make.log 2>/dev/null || true
   ```

The desktop GUI preserves all other telemetry (CPU, GPU, RAM, Battery, Power Profiles) even if a kernel module fails to load.

---

## 3. Keyboard Backlight Shows "Module Not Loaded" or "Read-Only"

- **Module not loaded:** Install `acer-control-centre-dkms` (AUR) or run:
  ```bash
  sudo bash drivers/alg-rgb/install-alg-rgb.sh
  ```
- **Permission denied on `/dev/alg_rgb`:** Verify group membership and udev seat ACLs:
  ```bash
  groups
  ls -la /dev/alg_rgb
  sudo usermod -aG alg-rgb "$USER"
  ```
  Log out and back in if you were just added to the `alg-rgb` group.

---

## 4. NVIDIA GPU Shows "Suspended (D3cold)" or "Integrated GPU only"

- **Cause:** To preserve battery, **Avoid waking suspended discrete GPU during telemetry polls** pauses `nvidia-smi` whenever `/sys/bus/pci/devices/*/power/runtime_status` is `suspended`, and **Quiet** mode locks GPU Switch to Integrated GPU only.
- **Fix:** Switch **Power Mode** to **Entertainment** or **Performance**, or choose **Dynamic (PRIME)** in **GPU Switch**.

---

## 5. Why Does GPU Switch Say "No Hardware MUX"?

On AL15G-52, `/sys/class/drm/` shows the internal `eDP-1` panel is physically wired to the Intel iGPU. Linux therefore uses Optimus **PRIME Render Offload** (`__NV_PRIME_RENDER_OFFLOAD=1` / `switcherooctl`) rather than reboot-level display MUX switching.

---

## 6. Fan Control Locked or FlexiCharger Unavailable

- **Read-only fan safety lock:** `alg_fan` loads with `experimental_fan_write=0` by default to prevent accidental zero-duty fan stalls (`0x68`).
- **Unlocking FlexiCharger (and optional watchdog-guarded manual fan control):**
  ```bash
  # Safe Read-Only Fans + FlexiCharger Battery Limit:
  sudo bash drivers/alg-fan/install-alg-fan.sh

  # Or also enable watchdog-guarded Manual Fan Control (15s auto-revert, 25% floor):
  sudo bash drivers/alg-fan/install-alg-fan.sh --enable-fan-write
  ```
- **Inspect live hwmon attributes:**
  ```bash
  grep -H . /sys/class/hwmon/hwmon*/name /sys/class/hwmon/hwmon*/fan*_input /sys/class/hwmon/hwmon*/flexicharger_state 2>/dev/null
  ```

---

## 7. CPU Package Power Shows "Restricted (root-only intel-rapl energy_uj)"

Linux kernel CVE-2020-8694 mitigation sets `/sys/class/powercap/intel-rapl:0/energy_uj` to `0400 root:root`. This is normal non-root security behavior; the GUI intentionally never runs as `root`.

---

## 8. Configuration & Log Locations

- **Config:** `~/.config/acer-control-center/config.json`
- **Logs:** `~/.local/state/acer-control-center/app.log`
