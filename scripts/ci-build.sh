#!/usr/bin/env bash
# Run from the Predict checkout after preparing and testing one port.
set -euo pipefail
port=${1:?Expected the prepared port path}
variant=${2:?Expected usb-ble or rf24g}
if [[ ${GITHUB_REF_TYPE:-} == tag && $GITHUB_REF_NAME != "v$(<VERSION)" ]]; then
    echo "Tag $GITHUB_REF_NAME does not match VERSION" >&2
    exit 1
fi
case "$variant" in
    usb-ble) profiles=(standard compact compact-ram); flags=(); root=artifacts ;;
    rf24g)   profiles=(compact compact-ram); flags=(--rf24g); root=artifacts/rf24g ;;
    *) echo "Unknown port: $variant" >&2; exit 2 ;;
esac

# Include Halo's complete terms alongside the modified engine in each image.
licenses=.work/ci-licenses
mkdir -p "$licenses"
halo=https://raw.githubusercontent.com/narasim-teja/halo/197ccdf4cb75ca472892194ec503da7a52685701
for file in LICENSE APACHE-2.0.txt; do
    curl -fsSL --retry 3 "$halo/$file" -o "$licenses/halo-$file"
done
(
    cd "$licenses"
    sha256sum -c <<'HASHES'
58c2a2c8093df1729183bfa7d02dca473984b95a21c7bd10dd7524bb3d36eb51  halo-LICENSE
87a3f091ec773f0f8bae6652cfe07cbc3c2167a774c955b4275de01eaeafeaaa  halo-APACHE-2.0.txt
HASHES
)
cp LICENSE "$licenses/predict.txt"
cp models/LICENSE.md "$licenses/switch25.md"
cp "$port/LICENSE" "$licenses/port.txt"
cp "$port/NOTICE" "$licenses/port-NOTICE.txt"
cp "$port/zmk-src/LICENSE" "$licenses/zmk.txt"
cp "$port/zephyr/LICENSE" "$licenses/zephyr.txt"
cp "$port/bootloader/mcuboot/LICENSE" "$licenses/mcuboot.txt"
cp "$port/modules/lib/nanopb/LICENSE.txt" "$licenses/nanopb.txt"
cp "$port/modules/lib/zcbor/LICENSE" "$licenses/zcbor.txt"
cp "$port/modules/crypto/mbedtls/LICENSE" "$licenses/mbedtls.txt"
cp "$port/modules/crypto/tinycrypt/README.zephyr" "$licenses/tinycrypt.txt"
sdk="$port/toolchain/zephyr-sdk-0.17.0/riscv64-zephyr-elf/share/licenses"
cp "$sdk/picolibc/COPYING.picolibc" "$sdk/gcc/COPYING.RUNTIME" "$sdk/gcc/COPYING3" "$licenses/"

commit=$(git rev-parse HEAD)
{
    echo "### Rainy 75 Pro ANSI · $variant"
    echo
    echo '| Profile | Image (B) | Slot free (B) | Static RAM free (B) |'
    echo '| --- | ---: | ---: | ---: |'
} >> "$GITHUB_STEP_SUMMARY"

# Exercise the opt-in manual-confirm build on each port. Never package it.
echo "::group::Check $variant developer trial"
bash scripts/build.sh "$port" "${flags[@]}" --profile compact-ram --test-image
echo "::endgroup::"

# Profiles share generated sources. Only separate runners may build in parallel.
mkdir -p artifacts/packages
for profile in "${profiles[@]}"; do
    echo "::group::Build $variant $profile"
    bash scripts/build.sh "$port" "${flags[@]}" --profile "$profile"
    echo "::endgroup::"
    out=$root
    if [[ $profile != standard ]]; then out+="/$profile"; fi
    package="artifacts/packages/$profile"
    image="rainy75-ansi-$variant-$profile.bin"
    # Refuse to mix a previous run's files into a release.
    mkdir "$package"
    cp "$out/rainy75-predict.bin" "$package/$image"
    cp "$out/memory.json" "$package/"
    cp -R "$licenses" "$package/licenses"
    {
        echo "# Rainy 75 Pro ANSI · $variant · $profile"
        echo
        echo "**Experimental MCUboot application. Flashing over stock firmware can brick the keyboard.**"
        echo "Use a compatible MCUboot test slot with a known-good fallback. This image has no cryptographic signature."
        echo "This build automatically confirms itself about five seconds after initialization. Once confirmed, a reset will no longer roll it back."
        echo "Rainy75 deep sleep is enabled. For manual confirmation, build locally with --test-image."
        echo
        echo "Source and precautions: https://github.com/$GITHUB_REPOSITORY/blob/$commit/docs/build.md"
        echo "Port revision: $(git -C "$port" rev-parse HEAD)"
        echo
        sed -n '/^## Sources and terms/,$p' docs/build.md | \
            sed "s|](\\.\\./|](https://github.com/$GITHUB_REPOSITORY/blob/$commit/|g"
    } > "$package/README.md"
    (
        cd "$package"
        jq -er --arg profile "$profile" --arg variant "$variant" --arg image "$image" '
            select(.profile == $profile and .rf24g == ($variant == "rf24g")
                   and .manual_confirm == false and .deep_sleep == true)
            | .image_sha256 + "  " + $image' memory.json > SHA256SUMS
        sha256sum --check SHA256SUMS
        jq -r '"| \(.profile) | \(.image_size) | \(.free_for_growth) | \(.static_ram_free) |"' \
            memory.json >> "$GITHUB_STEP_SUMMARY"
    )
done
