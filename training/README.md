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
