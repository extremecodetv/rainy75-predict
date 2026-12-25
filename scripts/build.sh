#!/usr/bin/env bash
# Build the application only. No flashing or device access.
set -euo pipefail
usage() {
    echo "Usage: bash scripts/build.sh PORT [--rf24g] [--profile standard|compact|compact-ram] [--test-image]"
    echo "Use the pinned jfiedelak fork for --rf24g (defaults to compact-ram)."
    echo "Default: automatic MCUboot confirmation and Rainy75 sleep. --test-image: manual confirmation, no deep sleep."
}
if [[ ${1:-} == --help ]]; then usage; exit 0; fi
if [[ $# == 0 || $1 == -* ]]; then usage >&2; exit 2; fi
port_path=$1
shift
profile=""
rf24g=0
test_image=0
while (( $# )); do
    case "$1" in
        --test-image)
            if (( test_image )); then usage >&2; exit 2; fi
            test_image=1
            shift ;;
        --rf24g)
            if (( rf24g )); then usage >&2; exit 2; fi
            rf24g=1
            shift ;;
        --profile)
            if [[ -n $profile || -z ${2:-} ]]; then usage >&2; exit 2; fi
            profile=$2
            shift 2 ;;
        *) usage >&2; exit 2 ;;
    esac
done
# Keep Zephyr and west source prefixes consistent through symlinked checkouts.
repo=$(cd "$(dirname "$0")/.." && pwd -P)
version=$(<"$repo/VERSION")
root=$(cd "$port_path" && pwd -P)
out="$repo/artifacts"
build="$repo/.work/build"
revision=cb4b7edeb9f8a6d4d81b48ddfb3b145a0a97cd5d
lock="$repo/scripts/trees.lock"
dts="-DRAINY75_ANSI"
extra_conf="$root/conf/app.conf;$root/conf/openll.conf"
image=rainy75-predict.bin
verify_args=()
if (( test_image )); then
    out+="/test"
    build+="-test"
    image=rainy75-predict-test.bin
    extra_conf+=";$root/conf/test-image.conf"
    verify_args+=(--test-image)
fi
extra_conf+=";$repo/conf/completion.conf"
if (( rf24g )); then
    revision=4cd7dee59e8f230de1898f81bd919bd7637eef17
    lock="$repo/scripts/trees-rf24g.lock"
    out+="/rf24g"
    build+="-rf24g"
    dts+=";-DRAINY75_RF24G"
    extra_conf+=";$root/conf/rf24g.conf"
    verify_args+=(--rf24g)
    profile=${profile:-compact-ram}
    if [[ $profile == standard ]]; then
        echo "The 2.4 GHz standard image exceeds the MCUboot limit. Use compact or compact-ram." >&2
        exit 2
    fi
fi
profile=${profile:-standard}
case "$profile" in
    standard) ;;
    compact|compact-ram)
        out="$out/$profile"
        build="$build-$profile"
        extra_conf+=";$repo/conf/compact.conf"
        if [[ $profile == compact-ram ]]; then extra_conf+=";$repo/conf/compact-ram.conf"; fi
        ;;
    *) usage >&2; exit 2 ;;
esac
cd "$root"
if [[ $(git rev-parse HEAD) != "$revision" ]]; then
    echo "Unexpected Rainy75 revision. Expected $revision. See docs/build.md for port selection." >&2
    exit 1
fi
git diff --exit-code HEAD -- zmk conf
# The port applies local commits. Tree IDs stay stable across different commit dates.
while read -r tree module; do
    if [[ $(git -C "$module" rev-parse 'HEAD^{tree}') != "$tree" ]]; then
        echo "Unexpected source tree in $module. Run the pinned port's build.sh first." >&2
        exit 1
    fi
    git -C "$module" diff --quiet HEAD -- || { echo "Modified module: $module" >&2; exit 1; }
done < "$lock"
source "$root/.venv/bin/activate"
export ZEPHYR_BASE="$root/zephyr" Zephyr_DIR="$root/zephyr/share/zephyr-package/cmake"
export ZEPHYR_SDK_INSTALL_DIR="$root/toolchain/zephyr-sdk-0.17.0"
echo "Building $profile profile in $build"
mkdir -p "$out"
python3 "$repo/scripts/prepare.py" --offline --zephyr "$ZEPHYR_BASE"
port="$repo/.work/port"
if (( rf24g )); then port+="-rf24g"; fi
python3 "$repo/scripts/profile.py" "$root" "$port"
python3 "$repo/scripts/keymap.py" "$root/zmk/boards/rainy75/rainy75.keymap" "$port/boards/rainy75/rainy75.keymap"

west build -p -b rainy75 -d "$build" zmk-src/app -- \
    -DZMK_CONFIG="$port/boards/rainy75" \
    -DZMK_EXTRA_MODULES="$port;$repo" \
    -DEXTRA_CONF_FILE="$extra_conf" \
    "-DCONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION=\"$version\"" \
    -DEXTRA_DTC_OVERLAY_FILE="$port/boards/rainy75/rainy75.keymap;$root/conf/mcumgr.overlay;$root/conf/studio-usb.overlay" \
    "-DDTS_EXTRA_CPPFLAGS=$dts" -DCONFIG_RAINY_RGB_ANSI_LEDMAP=y \
    -DRAINY_ROOT="$root" -DCONFIG_HAVE_CUSTOM_LINKER_SCRIPT=y \
    "-DCONFIG_CUSTOM_LINKER_SCRIPT=\"$repo/.work/generated/linker.ld\"" 2>&1 | tee "$out/build.log"

objdump="$ZEPHYR_SDK_INSTALL_DIR/riscv64-zephyr-elf/bin/riscv64-zephyr-elf-objdump"
"$objdump" -d "$build/zephyr/zmk.elf" > "$build/disassembly.txt"
radio_calls=()
if (( rf24g )); then radio_calls=(rp_rf_changed rp_usb_injecting rp_rf_start rp_rf_ready); fi
for target in rp_input rp_next ms_step rp_publish rp_complete rp_ru_lookup rp_offer rp_accept rp_take_offer \
    rp_delivery_valid rp_ble_ready rp_ble_start \
    rp_lighting_changed rp_render_hints rp_profile_select rp_profile_draw rp_paint rrgb_overlay_bat_low_render "${radio_calls[@]}"; do
    grep -E "[[:space:]](jal|jalr|j)[[:space:]].*<$target>" "$build/disassembly.txt"
done
python3 "$repo/scripts/verify.py" "$build" "$out/build.log" --profile "$profile" "${verify_args[@]}" | tee "$out/memory.json"
cp "$build/zephyr/zmk.signed.bin" "$out/$image"
echo "Verified $profile image: $out/$image"
