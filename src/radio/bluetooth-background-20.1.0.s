// Bluetooth system module 010000000000000B, Horizon 20.1.0.
// Offsets are relative to the mapped NSO text. Apply only to the pinned build ID.
.text

.equ connect_message,   .text + 0x17520
.equ cancel_message,    .text + 0x17580
.equ get_client_state,  .text + 0x9f30
.equ mark_connecting,   .text + 0x8d68
.equ init_connect,      .text + 0x42990
.equ init_cancel,       .text + 0x429d0
.equ gatt_connect,      .text + 0xbe800
.equ start_auto_connect, .text + 0xa2110
.equ btm_state_pointer_page, .text + 0x15e000

.org 0x4918
    str w3, [sp, #4]           // Save is_direct across the driver state checks.
    str xzr, [sp, #8]          // Clear the six-byte address scratch field.

.org 0x4948
    tbnz w21, #0, connect_busy
    tbnz w0, #0, connect_busy
    ldr w2, [sp, #4]
    mov w0, w20
    mov x1, x19
    bl connect_message
    cbnz w0, connect_done
    bl get_client_state
    mov w1, w20
    mov x2, x19
    bl mark_connecting
    mov w0, wzr
    b connect_done
connect_busy:
    ldr w0, busy_result
connect_done:
    ldp x20, x19, [sp, #0x30]
    ldr x21, [sp, #0x20]
    ldp x29, x30, [sp, #0x10]
    add sp, sp, #0x40
    ret
.org 0x49a4
busy_result:
    .word 0x00029e71

.org 0x49c8
    str w3, [sp, #4]
    str xzr, [sp, #8]

.org 0x49f8
    tbnz w0, #0, cancel_busy
    tbz w21, #0, cancel_busy
    ldr w2, [sp, #4]
    mov w0, w20
    mov x1, x19
    bl cancel_message
    b cancel_done
cancel_busy:
    ldr w0, busy_result
cancel_done:
    ldp x20, x19, [sp, #0x30]
    ldr x21, [sp, #0x20]
    ldp x29, x30, [sp, #0x10]
    add sp, sp, #0x40
    ret

.org 0x17538
    str w2, [sp, #4]           // The initializer already clears the message.
    mov x19, x1
    bl init_connect
    ldr w8, [sp, #4]           // The following store writes the BSA is_direct byte.

.org 0x17598
    str w2, [sp, #4]
    mov x19, x1
    bl init_cancel
    ldr w8, [sp, #4]

// This GATT client call site is reached only for a background open.
.org 0x74fdc
    bl start_background_open

// Defaults for allow-list initiation when the stack has no configured scan parameters.
.org 0xa2214
    mov w11, #0x80            // 80 ms scan interval instead of 1.28 s.

.org 0xa2220
    mov w12, #0x40            // 40 ms scan window instead of 11.25 ms.

// Unused alignment after the return at 0x112c48 and before the function at 0x112c80.

// The installed MissionControl driver occupies both large alignment areas.
// In the release each slot uses at most three words after a verified RET.
.macro wake_slot pos, chain=1, combined=0
.ifdef COMBINED_WAKE
    .if \chain
        b .text + \combined
    .endif
    .org \combined
.endif
.ifdef WAKE_RELEASE
    .if \chain
        b .text + \pos
    .endif
    .org \pos
.endif
.endm

.ifndef WAKE_RELEASE
.ifndef COMBINED_WAKE
.org 0x112c4c
.endif
.endif
wake_slot 0xfa324, 0, 0xa22b4
start_background_open:
    stp x29, x30, [sp, #-0x10]!
    bl gatt_connect
wake_slot 0xfcb04, 1, 0xa2644
    tst w0, #0xff
    b.eq background_return
wake_slot 0x1070f4, 1, 0xa2754
    adrp x8, btm_state_pointer_page
    ldr x8, [x8, #0xe0]
wake_slot 0x107894, 1, 0xa2c94
    mov w9, #0x14a8
    ldrb w8, [x8, x9]
wake_slot 0x10d7a4, 1, 0xa3394
    cbnz w8, background_return
    // In mode NONE the address is registered but adding it does not start HCI initiation.
    bl start_auto_connect
wake_slot 0x10d7d4, 1, 0xa46e4
    mov w0, #1               // Preserve the result of the successful GATT open.
background_return:
    ldp x29, x30, [sp], #0x10
wake_slot 0x10d8c4, 1, 0xa4904
    ret
