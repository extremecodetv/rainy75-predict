# Build and test

## GitHub Actions

> [!WARNING]
> **Flashing over stock firmware can brick the keyboard.** These experimental MCUboot applications require a compatible bootloader on the Rainy 75 Pro ANSI. Releases from 1.0.1 onward confirm themselves automatically. Read the [hardware precautions](#hardware-precautions) first.

Download one ZIP from the [latest release](https://github.com/extremecodetv/rainy75-predict/releases/latest). For a development build, sign in to GitHub, open [Build firmware](https://github.com/extremecodetv/rainy75-predict/actions/workflows/firmware.yml) and select a successful **main** run. Its ZIPs are under **Artifacts**.

| Outputs | Artifact prefix | Profiles |
| --- | --- | --- |
| USB + Bluetooth | `rainy75-ansi-usb-ble-` | `standard`, `compact`, `compact-ram` |
| USB + Bluetooth + Evision dongle | `rainy75-ansi-rf24g-` | `compact`, `compact-ram` |

Each archive contains one `rainy75-ansi-<variant>-<profile>.bin` application, `memory.json`, source credits, licenses and `SHA256SUMS`. Run `sha256sum -c SHA256SUMS` in the extracted directory to check the file. The MCUboot header and memory report use the project [version](../VERSION) on both ports. The 30-day retention period applies only to Actions artifacts.

The [workflow](../.github/workflows/firmware.yml) runs native and RV32 QEMU tests and builds all five profiles for firmware changes in PRs to `main`, pushes to `main` and `v*` tags. It also checks a `compact-ram` [developer trial](#developer-trials) on each port. Only the five automatic-confirmation builds are packaged. Maintainers can also choose **Run workflow**. The job summary lists image size, spare slot space and free static RAM. See [hardware coverage](benchmarks.md#hardware-coverage) for separate checks on a physical board.

## Prepare the port once

Use Linux x86-64 or Ubuntu in WSL. Keep this repository and the port as **sibling directories** in the Linux filesystem. The scripts do not talk to the keyboard.

Install Git, CMake, Ninja, Python with venv and the [pinned port's build prerequisites](https://github.com/scholzri/rainy75-zmk/blob/cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d/INSTALL.md#4-build-from-source). Install [Zephyr SDK 0.17.0](https://github.com/zephyrproject-rtos/sdk-ng/releases/tag/v0.17.0) with the RISC-V toolchain and host tools, including QEMU, under `rainy75-zmk/toolchain/zephyr-sdk-0.17.0`. Run the SDK setup before building. Configure a Git author name and email so the port can apply its patches.

```bash
# From the directory containing rainy75-predict/
git clone https://github.com/scholzri/rainy75-zmk.git
cd rainy75-zmk
git checkout --detach cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d
# Set up the SDK here if it is not already present.
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install west
west init -l zmk
west update
python3 -m pip install -r zephyr/scripts/requirements.txt pyelftools
west zephyr-export
./build.sh -pa --ansi
cd ../rainy75-predict
```

The port applies its patches in the previous step. The module checks the resulting Git tree IDs in [trees.lock](../scripts/trees.lock). A separate checkout keeps the port's patches and build products out of this project.

## Build Rainy75 Predict

The [switch25 weights](../models/switch25.bin) are included. Building the firmware requires neither PyTorch nor a GPU.

```bash
python3 scripts/prepare.py
bash scripts/test.sh ../rainy75-zmk
bash scripts/build.sh ../rainy75-zmk
```

[prepare.py](../scripts/prepare.py) downloads the pinned engine sources, English dictionary and Russian word list. It verifies all inputs by SHA-256, packs 14,000 Russian word forms and stages the generated files in `.work/`. Subsequent runs can use `--offline`. To start with local copies, point `--engine` to the directory containing both `engine/` and `keyboard/`.

```bash
python3 scripts/prepare.py --offline --engine /path/to/makes_sense/firmware \
    --words /path/to/words.bin --ru-words /path/to/ru_50k.txt
```

The tests run on RV32 QEMU by default. For a host C compiler, use `bash scripts/test.sh ../rainy75-zmk --native`. Both modes test model predictions, all 31,049 Russian dictionary prefixes, the RGB overlay, hint expiry, Tab completion and the port's sleep policy. The USB and Bluetooth tests simulate HID reports and connection changes. Passing the dongle fork adds the Evision packet parser, transmit queue, simulated radio acknowledgements and status LED tests. See [hardware results](benchmarks.md#hardware-coverage) for the separate typing checks.

## Build profiles

The original command selects `standard`. Use `compact` for more flash space and `compact-ram` when you also need data RAM. Run builds one at a time because they share the staged port and model sources.

```bash
bash scripts/build.sh ../rainy75-zmk --profile compact
bash scripts/build.sh ../rainy75-zmk --profile compact-ram
```

| Profile | Default log level | Log buffer | Output directory | Build directory |
| --- | --- | ---: | --- | --- |
| `standard` | INFO | 4,096 B | `artifacts/` | `.work/build/` |
| [`compact`](../conf/compact.conf) | ERROR | 4,096 B | `artifacts/compact/` | `.work/build-compact/` |
| [`compact-ram`](../conf/compact-ram.conf) | ERROR | 1,024 B | `artifacts/compact-ram/` | `.work/build-compact-ram/` |

Both compact profiles lower the Zephyr default, ZMK and Bluetooth HCI driver log levels at compile time. Modules that set their own level can still emit informational messages. The smaller buffer in `compact-ram` can drop more diagnostics during bursts. Use `standard` to investigate issues. All profiles keep the same model, dictionaries, logger stack, USB serial buffers, MCUmgr and Studio transports.

The build checks effective logging settings, selected ZMK options, linked calls, embedded assets, memory layout, image header, hash and size. The application uses the port's open BLE controller. All profiles [allocate 1,024 bytes](../conf/completion.conf) for the Bluetooth HID thread stack. See [measured footprints](benchmarks.md#firmware-footprint).

### Local build outputs

The build creates these files locally. Both `artifacts/` and `.work/` are ignored by Git. The paths below are for the standard profile.

| File | Contents |
| --- | --- |
| `artifacts/memory.json` | Verified build footprint, image hash, `manual_confirm` and `deep_sleep` flags |
| `artifacts/build.log` | Full compiler and linker log |
| `artifacts/rainy75-predict.bin` | MCUboot application with automatic confirmation and deep sleep |
| `.work/build/zephyr/zmk.elf` | ELF with symbols |
| `.work/build/disassembly.txt` | RISC-V disassembly |

## 2.4 GHz dongle

This optional build adds the stock **Evision USB receiver** (`320F:5088`) to USB and Bluetooth on the Rainy 75 Pro ANSI. It uses [jfiedelak's fork](https://github.com/jfiedelak/rainy75-sk75-zmk/tree/4cd7dee59e8f230de1898f81bd919bd7637eef17) in a **separate** checkout. Use the same prerequisites as above and put the SDK under `rainy75-sk75-zmk/toolchain/zephyr-sdk-0.17.0`. The original port is optional for this build.

```bash
# From the directory containing rainy75-predict/
git clone https://github.com/jfiedelak/rainy75-sk75-zmk.git
cd rainy75-sk75-zmk
git checkout --detach 4cd7dee59e8f230de1898f81bd919bd7637eef17
# Set up the SDK here before continuing.
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install west
west init -l zmk
west update
python3 -m pip install -r zephyr/scripts/requirements.txt pyelftools
west zephyr-export
./build.sh -p --rainy75 --ansi --rf24g
cd ../rainy75-predict
python3 scripts/prepare.py
bash scripts/test.sh ../rainy75-sk75-zmk
bash scripts/build.sh ../rainy75-sk75-zmk --rf24g
```

The script checks [the fork's patched trees](../scripts/trees-rf24g.lock) and stages its own copy in `.work/port-rf24g/`. The default radio profile is `compact-ram`. Look in `artifacts/rf24g/compact-ram/` for the application, build log and memory report. Add `--profile compact` to keep the larger log buffer and write to `artifacts/rf24g/compact/`. The radio build with standard logging exceeds the application limit.

### Controls on the default ANSI keymap

1. For first pairing, unplug the receiver. Hold **Fn + F4** for at least two seconds until F4 blinks green. Plug the receiver back in. Look for solid green on F4 while holding Fn. The keyboard saves the pairing locally. The image contains no factory pairing ID.
2. Tap **Fn + F4** to toggle the dongle. **Fn + Home** cycles USB → 2.4 GHz → Bluetooth → USB, skipping unpaired outputs and unavailable USB. **Fn + F1–F3** select Bluetooth profiles. The dongle and Bluetooth share a radio.
3. Keep **GPT-T9** selected and the backlight on. After switching outputs, type a letter to see fresh hints. During pairing the status LEDs take priority. When Tab glows cyan, completion uses the selected output even if the USB cable is charging the keyboard.

Saved Studio bindings can override these shortcuts. See [hardware precautions](#hardware-precautions) before any trial.

## Hardware precautions

The scripts never access the keyboard. The application requires a matching MCUboot setup. Never use it as a factory updater, combined image or Bridge payload. Use MCUboot test mode with a known-good fallback and a recovery plan. Never overwrite the fallback while running an unconfirmed image. The generated `signed.bin` contains a digest without a cryptographic signature.

**Starting with 1.0.1**, the default firmware attempts to confirm itself about five seconds after application initialization. In MCUboot test mode, a reset before confirmation restores the previous image. After confirmation, resets keep the new image. The timer does not check typing, pairing or other functions.

The Rainy75 port defaults to deep sleep after 15 minutes of inactivity without a USB host. Set `kb.sleep_min` to zero to disable it. `kb.sleep_on_usb` allows sleep with a USB host connected. A keypress wakes the board with a cold boot.

Review the inherited `CONFIG_TEST_CSPRNG_GENERATOR=y` setting before considering everyday use. Battery life, inference latency and peak worker stack use under load remain unmeasured.

### Developer trials

To test the keyboard before accepting an update, build with `--test-image` and install in MCUboot test mode. This reproduces the **1.0.0** behavior. A reset rolls back the trial until you explicitly confirm the running image. Deep sleep stays disabled in that binary even after manual confirmation.

```bash
bash scripts/build.sh ../rainy75-zmk --test-image
bash scripts/build.sh ../rainy75-sk75-zmk --rf24g --test-image
```

Choose the command for your port. All supported profiles accept this flag. Look for `rainy75-predict-test.bin` under `artifacts/test/` with the usual profile subdirectory, e.g. `artifacts/test/rf24g/compact-ram/` for the default dongle build.

## Behavior and limitations

- On the default ANSI keymap, **Fn + Backslash** (above Enter) cycles effects, **Fn + Backspace** toggles the backlight and **Fn + Enter** changes hue. You can also select **GPT-T9** in [Lighting Studio](https://extremecodetv.github.io/rainy75-predict/).
- Hints start automatically when you type with GPT-T9 and the backlight on. Pausing never disables the predictor. Choose another effect or turn off the backlight to stop predictions.
- The [worker](../src/adapter.c) initializes on the first eligible key. [Session state](../src/session.c) tracks a 16-key queue and discards stale results. A full queue or an edit starts fresh context. The model processes up to 63 keys plus the start token. Its 33,280-byte KV cache lives in ILM.
- The model sees letters, spaces and seven US punctuation keys that double as Russian letters. Shifted punctuation, navigation, shortcuts and digits clear the context. Layer, connection, endpoint, Bluetooth profile and pairing changes also clear the context. Direct host RGB, pairing code entry and connection animations temporarily suppress hints.
- [Letter hints](../src/lighting.c) normally last 1.5 seconds. A [Tab offer](../src/tab.c) expires three seconds after the last letter. Only the physical Tab key on the base layer can accept a fresh, visible cyan offer. Modifiers, Caps Lock and other held keys block acceptance. A saved Studio binding can override the default Tab. Remapping keys can change where hints appear.
- USB must be ready for HID reports. [Bluetooth](../src/ble.c) requires an encrypted connection and a host subscribed to keyboard notifications. The [2.4 GHz driver](../src/radio.inc) checks for a recent acknowledgement from the paired receiver. Until the link is ready, GPT-T9 can show letter hints only.
- The keyboard sends a press and a release for each added letter to the original host. It leaves existing text intact and adds no space. Switching outputs or Bluetooth profiles, losing the connection or pressing another key can interrupt delivery and leave a partial word. The remaining letters never move to another output.
- When leaving 2.4 GHz mode during a synthetic keypress, the driver allows up to six 1 ms waits for the receiver to acknowledge the release. A radio outage can still prevent the release from arriving. Switching back to the receiver forces a fresh keyboard report.

## Check completion on hardware

Follow the [hardware precautions](#hardware-precautions) and use a scratch editor on each host. Select GPT-T9, turn on lighting and turn off Caps Lock. See [hardware coverage](benchmarks.md#hardware-coverage) for the results recorded so far.

1. On USB, type `see you tomo`, release all keys and tap **Tab** while it glows cyan. Expect `see you tomorrow`. Check for exactly two consecutive **r** characters and no trailing space.
2. On a fresh line, press the physical keys `G H B D` and accept the next cyan offer. Expect `ghbdtn` on US English or the Russian greeting on the standard Russian layout. The added keys should be **T** and **N** in both cases.
3. Repeat both checks on Bluetooth and, with `--rf24g`, on the dongle. Test each wireless output first with the cable unplugged, then while charging over USB. Confirm that only the selected host receives the ending.
4. Let the cyan offer expire, then tap **Tab**. Check ordinary Tab behavior. Try a fresh prefix with Caps Lock on and another with Shift held when you press Tab. Neither case should add letters.
5. Switch outputs or Bluetooth profiles while Tab is cyan. The offer should disappear. Start a fresh word on the new host. If you interrupt a completion already in progress, check that no remaining letters reach the new host.

## Sources and terms

- [Rainy75 ZMK](https://github.com/scholzri/rainy75-zmk/tree/cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d) by scholzri uses Apache-2.0. See the port's [NOTICE](https://github.com/scholzri/rainy75-zmk/blob/cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d/NOTICE) for ZMK, Zephyr, MCUboot and other dependencies.
- The [Halo engine and dictionary reader](https://github.com/narasim-teja/halo/tree/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware) are fetched at build time. The build moves the KV cache and adds a reset function in a local copy. Review the [Halo license and supplemental terms](https://github.com/narasim-teja/halo/blob/197ccdf4cb75ca472892194ec503da7a52685701/LICENSE), including section 5 on redistribution, before sharing modified sources or firmware.
- The English dictionary comes from the [makes-sense demo](https://huggingface.co/spaces/makes-sense/keyboard/tree/26791b6a4fa3eb47b1ab959b51e7a06fa88f9c61/demo). It is downloaded separately. Check redistribution rights for `words.bin` before sharing a compiled image.
- The [training recipe](../training/README.md) and [Russian dictionary packer](../scripts/ruwords.py) use Hermit Dave's [FrequencyWords 2018](https://github.com/hermitdave/FrequencyWords/tree/525f9b560de45753a5ea01069454e72e9aa541c6/content/2018) from OpenSubtitles. The word lists and adapted Russian dictionary use [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The packer filters words, adds technical terms, maps letters to physical keys and compresses the result.
