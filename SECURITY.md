# Security Policy

## Hardware & Privilege Model

Acer Control Centre Linux is designed around **least-privilege execution**:

- **The Qt6 GUI (`acer-control-center`) never runs as `root`.**
- Screen brightness, Night Light, audio volume, and power profiles are delegated to standard desktop/system D-Bus services (`org.kde.Solid.PowerManagement`, `org.kde.KWin.NightLight`, PipeWire `wpctl`, `power-profiles-daemon`).
- Application launching uses `QProcess::splitCommand` and `QProcess::startDetached` directly without invoking a shell.
- Hardware access via `/dev/alg_rgb` and `alg_fan` sysfs attributes is gated by `udev` seat ACLs (`uaccess` / `alg-rgb` group), kernel-enforced bounds checks, and read-only-by-default fan controls (`experimental_fan_write=0`).

## Reporting a Vulnerability

If you discover a security or hardware-safety issue (for example, an unguarded EC/WMI write, unsafe privilege escalation, udev permission leak, or command injection):

- **Do not** disclose exploit details or unsafe EC register write payloads in a public issue before mitigation.
- Report privately via GitHub Security Advisories on `Soham-Barate/Acer-Control-Centre-Linux` or open a minimal contact issue without exploit details requesting a private channel.

Include:
1. Affected component (`acer-control-center`, `alg_rgb`, `alg_fan`, packaging, or scripts)
2. Laptop model, BIOS/EC version, and kernel version
3. Reproduction steps and expected safe behavior
