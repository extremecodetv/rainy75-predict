# Changelog

## Unreleased

## [1.0.1](https://github.com/extremecodetv/rainy75-predict/releases/tag/v1.0.1) — 2026-12-25

### Fixed

- All five release builds now confirm the MCUboot update about five seconds after initialization. Once confirmed, the firmware survives a reset. Version 1.0.0 required manual confirmation.
- Restored Rainy75 deep sleep on both ports. By default the keyboard sleeps after 15 minutes of inactivity without a USB host.
- The MCUboot header now reports the Rainy75 Predict version on both ports.
- The build verifier accepts exact KiB totals printed as `KB` by the linker.

### Changed

- Use [`--test-image`](docs/build.md#developer-trials) for a manual-confirmation build with deep sleep disabled. GitHub Actions checks this mode separately and packages only the regular builds.

## [1.0.0](https://github.com/extremecodetv/rainy75-predict/releases/tag/v1.0.0) — 2026-12-25

### Added

- [GitHub Actions](docs/build.md#github-actions) builds all five ANSI variants and packages each verified test image with a memory report, checksum and licenses.
- G, P, T and 9 light up when you cycle to GPT-T9. The keys pulse and fade when you release Fn or select the effect in Lighting Studio.
- [Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) previews the 13 lighting effects, edits the startup profile and effect cycle, and verifies changes over USB or Bluetooth.
- Optional [2.4 GHz Evision dongle build](docs/build.md#24-ghz-dongle) using jfiedelak's Rainy75 port. It supports pairing and three-way output selection.
- [Build profiles](docs/build.md#build-profiles) for smaller firmware (`compact`) and a smaller log buffer (`compact-ram`). The original `standard` build remains the default.
- On-device English and Russian next-letter hints on the Rainy 75 Pro ANSI.
- GPT-T9 lighting with optional word completion. Tap Tab while it glows cyan to accept an ending.
- A bundled 36 KB transformer with [training and evaluation tools](training/README.md).
- [Firmware checks](docs/build.md) for native and RV32 QEMU runs, simulated USB, Bluetooth and 2.4 GHz connections, dictionary lookup and build-time memory limits.

### Changed

- Tab completion now follows the active output. [Tested on a Rainy 75 Pro ANSI](docs/benchmarks.md#hardware-coverage) over USB, Bluetooth and the optional 2.4 GHz dongle. Switching hosts cancels the remaining letters.
- With the backlight on, GPT-T9 enables hints automatically. Switching outputs clears the typing context and keeps hints available. We removed the 30-second inactivity cutoff and the shortcut that used both Shift keys.
- Firmware builds now skip the legacy HTML configurator. The optional `scripts/profile.py --web` flag remains available.

### Fixed

- Retry a failed USB key release when switching outputs during a completion. Stop sending the rest of the word.
- Allow lighting previews to start while the connection tools are still loading.
