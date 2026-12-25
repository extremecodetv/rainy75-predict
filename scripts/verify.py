"""Verify a Rainy75 application, its boot policy and its byte budgets."""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path

from elftools.elf.elffile import ELFFile
from prepare import HASHES, RU_PACKED_SHA256, RU_PACKED_SIZE
from ruwords import COUNT


FLASH_BASE = 0x20010000
# MCUboot swap using move reserves one sector for the move and one for the trailer.
IMAGE_LIMIT = (112 - 2) * 4096
# Expected effective Zephyr, ZMK and Bluetooth HCI log level and log buffer size.
PROFILES = {"standard": (3, 4096), "compact": (1, 4096), "compact-ram": (1, 1024)}
MODEL_SHA256 = HASHES["switch25.bin"]
WORDS_SHA256 = HASHES["words.bin"]
VERSION = (Path(__file__).resolve().parents[1] / "VERSION").read_text().strip()


def require(condition, message):
    if not condition:
        raise SystemExit(f"Verification failed: {message}")


def verify_image(image, raw):
    require(552 <= len(image) <= IMAGE_LIMIT, "unexpected MCUboot image size")
    magic, load, header, protected, size, flags = struct.unpack_from("<IIHHII", image)
    require((magic, load, header, protected, flags) == (0x96F3B83D, 0, 512, 0, 0),
            "unexpected MCUboot application header")
    major, minor, revision, build = struct.unpack_from("<BBHI", image, 20)
    require(f"{major}.{minor}.{revision}" == VERSION and build == 0, "wrong MCUboot version")
    end = header + size
    require(end == len(raw) and image[header:end] == raw[header:], "payload mismatch")
    # This port uses a single SHA-256 TLV. No trailer, padding or confirmation
    # marker is allowed. The digest checks consistency, not publisher identity.
    require(image[end:] == bytes.fromhex("0769280010002000") + hashlib.sha256(image[:end]).digest(),
            "unexpected MCUboot TLV, digest or trailer")


def verify_elf(elf, image, ilm_used, rf24g, test_image):
    kv = elf.get_section_by_name(".ms_kv")
    require(kv is not None and kv["sh_type"] == "SHT_NOBITS" and kv["sh_size"] == 33280
            and kv["sh_addr"] + kv["sh_size"] <= ilm_used and kv["sh_addr"] % 8 == 0,
            "invalid NOLOAD KV section in RAM_ILM")
    table = elf.get_section_by_name(".symtab")
    require(table is not None, "missing ELF symbol table")

    def symbol(name):
        hits = table.get_symbol_by_name(name) or []
        require(len(hits) == 1 and hits[0]["st_size"] > 0, f"invalid symbol {name}")
        return hits[0]

    symbol("mcuboot_confirm_init")
    symbol("confirm_work_handler")
    if test_image:
        require(not table.get_symbol_by_name("sleep_policy_should_sleep"), "trial includes sleep policy")
    else:
        symbol("sleep_policy_should_sleep")
    symbol("rp_render_hints")
    for name in ("rp_ble_ready", "rp_ble_start", "rp_delivery_valid", "hog_svc", "hog_work_q"):
        symbol(name)
    symbol("ms_step")
    symbol("fx_gpt_t9")
    if rf24g:
        for name in ("rp_rf_changed", "rp_usb_injecting", "rp_rf_start", "rp_rf_ready", "rf24g_is_enabled",
                     "rf24g_radio_enter", "rf24g_begin_pairing",
                     "rf24g_cycle_output", "__wrap_zmk_endpoint_send_report",
                     "__wrap_zmk_endpoint_set_preferred_transport"):
            symbol(name)
    else:
        require(not table.get_symbol_by_name("rf24g_is_enabled"), "unexpected dongle driver")
    require(b"gpt-t9\0" in image, "missing profile name")
    require(not any(s.name.startswith(("ms_guard", "kb_guard", "kb_correct"))
                    for s in table.iter_symbols()), "unexpected guard or correction code")

    def asset(name, size, digest):
        blob = symbol(name)
        offset = blob["st_value"] - FLASH_BASE
        require(blob["st_size"] == size and 512 <= offset <= len(image) - 40 - size,
                f"invalid {name} address or size")
        section = elf.get_section(blob["st_shndx"])
        start = blob["st_value"] - section["sh_addr"]
        data = section.data()[start:start + size]
        require(hashlib.sha256(data).hexdigest() == digest, f"incorrect {name} in ELF")
        require(image[offset:offset + size] == data and image.count(data) == 1,
                f"missing or duplicated {name} in MCUboot image")

    asset("ms_model_data", 36060, MODEL_SHA256)
    asset("ms_words_data", 24565, WORDS_SHA256)
    asset("ms_ru_data", RU_PACKED_SIZE, RU_PACKED_SHA256)
    symbol("rp_ru_lookup")
    return {"model_size": 36060, "model_sha256": MODEL_SHA256, "kv_size": kv["sh_size"],
            "words_size": 24565, "words_sha256": WORDS_SHA256,
            "ru_words_size": RU_PACKED_SIZE, "ru_words_sha256": RU_PACKED_SHA256,
            "ru_words_count": COUNT,
            "kv_address": hex(kv["sh_addr"])}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("build_log", type=Path)
    parser.add_argument("--profile", choices=PROFILES, default="standard")
    parser.add_argument("--rf24g", action="store_true")
    parser.add_argument("--test-image", action="store_true")
    args = parser.parse_args()
    app = args.build_dir / "zephyr"
    config = set((app / ".config").read_text().splitlines())
    for key in ("BOOTLOADER_MCUBOOT", "IMG_MANAGER", "WDT_B91", "RAINY_RGB_ANSI_LEDMAP", "BT_HCI_B91_CTLR_OPEN",
                "ZMK_BLE", "ZMK_BLE_PASSKEY_ENTRY", "ZMK_USB", "LOG", "LOG_BACKEND_UART",
                "ZMK_STUDIO_TRANSPORT_UART", "ZMK_STUDIO_TRANSPORT_BLE",
                "MCUMGR_TRANSPORT_UART", "MCUMGR_TRANSPORT_BT", "RGB_MGMT", "OPENLL_MGMT"):
        require(f"CONFIG_{key}=y" in config, f"{key} must be enabled")
    level, buffer_size = PROFILES[args.profile]
    for key in ("LOG_DEFAULT_LEVEL", "ZMK_LOG_LEVEL", "BT_HCI_DRIVER_LOG_LEVEL"):
        require(f"CONFIG_{key}={level}" in config, f"{args.profile} requires {key}={level}")
    for key, size in (("LOG_BUFFER_SIZE", buffer_size), ("LOG_PROCESS_THREAD_STACK_SIZE", 1024),
                      ("ZMK_BLE_THREAD_STACK_SIZE", 1024), ("USB_CDC_ACM_RINGBUF_SIZE", 4096)):
        require(f"CONFIG_{key}={size}" in config, f"{args.profile} requires {key}={size}")
    manual = "CONFIG_RAINY75_MCUBOOT_MANUAL_CONFIRM=y" in config
    sleep = "CONFIG_RAINY75_SLEEP=y" in config
    require(manual == args.test_image, "wrong MCUboot confirmation mode")
    require(sleep == (not args.test_image), "wrong Rainy75 deep sleep mode")
    if sleep:
        require("CONFIG_PM_DEVICE_SYSTEM_MANAGED=y" in config, "missing device suspend support")
    require("CONFIG_ZMK_SLEEP=y" not in config, "ZMK_SLEEP must be disabled")
    cache = (args.build_dir / "CMakeCache.txt").read_text()
    require("-DRAINY75_ANSI" in cache and "-DSK75_BOARD" not in cache, "Rainy75 ANSI keymap")
    require(("CONFIG_RAINY75_RF_24G=y" in config) == args.rf24g and
            ("-DRAINY75_RF24G" in cache) == args.rf24g, "wrong 2.4 GHz build variant")
    if args.rf24g:
        require("CONFIG_RAINY75_RF_24G_DEFAULT_PAIR_ID=0x0" in config, "expected runtime pairing")
    dts = (app / "zephyr.dts").read_text()
    require("reg = < 0x10000 0x70000 >" in dts, "unexpected slot")
    if args.rf24g:
        fn = re.findall(r"bindings\s*=\s*<([^>]*&rf_24g\b[^>]*)>", dts)
        keys = [k.split() for k in fn[0].split("&")[1:]] if len(fn) == 1 else []
        require('compatible = "rainy,behavior-rf-24g"' in dts and
                'compatible = "rainy,behavior-outputs-24g"' in dts and
                len(keys) > 14 and keys[4] == ["rf_24g"] and keys[14] == ["out", "0x0"],
                "expected dongle pairing on Fn+F4 and output cycle on Fn+Home")
    bindings = re.findall(r"bindings\s*=\s*<([^>]*&rp_tab\b[^>]*)>", dts)
    require('compatible = "rainy,behavior-predict-tab"' in dts and len(bindings) == 1 and
            dts.count("&rp_tab") == 1 and bindings[0].split("&rp_tab")[0].count("&") == 30,
            "missing or misplaced ANSI Tab behavior")

    regions = {}
    log = args.build_log.read_text(errors="replace")
    # GNU ld switches to KB when the used byte count is an exact multiple of 1024.
    for name, used, unit, kib in re.findall(r"^\s*(RAM_ILM|ROM|RAM):\s+(\d+) (K?B)\s+(\d+) KB", log, re.M):
        total, used = int(kib) * 1024, int(used) * (1024 if unit == "KB" else 1)
        regions[name] = {"total": total, "used": used, "free": total - used}
    for name, kib in (("RAM", 128), ("RAM_ILM", 128), ("ROM", 448)):
        require(name in regions and regions[name]["total"] == kib * 1024
                and regions[name]["free"] >= 0, f"missing or invalid {name} budget")

    raw = (app / "zmk.bin").read_bytes()
    image = (app / "zmk.signed.bin").read_bytes()
    require(len(raw) == regions["ROM"]["used"], "linker log and binary sizes differ")
    verify_image(image, raw)
    with (app / "zmk.elf").open("rb") as stream:
        model = verify_elf(ELFFile(stream), image, regions["RAM_ILM"]["used"], args.rf24g, args.test_image)
    print(json.dumps({
        "version": VERSION, "profile": args.profile, "rf24g": args.rf24g,
        "manual_confirm": manual, "deep_sleep": sleep,
        "log_level": level, "log_buffer_bytes": buffer_size,
        "unit": "bytes", "regions": regions, "image_size": len(image),
        "image_sha256": hashlib.sha256(image).hexdigest(),
        "image_limit": IMAGE_LIMIT, "free_for_growth": IMAGE_LIMIT - len(image),
        "static_ram_free": regions["RAM"]["free"], **model,
    }, indent=2))


if __name__ == "__main__":
    main()
