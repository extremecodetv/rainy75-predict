# Changelog

## Unreleased

### Added

- [Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) previews the 13 lighting effects, edits the startup profile and effect cycle, and verifies changes over USB or Bluetooth.
- Optional [2.4 GHz Evision dongle build](docs/build.md#24-ghz-dongle) using jfiedelak's Rainy75 port. It supports pairing, three-way output selection and letter hints. Tab completion stays on USB.
- [Build profiles](docs/build.md#build-profiles) for smaller firmware (`compact`) and a smaller log buffer (`compact-ram`). The original `standard` build remains the default.
- On-device English and Russian next-letter hints on the Rainy 75 Pro ANSI. Hold both Shift keys to toggle them.
- GPT-T9 lighting with optional word completion over USB. A cyan Tab accepts the suggested ending. Bluetooth keeps ordinary Tab behavior.
- A bundled 36 KB transformer with [training and evaluation tools](training/README.md).
- [Firmware checks](docs/build.md) for RV32 QEMU, simulated USB and Bluetooth endpoints, dictionary lookup and memory limits.

### Fixed

- Retry a failed USB key release when switching outputs during a completion. Stop sending the rest of the word.
- Show the correct ANSI lighting shortcuts in the generated configurator.
