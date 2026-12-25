#!/usr/bin/env bash
# Run once from a fresh, pinned port checkout on an Ubuntu runner.
set -euo pipefail

sdk=zephyr-sdk-0.17.0
base=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.17.0
fetch() {
    local file="../downloads/$1"
    if [[ ! -f $file ]]; then
        curl --fail --location --silent --show-error --retry 3 "$base/$1" -o "$file"
    fi
    echo "$2  $file" | sha256sum --check
    tar -xf "$file" -C "$3"
}

# Cache only the archives. SDK setup installs host tools with absolute paths.
mkdir -p ../downloads toolchain
fetch "${sdk}_linux-x86_64_minimal.tar.xz" \
    0514d2c684dfb5f6327374bfed0b3dcf727ff1500195d26b3730f98252fed095 toolchain
fetch toolchain_linux-x86_64_riscv64-zephyr-elf.tar.xz \
    cd97784c88de0207c93cf386f79d8d2606b46598dc74d4ad12cadd5617595964 "toolchain/$sdk"
(cd "toolchain/$sdk" && ./setup.sh -t riscv64-zephyr-elf -h -c)

python3 -m venv .venv
source .venv/bin/activate
python -m pip install west==1.5.0
west init -l zmk
west update --narrow -o=--depth=1
python -m pip install -r zephyr/scripts/requirements-base.txt \
    -r bootloader/mcuboot/scripts/requirements.txt protobuf grpcio-tools
west zephyr-export
west patch -b ../patches apply
