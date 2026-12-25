# Rainy75 Predict

A 36 KB transformer runs on the **Wobkey Rainy 75 Pro** and lights up the three letters you're most likely to type next. It works in English and Russian. On USB, tap a glowing **Tab** to finish a word.

![Animated Rainy 75 Pro showing R, U and N after “see you tomo”, then adding “rrow” when Tab is pressed](docs/rainy75.gif)

*Simulated USB demo using the firmware's predictions. Green ranks first, amber second and violet third. Cyan means a completion is ready.*

[Build and test](docs/build.md) · [Benchmarks](docs/benchmarks.md) · [Training](training/README.md) · [Changelog](CHANGELOG.md)

## Try it

This experimental [ZMK](https://github.com/zmkfirmware/zmk) module targets the **ANSI** board with the default keymap. The [build guide](docs/build.md) includes a way to run the tests without a keyboard.

1. Select **Lighting → Effect → GPT-T9** in the generated configurator. Turn on the backlight and set brightness above zero.
2. Hold **both Shift keys** together. Space flashes cyan when enabled and red when disabled. Hints turn off after 30 seconds of inactivity or a change of output.
3. Type `see you tomo`. Release the keys and pause. On USB, tap **Tab** when it lights up to get `see you tomorrow`. Keep typing to dismiss the suggestion.

| Selected output | Next-letter hints | Tab |
| --- | --- | --- |
| USB | Yes | Accepts a visible offer on GPT-T9 |
| Bluetooth | Yes | Always works as regular Tab |

**Fn + F4** toggles the preferred output. The selected ZMK endpoint controls the behavior even if a cable is plugged in. Other lighting effects support letter hints only.

## One model, two layouts

The keyboard sees physical keys. The OS decides which characters they produce. With the standard Russian layout active, press the keys labelled `G H B D` on a US keyboard. The model predicts **T, K, S**. On USB, accepting the offer sends **T** and **N** to finish the Russian greeting. With US English active, the same six keystrokes produce `ghbdtn`.

The [model](models/switch25.bin) learned spelling patterns from English and Russian word lists. It gets no layout signal and can guess wrong. A separate [dictionary search](src/complete.c) skips ambiguous prefixes and ranks possible endings after a 350 ms pause.

## Hardware status

The [compact build](docs/build.md#build-profiles) frees **20,636 bytes of flash** by reducing firmware diagnostics. Use `--profile compact-ram` to also shrink the log buffer. Both keep the full model and both dictionaries. The default `standard` build preserves the original logging settings.

USB hints and completion worked on the board. The Bluetooth build booted on hardware, with radio behavior still to verify. See [measurements and test coverage](docs/benchmarks.md) for the memory budget and emulator results.

> [!WARNING]
> This is a development build with sleep disabled and manual MCUboot confirmation. Read the [hardware precautions](docs/build.md#hardware-precautions) before any trial. The predictor runs locally and keeps no typing log, but it cannot recognize password fields. The LEDs can reveal clues about your input.

## Credits

Built on [scholzri's Rainy75 port](https://github.com/scholzri/rainy75-zmk) and the [makes-sense keyboard](https://huggingface.co/spaces/makes-sense/keyboard). The bilingual model was trained from scratch using Hermit Dave's [FrequencyWords](https://github.com/hermitdave/FrequencyWords) lists from OpenSubtitles. See [sources and terms](docs/build.md#sources-and-terms) for the pinned revisions and data credits. GPT-T9 is the name of the lighting effect. No ChatGPT or cloud service is involved.

## License

- Original code, documentation and demo GIF — [MIT + NO CLAUDE 1.0](LICENSE) (MITNC-1.0). This source-available license excludes Anthropic and the other parties defined in section 2.
- `models/switch25.bin` — [CC BY-SA 4.0](models/LICENSE.md). The root license does not apply to these weights.
- External dependencies and dictionaries retain their [upstream terms](docs/build.md#sources-and-terms).
