# `alg_rgb` — Native Linux ACPI Keyboard Lighting Driver & CLI

Kernel DKMS driver (`alg_rgb.ko`) and CLI (`alg-rgb`) for Acer ALG laptops exposing ACPI `CLV0001` (`\_SB.DCHU._DSM` function `0x67`, UUID `93f224e4-fbdc-4bbf-add6-db71bdc0afad`).

## Protocol & Safety
- **Only verified `_DSM 0x67` is called.** Functions `0x68`, `0x69`, and `0x6A` remain strictly quarantined.
- Payload order is `[Green, Red, Blue, Zone/Command]`.
- Zones: `0xF0` (Main/Left), `0xF1` (Mid), `0xF2` (Right), `0xF3` (Light Bar), `0xF6` (Logo).
- See [`docs/PROTOCOL.md`](docs/PROTOCOL.md), [`docs/PERKEY.md`](docs/PERKEY.md), and [`docs/TESTING.md`](docs/TESTING.md) for details.

## Manual Build & Install (or use AUR `acer-control-centre-dkms`)

```bash
# Non-root build check
make -C drivers/alg-rgb/kernel
make -C drivers/alg-rgb/cli

# System install (DKMS + udev + systemd restore/sleep hooks)
sudo bash drivers/alg-rgb/install-alg-rgb.sh

# Uninstall
sudo bash drivers/alg-rgb/uninstall-alg-rgb.sh
```

## License & Credits
- **License:** GNU General Public License v2.0 ([LICENSE](LICENSE)).
- **Credits:** Adapted from [`chiragkoyande/luma-alg_rgb`](https://github.com/chiragkoyande/luma-alg_rgb) and [`24kaushik/alg-cli`](https://github.com/24kaushik/alg-cli) for initial ACPI `CLV0001` discovery, with automatic Clang (`LLVM=1`) / GCC DKMS detection and integration into Acer Control Centre Linux.
