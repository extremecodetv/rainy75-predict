# Rainy75 Predict

GPT-T9 is a **36 KB bilingual transformer** that runs on the **Wobkey Rainy 75 Pro**. For this experiment, we trained one model from scratch on **English and Russian** word lists. It lights up the three most likely next keys. On USB, tap a glowing **Tab** to finish a word.

![Animated Rainy 75 Pro showing R, U and N after “see you tomo”, then adding “rrow” when Tab is pressed](docs/rainy75.gif)

*Simulated USB demo using the firmware's predictions. Green ranks first, amber second and violet third. Cyan means a completion is ready.*

[Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) · [Build and test](docs/build.md) · [Benchmarks](docs/benchmarks.md) · [Training](training/README.md) · [Changelog](CHANGELOG.md)

## Try it

This experimental [ZMK](https://github.com/zmkfirmware/zmk) module targets the **ANSI** board with the default keymap. The [build guide](docs/build.md) includes a way to run the tests without a keyboard.

1. Open [Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) in Chrome or Edge. Connect via USB or Bluetooth, turn on lighting, select **GPT-T9** and click **Apply to keyboard**. The [offline configurator](docs/build.md#build-profiles) also offers **Lighting → Effect → GPT-T9**.
2. Hold **both Shift keys** together. Space flashes cyan when enabled and red when disabled. Hints turn off after 30 seconds of inactivity or a change of output.
3. Type `see you tomo`. Release the keys and pause. On USB, tap **Tab** when it lights up to get `see you tomorrow`. Keep typing to dismiss the suggestion.

| Selected output | Next-letter hints | Tab |
| --- | --- | --- |
| USB | Yes | Accepts a visible offer on GPT-T9 |
| Bluetooth | Yes | Always works as regular Tab |
| [2.4 GHz dongle](docs/build.md#24-ghz-dongle) (optional) | Yes | Always works as regular Tab |

On the original build, **Fn + F4** toggles USB and Bluetooth. In the optional **`--rf24g`** build, **Fn + F4** toggles the stock Evision dongle and **Fn + Home** cycles USB → 2.4 GHz → Bluetooth. You can keep the cable plugged in for power while typing wirelessly. Other lighting effects support letter hints only.

## Lighting Studio

Preview all 13 effects in your browser without a keyboard. [Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) simulates the LEDs and typing. Connect to load the actual profiles and settings. For USB use the MCUmgr console port. ZMK Studio uses the other port for key bindings. The 2.4 GHz receiver carries keystrokes only.

Adjust brightness, hue, saturation and speed. **Startup & cycle** controls the power-on effect and the order for **Fn + Backslash**. Only **Apply to keyboard** writes settings. The page reads the changed values back to verify them. See the [web guide](web/README.md) for offline use and tests.

## One model, two layouts

The keyboard sees physical keys. The OS decides which characters they produce. With the standard Russian layout active, press the keys labelled `G H B D` on a US keyboard. The model predicts **T, K, S**. On USB, accepting the offer sends **T** and **N** to finish the Russian greeting. With US English active, the same six keystrokes produce `ghbdtn`.

The [model](models/switch25.bin) gets no layout signal and can guess wrong. A separate [dictionary search](src/complete.c) skips ambiguous prefixes and ranks possible endings after a 350 ms pause.

## Train your own model

Try a short CPU run with Python 3, PyTorch and NumPy. Run these commands from the repository root. The first and last steps download public data on first use. You can leave the keyboard unplugged.

```sh
python3 training/frequency.py --source .work/open-words --download \
    --out .work/quickstart --power .55 --switch-rate .25 --rows 1024
python3 training/train.py --data .work/quickstart --out artifacts/quickstart \
    --steps 100 --batch 64 --lr .003 --device cpu
python3 training/evaluate.py --model artifacts/quickstart/model.bin \
    --download --out artifacts/quickstart
```

In `artifacts/quickstart/`, open `evaluation.json` and compare `top3` for `en_ud` and `ru_ud`. That's how often one of the three LEDs would have matched the next letter. The 100 steps just check the pipeline. The firmware still uses the bundled weights.

Use a fresh output directory for each run. See the [full 24,000-step recipe](training/README.md#train-from-scratch) to reproduce the experiment or [adapt it to another language pair](training/README.md#try-another-language-pair).

## Hardware status

The [compact build](docs/build.md#build-profiles) frees **20,636 bytes of flash** by reducing firmware diagnostics. Use `--profile compact-ram` to also shrink the log buffer. Both keep the full model and both dictionaries. The default `standard` build preserves the original logging settings.

We tested the [2.4 GHz build](docs/build.md#24-ghz-dongle) on a Rainy 75 Pro ANSI with the stock Evision receiver (`320F:5088`). Wireless typing and GPT-T9 letter hints worked with the USB cable unplugged. Earlier builds also passed USB hint and completion tests. Bluetooth hints still need a physical typing test. See [measurements and test coverage](docs/benchmarks.md).

> [!WARNING]
> This is a development build with sleep disabled and manual MCUboot confirmation. Read the [hardware precautions](docs/build.md#hardware-precautions) before any trial. The predictor runs locally and keeps no typing log, but it cannot recognize password fields. The LEDs can reveal clues about your input.

## Credits

Built on [scholzri's Rainy75 port](https://github.com/scholzri/rainy75-zmk) and the [makes-sense keyboard](https://huggingface.co/spaces/makes-sense/keyboard). The bilingual model was trained from scratch using Hermit Dave's [FrequencyWords](https://github.com/hermitdave/FrequencyWords) lists from OpenSubtitles. See [sources and terms](docs/build.md#sources-and-terms) for the pinned revisions and data credits. GPT-T9 is the name of the lighting effect. No ChatGPT or cloud service is involved.

## License

- Original code, documentation and demo GIF — [MIT + NO CLAUDE 1.0](LICENSE) (MITNC-1.0). This source-available license excludes Anthropic and the other parties defined in section 2.
- `models/switch25.bin` — [CC BY-SA 4.0](models/LICENSE.md). The root license does not apply to these weights.
- External dependencies and dictionaries retain their [upstream terms](docs/build.md#sources-and-terms).
- The [vendored web client](web/vendor/rainy.js) is covered by [Apache-2.0](web/vendor/LICENSE.txt) and its [upstream notice](web/vendor/NOTICE.txt).
