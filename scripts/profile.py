"""Stage the pinned Rainy75 module and optionally its offline configurator."""

import argparse
import shutil
from pathlib import Path


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f"Unexpected Rainy75 source, expected one occurrence of {old!r}")
    return text.replace(old, new)


def engine(text):
    # Preserve the port's battery cap, dimming, effect fades and overlay order.
    anchor = "static void render_once(enum rrgb_idle_state idle) {"
    text = replace_once(text, anchor, """\
extern void rp_render_hints(struct rrgb *, uint16_t, uint32_t, uint8_t);

""" + anchor)
    battery = "        rrgb_overlay_bat_low_render(pixels, RRGB_N, rt.tick, usb_host);"
    return replace_once(text, battery,
                        "        rp_render_hints(pixels, RRGB_N, rt.tick, tint_v);\n" + battery)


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


def configurator(text):
    # The upstream UI hides names it does not recognize, even on live devices.
    text = replace_once(text, '"heatmap", "speedcolour"];', '"heatmap", "speedcolour", "gpt-t9"];')
    anchor = '    walker: ["Walker (diagnostic)",'
    return replace_once(text, anchor,
                        '    "gpt-t9": ["GPT-T9", "Dark background with prediction and status lights."],\n'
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
                           (rgb / "tests/test_effects.c", effects_test)):
        patched[rel] = transform((source / rel).read_text(encoding="utf-8"))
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
