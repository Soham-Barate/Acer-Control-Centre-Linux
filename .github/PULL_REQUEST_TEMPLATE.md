## Summary
Describe what changed and why.

## Hardware & Safety Checklist
- [ ] Does NOT add unverified EC/WMI/ACPI writes or bypass safety locks
- [ ] Does NOT include proprietary Windows binaries, assets, BIOS/EC dumps, or personal paths
- [ ] Preserves graceful fallback when `alg_rgb` or `alg_fan` modules are absent

## Verification Evidence
- [ ] `./scripts/run-tests.sh` passes (`0 failed`)
- [ ] `bash -n` passes on modified shell scripts
- [ ] Kernel modules compile cleanly (if modified)
