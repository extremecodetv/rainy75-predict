#!/usr/bin/env bash
# Run the component tests with the firmware's instruction set and ABI or natively.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "${1:?Usage: bash scripts/test.sh /path/to/rainy75-zmk [--native]}" && pwd)
cd "$repo"
python3 scripts/prepare.py --offline
port=.work/port
if [[ -f $root/zmk/src/rf_24g/zmk_24g.h ]]; then port+="-rf24g"; fi
python3 scripts/profile.py "$root" "$port"
rgb="$port/src/rainy_rgb"
gen=.work/generated
mock=.work/tab-mock
mkdir -p "$mock"/{zephyr/sys,zephyr/bluetooth,drivers,zmk/events}
# Tests provide in-memory Zephyr and ZMK interfaces for the production adapters.
for h in zephyr/{device,kernel,sys/atomic,bluetooth/conn,bluetooth/gatt} drivers/behavior zmk/{behavior,ble,endpoints,event_manager,hid,hid_indicators,keymap,usb,usb_hid} \
    zmk/events/{ble_active_profile,ble_auth_state,endpoint,keycode_state,layer_state,usb_conn_state}_changed; do
    touch "$mock/$h.h"
done

# Some host compilers define NDEBUG at -Os. The test suites rely on assert().
flags=(-std=c11 -Os -UNDEBUG -Wall -Wextra -Werror -DCONFIG_RAINY_RGB_ANSI_LEDMAP=1)
native=${2:-}
sdk="$root/toolchain/zephyr-sdk-0.17.0"
tools="$sdk/riscv64-zephyr-elf"
arch=rv32imafc_zicsr_zifencei
crt="$tools/picolibc/riscv64-zephyr-elf/lib/$arch/ilp32f/crt0-semihost.o"
qemu="$sdk/sysroots/x86_64-pokysdk-linux/usr/bin/qemu-system-riscv32"

run_test() {
    local output=".work/$1"
    echo "Running $1"
    shift
    if [[ $native == --native ]]; then
        "${CC:-cc}" "${flags[@]}" "$@" -lm -o "$output"
        "$output"
        return
    fi
    "$tools/bin/riscv64-zephyr-elf-gcc" -march="$arch" -mabi=ilp32f \
        -specs=picolibc.specs --oslib=semihost -nostartfiles "$crt" \
        -Wl,--defsym=__flash=0x80000000,--defsym=__flash_size=0x100000 \
        -Wl,--defsym=__ram=0x80100000,--defsym=__ram_size=0x100000 \
        -T picolibc.ld "${flags[@]}" "$@" -lm -o "$output.elf"
    timeout 20s "$qemu" -machine virt -cpu rv32 -nographic -bios none -kernel "$output.elf" \
        -semihosting-config enable=on,target=native -no-reboot
}

run_test test_sleep_policy "$port/src/sleep/tests/test_sleep_policy.c" "$port/src/sleep/sleep_policy.c"
run_test test_tab -Wno-unused-parameter -I"$mock" -Isrc tests/tab.c
run_test test_ble -I"$mock" -Isrc tests/ble.c
run_test test_adapter -Wno-unused-parameter -I"$mock" -Isrc -I"$rgb" tests/adapter.c \
    src/{session,lighting}.c "$rgb/led_map.c"
rgb_sources=("$rgb"/{color,effects,led_map,overlay,ble_status,lighting}.c src/lighting.c)
run_test test_cue -Isrc -I"$rgb" tests/cue.c "${rgb_sources[@]}"
if [[ -f $root/zmk/src/rf_24g/zmk_24g.h ]]; then
    rf="$port/src/rf_24g"
    radio=(-DCONFIG_RAINY75_RF_24G=1 -I"$port/src")
    run_test test_tab_rf24g "${radio[@]}" -Wno-unused-parameter -I"$mock" -Isrc tests/tab.c
    run_test test_adapter_rf24g "${radio[@]}" -Wno-unused-parameter -I"$mock" -Isrc -I"$rgb" \
        tests/adapter.c src/{session,lighting}.c "$rgb/led_map.c"
    run_test test_proto_rf24g "$rf/tests/test_proto.c" "$rf/proto.c"
    run_test test_radio -Isrc -I"$rf" tests/radio.c "$rf/proto.c"
    run_test test_radio_nkro -DRF24G_KBD_STATE_LEN=15u -Isrc -I"$rf" tests/radio.c "$rf/proto.c"
    run_test test_overlay_rf24g "${radio[@]}" -I"$rgb" "$rgb/tests/test_overlay.c" "${rgb_sources[@]}"
    run_test test_cue_rf24g "${radio[@]}" -Isrc -I"$rgb" tests/cue.c "${rgb_sources[@]}"
fi
python3 tests/ruwords.py .work/cache/ru_50k.txt "$gen/ru_reference.h"
run_test test_ruwords -Isrc -I"$gen" tests/ruwords.c src/ruwords.c "$gen/assets.c"
run_test test -Isrc -I"$gen" -I"$rgb" tests/{test,completion}.c src/{predict,session,lighting,complete,ruwords}.c \
    "$gen"/{model,assets,words}.c "$rgb/led_map.c"
for suite in effects color overlay ble_status lighting; do
    run_test "test_$suite" -I"$rgb" "$rgb/tests/test_$suite.c" "${rgb_sources[@]}"
done
