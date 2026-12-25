# Rainy75 Predict

Keep documentation and code comments in English. This ZMK module targets the Rainy 75 Pro ANSI with the default keymap.

## Development

- Start each change on a feature branch based on the latest `origin/main`. Commit and push to the feature branch only. Use a pull request to merge into `main`. Never commit or push directly to `main`.
- Use Linux or WSL. Follow [the build guide](docs/build.md) to prepare the sibling `../rainy75-zmk` checkout. The build checks its revision and the patched trees in `scripts/trees.lock`.
- Edit `scripts/profile.py` or `scripts/keymap.py` for port integration. The scripts regenerate the staged copy in `.work/`. Keep the upstream checkout clean.
- Keep inference in the worker in `src/adapter.c`. RGB rendering and key events must stay responsive. Discard stale predictions on context or endpoint changes.
- Check the dongle state before the ZMK endpoint. USB can still appear selected while the dongle owns HID. On every output, require a fresh, visible GPT-T9 offer and a physical Tab press. Bind each suffix to the original host and cancel on a route change. Never fall back to another output.
- Keep the physical key mapping consistent across `src/keys.h`, `src/lighting.c`, `training/corpus.py` and `scripts/ruwords.py`. The host owns the layout.

## Verification

Run from the repository root after firmware changes. The first command populates the cache for the two offline scripts.

```bash
python3 scripts/prepare.py
bash scripts/test.sh ../rainy75-zmk
bash scripts/build.sh ../rainy75-zmk
bash scripts/build.sh ../rainy75-zmk --profile compact
bash scripts/build.sh ../rainy75-zmk --profile compact-ram
bash scripts/build.sh ../rainy75-zmk --profile compact-ram --test-image
# For the optional dongle build, prepare the separate fork in docs/build.md.
bash scripts/test.sh ../rainy75-sk75-zmk
bash scripts/build.sh ../rainy75-sk75-zmk --rf24g
bash scripts/build.sh ../rainy75-sk75-zmk --rf24g --profile compact
bash scripts/build.sh ../rainy75-sk75-zmk --rf24g --test-image
```

- Run builds sequentially. Check each [profile's](docs/build.md#build-profiles) `memory.json` against [benchmarks](docs/benchmarks.md) after changes to code or assets. Distinguish QEMU, mocked endpoints and physical tests in reports.
- For model changes, run the [Python tests and C comparison](training/README.md#check-the-included-model). Keep the model pin in `scripts/prepare.py` and prediction fixtures consistent with `models/switch25.bin`.
- Keep generated firmware, device backups, logs, datasets and training checkpoints out of Git. Use synthetic input for tests. Never log keystrokes.
- Package only builds with automatic confirmation and Rainy75 deep sleep. Keep manual-confirmation images in `artifacts/test/` with sleep disabled.
- Before tagging a release, update `VERSION` to match its MCUboot version. CI checks the tag against this file.
- Building and testing require no hardware. Get explicit permission before flashing, resetting or confirming an image. Preserve the known-good fallback slot.
