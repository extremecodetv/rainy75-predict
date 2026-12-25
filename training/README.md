# Bilingual next-key model

For this experiment we trained a single bilingual model on English and Russian. The five-layer transformer has 35,856 parameters and fits in a 36,060-byte MKS1 file. It scores physical keys for US QWERTY and standard Russian without seeing a language flag. The same key sequence always produces the same predictions in either layout.

The firmware includes [models/switch25.bin](../models/switch25.bin), licensed separately under [CC BY-SA 4.0](../models/LICENSE.md). Training is optional. Start with the [100-step CPU walkthrough](../README.md#train-your-own-model) to check your setup.

## Check the included model

Run from the repository root with Python 3, PyTorch and NumPy. The two regression tests run offline. The evaluator downloads two public test sets on first use, verifies their hashes and stores them in `.work/open-words/`. Omit `--download` once they are cached.

```sh
python3 training/test_data.py
python3 training/test_model.py
python3 training/evaluate.py --download --out artifacts/reference
```

The evaluator writes `evaluation.json` and `vectors.json`. See [benchmarks](../docs/benchmarks.md#next-key-accuracy) for the test sets, scoring method and reference values. After running [the firmware preparation script](../scripts/prepare.py), you can also compare the reference vectors with the C engine. Replace the SDK argument with `--native` to use a host C compiler.

```sh
python3 training/check_engine.py --engine .work/cache \
    --sdk ../rainy75-zmk/toolchain/zephyr-sdk-0.17.0 \
    --model models/switch25.bin --vectors artifacts/reference/vectors.json \
    --report artifacts/reference/engine-check.json
```

## Train from scratch

Run from the repository root with Python 3, NumPy and PyTorch. The reference run used PyTorch 2.11.0+cu128 and seed 75. For CPU training, append `--device cpu` to the **second** command. For CUDA without graph capture, append `--eager`. Pick a fresh output directory for each run and use the same path for evaluation.

```sh
python3 training/frequency.py --source .work/open-words --download \
    --out .work/switch25 --power .55 --switch-rate .25
python3 training/train.py --data .work/switch25 --out artifacts/switch25 \
    --steps 24000 --batch 64 --lr .003
python3 training/evaluate.py --model artifacts/switch25/model.bin \
    --download --out artifacts/switch25
```

1. **Generate key sequences.** `--power .55` reduces the dominance of common words. With `--switch-rate .25`, each word boundary has a 25% chance of switching languages. Neither layout appears as an input token.
2. **Train and export.** The lowest mean validation loss across both languages determines which checkpoint becomes `best.pt` and which weights go into `model.bin`. The run records the step, timing and export SHA-256 in `train.json`.
3. **Score your export.** Keep `--model` in the evaluation command. Omitting it evaluates the bundled weights. Compare `controls.en_ud.top3` and `controls.ru_ud.top3` in `evaluation.json` with the [reference results](../docs/benchmarks.md#next-key-accuracy). Results can vary with hardware and library versions.

## Fine-tune on your own messages

For everyday typing, start with messages or emails you wrote yourself. They capture your abbreviations, slang and the words you tend to use together. Fine-tune the bundled model first. If Tab still misses your vocabulary, adapt the [completion dictionary](../scripts/ruwords.py) separately.

### What changed for one writer

We fine-tuned on 8,013 distinct messages, mostly in Russian, and used a later validation set to choose the checkpoint and dictionary. We then replayed the same 1,001 held-out messages through the firmware's C prediction and completion functions on a computer. We excluded messages seen during training or validation and reset the context for each message.

| Model | Russian dictionary | Top 1 | Top 3 | Exact Tab completions / offers |
| --- | --- | ---: | ---: | ---: |
| Bundled | Bundled | 31.89% | 56.38% | 687 / 1,386 (49.57%) |
| Bundled | Personalized | 31.89% | 56.38% | 764 / 1,406 (54.34%) |
| Fine-tuned | Bundled | 42.87% | 66.94% | 921 / 1,756 (52.45%) |
| Fine-tuned | Personalized | 42.87% | 66.94% | 1,115 / 2,069 (53.89%) |

**LEDs.** We scored 46,714 Russian letters, skipping the first key of each 63-key window. Top 1 counts hits on the highest-ranked key. Top 3 counts hits on any of the three highlighted keys. Changing the dictionary alone had no effect on either score.

**Tab.** We checked for an offer after the fourth letter of each of 6,007 Russian words. Only an exact match for the rest of the word counted. With both changes, the keyboard got **428 more endings right** and made 683 more offers. The custom dictionary added 1,350 word forms seen in at least three distinct training messages and adjusted frequency ranks. We did not measure typing speed or how often someone would press Tab.

**Trade-off.** On the [public sentence tests](../docs/benchmarks.md#next-key-accuracy), top-three accuracy fell from **60.39% to 57.52%** in Russian and **59.24% to 32.39%** in English. If you type in both languages, include both and check them separately before flashing.

<details>
<summary>Try it locally with your own dataset</summary>

Remove other people's text, quoted replies, signatures, links, identifiers and secrets. Keep the files, weights, custom dictionaries and resulting firmware private.

From the repository root, create `.work/personal/` and save one message per line in three UTF-8 files. Use the oldest messages for `train.txt`, the next batch for `valid.txt` and the most recent ones for `test.txt`. The snippet below keeps the first copy of each normalized message.

Run this in Bash with NumPy and PyTorch installed. The trainer samples two pools equally. Using the same rows for both preserves your language mix.

```bash
python3 - <<'PY'
from pathlib import Path
import numpy as np
from training.corpus import WORD, pack

root = Path(".work/personal")
seen = set()
def split(name):
    lines = (root / f"{name}.txt").read_text(encoding="utf-8").splitlines()
    messages = []
    for line in lines:
        text = " ".join(WORD.findall(line.lower()))
        if len(text) >= 2 and text not in seen:
            messages.append(text)
            seen.add(text)
    if not messages:
        raise ValueError(f"No usable messages in {name}")
    return pack(messages)

train, _ = split("train")
valid, _ = split("valid")
test, tags = split("test")
np.savez(root / "data.npz", ru=train, en=train, val_ru=valid, val_en=valid)
np.savez(root / "test.npz", rows=test, tags=tags)
PY
python3 training/train.py --init models/switch25.bin --data .work/personal \
    --out artifacts/personal --steps 12800 --batch 32 --lr .001 --mix 0
```

These are the settings from the example. For a CPU smoke test, add `--device cpu` and reduce `--steps` to 100. Use a fresh output directory for each run. Once you have chosen a checkpoint using validation loss, compare it with the original on the reserved messages.

```bash
PYTHONPATH=training python3 - <<'PY'
import numpy as np
from evaluate import score
from model import Model

data = np.load(".work/personal/test.npz")
tags = data["tags"]
tags[:, 1] = 0  # No prediction before the first key in a window.
for path in ("models/switch25.bin", "artifacts/personal/model.bin"):
    model = Model().load_packed(path).eval()
    for language, label in (("ru", 1), ("en", 2)):
        print(path, language, score(model, data["rows"], tags == label, "cpu"))
PY
```

This Python check scores next-key predictions only. The training command leaves the firmware and Tab dictionaries unchanged.

</details>

## Check new weights before building

The training run leaves the firmware unchanged. To compare your export against the C engine, run the following from the repository root with a host C compiler. The first command prepares the engine while the bundled weights are still in place.

```sh
python3 scripts/prepare.py
python3 training/check_engine.py --native --engine .work/cache \
    --model artifacts/switch25/model.bin --vectors artifacts/switch25/vectors.json \
    --report artifacts/switch25/engine-check.json
```

To use a verified export in your fork, replace `models/switch25.bin` with `model.bin` and update `HASHES["switch25.bin"]` in [prepare.py](../scripts/prepare.py) to match the export's SHA-256. Review the expected next keys in [test_model.py](test_model.py) and [test.c](../tests/test.c), and the word endings in [completion.c](../tests/completion.c). Run both regression tests above and the [firmware checks](../docs/build.md#build-rainy75-predict). Keep the original format and dimensions for the existing C engine.

## Try another language pair

The scripts currently expect English and Russian. To adapt them, map letters to physical keys in [corpus.py](corpus.py), change the word sources, filters and pinned file hashes in [frequency.py](frequency.py), and provide matching evaluation data in [controls.py](controls.py). The word lists use UTF-8 with one `word count` pair per line. Keep the two data slots (`en` and `ru`) or update their names in the trainer and evaluator too. Check that the [firmware key map](../src/keys.h) and [LED positions](../src/lighting.c) agree with your mapping.

The model predicts key positions. Tab completion uses [separate dictionaries](../src/complete.c), so a new language also needs dictionary support if you want word completion.

## Training data

The training data comes from Hermit Dave's [FrequencyWords 2018](https://github.com/hermitdave/FrequencyWords/tree/525f9b560de45753a5ea01069454e72e9aa541c6/content/2018) lists derived from OpenSubtitles. The word lists are licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The generator filters and lowercases words, reserves about 5% of word forms for validation and samples the remaining forms with weights proportional to frequency raised to 0.55. It maps each word to physical keys and switches languages with 25% probability after each word. Each starting language contributes 120,000 windows of 63 keys plus a start token. The training streams preserve spelling but lose sentence context. Mean validation loss across both pools selects the checkpoint.
