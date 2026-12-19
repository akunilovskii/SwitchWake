// BCM4356A3, Horizon 20.1.0. Only the original download's wake handlers change.
// The save word at wake_data+4 holds two flag bits. Keep its entire low byte.
// RC01 uses three-bit fields. RC02 trades one bit per field for the full
// discriminator byte from the last event. RC03 checks HCI framing. RC04
// tests a targeted connection event using the existing armed wake transition.
.syntax unified
.thumb
.text
.equ wake_data, 0x20d3e4
.equ enable_byte, 0x203905
.equ saved_flags, 0x2048cb

.ifdef WAKE_RELEASE
.equ RADIO_PEER, 1
.endif
.ifdef RADIO_PEER
.equ RADIO_STATUS, 1
.endif
.ifdef RADIO_STATUS
.equ width, 1
.ifdef RADIO_PEER
.equ diagnostic_code, 0x78
.else
.equ diagnostic_code, 0x77
.endif
.else
.ifdef RADIO_EVENT
.equ width, 2
.equ diagnostic_code, 0x76
.else
.equ width, 3
.equ diagnostic_code, 0x75
.endif
.endif
.equ limit, (1 << width) - 1

.macro count index
.ifdef RADIO_STATUS
    movs r0, #(1 << \index)
.else
    movs r0, #(8 + \index * width)
.endif
    bl increment
.endm

.macro exit_alternate
alternate_exit:
    movs r0, #0
    bl .text + 0x1373c
    pop.w {r4, r5, r6, lr}
    b.w .text + 0xd7ada
.endm

.macro compare_peer mismatch
    // Central role, public address and the configured controller in wire order.
    ldrh r2, [r4, #6]
    cmp r2, #0
    bne \mismatch
    ldr r2, [r4, #8]
    ldr r3, peer_low
    cmp r2, r3
    bne \mismatch
    ldrh r2, [r4, #12]
    movw r3, #0x0000
    cmp r2, r3
.endm

.org 0xd1210
primary:
.ifdef RADIO_STATUS
    push {r2, r3, r4, r5, r6, lr}
.else
    push {r4, r5, r6, lr}
.endif
    mov r4, r0
    ldr r5, primary_enable
    ldrb r0, [r5, #3]
    cmp r0, #2
    bne forward
.ifdef RADIO_PEER
    ldrb r0, [r5]
    cbz r0, forward
    ldrb r0, [r4, #2]
    cmp r0, #2
    beq advertising_report
    // Only a full legacy LE Connection Complete with status 0. Do not
    // access the address until event code, length and subevent are checked.
    ldrh r2, [r4]
    movw r3, #0x133e
    cmp r2, r3
    bne forward
    ldrh r2, [r4, #2]
    cmp r2, #1
    bne forward
.ifdef WAKE_RELEASE
    compare_peer forward
    bne forward
.else
    bl match_wake_peer
    bne forward
    count 1
.endif
    // The paired control records the same match, then follows the stock path.
.if RADIO_PEER
    b peer_transition
.else
    b forward
.endif
advertising_report:
    // Preserve the type-2 ROM predicate with r0 still holding 2.
    bl .text + 0x12c32
    cbnz r0, forward
peer_transition:
.else
    count 1
    ldrb r0, [r4, #2]
.ifdef RADIO_STATUS
    bl capture_header
.else
.ifdef RADIO_EVENT
    ldr r6, primary_data
    strb r0, [r6, #7]
.endif
.endif
    cmp r0, #2
    bne forward
    count 2
    ldrb r0, [r5]
    cbz r0, forward
    count 3
    movs r0, #2              // Stock ROM sees the armed state, not the shift.
    bl .text + 0x12c32
    cbnz r0, forward
.endif
    movs r6, #2

// Both branches use the same pin, configured polarity and state transition.
signal_gpio:
    ldrb r0, [r5, #5]
    subs r1, r0, #1
    lsrs r1, #31
    ldrb r0, [r5, #4]
    bl .text + 0x69006
commit:
    movs r0, #1
    strb r0, [r5, #3]
    ldr r1, primary_data
    strb r6, [r1]
.ifdef RADIO_PEER
.ifdef WAKE_RELEASE
    b.w finish
.else
    b.w count_transition
.endif
.else
    // Count the completed transition by reason: 0 host, 1 alternate, 2 primary.
.ifdef RADIO_STATUS
    movs r0, #128
    lsrs r0, r6
.else
    movs r0, #(8 + 7 * width)
    .rept width
        subs r0, r6
    .endr
.endif
    bl increment
    b.w finish
.endif
forward:
    mov r0, r4
.ifdef RADIO_STATUS
    pop.w {r2, r3, r4, r5, r6, lr}
.else
    pop.w {r4, r5, r6, lr}
.endif
    b.w .text + 0x23038
.ifndef WAKE_RELEASE
    exit_alternate
.endif
.balign 4
primary_enable: .word enable_byte
primary_data: .word wake_data
.ifdef WAKE_RELEASE
peer_low: .word 0x0000
.endif
.org 0xd1288

.org 0xd29fa
alternate:
    ldr r5, alternate_enable
    ldrb r0, [r5, #3]
    cmp r0, #2
    bne .text + 0xd2a8a
.ifndef WAKE_RELEASE
    count 4
.endif
    ldrb r0, [r5]
    cmp r0, #0
    beq .text + 0xd2a8a
    movs r6, #1
    b.w signal_gpio
.ifdef RADIO_PEER
.ifndef WAKE_RELEASE
count_transition:
    movs r0, #128
    lsrs r0, r6
    bl increment
.endif
.endif
finish:
    cmp r6, #1
    bne restore_flags
    ldr r1, [r4]
    ldrb.w r0, [r4, #0xa2]
    bl .text + 0x27b4

restore_flags:
    ldr r1, flag_address
    ldr r2, data_address
    ldrb r0, [r1]
    ldrb r2, [r2, #4]
    bfi r0, r2, #0, #2
    strb r0, [r1]
    cmp r6, #1
    beq.w alternate_exit
    bl .text + 0xd7a4c
    bl .text + 0xd7ada
.ifdef WAKE_RELEASE
    // The host handler is untouched and never calls this shared tail.
    b.w forward
    exit_alternate
.else
    cmp r6, #2
    beq.w forward
    pop {r4, r5, r6, pc}
.ifndef RADIO_PEER
.ifdef RADIO_STATUS
unknown_header:
    bic r2, #0x8000
    b.w save_header
.endif
.endif
.endif
.org 0xd2a50

.ifdef WAKE_RELEASE
// The original alternate handler's literals stay intact in the download.
.org 0xd2ab0
alternate_enable: .word enable_byte
.org 0xd2ac4
data_address: .word wake_data
flag_address: .word saved_flags
.else
// Three earlier literals are shared with other handlers and stay in place.
.org 0xd2abc
alternate_enable: .word enable_byte
flag_address: .word saved_flags
data_address: .word wake_data
.org 0xd2ad0

// This vendor command already returns up to five bytes. Keep 1, 2, 3, 5
// compatible and dedicate one fixed, local subcommand to the wake snapshot.
.org 0xd40d8
    push {r1, r2, r3, r4, r5, r6, r7, lr}
    add.w r4, r0, #9
    mov r7, sp
    movs r5, #0
    ldrb r2, [r4, #3]
    strb r2, [r7]
    cmp r2, #1
    beq by_address
    cmp r2, #2
    beq by_handle
    cmp r2, #3
    beq link_info
    cmp r2, #5
    beq reason
    cmp r2, #diagnostic_code
    beq diagnostic
    movs r7, #0
    movs r2, #0
    movs r5, #0x12
    b send
by_address:
    adds r0, r4, #4
    bl .text + 0x4b13e
    b lookup
by_handle:
    ldrh r0, [r4, #4]
    movs r1, #5
    bl .text + 0x4b2b8
lookup:
    cbnz r0, found
    movs r0, #255
    movs r5, #0x12
    b short_reply
found:
    ldrb.w r0, [r0, #0xf1]
    lsrs r0, #5
    b short_reply
reason:
    ldr r0, query_data
    ldrb r0, [r0]
short_reply:
    strb r0, [r7, #1]
    movs r2, #2
    b send
link_info:
    ldrh r6, [r4, #4]
    movs r1, #5
    mov r0, r6
    bl .text + 0x4b2b8
    strb r5, [r7, #4]
    cbnz r0, link_found
    movs r5, #0x12
    b long_reply
link_found:
    strh r6, [r7, #1]
    ldr r1, [r0, #0x1c]
    ubfx r1, r1, #15, #1
    strb r1, [r7, #3]
    ldr r1, [r0, #0x1c]
    lsls r1, #16
    bmi long_reply
    ldr r0, [r0]
    bl .text + 0x4bc4a
    ldrb.w r0, [r0, #0x158]
    ubfx r0, r0, #7, #1
    strb r0, [r7, #4]
    b long_reply
diagnostic:
    ldr r0, query_data
    ldr r1, [r0, #4]
    str.w r1, [r7, #1]
    uxtb r1, r1
    str r1, [r0, #4]
    ldrb r0, [r0]
    strb r0, [r7, #1]
long_reply:
    movs r2, #5
send:
    ldrh r0, [r4]
    mov r3, r7
    mov r1, r5
    bl .text + 0x25f0
    pop {r1, r2, r3, r4, r5, r6, r7, pc}
.org 0xd4184
.org 0xd4188
query_data: .word wake_data

.org 0xd7b44
    strb r2, [r5, #4]
.org 0xd7b7e
    count 0
    b rearmed
.org 0xd7b88

.org 0xd7bf8
    cbz r4, host_return
    ldr r5, host_enable
    ldrb r0, [r5]
    cbz r0, host_return
    ldrb r6, [r5, #3]
    subs r6, #2
    bne host_return
    b.w commit
host_return:
    pop {r4, r5, r6, pc}
increment:
.ifdef RADIO_STATUS
    // One presence bit per counter. Only the diagnostic byte can lose a
    // concurrent update, and the original saved flags remain untouched.
    push {r1, r2, lr}
    ldr r1, host_data
    ldrb r2, [r1, #5]
    orrs r2, r0
    strb r2, [r1, #5]
    pop {r1, r2, pc}
.ifdef RADIO_PEER
match_wake_peer:
    // Z=1 only for central role, public peer, and the configured controller.
    compare_peer match_done
match_done:
    bx lr
.balign 4
peer_low: .word 0x0000
.else
capture_header:
    // Read the status only for a full legacy LE Connection Complete frame.
    ldrh r2, [r4]
    movw r3, #0x133e
    cmp r2, r3
    it eq
    cmpeq r0, #1
    bne.w unknown_header
    ldrb r2, [r4, #3]
    orr r2, #0x8000
save_header:
    ldr r3, host_data
    strh r2, [r3, #6]
    bx lr
.endif
.else
    push {r1, r2, r3, lr}
    ldr r1, host_data
    ldrex r2, [r1, #4]
    lsr.w r3, r2, r0
    and r3, #limit
    cmp r3, #limit
    beq saturated
    movs r3, #1
    lsls r3, r0
    adds r2, r3
    // Never stall a radio callback if interrupted during the diagnostic update.
    strex r3, r2, [r1, #4]
    pop {r1, r2, r3, pc}
saturated:
    clrex
    pop {r1, r2, r3, pc}
.endif
.org 0xd7c34

.org 0xd7c50
host_enable: .word enable_byte
host_data: .word wake_data
rearmed:
    movs r0, #2
    strb r0, [r4]
    strb r6, [r5]
    pop {r4, r5, r6, pc}
.org 0xd7c64
.endif
