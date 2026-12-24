"""Build word streams using only the two FrequencyWords 2018 lists (CC BY-SA 4.0)."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
from urllib.request import urlopen
import numpy as np
from corpus import BOS, EN, RU, T, encode

REVISION = "525f9b560de45753a5ea01069454e72e9aa541c6"
ROOT = f"https://raw.githubusercontent.com/hermitdave/FrequencyWords/{REVISION}/content/2018"
HASH = {
    "ru": "6095f507cc167488ec66ada5a85ac50433503a08ad24a07c6eabdf54352c4e7f",
    "en": "5351ff405b1126ef555791dd4d9798a48e3e9a501a9fc481a9da957752cfb458",
}


def source(path, lang, download):
    file = path / f"{lang}_50k.txt"
    if file.exists():
        data = file.read_bytes()
    elif download:
        with urlopen(f"{ROOT}/{lang}/{file.name}", timeout=35) as response:
            data = response.read(4_000_000)
    else:
        raise FileNotFoundError(f"Missing {file}, run with --download to fetch the lists")
    if hashlib.sha256(data).hexdigest() != HASH[lang]:
        raise ValueError(f"Unexpected {lang} source")
    if not file.exists():
        file.write_bytes(data)
    valid = set(RU if lang == "ru" else EN)
    counts = Counter()
    for line in data.decode("utf8").splitlines():
        word, count = line.rsplit(" ", 1)
        word = word.lower()
        if 1 <= len(word) <= 32 and set(word) <= valid:
            counts[word] += int(count)
    # Reserve 5% of the *types* for model selection, independent of list order.
    train, val = {}, {}
    for w, count in counts.items():
        bucket = int(hashlib.sha256(w.encode()).hexdigest()[:8], 16) % 20
        (val if bucket == 0 else train)[w] = count
    return train, val


def stream(counts, n, power, rng, alternate=None, switch_rate=0, flips=None):
    weights = np.array(list(counts.values()), dtype=np.float64) ** power
    words = [bytes(encode(w + " ")) for w in counts]
    rows = np.zeros((n, T), dtype=np.uint8)
    rows[:, 0] = BOS
    # Start each window on a word boundary. At least 32 two-key word/space pairs
    # always fill 63 positions. Each space separates independent samples.
    cdf = np.cumsum(weights / weights.sum())
    cdf[-1] = 1.
    if switch_rate:
        weights = np.array(list(alternate.values()), dtype=np.float64) ** power
        other = np.cumsum(weights / weights.sum())
        other[-1] = 1.
        words.extend(bytes(encode(w + " ")) for w in alternate)
    for start in range(0, n, 2048):
        batch = min(n - start, 2048)
        uniform = rng.random((batch, 32))
        draws = np.searchsorted(cdf, uniform)
        if switch_rate:
            mask = flips.random((batch, 32)) < switch_rate
            mask[:, 0] = False
            # Flip language only at word boundaries, never signal it to the model.
            flipped = (mask.cumsum(axis=1) % 2).astype(bool)
            draws[flipped] = len(cdf) + np.searchsorted(other, uniform[flipped])
        for j, indices in enumerate(draws):
            text = b"".join(words[k] for k in indices)
            rows[start + j, 1:] = np.frombuffer(text, np.uint8, count=T - 1)
    return rows


def main(args):
    args.source.mkdir(parents=True, exist_ok=True)
    args.out.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(args.seed)
    flips = np.random.default_rng(args.seed + 1)
    arrays = {}
    if not 0 <= args.switch_rate <= 1:
        raise ValueError("Invalid switch probability")
    manifest = dict(revision=REVISION, seed=args.seed, power=args.power, source_sha256=HASH,
                    switch_rate=args.switch_rate,
                    credit="Hermit Dave / FrequencyWords / OpenSubtitles 2018, CC BY-SA 4.0")
    pools = {lang: source(args.source, lang, args.download) for lang in ("ru", "en")}
    for lang in ("ru", "en"):
        train, val = pools[lang]
        alternate = pools["en" if lang == "ru" else "ru"][0]
        assert not train.keys() & val.keys()
        arrays[lang] = stream(train, args.rows, args.power, rng, alternate, args.switch_rate, flips)
        arrays["val_" + lang] = stream(val, 1024, .65, rng)
        manifest[lang] = dict(retained_types=len(train)+len(val), train_types=len(train),
                              val_types=len(val), windows=args.rows, train_keys=args.rows*(T-1))
        print(lang, manifest[lang], flush=True)
    np.savez(args.out / "data.npz", **arrays)
    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--download", action="store_true")
    p.add_argument("--seed", type=int, default=75)
    p.add_argument("--power", type=float, default=.8)
    p.add_argument("--switch-rate", type=float, default=0.,
                   help="Probability of switching languages after each training word")
    p.add_argument("--rows", type=int, default=120000)
    main(p.parse_args())
