#!/usr/bin/env bash
# Copyright (c) 2026 SP9TKN, MIT license (see COPYING).
#
# Build the firmware on Linux or macOS (the counterpart of build_win.ps1, used
# by the GitHub workflow). Needs GCC 9.3.1 for ARM (xPack arm-none-eabi-gcc
# 9.3.1; newer versions fail on warnings in the nRF5 SDK), make and Python 3.
#
#   GNU_INSTALL_ROOT=<path to the bin/ folder of the compiler>/ tools/build_release.sh [version]
#
# Without a version: last upstream tag + "-sp9tkn-" + build date (UTC).
# Output in _build/:
#   t-echo-lora-aprs-<version>.uf2          update (SoftDevice S140 7.2.0 already on the T-Echo)
#   t-echo-lora-aprs-with-sd-<version>.uf2  first installation (includes the SoftDevice)
set -euo pipefail
cd "$(dirname "$0")/.."

if [ $# -ge 1 ] && [ -n "$1" ]; then
	VER="$1"
else
	BASE="$(git describe --tags --abbrev=0 | sed 's/-sp9tkn.*$//')"
	VER="$BASE-sp9tkn-$(date -u +%y%m%d-%H%M)"
fi

# the version is compiled into these two files only - force their recompilation
rm -f _build/nrf52840_xxaa/main.c.o _build/nrf52840_xxaa/menusystem.c.o

make -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" VERSION="$VER"

APP=_build/nrf52840_xxaa.hex
SD=nrf5-sdk/components/softdevice/s140/hex/s140_nrf52_7.2.0_softdevice.hex

# Instead of Nordic's mergehex: SoftDevice without its end-of-file record + application
# (uf2conv stops at the first EOF record; the areas do not overlap: SD < 0x27000 <= application).
{ tr -d '\r' < "$SD" | grep -v '^:00000001FF'; tr -d '\r' < "$APP"; } > _build/merged.hex

python3 -I tools/uf2conv.py "$APP" -f 0xADA52840 -c -o "_build/t-echo-lora-aprs-$VER.uf2"
python3 -I tools/uf2conv.py _build/merged.hex -f 0xADA52840 -c -o "_build/t-echo-lora-aprs-with-sd-$VER.uf2"

echo "Version: $VER"
ls -l "_build/t-echo-lora-aprs-$VER.uf2" "_build/t-echo-lora-aprs-with-sd-$VER.uf2"
