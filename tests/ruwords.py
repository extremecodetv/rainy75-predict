"""Write plain reference entries for a full native or RV32 lookup check."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from ruwords import entries, TRANSLATE  # noqa: E402


def main(source, destination):
    words = entries(source)
    counts = {}
    for line in source.read_text(encoding="utf-8").splitlines():
        word, count = line.rsplit(" ", 1)
        if all(ord(c) > 127 for c in word):
            counts[word.translate(TRANSLATE)] = int(count)
    with destination.open("w", encoding="ascii") as out:
        print("static const struct { char text[17]; uint8_t tier; } expected[] = {", file=out)
        for word in words:
            count = counts.get(word, 0)
            tier = 3 if count >= 48000 else 2 if count >= 12000 else int(count >= 3000)
            print(f'    {{"{word}", {tier}}},', file=out)
        print("};", file=out)


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
