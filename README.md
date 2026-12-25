# Rainy75 Predict

GPT-T9 is a **36 KB bilingual transformer** that runs on the **Wobkey Rainy 75 Pro**. For this experiment, we trained one model from scratch on **English and Russian** word lists. It lights up the three most likely next keys. Tap **Tab** when it glows cyan to finish a word over USB, Bluetooth or the optional 2.4 GHz dongle.

![Animated Rainy 75 Pro showing R, U and N after “see you tomo”, then adding “rrow” when Tab is pressed](docs/rainy75.gif)

*Simulated USB demo using the firmware's predictions. Green ranks first, amber second and violet third. Cyan means a completion is ready.*

[Lighting Studio](https://extremecodetv.github.io/rainy75-predict/) · [Build and test](docs/build.md) · [Benchmarks](docs/benchmarks.md) · [Training](training/README.md) · [Changelog](CHANGELOG.md)

## Try it

> [!WARNING]
> **Flashing this experimental firmware can brick your Rainy 75 Pro.** If the keyboard stops responding over USB, [recovery](https://github.com/scholzri/rainy75-zmk/blob/cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d/docs/recovery.md) may require opening it and using a Telink programmer.
>
> **Never flash the test image directly over the stock firmware.** It requires a compatible MCUboot installation. Back up your firmware and read the [hardware precautions](docs/build.md#hardware-precautions) first.

You can [run the tests without a keyboard](docs/build.md#build-rainy75-predict). If your Rainy 75 Pro ANSI already runs this [ZMK](https://github.com/zmkfirmware/zmk) build, try the following with the default keymap.

1. Select the **GPT-T9** lighting effect.
   - **[Lighting Studio](https://extremecodetv.github.io/rainy75-predict/)** — Use Chrome or Edge to connect via USB or Bluetooth. Turn on lighting, select **GPT-T9** and click **Apply to keyboard**.
   - **On the keyboard** — Turn on the backlight with **Fn + Backspace** if needed. Hold **Fn** and tap **Backslash** (above Enter) until **G, P, T and 9** light up. Release **Fn** to see them pulse and fade.
2. With Caps Lock off, type `see you tomo`. Release all keys and pause. Tap **Tab** while it glows cyan to get `see you tomorrow`. Keep typing to dismiss the suggestion.

Hints start automatically with **GPT-T9**. Individual hints fade, but you can pause as long as you like and resume typing. Switching outputs clears the previous word. The next letter starts fresh predictions. To stop hints, choose another effect or turn off the backlight.

| Selected output | When GPT-T9 can offer a completion |
| --- | --- |
| USB | The host is ready to receive keyboard reports. |
| Bluetooth | The connection is encrypted and the host has subscribed to keyboard notifications. |
| [2.4 GHz dongle](docs/build.md#24-ghz-dongle) (optional) | The paired receiver has recently acknowledged a packet. |

Until the link is ready, you may still see letter hints. Without a fresh cyan offer, **Tab** works normally. The keyboard sends the ending only to the host you were typing on. Switching outputs, losing the connection or pressing another key during completion can leave a partial word.

> [!NOTE]
> **Switching from stock Rainy75 firmware?**
>
> These are the default ZMK shortcuts for the ANSI layout. You can keep the USB cable plugged in for power while typing wirelessly.
>
> | Shortcut | Action |
> | --- | --- |
> | **Fn + Home** | USB ↔ Bluetooth. With [`--rf24g`](docs/build.md#24-ghz-dongle), cycle USB → 2.4 GHz → Bluetooth → USB. |
> | **Fn + F4** | USB ↔ Bluetooth on the default build. With `--rf24g`, tap to toggle the dongle or hold for 2 seconds to [pair it](docs/build.md#controls-on-the-default-ansi-keymap). |
> | **Fn + F1 / F2 / F3** | Switch to Bluetooth profile 1, 2 or 3. |
> | **Fn + F5 / F6 / F10** | Previous track, next track, play/pause. |
> | **Fn + F7 / F8 / F9** | Mute, volume down, volume up. |
> | **Fn + F11 / F12** | Screen brightness down / up. |
> | **Fn + Backspace** | Toggle the backlight. |
> | **Fn + Backslash** | Cycle effects, including GPT-T9. |
> | **Fn + Enter** | Change the lighting hue. |
> | **Fn + ↑ / ↓** | Raise / lower backlight brightness. |
> | **Fn + ← / →** | Slow down / speed up animations. |
> | **Fn + B** | Show battery level on the number row. |
> | **Fn + Esc** | Unlock ZMK Studio for key remapping. |

## One model, two layouts

The keyboard sees physical keys. The OS decides which characters they produce. With the standard Russian layout active, press the keys labelled `G H B D` on a US keyboard. The model predicts **T, K, S**. Accepting the offer sends **T** and **N** to finish the Russian greeting. With US English active, the same six keystrokes produce `ghbdtn`.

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

The [compact build](docs/build.md#build-profiles) frees **20,628 bytes of flash** by reducing firmware diagnostics. Use `--profile compact-ram` to also shrink the log buffer. Both keep the full model and both dictionaries. The default `standard` build preserves the original logging settings.

**Tab completion worked over USB, Bluetooth and the stock 2.4 GHz Evision receiver** on a Rainy 75 Pro ANSI running the `--rf24g` `compact-ram` build. See [hardware results](docs/benchmarks.md#hardware-coverage) and [how to test your board](docs/build.md#check-completion-on-hardware).

This development build disables sleep and requires manual MCUboot confirmation.

> [!CAUTION]
> **The LEDs can reveal clues about passwords.** The predictor runs locally and keeps no typing log, but it cannot detect password fields. Turn off the backlight with **Fn + Backspace** before entering sensitive text.

## Credits

Built on [scholzri's Rainy75 port](https://github.com/scholzri/rainy75-zmk) and the [makes-sense keyboard](https://huggingface.co/spaces/makes-sense/keyboard). The bilingual model was trained from scratch using Hermit Dave's [FrequencyWords](https://github.com/hermitdave/FrequencyWords) lists from OpenSubtitles. See [sources and terms](docs/build.md#sources-and-terms) for the pinned revisions and data credits. GPT-T9 is the name of the lighting effect. No ChatGPT or cloud service is involved.

## License

- Original code, documentation and demo GIF — [MIT + NO CLAUDE 1.0](LICENSE) (MITNC-1.0). This source-available license excludes Anthropic and the other parties defined in section 2.
- `models/switch25.bin` — [CC BY-SA 4.0](models/LICENSE.md). The root license does not apply to these weights.
- External dependencies and dictionaries retain their [upstream terms](docs/build.md#sources-and-terms).
- The [vendored web client](web/vendor/rainy.js) is covered by [Apache-2.0](web/vendor/LICENSE.txt) and its [upstream notice](web/vendor/NOTICE.txt).
