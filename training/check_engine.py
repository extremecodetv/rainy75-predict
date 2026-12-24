"""Compare a packed model's C scores with Python reference log probabilities.

The vector file is a JSON list of {"ids": [token, ...], "logp": [[...], ...]}.
Each sequence starts with a fresh cache. Include the start token explicitly.
Supply its 43 next-token scores and those for each subsequent token.
Use CPU float32 with the exported weights for the reference.
"""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "scripts"))
from prepare import HASHES

SYMBOLS = 43
CONTEXT = 64
ROW = struct.Struct(f">{SYMBOLS}f")


def read_vectors(path):
    cases = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(cases, list) or not cases:
        raise ValueError("Expected at least one test sequence")
    tokens = bytearray()
    expected = []
    for case in cases:
        ids = case["ids"]
        if not 1 <= len(ids) <= CONTEXT or len(case["logp"]) != len(ids):
            raise ValueError("Expected 1..64 tokens and one reference row per token")
        if any(type(t) is not int or not 0 <= t < SYMBOLS for t in ids):
            raise ValueError("Token outside the 43-symbol vocabulary")
        tokens.extend(ids)
        tokens.append(SYMBOLS)  # Reset between independent examples.
        for row in case["logp"]:
            check_row(row)
            expected.append(row)
    return tokens, expected


def check_row(row):
    if (len(row) != SYMBOLS or not all(math.isfinite(x) for x in row)
            or abs(sum(math.exp(x) for x in row) - 1) > 1e-4):
        raise ValueError("Expected 43 finite, normalized log probabilities per step")


def c_array(name, data):
    lines = [f"static const uint8_t {name}[] = {{"]
    for i in range(0, len(data), 32):
        lines.append(",".join(map(str, data[i:i+32])) + ",")
    return "\n".join(lines) + "\n};\n"


def replay(tmp, engine, sdk, model, tokens):
    for name in ("engine/model.h", "engine/model.c"):
        source = (engine / name).read_bytes()
        if hashlib.sha256(source).hexdigest() != HASHES[name]:
            raise ValueError(f"Expected pinned {name} from scripts/prepare.py")
        (tmp / Path(name).name).write_bytes(source)
    (tmp / "probe_data.h").write_text(c_array("packed", model) + c_array("tokens", tokens))
    elf = tmp / "probe.elf"
    compiler = [os.environ.get("CC", "cc")]
    run = [elf]
    if sdk:
        arch = "rv32imafc_zicsr_zifencei"
        tools = sdk / "riscv64-zephyr-elf"
        crt = tools / f"picolibc/riscv64-zephyr-elf/lib/{arch}/ilp32f/crt0-semihost.o"
        compiler = [tools / "bin/riscv64-zephyr-elf-gcc", f"-march={arch}", "-mabi=ilp32f",
                    "-specs=picolibc.specs", "--oslib=semihost", "-nostartfiles", crt,
                    "-Wl,--defsym=__flash=0x80000000,--defsym=__flash_size=0x100000",
                    "-Wl,--defsym=__ram=0x80100000,--defsym=__ram_size=0x100000",
                    "-T", "picolibc.ld"]
        qemu = sdk / "sysroots/x86_64-pokysdk-linux/usr/bin/qemu-system-riscv32"
        run = [qemu, "-machine", "virt", "-cpu", "rv32", "-nographic", "-bios", "none",
               "-kernel", elf, "-semihosting-config", "enable=on,target=native", "-no-reboot"]
    subprocess.run([*compiler, "-std=c11", "-Os", "-Wall", "-Wextra", "-Werror",
                    "-I", tmp, HERE / "engine_probe.c", tmp / "model.c", "-lm", "-o", elf],
                   check=True)
    data = subprocess.check_output(run, text=True, timeout=60, stderr=subprocess.STDOUT)
    return [ROW.unpack(bytes.fromhex(line)) for line in data.splitlines()]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", type=Path, required=True)
    parser.add_argument("--vectors", type=Path, required=True)
    parser.add_argument("--engine", type=Path, required=True, help="makes_sense/firmware root")
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--sdk", type=Path, help="Zephyr SDK 0.17.0 root for RV32 QEMU")
    target.add_argument("--native", action="store_true", help="Compile with the host CC")
    parser.add_argument("--report", type=Path)
    parser.add_argument("--atol", type=float, default=0.02, help="Maximum absolute logp error")
    args = parser.parse_args()
    if not math.isfinite(args.atol) or args.atol < 0:
        parser.error("Use a nonnegative finite tolerance")
    model = args.model.read_bytes()
    if len(model) != 36060 or model[:10] != b"MKS1" + bytes([SYMBOLS, 24, 5, 4, 64, CONTEXT]):
        parser.error("Expected a 36,060-byte MKS1 student export")
    tokens, expected = read_vectors(args.vectors)
    with tempfile.TemporaryDirectory() as work:
        actual = replay(Path(work), args.engine, args.sdk, model, tokens)
    if len(actual) != len(expected):
        raise ValueError(f"Got {len(actual)} engine steps, expected {len(expected)}")
    errors = []
    matches = 0
    for got, want in zip(actual, expected):
        check_row(got)
        matches += got.index(max(got)) == want.index(max(want))
        errors.extend(abs(a - b) for a, b in zip(got, want))
    result = {
        "engine": "rv32-qemu" if args.sdk else "native",
        "model_sha256": hashlib.sha256(model).hexdigest(),
        "sequences": tokens.count(SYMBOLS),
        "steps": len(expected),
        "scores": len(errors),
        "top1_matches": matches,
        "max_abs_logp_error": max(errors),
        "mean_abs_logp_error": sum(errors) / len(errors),
        "atol": args.atol,
        "passed": max(errors) <= args.atol,
    }
    report = json.dumps(result, indent=2)
    print(report)
    if args.report:
        args.report.write_text(report + "\n", encoding="utf-8")
    if not result["passed"]:
        raise SystemExit("C and Python next-token log probabilities differ beyond tolerance")


if __name__ == "__main__":
    main()
