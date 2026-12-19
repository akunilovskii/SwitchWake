#!/bin/bash
set -euo pipefail
cd /src/radio
function assemble {
    local prefix=$1 source=$2 name=$3
    shift 3
    "${prefix}-as" "$@" -o "/tmp/$name.o" "$source"
    "${prefix}-ld" -Ttext=0 -e 0 -o "/tmp/$name.elf" "/tmp/$name.o"
    "${prefix}-objcopy" -j .text -O binary "/tmp/$name.elf" "/tmp/$name.bin"
}
a64=/opt/devkitpro/devkitA64/bin/aarch64-none-elf
assemble "$a64" bluetooth-background-20.1.0.s base --defsym COMBINED_WAKE=1
assemble "$a64" bluetooth-native-wake-20.1.0.s host --defsym BACKGROUND_TRACE=1 --defsym RECOVER_CANCEL=1 --defsym CANCEL_WAKE_DIRECT=1 --defsym EXACT_PEER=1 --defsym CLOSE_WAKE_PEER=1 --defsym CLOSE_FILTER_PEER=1 --defsym COMBINED_WAKE=1 --defsym TRACE_SLEEP_READY=1 --defsym WAKE_RELEASE=1
assemble /opt/devkitpro/devkitARM/bin/arm-none-eabi bcm4356a3-wake-counters.s radio -mcpu=cortex-m3 -mthumb --defsym WAKE_RELEASE=1
{
    printf IPS32
    truncate -s $((0xa4910)) /tmp/base.bin
    # Each line maps a source range to its destination, excluding the NSO header.
    while read -r name destination start length; do
        printf '%08x%04x' "$((16#$destination + 256))" "$length" | sed 's/../\\x&/g' | xargs -0 printf '%b'
        dd if="/tmp/$name.bin" bs=1 skip="$((16#$start))" count="$length" status=none
    done < layout.txt
    printf EEOF
} | base64 -w0
