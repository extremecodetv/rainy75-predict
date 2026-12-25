#!/usr/bin/env bash
# Build the application only. No flashing or device access.
set -euo pipefail
usage() {
    echo "Usage: bash scripts/build.sh /path/to/prepared/rainy75-zmk [--profile standard|compact|compact-ram]"
}
if [[ ${1:-} == --help ]]; then usage; exit 0; fi
if [[ $# != 1 && ( $# != 3 || ${2:-} != --profile ) ]]; then usage >&2; exit 2; fi
profile=${3-standard}
# Keep Zephyr and west source prefixes consistent through symlinked checkouts.
repo=$(cd "$(dirname "$0")/.." && pwd -P)
out="$repo/artifacts"
build="$repo/.work/build"
extra_conf=""
case "$profile" in
    standard) ;;
    compact|compact-ram)
        out="$out/$profile"
        build="$build-$profile"
        extra_conf=";$repo/conf/compact.conf"
        if [[ $profile == compact-ram ]]; then extra_conf+=";$repo/conf/compact-ram.conf"; fi
        ;;
    *) usage >&2; exit 2 ;;
esac
root=$(cd "$1" && pwd -P)
cd "$root"
if [[ $(git rev-parse HEAD) != cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d ]]; then
    echo "Unexpected Rainy75 revision" >&2
    exit 1
fi
git diff --exit-code HEAD -- zmk conf web/config/index.html
# The port applies local commits. Tree IDs stay stable across different commit dates.
while read -r tree module; do
    if [[ $(git -C "$module" rev-parse 'HEAD^{tree}') != "$tree" ]]; then
        echo "Unexpected source tree in $module. Run the pinned port's build.sh first." >&2
        exit 1
    fi
    git -C "$module" diff --quiet HEAD -- || { echo "Modified module: $module" >&2; exit 1; }
done < "$repo/scripts/trees.lock"
source "$root/.venv/bin/activate"
export ZEPHYR_BASE="$root/zephyr" Zephyr_DIR="$root/zephyr/share/zephyr-package/cmake"
export ZEPHYR_SDK_INSTALL_DIR="$root/toolchain/zephyr-sdk-0.17.0"
echo "Building $profile profile in $build"
mkdir -p "$out"
python3 "$repo/scripts/prepare.py" --offline --zephyr "$ZEPHYR_BASE"
port="$repo/.work/port"
python3 "$repo/scripts/profile.py" "$root" "$port" --web "$out/rainy75-config.html"
python3 "$repo/scripts/keymap.py" "$root/zmk/boards/rainy75/rainy75.keymap" "$port/boards/rainy75/rainy75.keymap"

west build -p -b rainy75 -d "$build" zmk-src/app -- \
    -DZMK_CONFIG="$port/boards/rainy75" \
    -DZMK_EXTRA_MODULES="$port;$repo" \
    -DEXTRA_CONF_FILE="$root/conf/app.conf;$root/conf/openll.conf;$root/conf/test-image.conf$extra_conf" \
    -DEXTRA_DTC_OVERLAY_FILE="$port/boards/rainy75/rainy75.keymap;$root/conf/mcumgr.overlay;$root/conf/studio-usb.overlay" \
    -DDTS_EXTRA_CPPFLAGS=-DRAINY75_ANSI -DCONFIG_RAINY_RGB_ANSI_LEDMAP=y \
    -DRAINY_ROOT="$root" -DCONFIG_HAVE_CUSTOM_LINKER_SCRIPT=y \
    "-DCONFIG_CUSTOM_LINKER_SCRIPT=\"$repo/.work/generated/linker.ld\"" 2>&1 | tee "$out/build.log"

objdump="$ZEPHYR_SDK_INSTALL_DIR/riscv64-zephyr-elf/bin/riscv64-zephyr-elf-objdump"
"$objdump" -d "$build/zephyr/zmk.elf" > "$build/disassembly.txt"
for target in rp_input rp_next ms_step rp_publish rp_complete rp_ru_lookup rp_offer rp_accept rp_take_offer \
    rp_render_hints rp_paint rrgb_overlay_bat_low_render; do
    grep -E "[[:space:]](jal|jalr|j)[[:space:]].*<$target>" "$build/disassembly.txt"
done
python3 "$repo/scripts/verify.py" "$build" "$out/build.log" --profile "$profile" | tee "$out/memory.json"
cp "$build/zephyr/zmk.signed.bin" "$out/rainy75-predict-test.bin"
echo "Verified $profile artifacts in $out"
