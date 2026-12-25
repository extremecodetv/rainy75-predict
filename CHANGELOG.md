# Changelog

## Unreleased

### Added

- [Build profiles](docs/build.md#build-profiles) for smaller firmware (`compact`) and a smaller log buffer (`compact-ram`). The original `standard` build remains the default.
- On-device English and Russian next-letter hints on the Rainy 75 Pro ANSI. Hold both Shift keys to toggle them.
- GPT-T9 lighting with optional word completion over USB. A cyan Tab accepts the suggested ending. Bluetooth keeps ordinary Tab behavior.
- A bundled 36 KB transformer with [training and evaluation tools](training/README.md).
- [Firmware checks](docs/build.md) for RV32 QEMU, simulated USB and Bluetooth endpoints, dictionary lookup and memory limits.
