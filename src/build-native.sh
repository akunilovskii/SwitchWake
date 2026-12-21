#!/bin/bash
set -euo pipefail
cd /tmp
lib="$DEVKITPRO/libnx"
tool="$DEVKITPRO/tools/bin"
ports="$DEVKITPRO/portlibs/switch"
cc="$DEVKITPRO/devkitA64/bin/aarch64-none-elf"
bash /src/build-module.sh | base64 -d > boot.nsp
cmp boot.nsp module.nsp
bash /src/radio/assemble.sh | base64 -d > wake.template
echo 'e4051a491069bc2778463fb059628307b4ffb834ec93aeb1de369a73a05cf711  module.nsp' | sha256sum -c - >&2
echo '11da1891ec74c021895d26d3845e7f7f2402dd0c355a0305d682859cabc342f6  wake.template' | sha256sum -c - >&2
common=(-std=c++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti)
g++ "${common[@]}" -DWAKE_TEST -no-pie -fsanitize=address,undefined -g -O0 \
  /src/native/{model,storage,test}.cpp -l:libcrypto.so.3 -o tests
./tests >&2
g++ "${common[@]}" -no-pie -fsanitize=address,undefined -g -O0 -I/src/native/test \
  /src/native/{model,radio,ui,test/scanner}.cpp -l:libcrypto.so.3 -o scanner-tests
./scanner-tests >&2
for file in module.nsp wake.template; do
    "$cc-objcopy" -I binary -O elf64-littleaarch64 -B aarch64 \
        --rename-section .data=.rodata,alloc,load,readonly,data,contents "$file" "$file.o"
done
"$cc-g++" "${common[@]}" -O2 -ffunction-sections -fdata-sections -march=armv8-a+crc+crypto \
    -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -isystem "$lib/include" \
    -isystem "$ports/include/freetype2" -isystem "$ports/include" -specs="$lib/switch.specs" \
    /src/native/{model,storage,radio,ui,draw,main}.cpp module.nsp.o wake.template.o \
    -Wl,--gc-sections -L"$ports/lib" -L"$lib/lib" -Wl,--start-group \
    -lfreetype -lharfbuzz -lbz2 -lpng -lz -lnx -Wl,--end-group -o setup.elf
"$tool/nacptool" --create "SwitchWake" "SwitchWake" "0.5.0" setup.nacp
"$tool/elf2nro" setup.elf SwitchWake.nro --nacp=setup.nacp --icon=/icon.jpg
base64 -w0 SwitchWake.nro
