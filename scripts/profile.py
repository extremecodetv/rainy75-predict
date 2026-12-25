"""Stage the pinned Rainy75 module and optionally its offline configurator."""

import argparse
import shutil
from pathlib import Path


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f"Unexpected Rainy75 source, expected one occurrence of {old!r}")
    return text.replace(old, new)


def engine(text):
    # Invalidate predictions even when the new RGB mode skips effect rendering.
    host = "static void host_touch(void) {"
    text = replace_once(text, host, """\
extern void rp_lighting_changed(void);

""" + host)
    text = replace_once(text, "    host_mode = true;", """\
    if (!host_mode) {
        host_mode = true;
        rp_lighting_changed();
    }""")
    changed = "static void state_changed(void) {"
    text = replace_once(text, changed, changed + "\n    rp_lighting_changed();")
    # Preserve the port's battery cap, dimming, effect fades and overlay order.
    anchor = "static void render_once(enum rrgb_idle_state idle) {"
    text = replace_once(text, anchor, """\
extern void rp_render_hints(struct rrgb *, uint16_t, uint32_t, uint8_t);

""" + anchor)
    battery = "        rrgb_overlay_bat_low_render(pixels, RRGB_N, rt.tick, usb_host);"
    return replace_once(text, battery,
                        "        rp_render_hints(pixels, RRGB_N, rt.tick, tint_v);\n" + battery)


def overlay(text):
    # Fn clears the effect layer while the user cycles profiles. Draw the cue
    # after that clear, before Caps Lock, battery, BLE and radio indicators.
    anchor = "void rrgb_overlay_render(struct rrgb *px, uint16_t n, uint32_t tick, uint8_t tint_v) {"
    text = replace_once(text, anchor, """\
extern void rp_profile_draw(struct rrgb *, uint16_t, uint8_t, bool);

""" + anchor)
    caps = "    /* 2. CapsLock (ind.caps_style, ind.caps_color):"
    return replace_once(text, caps, """\
    if (tint_v && !rrgb_overlay_suppress_effect(tick)) {
        rp_profile_draw(px, n, tint_v, s_fn);
    }
""" + caps)


def effects(text):
    registry = "const struct rrgb_effect rrgb_effects[] = {"
    text = replace_once(text, registry, """\
/* Prediction and status overlays are applied separately by the engine. */
static void fx_gpt_t9(struct rgb_frame *f) {
    for (uint16_t i = 0; i < f->n; i++) {
        f->px[i] = (struct rrgb){0, 0, 0};
    }
}

""" + registry)
    # Insert after the optional walker to preserve every existing effect index.
    end = "\n};\nconst uint16_t rrgb_effect_count ="
    return replace_once(text, end, '\n    { "gpt-t9",     fx_gpt_t9 },' + end)


def effects_test(text):
    text = replace_once(text, "registry: 12 effects", "registry: 13 effects")
    return replace_once(text, """\
    CHECK(rrgb_effect_count == 12);
    CHECK(rrgb_effects[rrgb_effect_count-1].render == fx_speed_colour);""", """\
    CHECK(rrgb_effect_count == 13);
    CHECK(rrgb_effects[11].render == fx_speed_colour);
    CHECK(strcmp(rrgb_effect_name(12), "gpt-t9") == 0);
    uint8_t heat[83];
    memset(heat, 255, sizeof(heat));
    memset(px, 255, sizeof(px));
    f.key_heat = heat;
    f.last_press_tick = f.tick;
    f.val = f.val_max = 255;
    rrgb_effects[12].render(&f);
    for (int i = 0; i < 83; i++) {
        CHECK((px[i].r | px[i].g | px[i].b) == 0);
    }""")


def dongle(text):
    # The fork can leave the ZMK endpoint on USB while its radio owns the output.
    anchor = "static void update_rgb_status(void)"
    text = replace_once(text, anchor, """\
extern void rp_rf_changed(uint8_t state);
extern bool rp_usb_injecting(void);
static void rp_rf_reset(bool handover);

""" + anchor)
    status = "\trrgb_overlay_set_rf24g(st, rrgb_now());"
    text = replace_once(text, status, "\trp_rf_reset(true);\n\trp_rf_changed(st);\n" + status)
    # Keep the Evision queue private. Only its normal mode can emit a suffix.
    code = (Path(__file__).resolve().parents[1] / "src/radio.inc").read_text(encoding="utf-8")
    marker = "/* Sync current ZMK keyboard & consumer HID reports"
    text = replace_once(text, marker, code + "\n" + marker)
    # On a corrupt RX frame the port may return without filling the result.
    text = replace_once(text, "struct rf24g_rx_result res;", "struct rf24g_rx_result res = {0};")
    ack = "\t\t\tcommit_acked_report(&ack_candidate);"
    text = replace_once(text, ack, ack + "\n\t\t\trp_rf_ack(&ack_candidate, res.kind == RF24G_RX_SHORT_ACK);")
    # Give the active receiver a chance to release a synthetic key before
    # the radio stops or switches to a different access code.
    text = replace_once(text, "\t\tg_enabled = false;", "\t\trp_rf_leave();\n\t\tg_enabled = false;")
    for signature in ("rf24g_begin_pairing(void)", "rf24g_set_pair_id(uint32_t pair_id)"):
        start = "int " + signature + "\n{"
        text = replace_once(text, start, start + "\n\tif (g_enabled) rp_rf_leave();")
    tick = "\trf24g_sync_hid_reports(force_resync);"
    text = replace_once(text, tick, tick + "\n\trp_rf_tick();")
    # The 1 ms RF poller reads the same HID buffer as USB. Keep an outstanding
    # resync request for the next tick if a USB press/release is in progress.
    sync = """\
static void rf24g_sync_hid_reports(bool force_resync)
{
\tif (!g_enabled || g_state.mode != RF24G_MODE_NORMAL) {
\t\treturn;
\t}
"""
    return replace_once(text, sync, sync + """\
\tif (force_resync) rp_rf_reset(false);
\tif (rp_usb_injecting()) {
\t\tif (force_resync) {
\t\t\tg_state.resync_needed = true;
\t\t}
\t\treturn;
\t}
""")


def configurator(text):
    # Both pinned pages describe the ISO layer. The ANSI effect key sits above Enter.
    text = text.replace("Fn+Enter", "Fn+Backslash")
    text = replace_once(text, "Fn + the # key left of Enter", "Fn+Enter")
    if 'key: "rf24g.active"' in text:
        text = replace_once(text,
                            "Send keys over the 2.4 GHz USB dongle (Fn+F4). Turns off when switching to USB or Bluetooth.",
                            "Fn+F4 toggles the dongle. Fn+Home cycles through available outputs.")
    # The upstream UI hides names it does not recognize, even on live devices.
    text = replace_once(text, '"heatmap", "speedcolour"];', '"heatmap", "speedcolour", "gpt-t9"];')
    anchor = '    walker: ["Walker (diagnostic)",'
    return replace_once(text, anchor,
                        '    "gpt-t9": ["GPT-T9", "Type to see next-letter hints. Tap a glowing Tab to finish a word."],\n'
                        + anchor)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("--web", type=Path, help="Also generate a standalone configurator HTML file.")
    args = parser.parse_args()
    root = args.root.resolve(strict=True)
    target = args.target.resolve()
    web = args.web.resolve() if args.web else None
    if root == target or root in target.parents or target in root.parents:
        parser.error("Use a private staging directory outside the Rainy75 checkout.")
    marker = target / ".rainy75-predict"
    if target.exists():
        if not target.is_dir() or (not marker.is_file() and any(target.iterdir())):
            parser.error(f"Expected an empty or previously staged directory: {target}")
        if any(p.is_symlink() or (p.is_file() and p.stat().st_nlink > 1) for p in target.rglob("*")):
            parser.error("Staging directory contains links, refusing to overwrite files.")
    source = root / "zmk"
    rgb = Path("src/rainy_rgb")
    patched = {}
    for rel, transform in ((rgb / "engine.c", engine), (rgb / "effects.c", effects),
                           (rgb / "overlay.c", overlay),
                           (rgb / "tests/test_effects.c", effects_test)):
        patched[rel] = transform((source / rel).read_text(encoding="utf-8"))
    radio = Path("src/rf_24g/zmk_24g.c")
    if (source / radio).is_file():
        patched[radio] = dongle((source / radio).read_text(encoding="utf-8"))
    if web:
        if root in web.parents or target in web.parents or web.suffix != ".html":
            parser.error("Write the HTML file outside both module trees.")
        if web.exists() and (web.stat().st_nlink > 1 or '"gpt-t9": ["GPT-T9"' not in web.read_text(encoding="utf-8")):
            parser.error(f"Refusing to overwrite an unrelated file: {web}")
        page = configurator((root / "web/config/index.html").read_text(encoding="utf-8"))
    shutil.copytree(source, target, dirs_exist_ok=True)
    marker.touch()
    for rel, text in patched.items():
        (target / rel).write_text(text, encoding="utf-8")
    if web:
        web.parent.mkdir(parents=True, exist_ok=True)
        web.write_bytes(page.encode("utf-8"))  # Keep LF and the upstream 100 KB size budget.


if __name__ == "__main__":
    main()
