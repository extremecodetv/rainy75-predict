# Bilingual next-key model

The firmware uses [models/switch25.bin](../models/switch25.bin), licensed separately under [CC BY-SA 4.0](../models/LICENSE.md). Training is optional. This five-layer transformer has 35,856 parameters and fits in a 36,060-byte MKS1 file. It scores physical keys for US QWERTY and standard Russian without seeing a language flag. The same key sequence always produces the same predictions in either layout.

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

```sh
python3 training/frequency.py --source .work/open-words --download \
    --out .work/switch25 --power .55 --switch-rate .25
python3 training/train.py --data .work/switch25 --out artifacts/switch25 \
    --steps 24000 --batch 64 --lr .003
python3 training/evaluate.py --model artifacts/switch25/model.bin \
    --download --out artifacts/switch25
```

Training defaults to CUDA. Pass `--device cpu` to `train.py` for CPU training. Use a fresh output directory for each run. The reference run used PyTorch 2.11.0+cu128 and seed 75. Hardware and library versions can change the result. The firmware build checks the included model's SHA-256, so training a new model leaves the build unchanged.

The training data comes from Hermit Dave's [FrequencyWords 2018](https://github.com/hermitdave/FrequencyWords/tree/525f9b560de45753a5ea01069454e72e9aa541c6/content/2018) lists derived from OpenSubtitles. The word lists are licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The generator filters and lowercases words, reserves about 5% of word forms for validation and samples the remaining forms with weights proportional to frequency raised to 0.55. It maps each word to physical keys and switches languages with 25% probability after each word. Each starting language contributes 120,000 windows of 63 keys plus a start token. The training streams preserve spelling but lose sentence context. Mean validation loss across both pools selects the checkpoint.
