#!/bin/bash
set -euo pipefail
cd /tmp
lib=$DEVKITPRO/libnx
tool=$DEVKITPRO/tools/bin
cc=$DEVKITPRO/devkitA64/bin/aarch64-none-elf
gcc -std=c11 -Wall -Wextra -Werror /src/test_wake.c -o test_wake
./test_wake >&2
gcc -std=c11 -Wall -Wextra -Werror /src/test_sleep_log.c -o test_sleep_log
./test_sleep_log >&2
mkdir exefs
"$cc-gcc" -Os -Wall -Wextra -Werror -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -I"$lib/include" -specs="$lib/switch.specs" /src/switchwake.c -L"$lib/lib" -lnx -o wake.elf
"$tool/elf2nso" wake.elf exefs/main
"$tool/npdmtool" /src/switchwake.json exefs/main.npdm
python3 -B /src/check_syscalls.py "$cc-objdump" wake.elf exefs/main.npdm >&2
"$tool/build_pfs0" exefs module.nsp >&2
base64 -w0 module.nsp
