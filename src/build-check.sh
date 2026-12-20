#!/bin/bash
set -euo pipefail
cd /tmp
lib=$DEVKITPRO/libnx
"$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" -O2 -Wall -Wextra -Werror -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -I"$lib/include" -specs="$lib/switch.specs" /src/check.c -L"$lib/lib" -lnx -o check.elf
"$DEVKITPRO/tools/bin/nacptool" --create "SwitchWake Check" "SwitchWake" "0.2.0" check.nacp
"$DEVKITPRO/tools/bin/elf2nro" check.elf check.nro --nacp=check.nacp
base64 -w0 check.nro
