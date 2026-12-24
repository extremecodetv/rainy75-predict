"""Verify upstream inputs and stage a private build copy. No device I/O."""
import argparse
import hashlib
from pathlib import Path
from urllib.request import urlopen
import ruwords

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work"
GEN = WORK / "generated"
HALO = "https://raw.githubusercontent.com/narasim-teja/halo/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware/"
DEMO = "https://huggingface.co/spaces/makes-sense/keyboard/resolve/26791b6a4fa3eb47b1ab959b51e7a06fa88f9c61/demo/"
HASHES = {
    "engine/model.c": "44baee943dcb6faf0f256f630669372b156598508f7768dc2e75a840c8033193",
    "engine/model.h": "ed8c724bd31390f1846b77ad1f1893f965836e4ee5c1baa8ad5311a91e2d9e5c",
    "keyboard/symbols.h": "b39ca9cb13d7e4a21acd8237a5de8ebf7525b3c2c4b0931f4640e6ef35927a0a",
    "keyboard/words.c": "c434d3f8a147ed061a786b2adfe4db5d69355daa86235810c75fe9e7f0a128dd",
    "keyboard/words.h": "84fb70fa1872486ac3c0389139a573a8306d30e557ff020feb94de0455982b0b",
    "keyboard/rules.h": "0b8decfb5184ab1c146e1123553d6d2817159b2fa8b3090dce9d1380c536908b",
    "switch25.bin": "8b9a303ebd6a511ae123bf602d8b1f55b6228e6efff661e2bc65a04a512a90d2",
    "ru_50k.txt": ruwords.SHA256,
    "words.bin": "28598ac2ac3fbc855149a80fa388da67c71a75609d7244705d3fdcaedcbb6353",
}
RU_PACKED_SHA256 = "b09ee340de4ef0d4df8d4678ef2ec51d48d06531502b4e89d489a5e5fa4a7eea"
RU_PACKED_SIZE = 39276


def get_input(name, supplied, offline):
    cached = WORK / "cache" / name
    if supplied is not None or cached.exists():
        data = (supplied or cached).read_bytes()
    elif offline:
        raise SystemExit(f"Missing offline input: {name}")
    else:
        base = DEMO if name.endswith(".bin") else HALO
        if name == "ru_50k.txt":
            base = ("https://raw.githubusercontent.com/hermitdave/FrequencyWords/"
                    "525f9b560de45753a5ea01069454e72e9aa541c6/content/2018/ru/")
        with urlopen(base + name, timeout=45) as reply:
            data = reply.read(1024 * 1024)
    if hashlib.sha256(data).hexdigest() != HASHES[name]:
        raise SystemExit(f"SHA-256 mismatch: {name}")
    if not cached.exists() or supplied is not None:
        cached.parent.mkdir(parents=True, exist_ok=True)
        cached.write_bytes(data)
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, help="Local makes_sense/firmware directory")
    parser.add_argument("--model", type=Path, default=ROOT / "models/switch25.bin",
                        help="Override the bundled model path (same SHA-256 required)")
    parser.add_argument("--ru-words", type=Path, help="Local FrequencyWords 2018 RU 50k list")
    parser.add_argument("--words", type=Path, help="Local packed English dictionary")
    parser.add_argument("--zephyr", type=Path, help="Patched Zephyr root (firmware build only)")
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args()
    inputs = {}
    local_inputs = {"switch25.bin": args.model, "words.bin": args.words,
                    "ru_50k.txt": args.ru_words}
    ru_list = WORK / "open-words/ru_50k.txt"
    if not args.ru_words and ru_list.is_file():
        local_inputs["ru_50k.txt"] = ru_list
    for name in HASHES:
        if name in local_inputs:
            local = local_inputs[name]
        else:
            local = args.engine / name if args.engine else None
        inputs[name] = get_input(name, local, args.offline)

    data = inputs["switch25.bin"]
    russian, count = ruwords.pack(WORK / "cache/ru_50k.txt")
    if len(russian) != RU_PACKED_SIZE or hashlib.sha256(russian).hexdigest() != RU_PACKED_SHA256:
        raise SystemExit("Unexpected packed Russian dictionary")
    if len(data) != 36060 or data[:10] != b"MKS1" + bytes([43, 24, 5, 4, 64, 64]):
        raise SystemExit("Unexpected model layout")
    words = inputs["words.bin"]
    if len(words) != 24565 or words[:4] != b"MKW1":
        raise SystemExit("Unexpected dictionary layout")
    GEN.mkdir(parents=True, exist_ok=True)
    for name in ("engine/model.h", "keyboard/symbols.h", "keyboard/words.h", "keyboard/words.c"):
        (GEN / Path(name).name).write_bytes(inputs[name])
    # Keep only the four format constants required by the unmodified reader.
    constants = ("KB_MAX_WORD", "KB_WORD_LETTERS", "KB_MAX_SHARED", "KB_LETTER_TABLES")
    lines = inputs["keyboard/rules.h"].decode().splitlines()
    rules = [s for s in lines if s.startswith("#define ") and s.split()[1] in constants]
    if len(rules) != len(constants):
        raise SystemExit("Unexpected dictionary constants")
    (GEN / "rules.h").write_text("#pragma once\n" + "\n".join(rules) + "\n")
    code = inputs["engine/model.c"].decode()
    for prefix in ("static int16_t keys[", "static int16_t values[", "static float key_scale["):
        if code.count(prefix) != 1:
            raise SystemExit(f"Unexpected cache declaration: {prefix}")
        code = code.replace(prefix, '__attribute__((section(".ms_kv"), aligned(8))) ' + prefix)
    # The scales share a declaration. Explicitly initialize all four NOLOAD arrays.
    code += """
void rp_clear_cache(void) {
    ms_truncate(0);
    memset(keys, 0, sizeof keys);
    memset(values, 0, sizeof values);
    memset(key_scale, 0, sizeof key_scale);
    memset(value_scale, 0, sizeof value_scale);
}
"""
    (GEN / "model.c").write_text(code)
    with (GEN / "assets.c").open("w") as out:
        print("#include <stdint.h>", file=out)
        for name, blob in (("model", data), ("words", words), ("ru", russian)):
            print(f"const uint8_t ms_{name}_data[] __attribute__((aligned(4))) = {{", file=out)
            for i in range(0, len(blob), 32):
                print(",".join(map(str, blob[i:i+32])) + ",", file=out)
            print("};", file=out)
        print("const uint32_t ms_ru_size = sizeof ms_ru_data;", file=out)
    if args.zephyr:
        linker = (args.zephyr / "soc/telink/tlsr/tlsr951x/linker.ld").resolve(strict=True)
        (GEN / "linker.ld").write_text(f'#include "{linker}"\n' + """
SECTIONS {
  .ms_kv (NOLOAD) : ALIGN(8) {
    __ms_kv_start = .;
    KEEP(*(.ms_kv))
    __ms_kv_end = .;
  } > RAM_ILM
  ASSERT(SIZEOF(.ms_kv) == 33280, "incorrect KV allocation")
}
""")
    print(f"Verified switch25 ({len(data)} bytes), English ({len(words)} bytes), "
          f"Russian ({count} forms, {len(russian)} bytes).")


if __name__ == "__main__":
    main()
