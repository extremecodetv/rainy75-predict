"""Generate a private ANSI keymap while preserving every other upstream binding."""

import argparse
from pathlib import Path
import re


def generate(source: Path, destination: Path) -> None:
    if source.resolve() == destination.resolve() or destination.is_symlink() or (
        destination.exists() and destination.stat().st_nlink > 1
    ):
        raise ValueError("The generated keymap must be separate from the upstream keymap")
    original = source.read_text(encoding="utf-8")
    start = original.index("bindings = <")
    match = re.search(r"&kp\s+TAB\b(?=\s+&kp\s+Q\b)", original)
    if (not match or original[start:match.start()].count("&") != 30
            or len(re.findall(r"&kp\s+TAB\b", original)) != 1 or "&rp_tab" in original):
        raise ValueError("Expected a single Tab at Rainy75 base-layer position 30 before Q")
    generated = original[:match.start()] + "&rp_tab" + original[match.end():]
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text('#include <rp_tab.dtsi>\n' + generated, encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    generate(args.source, args.destination)
