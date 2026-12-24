"""Independent text and word-start controls. No data from here is used for training."""
from pathlib import Path
import hashlib
from urllib.request import urlopen
import numpy as np

from corpus import EN, RU, WORD, pack

SOURCES = {
    "ru": ("UD_Russian-GSD", "ru_gsd-ud-test.conllu",
           "f26e022329162a1c6306f76644d06f770f1572501755421165387137fe63138d"),
    "en": ("UD_English-EWT", "en_ewt-ud-test.conllu",
           "e266e515a0a7547657ed3d90d9ba46487d6bd251f27ad4269d4e8a427c8555cd"),
}


def read(root: Path, lang, download):
    repo, name, digest = SOURCES[lang]
    path = root / name
    if path.exists():
        data = path.read_bytes()
    elif download:
        url = f"https://raw.githubusercontent.com/UniversalDependencies/{repo}/r2.16/{name}"
        with urlopen(url, timeout=90) as response:
            data = response.read(8_000_000)
    else:
        raise FileNotFoundError(f"Missing {path}, use --download to fetch public controls")
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected test data for {lang}")
    if not path.exists():
        root.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)
    valid = set(RU if lang == "ru" else EN)
    for line in data.decode("utf8").splitlines():
        if line.startswith("# text = "):
            words = [w for w in WORD.findall(line[9:].lower()) if set(w) <= valid]
            if words:
                yield words


def controls(root, download=False):
    result, pool = {}, {}
    for lang in SOURCES:
        sentences = list(read(root, lang, download))
        pool[lang] = [w for s in sentences for w in s if 5 <= len(w) <= 12]
        result[lang + "_ud"] = pack(" ".join(s) for s in sentences)
        # Reset on each word, keep repeated occurrences, skip the first letter.
        ids, tags = pack(w for s in sentences for w in s)
        tags[:, 1] = 0
        result[lang + "_words"] = ids, tags
    # Keep target tokens and lengths fixed across changed/unchanged prefixes.
    # Each row has a fresh start and no explicit switch marker.
    rng = np.random.default_rng(75)
    for lang, other in (("ru", "en"), ("en", "ru")):
        targets = rng.permutation(pool[lang])[:4000]
        lengths = rng.integers(5, 11, size=len(targets))
        for before in (lang, other):
            prefixes = []
            by_length = {k: [w for w in pool[before] if len(w) == k] for k in range(5, 11)}
            for k, target in zip(lengths, targets):
                group = by_length[k]
                word = group[rng.integers(len(group))]
                while word == target:
                    word = group[rng.integers(len(group))]
                prefixes.append(word)
            ids, tags = pack(f"{w} {t}" for w, t in zip(prefixes, targets))
            tags[np.arange(tags.shape[1])[None, :] < lengths[:, None] + 2] = 0
            result[f"{before}_to_{lang}"] = ids, tags
    return result
