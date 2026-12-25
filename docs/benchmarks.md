# Benchmarks

The [2.4 GHz build](build.md#24-ghz-dongle) has **13,020 bytes** of application space left. The original USB and Bluetooth build leaves **7,208 bytes** with standard logging and **27,836 bytes** with compact logging. On the English and Russian sentence tests, about three in five target letters land on one of the three highlighted keys.

## Firmware footprint

[Build the ANSI application](build.md#build-profiles) with Zephyr SDK 0.17.0, the pinned port and the open BLE controller. [verify.py](../scripts/verify.py) checks the MCUboot payload and ELF. Compare each profile's `memory.json` with these measurements. All values are bytes.

| Outputs | Profile | Application size | Flash remaining | DLM used | DLM remaining |
| --- | --- | ---: | ---: | ---: | ---: |
| USB + BLE | `standard` | 443,352 | 7,208 | 124,876 | 6,196 |
| USB + BLE | `compact` | 422,724 | 27,836 | 124,748 | 6,324 |
| USB + BLE | `compact-ram` | 422,724 | 27,836 | 121,676 | 9,396 |
| USB + BLE + 2.4 GHz | `compact` | 437,540 | 13,020 | 128,532 | 2,540 |
| USB + BLE + 2.4 GHz | `compact-ram` | 437,540 | 13,020 | 125,460 | 5,612 |

The application limit is 450,560 bytes. DLM and ILM each have 131,072 bytes. The original port uses 41,024 bytes of ILM. The dongle fork uses 41,320 bytes. At matching log settings the fork adds 14,816 bytes of application code and data and 3,784 bytes of static DLM. The two ports also use different ZMK and Zephyr revisions.

The application budget reserves two 4,096-byte sectors for MCUboot. It includes the packed model (36,060 bytes), English dictionary (24,565 bytes) and Russian dictionary (39,276 bytes). The 33,280-byte key/value cache lives in ILM. The RAM figures describe static allocations. Peak stack usage under load remains unmeasured.

## Next-key accuracy

Run the [reference evaluation](../training/README.md#check-the-included-model) with the bundled weights. In `artifacts/reference/evaluation.json`, `top3` measures how often the next letter appears among the three highest-scoring keys out of 33 physical positions. Spaces provide context and do not count as targets. Sentence tests include first letters and reset after 63 positions. Isolated words start with a fresh context and skip the first letter. The controls use the public test splits of [UD Russian GSD](https://github.com/UniversalDependencies/UD_Russian-GSD/tree/r2.16) and [UD English EWT](https://github.com/UniversalDependencies/UD_English-EWT/tree/r2.16). Individual words may also appear in the training lists.

| Test | Russian (hits / targets) | English (hits / targets) |
| --- | ---: | ---: |
| Sentences | 60.39% (32,729 / 54,199) | 59.24% (56,733 / 95,771) |
| Isolated words | 66.30% (30,134 / 45,452) | 71.03% (52,428 / 73,814) |

### Switching languages

Each column shows the hit rate for that letter of the target word. The [switch test](../training/controls.py) pairs 4,000 word occurrences per target language with random preceding words. Each control keeps the target and the length of the preceding word fixed. The model receives no language flag. The first letter is harder to predict after a switch. By the fourth letter the two conditions are within one percentage point.

| Previous and target language | 1 | 2 | 3 | 4 | 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| EN to RU | 16.0% | 31.2% | 57.2% | 70.0% | 71.8% |
| RU to RU | 31.6% | 59.9% | 59.0% | 70.0% | 71.9% |
| RU to EN | 17.3% | 39.2% | 59.8% | 75.9% | 79.8% |
| EN to EN | 27.4% | 60.0% | 62.2% | 75.4% | 80.3% |

## Engine check

The [C engine check](../training/README.md#check-the-included-model) replays four sequences of 64 tokens in RV32 QEMU. The C engine and PyTorch agreed on the highest-scoring token at **256 of 256** steps. In the CPU reference run with PyTorch 2.11.0, the maximum absolute difference across 11,008 log probabilities was about 0.00145. Small numerical differences can vary across runs. See `artifacts/reference/engine-check.json` for the exact values.

## Hardware coverage

Earlier USB and BLE builds were tested on a Rainy 75 Pro ANSI. USB letter hints and Tab completion worked. The `standard` and `compact-ram` builds with Bluetooth hints booted on the board and their images were verified over USB. The `compact-ram` trial also passed fallback readback, USB enumeration, RGB heartbeat and lighting settings checks.

The `--rf24g` build from `b6bd43f` booted on a Rainy 75 Pro ANSI in MCUboot test mode using the default `compact-ram` profile. Readback matched all 435,152 bytes of the running image and all 325,936 bytes of the confirmed fallback. The GPT-T9 lighting setting survived the update. With the keyboard's USB cable disconnected, the tester confirmed typing and next-letter hints through the stock Evision receiver (`320F:5088`).

The `--rf24g` `compact-ram` build with the GPT-T9 selection pulse booted in MCUboot test mode on the same board. Readback matched the 435,508-byte application and the 325,936-byte confirmed fallback. The tester confirmed the selection pulse on the physical keyboard.

The tester confirmed automatic GPT-T9 hints on the same board with the `30fab0f` radio build. USB readback matched the 435,260-byte test image and the 325,936-byte confirmed fallback. The selected effect remained GPT-T9 after reboot.

With `4521616` (`--rf24g`, `compact-ram`), the tester confirmed **Tab completion over USB, Bluetooth and the stock 2.4 GHz Evision receiver** on the same Rainy 75 Pro ANSI. After the MCUboot test boot, USB readback matched the 437,540-byte application and the 325,936-byte confirmed fallback. GPT-T9 remained selected. The new image was left in test mode.

## Native and RV32 QEMU tests

Native and RV32 QEMU tests cover automatic GPT-T9 hints after a simulated minute of inactivity, rapid effect changes between frames and stale Tab offers. The tests cover the fork's protocol and lighting, simulated wireless outputs with USB power, pairing transitions and a failed USB key release during an output change.

The [Bluetooth test](../tests/ble.c) uses a mock HID work queue and GATT connections. The [dongle test](../tests/radio.c) uses the fork's real queue and packet parser with simulated radio acknowledgements, including timeouts during handover. Both exercise repeated letters and 16-key endings. Switching outputs during an active completion still needs a physical test. End-to-end latency and battery impact remain unmeasured.
