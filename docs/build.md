# Build and test

Use Linux x86-64 or Ubuntu in WSL. Keep this repository and the port as **sibling directories** in the Linux filesystem. The scripts do not talk to the keyboard.

## Prepare the port once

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

The tests run on RV32 QEMU by default. For a host C compiler, use `bash scripts/test.sh ../rainy75-zmk --native`. The suites cover model predictions, all 31,049 Russian dictionary prefixes, the RGB overlay, session expiry, endpoint changes and HID reports. The adapter and Tab tests simulate USB and Bluetooth.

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

The build checks effective logging settings, selected ZMK options, linked calls, embedded assets, memory layout, image header, hash and size. The application uses the port's open BLE controller. See [measured footprints](benchmarks.md#firmware-footprint). The paths below show the default build.

| File | Contents |
| --- | --- |
| `artifacts/memory.json` | Verified build footprint and image hash |
| `artifacts/build.log` | Full compiler and linker log |
| `artifacts/rainy75-predict-test.bin` | Experimental MCUboot application only |
| `artifacts/rainy75-config.html` | Local configurator with the extra lighting profile |
| `.work/build/zephyr/zmk.elf` | ELF with symbols |
| `.work/build/disassembly.txt` | RISC-V disassembly |

## Hardware precautions

The scripts never access the keyboard. The application requires a matching MCUboot setup. Never use it as a factory updater, combined image or Bridge payload. A trial requires MCUboot test mode, a known-good previous slot and a recovery plan. Keep the fallback intact throughout a trial. The generated `signed.bin` contains a digest without a cryptographic signature.

The test profile disables sleep and uses manual confirmation. Review the inherited `CONFIG_TEST_CSPRNG_GENERATOR=y` setting before considering everyday use. Battery life, inference latency and peak worker stack use under load remain unmeasured.

## Behavior and limitations

- On the default ANSI keymap, **Fn + Backslash** (above Enter) cycles effects and **Fn + Enter** changes hue. The generated HTML configurator knows the GPT-T9 name. The stock page may hide it. Wait for the Bluetooth connection animation to finish before enabling predictions. Both Shift presses reach the host.
- The [worker](../src/adapter.c) initializes on the first eligible key. [Session state](../src/session.c) tracks a 16-key queue and discards stale results. A full queue or an edit starts fresh context. The model processes up to 63 keys plus the start token. Its 33,280-byte KV cache lives in ILM.
- The model sees letters, spaces and seven US punctuation keys that double as Russian letters. Shifted punctuation, navigation, shortcuts and digits clear the context. Layer, connection, endpoint, Bluetooth profile and pairing changes end a session. Direct host RGB and pairing code entry disable hints.
- [Letter hints](../src/lighting.c) normally last 1.5 seconds. A visible [Tab offer](../src/tab.c) expires three seconds after the last letter. Modifiers, Caps Lock and other held keys block acceptance. A saved Studio binding can override the default Tab. Remapping keys can change where hints appear.
- Accepted suffixes use paired USB HID press and release reports. The keyboard never changes existing text or appends a space. Disconnecting during completion can leave a partial word.

## Sources and terms

- [Rainy75 ZMK](https://github.com/scholzri/rainy75-zmk/tree/cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d) by scholzri uses Apache-2.0. See the port's [NOTICE](https://github.com/scholzri/rainy75-zmk/blob/cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d/NOTICE) for ZMK, Zephyr, MCUboot and other dependencies.
- The [Halo engine and dictionary reader](https://github.com/narasim-teja/halo/tree/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware) are fetched at build time. The build moves the KV cache and adds a reset function in a local copy. Review the [Halo license and supplemental terms](https://github.com/narasim-teja/halo/blob/197ccdf4cb75ca472892194ec503da7a52685701/LICENSE), including section 5 on redistribution, before sharing modified sources or firmware.
- The English dictionary comes from the [makes-sense demo](https://huggingface.co/spaces/makes-sense/keyboard/tree/26791b6a4fa3eb47b1ab959b51e7a06fa88f9c61/demo). It is downloaded separately. Check redistribution rights for `words.bin` before sharing a compiled image.
- The [training recipe](../training/README.md) and [Russian dictionary packer](../scripts/ruwords.py) use Hermit Dave's [FrequencyWords 2018](https://github.com/hermitdave/FrequencyWords/tree/525f9b560de45753a5ea01069454e72e9aa541c6/content/2018) from OpenSubtitles. The word lists and adapted Russian dictionary use [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The packer filters words, adds technical terms, maps letters to physical keys and compresses the result.
