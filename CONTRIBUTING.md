# Contributing to Acer Control Centre Linux

Thank you for helping improve Linux hardware support for Acer ALG laptops!

## Hardware Safety Rules (Mandatory)

This project interacts with laptop ACPI `_DSM`, WMI (`WMBB`), and Embedded Controller (`EC`) interfaces. Every pull request touching `drivers/` or hardware backends **must** obey these rules:

1. **Never guess EC registers or ACPI/WMI command IDs.** Only expose commands verified from firmware disassembly (e.g. `iasl -d` DSDT analysis) and confirmed safe on target hardware.
2. **Never enable unverified write operations by default.** Experimental models must default to read-only telemetry.
3. **Never touch BIOS/UEFI firmware updates or NVRAM.**
4. **Preserve `_DSM 0x68..0x6A` quarantine in `alg_rgb`** and `SCMD 0x6A` quarantine in `alg_fan`.
5. **No proprietary assets or firmware dumps.** Do not commit `CC40.exe`, Windows DLLs, extracted proprietary icons/PNGs, DSDT `.dsl`/`.dat` dumps, or personal logs.

## Submitting Hardware Support for Another Model

If you own another Acer ALG model (e.g., AL15G-53, AL16G series, or a different BIOS/EC revision):

1. Run `acer-control-center --diagnose` (or click **Copy Sanitized Hardware Report** on the **Diagnostics** page).
2. Open a **Hardware Compatibility Report** issue using the issue template.
3. Never include serial numbers, product UUIDs, MAC addresses, or personal file paths.

## Development Workflow

```bash
# Build and run unit/mock-sysfs/offscreen UI tests
./scripts/run-tests.sh

# Run diagnostics CLI
./build/src/app/acer-control-center --diagnose

# Validate shell scripts and DKMS kernel build (non-root)
make -C drivers/alg-rgb/kernel
make -C drivers/alg-fan/kernel
make -C drivers/alg-rgb/cli
```

Please keep code changes clean, focused, and verified with `./scripts/run-tests.sh` before opening a pull request.
