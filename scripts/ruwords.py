"""Pack Russian word forms as physical keys for the bilingual Tab worker.

Source: Hermit Dave / FrequencyWords / OpenSubtitles 2018, CC BY-SA 4.0.
https://github.com/hermitdave/FrequencyWords/tree/525f9b560de45753a5ea01069454e72e9aa541c6/content/2018/ru
The derived list is filtered, augmented, mapped to US keys and front-coded.
"""
import hashlib
from pathlib import Path
import struct

SHA256 = "6095f507cc167488ec66ada5a85ac50433503a08ad24a07c6eabdf54352c4e7f"
COUNT = 14000
BLOCK = 32
RU = ("\u0451\u0439\u0446\u0443\u043a\u0435\u043d\u0433\u0448\u0449\u0437\u0445\u044a"
      "\u0444\u044b\u0432\u0430\u043f\u0440\u043e\u043b\u0434\u0436\u044d"
      "\u044f\u0447\u0441\u043c\u0438\u0442\u044c\u0431\u044e")
PHYSICAL = chr(96) + "qwertyuiop[]asdfghjkl;'zxcvbnm,."
TRANSLATE = str.maketrans(RU, PHYSICAL)
# The last two physical keys share an escape and require one additional bit.
ALPHABET = "abcdefghijklmnopqrstuvwxyz[;',." + chr(96) + "]"
assert len(ALPHABET) == 33 and set(ALPHABET) == set(PHYSICAL)
# Supplemental hardware and software terms in physical-key notation.
EXTRA = (
    "rkfdbfnehf", "ghjuhfvvbhjdfybt", "ghjuhfvvbcn", "ghjuhfvvbhjdfnm",
    "ytqhjctnm", "rkfdbib", "ghjwtccjh", "rjynhjkkth", "ghjibdrf",
    "hfcgjpyfdfybt", "fdnjljgjkytybt", "ghtlcrfpfybt", "bcreccndtyysq",
    "byntkktrn", "dbltjrfhnf", "nhfycajhvth", "kbyerc", "gjlcdtnrf",
    "gthtrk.xtybt", "hfcrkflrf", "ntcnbhjdfybt", "pfuhepxbr",
)


def entries(path: Path) -> list[str]:
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA256:
        raise ValueError("Unexpected FrequencyWords ru_50k.txt checksum")
    valid = set(RU)
    selected = set(EXTRA)
    # The pinned file is already ordered by decreasing occurrence count.
    for line in data.decode("utf-8").splitlines():
        word = line.rsplit(" ", 1)[0].lower()
        if 3 <= len(word) <= 16 and set(word) <= valid:
            selected.add(word.translate(TRANSLATE))
            if len(selected) == COUNT:
                return sorted(selected)
    raise ValueError("Too few words in the source")


def encode_block(words: list[str], tiers: dict[str, int]) -> bytes:
    bits = size = 0

    def append(value, width):
        nonlocal bits, size
        bits |= value << size
        size += width

    previous = ""
    for word in words:
        shared = 0
        for a, b in zip(previous, word):
            if a != b:
                break
            shared += 1
        tail = word[shared:]
        if not tail or len(word) > 16:
            raise ValueError("Invalid front-coded word")
        append(shared, 4)
        append(len(tail) - 1, 4)
        append(tiers.get(word, 0), 2)
        for key in tail:
            code = ALPHABET.index(key)
            append(min(code, 31), 5)
            if code >= 31:
                append(code - 31, 1)
        previous = word
    return bits.to_bytes((size + 7) // 8, "little")


def pack(path: Path) -> tuple[bytes, int]:
    words = entries(path)
    # Store only a two-bit frequency tier. Roughly a factor of four per level.
    tiers = {}
    valid = set(RU)
    for line in path.read_text(encoding="utf-8").splitlines():
        word, count = line.rsplit(" ", 1)
        if set(word) <= valid:
            tiers[word.translate(TRANSLATE)] = sum(int(count) >= n for n in (3000, 12000, 48000))
    blocks = [encode_block(words[i:i + BLOCK], tiers) for i in range(0, len(words), BLOCK)]
    # Header, little-endian absolute offsets (including end), byte-aligned blocks.
    offsets = [6 + 2 * (len(blocks) + 1)]
    for block in blocks:
        offsets.append(offsets[-1] + len(block))
    header = struct.pack("<4sH" + "H" * len(offsets), b"RUK2", len(words), *offsets)
    return header + b"".join(blocks), len(words)
