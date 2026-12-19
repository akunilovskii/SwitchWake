// Horizon 20.1.0 Bluetooth sysmodule. Offsets are relative to the mapped NSO text.
.text

// A standalone legacy build uses older RET slots. The current release shares
// the combined layout and the peer checks, without exposing debug snapshots.
.ifdef WAKE_RELEASE
.ifndef COMBINED_WAKE
.equ LEGACY_SLOTS, 1
.endif
.else
.ifdef EXACT_PEER
.equ OBSERVE_PEER, 1
.endif
.endif

// The installed MissionControl driver occupies both large alignment areas.
// In the release each slot uses at most three words after a verified RET.
// The combined profile keeps MissionControl's two shared regions intact.
// The linker places subsection 1 in RET padding before the main hooks in 2.
.macro combined_slot pos, chain=1
.ifdef COMBINED_WAKE
    .if \chain
        b .text + \pos
    .endif
    .org \pos
.endif
.endm

.macro wake_slot pos, chain=1, combined=0
.if \combined
    combined_slot \combined, \chain
.endif
.ifdef LEGACY_SLOTS
    .if \chain
        b .text + \pos
    .endif
    .org \pos
.endif
.endm

.equ acknowledge_psc,   .text + 0xfe3c8
.equ queue_bta_action,   .text + 0x69750
.equ update_filter_peer, .text + 0xa2ca0
.equ start_auto_connect, .text + 0xa2110
.equ sleep_thread,      .text + 0x421dc
.equ btm_state_pointer_page, .text + 0x15e000
.equ finish_active_adapter_address, .text + 0x3fe8
.equ finish_inactive_adapter_address, .text + 0x43ec
.equ handle_hci_command_complete, .text + 0xb8760
.equ handle_hci_command_status, .text + 0xb8940
.equ handle_le_connection_complete, .text + 0xa02e0
.equ finish_create_connection_cancel, .text + 0xcbb74
.equ wake_trace_page, .text + 0x2f3000
.equ wake_create_reply, 0xca0  // Eight writable bytes beyond the MOD0 BSS end, within the NSO mapping.
.equ wake_cancel_reply, wake_create_reply + 2
.equ wake_connection_complete, wake_create_reply + 4
.equ wake_early_cancel, wake_create_reply + 6
.equ reply_awaiting, 0x100
.equ reply_received, 0x200

// There is unused alignment after the startup routine's terminal branch.
.ifndef LEGACY_SLOTS
.org 0xc4
.endif
.macro le_complete_handler
wake_slot 0xe1f74, 0
trace_le_connection_complete:
    cmp w1, #19            // LE Connection Complete parameters, including the subevent byte.
    b.lo finish_le_connection_complete
wake_slot 0xe2b34
    adrp x9, wake_trace_page
    ldrh w8, [x9, #wake_create_reply]
wake_slot 0xe2bc4
    cbz w8, finish_le_connection_complete
    ldrb w8, [x0]
wake_slot 0xe3014
    orr w8, w8, #reply_received
    strh w8, [x9, #wake_connection_complete]
wake_slot 0xe3084
finish_le_connection_complete:
    b handle_le_connection_complete

.endm
.ifndef LEGACY_SLOTS
le_complete_handler
.endif

.ifndef BACKGROUND_TRACE
trace_early_cancel:
    adrp x9, wake_trace_page
    ldrh w8, [x9, #wake_cancel_reply]
    cbnz w8, finish_cancel_prologue
    strb w30, [x9, #wake_early_cancel] // Low byte of the caller's return offset, unaffected by page ASLR.
finish_cancel_prologue:
    stp x29, x30, [sp, #-0x10]!
    b finish_create_connection_cancel
.endif

.ifndef WAKE_RELEASE
.org 0x3fe4
    b append_active_wake_snapshot
.ifdef CLOSE_WAKE_PEER
    b finish_active_close
.endif

.org 0x43e8
    b append_inactive_wake_snapshot
.ifdef CLOSE_WAKE_PEER
    b finish_inactive_close
.endif
.endif
.ifdef BACKGROUND_TRACE
.ifdef TRACE_SLEEP_READY
.org 0x1ade0
    bl snapshot_sleep_ready
.endif
.ifdef OBSERVE_PEER
.org 0x4eedc
    b observe_wake_code
.endif
.ifdef CLOSE_WAKE_PEER
// BTA close saves a copy of the peer and client in the outgoing close event.
// The link record itself is gone by the time GATT_Disconnect has returned.
.org 0x74de8
    b remember_close_transport
.org 0x74e00
    b check_wake_close
.endif
.ifdef CANCEL_WAKE_DIRECT
.org 0x75144
    b finish_background_cancel
.endif
.ifdef CLOSE_WAKE_PEER
// Each fragment occupies verified 12-byte alignment after a RET. The BTA
// thread owns both registration tables. Never write to either table directly.
.macro close_slot pos
    b .text + \pos
    .org \pos
.endm
.equ find_background_peer, .text + 0xc9f80
.equ mark_background_peer, .text + 0x79430
.equ cancel_gatt_open, .text + 0xbe890
.equ close_result, wake_create_reply + 19

.org 0x751b4
remember_close_transport:
    mov w22, w8              // Classic still needs x22 as a pointer and skips this site.
    mov x0, x21
    b .text + 0x74dec
.org 0x75dc4
check_wake_close:
    cmp x22, #2              // LE only, after the local or remote close.
    b.ne deliver_close
close_slot 0x75e54
    adrp x9, wake_trace_page
    ldrb w8, [x9, #wake_create_reply + 16]
close_slot 0x76054
    tst w8, #8               // A warm accept list permits exact-peer initiation.
.ifdef CLOSE_FILTER_PEER
    b.eq check_sleep_target
.else
    b.eq deliver_close
.endif
close_slot 0x76574
check_close_address:
    ldur x8, [sp, #5]
    and x8, x8, #0xffffffffffff
close_slot 0x76854
    mov x9, #0x0000
    movk x9, #0x0000, lsl #16
close_slot 0x76b54
    movk x9, #0x0000, lsl #32
    cmp x8, x9
close_slot 0x79704
    b.ne deliver_close
    add x0, sp, #5
close_slot 0x79b94
    bl find_background_peer
    cbz x0, deliver_close
close_slot 0x79fa4
    ldrb w9, [sp, #4]
    sub w10, w9, #1
close_slot 0x7ae44
    cmp w10, #9
    b.hi deliver_close
close_slot 0x7b994
    ldrh w8, [x0]            // Sole initiator, no second client in the packed list.
    cmp w8, w9
close_slot 0x7bd14
    b.ne deliver_close
.ifndef WAKE_RELEASE
    mov w22, #1
.endif
close_slot 0x7d584
    mov w0, w9
    add x1, sp, #5
close_slot 0x7d6d4
    mov w2, wzr
    mov w3, wzr
close_slot 0x7d874
    bl mark_background_peer
.ifdef WAKE_RELEASE
    tbz w0, #0, deliver_close
close_slot 0x7dca4
.else
    tbz w0, #0, record_close
close_slot 0x7dca4
    mov w22, #3
.endif
    ldrb w0, [sp, #4]
close_slot 0x7dd54
    add x1, sp, #5
    mov w2, wzr              // Same background cancellation as the BTA cancel-open path.
close_slot 0x7dda4
    bl cancel_gatt_open
.ifndef WAKE_RELEASE
    bfi w22, w0, #2, #1
close_slot 0x7df24
    add x0, sp, #5
    bl find_background_peer
close_slot 0x7dfe4
    cbz x0, wake_peer_gone
    ldrb w8, [x0]            // An advertiser registration can keep this record alive.
close_slot 0x7e0a4
    cbnz w8, record_close
wake_peer_gone:
    orr w22, w22, #8
    b record_close
.org 0x7e214
record_close:
    adrp x9, wake_trace_page
    strb w22, [x9, #close_result]
.endif
close_slot 0x7ed04
deliver_close:
    mov w0, #5
    b .text + 0x74e04

.ifndef WAKE_RELEASE
// Encode the host diagnostic in a copy only. The real HCI replies stay intact.
.org 0x7ed44
finish_active_close:
    bl copy_close_result
    ldrh w8, [sp, #4]
    b .text + 0x3fec
.org 0x7f894
finish_inactive_close:
    bl copy_close_result
    ldr x19, [sp, #0x20]
    b .text + 0x43f0
.org 0x7f8b4
copy_close_result:
    adrp x9, wake_trace_page
    ldrb w9, [x9, #close_result]
close_slot 0x7fa24
    ldrb w8, [x11, #0x1b]
    bfi w8, w9, #4, #4
close_slot 0x7fa44
    strb w8, [x11, #0x1b]
    ret
.endif
.ifdef CLOSE_FILTER_PEER
// A cold accept list still has 128 free slots until the asynchronous vendor
// reply arrives. PSC 3 records the peer's BTM slot even on that first sleep.
.org 0x7fc44
check_sleep_target:
    ldrb w8, [x9, #wake_create_reply + 9]
    tst w8, #15
close_slot 0x7fe64
    b.eq deliver_close
    b check_close_address
.endif
.endif
.ifdef OBSERVE_PEER
.org 0x865f8
    b uart_packet
.endif
.ifdef COMBINED_WAKE
    .subsection 2
.endif
.org 0xa2110
    b trace_initiator
.ifdef TRACE_SLEEP_READY
.org 0xa21e8
    bl reuse_filter
.endif
.else
.org 0x1ade0
    bl acknowledge_with_ble_wake
.endif

.ifdef TRACE_SLEEP_READY
.ifndef WAKE_RELEASE
.org 0xb81fc
    b record_event
.endif
.endif
.org 0xb8274
    b trace_cancel_reply
    b trace_create_reply

.org 0xb8348
    b trace_le_connection_complete

.ifdef BACKGROUND_TRACE
.ifdef OBSERVE_PEER
.ifdef RADIO_COUNTERS
// FDA8/75 through /78 are local to the pinned downloads. Never accept an
// unsolicited completion or expose stale counters from the previous sleep.
.equ radio_snapshot, wake_create_reply + 24
.ifdef RADIO_PEER
.equ radio_command, 0x78
.equ radio_revision, 0x3430
.else
.ifdef RADIO_STATUS
.equ radio_command, 0x77
.equ radio_revision, 0x3330
.else
.ifdef RADIO_EVENT
.equ radio_command, 0x76
.equ radio_revision, 0x3230
.else
.equ radio_command, 0x75
.equ radio_revision, 0x3130
.endif
.endif
.endif
.org 0xc3144
radio_length:
    cmp w2, #9
    b.ne finish_command_complete
    b radio_subcommand
.org 0xc4e34
radio_subcommand:
    ldurh w8, [x1, #3]
    mov w10, #(radio_command << 8)
    b radio_success
.org 0xc4ea4
radio_success:
    cmp w8, w10
    b.ne finish_command_complete
    b radio_pending
.org 0xc7b74
radio_pending:
    adrp x9, wake_trace_page
    ldr x8, [x9, #radio_snapshot]
    b radio_match
.org 0xc8314
radio_match:
    cmp x8, #1
    b.ne finish_command_complete
    b radio_value
.org 0xc9054
radio_value:
    ldur w10, [x1, #5]
    movk x10, #0x4352, lsl #32
    b radio_publish
.org 0xc92f4
radio_publish:
    movk x10, #radio_revision, lsl #48
    str x10, [x9, #radio_snapshot]
    b read_reason
.org 0xc93a4
radio_property:
    ldr x12, [x10, #radio_snapshot]
    str x12, [x11, #8]
    b snapshot_wake_code_done
.endif
.org 0xc9404
check_reason_status:
    cmp w8, #0x500
    b.ne finish_command_complete
    b read_reason
.org 0xc9454
read_reason:
    ldrb w8, [x1, #5]
    cmp w8, #3
    b limit_reason
.org 0xc9e94
limit_reason:
    mov w10, #3
    csel w10, w8, w10, lo
    b record_reason
.org 0xcaf84
record_reason:
    orr w10, w10, #8
    adrp x9, wake_trace_page
    b finish_reason
.org 0xcb444
finish_reason:
    strb w10, [x9, #wake_create_reply + 21]
    b finish_command_complete
.ifdef RADIO_COUNTERS
.org 0xcb9c4
radio_failed:
    str xzr, [x9, #radio_snapshot]
    b restore_psc_args
.endif
.endif
.org 0xcbb50
    bl trace_background_create
.org 0xcbba0
    bl trace_background_cancel
.else
.org 0xcbb70
    b trace_early_cancel
.endif

// Atmosphère maps the rest of the final text page as executable before the rodata page.
.ifdef TRACE_SLEEP_READY
// Match all six host-order bytes in the ten BTM records at critical sleep.
.ifdef OBSERVE_PEER
// Only a critical resume followed by FullAwake can queue this read. Never
// submit during sleep or intermediate resumes, or wait for a reply in PSC.
.org 0xcbd54
track_resume:
    cmp w1, #4
    b.ne reset_power_history
    b mark_resume
.org 0xcbe94
mark_resume:
    strb w1, [x9, #wake_create_reply + 22]
.ifdef RADIO_COUNTERS
    str xzr, [x9, #radio_snapshot]
.endif
    b retain_phase
.org 0xcc1c4
check_resume:
    cbnz w1, retain_phase
    ldrb w8, [x9, #wake_create_reply + 22]
    b consume_resume
.org 0xcc2a4
consume_resume:
    cbz w8, retain_phase
    strb wzr, [x9, #wake_create_reply + 22]
    b check_reason
.org 0xcc314
check_reason:
.ifdef RADIO_COUNTERS
    mov w8, #1
    str x8, [x9, #radio_snapshot]
.else
    ldrb w8, [x9, #wake_create_reply + 21]
    cbnz w8, retain_phase
.endif
    b save_psc_args
.org 0xcc594
save_psc_args:
    stp x0, x1, [sp, #-0x30]!
    stp x2, x30, [sp, #16]
    b prepare_reason
.org 0xcc624
prepare_reason:
.ifdef RADIO_COUNTERS
    mov w8, #radio_command
.else
    mov w8, #5
.endif
    strb w8, [sp, #32]
    b setup_reason
.org 0xcc944
setup_reason:
    mov w0, #0xfda8
    mov w1, #1
    b mark_reason
.org 0xcccb4
mark_reason:
    strb w1, [x9, #wake_create_reply + 21]
    add x2, sp, #32
    b send_reason
.org 0xccdc4
send_reason:
    adr x3, ignore_reason_callback
    bl .text + 0x69020
    b check_queued
.org 0xccf14
check_queued:
    adrp x9, wake_trace_page
    cbz w0, restore_psc_args
    b queue_failed
.org 0xcd2f4
queue_failed:
    mov w8, #2
    strb w8, [x9, #wake_create_reply + 21]
.ifdef RADIO_COUNTERS
    b radio_failed
.else
    b restore_psc_args
.endif
.org 0xcd494
restore_psc_args:
    ldp x2, x30, [sp, #16]
    ldp x0, x1, [sp], #0x30
    b retain_phase
.org 0xcd604
ignore_reason_callback:
    // The Command Complete observer below already captured the response.
    ret
.org 0xcd804
check_reason_opcode:
    mov w9, #0xfda8
    cmp w8, w9
    b check_reason_length
.org 0xcd8a4
check_reason_length:
    b.ne filter_reply
    cmp w2, #6
    b check_reason_payload
.org 0xcdc84
check_reason_payload:
.ifdef RADIO_COUNTERS
    b.ne radio_length
.else
    b.ne finish_command_complete
.endif
    ldurh w8, [x1, #3]
    b check_reason_status
// The UART receiver has finished the packet. x0 and x1 are replaced before
// enqueueing x2. Keep the receiver byte separate from the dispatcher's mask.
.org 0xce614
observe_wake_code:
    // Stock callback has checked status and subcommand 5 of FDA8.
    str w8, [sp, #12]
    adrp x9, wake_trace_page
    b encode_wake_code
.org 0xce874
encode_wake_code:
    cmp w8, #3
    mov w10, #3
    b bound_wake_code
.org 0xce924
bound_wake_code:
    csel w10, w8, w10, lo
    orr w10, w10, #8
    b store_wake_code
.org 0xce9f4
store_wake_code:
    strb w10, [x9, #wake_create_reply + 21]
    b .text + 0x4eee0
.org 0xcf304
snapshot_wake_code:
    ldrb w8, [x10, #wake_create_reply + 20]
    ldrb w12, [x10, #wake_create_reply + 21]
    b combine_wake_code
.org 0xcfa64
combine_wake_code:
    and w8, w8, #15
    orr w8, w8, w12, lsl #4
.ifdef RADIO_COUNTERS
    b radio_property
.else
    b snapshot_wake_code_done
.endif
.org 0xd04f4
reset_wake_code:
    strb wzr, [x9, #wake_create_reply + 21]
    b freeze_power_history
.org 0xd1dd4
uart_packet:
    ldrh w0, [x2]
    cmp w0, #0x1000
    b uart_type
.org 0xd2284
uart_type:
    b.ne uart_done
    ldrh w0, [x2, #2]
    b uart_size
.org 0xd2d34
uart_size:
    cmp w0, #4
    b.lo uart_done
    b uart_code
.org 0xd2d54
uart_code:
    ldrb w0, [x2, #8]
    cmp w0, #0x3e
    b uart_meta
.org 0xd31a4
uart_meta:
    b.ne uart_done
    ldrb w0, [x2, #10]
    b uart_subevent
.org 0xd3f54
uart_subevent:
    cmp w0, #1
    ccmp w0, #10, #4, ne
    b uart_completion
.org 0xd4434
uart_completion:
    b.ne uart_done
    ldrb w0, [x2, #11]
    b uart_status
.org 0xd47b4
uart_status:
    mov w1, #32
    cbz w0, uart_store
    b uart_error
.org 0xd5c24
uart_error:
    mov w1, #64
    cmp w0, #2
    b uart_cancel
.org 0xd6cf4
uart_cancel:
    b.ne uart_store
    mov w1, #128
    b uart_store
.org 0xd6e24
uart_store:
    adrp x0, wake_trace_page
    strb w1, [x0, #wake_create_reply + 18]
    b uart_done
.org 0xd7204
uart_done:
    mov w1, wzr
    b .text + 0x865fc
// Track the two vendor completions without touching the address retention fields.
// The upper nibble is frozen at LE Create Connection. The lower continues live.
.org 0xd80e4
power_reply:
    mov w9, #0xfc27
    cmp w8, w9
    b check_sleep_reply
.org 0xd8334
check_sleep_reply:
    mov w10, #1
    b.eq record_power_reply
    b check_second_reply
.org 0xd9434
check_second_reply:
    mov w9, #0xfd90
    cmp w8, w9
    b select_power_reply
.org 0xda594
select_power_reply:
    b.ne check_reason_opcode
    mov w10, #4
    b record_power_reply
.org 0xda764
record_power_reply:
    ldrb w8, [x1, #3]
    cmp w8, #0
    b encode_power_reply
.org 0xdbfb4
encode_power_reply:
    cset w8, ne
    lsl w10, w10, w8
    b read_power_history
.org 0xdc964
read_power_history:
    adrp x9, wake_trace_page
    ldrb w8, [x9, #wake_create_reply + 20]
    b save_power_history
.org 0xdc974
save_power_history:
    orr w8, w8, w10
    strb w8, [x9, #wake_create_reply + 20]
    b finish_command_complete
.org 0xdc984
freeze_power_history:
    ldrb w8, [x9, #wake_create_reply + 20]
    lsl w8, w8, #4
    b store_power_history
.org 0xdc994
store_power_history:
    strb w8, [x9, #wake_create_reply + 20]
    b select_peer
.org 0xdd8a4
reset_power_history:
    cmp w1, #1
    b.hi retain_phase
    b clear_power_history
.org 0xddd14
clear_power_history:
    strb wzr, [x9, #wake_create_reply + 20]
    b check_resume
.endif
.org 0xe1f74
sample_filter_peer:
    mov x12, #0x0000
    movk x12, #0x0000, lsl #16
    b peer_tail
.org 0xe2b34
peer_tail:
    movk x12, #0x0000, lsl #32
    add x10, x10, #0x4bc
    b peer_count
.org 0xe2bc4
peer_count:
    mov w11, #10
    b peer_loop
.org 0xe3014
peer_loop:
    ldrb w13, [x10, #8]
    cbz w13, peer_next
    b peer_read
.org 0xe3084
peer_read:
    ldr x13, [x10]
    and x13, x13, #0xffffffffffff
    b peer_compare
.org 0xe3184
peer_compare:
    cmp x13, x12
    b.eq peer_done
    b peer_next
.org 0xe4374
peer_next:
    add x10, x10, #9
    subs w11, w11, #1
    b peer_test
.org 0xe5034
peer_test:
    b.ne peer_loop
peer_done:
.ifdef WAKE_RELEASE
    // A cold connection can still be using the list. Keep only membership
    // for the close guard and a possible intermediate resume.
    strb w11, [x9, #wake_create_reply + 9]
    b forward_psc
.else
    ldrh w12, [x9, #wake_create_reply + 12]
    b report_reuse
.org 0xe52f4
freeze_filter_reply:
    orr w11, w11, w12
    strb w11, [x9, #wake_create_reply + 9]
    b freeze_status
.endif
.org 0xe5ce4
filter_reply:
    mov w9, #0xfce9
    cmp w8, w9
    b check_vendor_length
.org 0xe5ef4
check_filter_opcode:
    cmp w8, #1
    b.hi finish_command_complete
    b read_filter_result
.org 0xe5f04
read_filter_result:
    ldrb w9, [x1, #3]
    add w8, w8, #2
    b encode_filter_result
.org 0xe6124
encode_filter_result:
    lsl w8, w8, #4
    orr w8, w8, w9, lsl #8
    b pack_filter_result
.org 0xe71e4
pack_filter_result:
    adrp x9, wake_trace_page
.ifdef WAKE_RELEASE
    b store_filter_status
.else
    b previous_filter_result
.org 0xe7274
previous_filter_result:
    // Preserve the preceding operation even if several replies arrive in one sleep cycle.
    ldrb w10, [x9, #wake_create_reply + 12]
    lsl w10, w10, #2
    b save_filter_result
.org 0xe75e4
save_filter_result:
    and w10, w10, #0xc0
    orr w8, w8, w10
    b store_filter_status
.endif
.org 0xe7854
check_vendor_length:
    b.ne finish_command_complete
    cmp w2, #5
    b vendor_subcommand
.org 0xe7a84
vendor_subcommand:
    b.lo finish_command_complete
    ldrb w8, [x1, #4]
    b vendor_filter_index
.org 0xe80d4
vendor_filter_index:
    sub w8, w8, #0x0e
    b check_filter_opcode
.ifndef WAKE_RELEASE
.org 0xe8474
freeze_status:
    lsr w12, w12, #8
    strb w12, [x9, #wake_create_reply + 11]
    b forward_psc
.endif
.org 0xe90a4
store_filter_status:
    strh w8, [x9, #wake_create_reply + 12]
    strb wzr, [x9, #wake_create_reply + 14]
    b finish_command_complete
.org 0xe9254
retain_slot_0:
retain_phase:
    cbz w1, clear_retention
    cmp w1, #4
    b retain_slot_1
.org 0xe9964
retain_slot_1:
    b.ne check_retention_sleep
    ldrb w8, [x9, #wake_create_reply + 9]
    b retain_slot_2
.org 0xea224
retain_slot_2:
    and w8, w8, #15
    strb w8, [x9, #wake_create_reply + 14]
    b retain_slot_3
.org 0xea754
retain_slot_3:
    b forward_psc
check_retention_sleep:
    cmp w1, #3
    b retain_slot_4
.org 0xeaa34
retain_slot_4:
    b.ne snapshot_phase
    strb wzr, [x9, #wake_create_reply + 14]
    b retain_slot_5
.org 0xead64
retain_slot_5:
    b snapshot_phase
clear_retention:
    strh wzr, [x9, #wake_create_reply + 14]
    b retain_slot_6
.org 0xeaef4
retain_slot_6:
    b forward_psc
reuse_filter:
    adrp x9, wake_trace_page
    b retain_slot_7
.org 0xeb564
retain_slot_7:
    ldrb w8, [x9, #wake_create_reply + 14]
    strb wzr, [x9, #wake_create_reply + 14]
    b retain_slot_8
.org 0xebe94
retain_slot_8:
    cbz w8, normal_update
    cmp w0, #1
    b retain_slot_9
.org 0xed334
retain_slot_9:
    b.ne normal_update
    cmp w2, #3
    b retain_slot_10
.org 0xed474
retain_slot_10:
    b.ne normal_update
    ldrh w8, [x9, #wake_create_reply + 12]
    b retain_slot_11
.org 0xee0f4
retain_slot_11:
    bic w8, w8, #0xc0
    cmp w8, #0x20
    b retain_slot_12
.org 0xee2b4
retain_slot_12:
    b.ne normal_update
    ldr w8, [x1]
    b retain_slot_13
.org 0xef7d4
retain_slot_13:
    mov w10, #0x0000
    movk w10, #0x0000, lsl #16
    b retain_slot_14
.org 0xef864
retain_slot_14:
    cmp w8, w10
    b.ne normal_update
    b retain_slot_15
.org 0xef9b4
retain_slot_15:
    ldrh w8, [x1, #4]
    mov w10, #0x0000
    b retain_slot_16
.org 0xefaa4
retain_slot_16:
    cmp w8, w10
    b.ne normal_update
    b retain_slot_17
.org 0xefc44
retain_slot_17:
    mov w0, #1
.ifndef WAKE_RELEASE
    strb w0, [x9, #wake_create_reply + 15]
.endif
    b retain_slot_18
.org 0xf0184
retain_slot_18:
    ret
normal_update:
    b .text + 0xa1100
.ifndef WAKE_RELEASE
    b retain_slot_19
.org 0xf0ab4
retain_slot_19:
report_reuse:
    ldrb w13, [x9, #wake_create_reply + 15]
    strb wzr, [x9, #wake_create_reply + 15]
    b retain_slot_20
.org 0xf1304
retain_slot_20:
    cbz w13, freeze_original
    and w12, w12, #0x3f
    b retain_slot_21
.org 0xf1964
retain_slot_21:
    orr w12, w12, #0x40
freeze_original:
    b freeze_filter_reply
// Observe events before the stock dispatcher drops unsupported LE subevents.
// x11-x13 are overwritten by the jump table. w10 holds the event code minus one.
.org 0xf1bb4
record_event:
    cmp w10, #0x3d
    b.eq record_le
    b check_disconnect
.org 0xf1de4
check_disconnect:
    mov w11, #1
    cmp w10, #4
    b check_vendor
.org 0xf1e74
check_vendor:
.ifdef EXACT_PEER
    b.eq record_disconnect
.else
    b.eq merge_event
.endif
    cmp w10, #0xfe
    b vendor_event
.org 0xf1f84
vendor_event:
    b.ne event_done
    mov w11, #2
    b merge_event
.org 0xf2234
record_le:
    ldrb w11, [x9, #2]
    cmp w11, #10
    b classify_le
.org 0xf2314
classify_le:
    mov w11, #4
    csel w11, w11, wzr, eq
    b merge_event
.org 0xf2ce4
merge_event:
    adrp x12, wake_trace_page
    ldrb w13, [x12, #wake_create_reply + 16]
    b save_event
.org 0xf34c4
save_event:
    orr w13, w13, w11
    strb w13, [x12, #wake_create_reply + 16]
event_done:
    b .text + 0xb8200
.endif
.org 0xf37a4
reset_events:
.ifdef WAKE_RELEASE
    strb wzr, [x9, #wake_create_reply + 16]
.else
    str wzr, [x9, #wake_create_reply + 16]
.endif
    strh wzr, [x9, #wake_connection_complete]
.ifdef EXACT_PEER
.ifdef WAKE_RELEASE
    b select_peer
.else
    b reset_wake_code
.endif
// Select the exact peer only for a filtered request with one active target.
// The original transport header starts at x1 + 8 and carries a zero offset.
.org 0xf3a54
select_peer:
    ldrb w8, [x1, #15]
    cmp w8, #1
    b check_policy
.org 0xf4954
check_policy:
    b.ne submit_create
    adrp x10, btm_state_pointer_page
    b load_peer_table
.org 0xf90a4
load_peer_table:
    ldr x10, [x10, #0xe0]
    add x10, x10, #1, lsl #12
    b count_peers
.org 0xf9274
count_peers:
    ldrh w8, [x10, #0x4b8]
    mov w11, #0x807f
    b check_count
.org 0xf96e4
check_count:
    cmp w8, w11
    b.ne submit_create
    b check_record
.org 0xf9864
check_record:
    ldrb w8, [x10, #0x4c4]
    cbz w8, submit_create
    b read_record
.org 0xfa324
read_record:
    add x11, x10, #0x4bc
    ldr x11, [x11]
    b mask_target

.org 0xfcb04
load_target:
    mov x12, #0x0000
    movk x12, #0x0000, lsl #16
    b match_target
.org 0x1070f4
match_target:
    movk x12, #0x0000, lsl #32
    cmp x11, x12
    b encode_target
.org 0x107894
encode_target:
    b.ne submit_create
    rev x12, x12
    b set_target
.org 0x10d7a4
set_target:
    // Reversal leaves both the initiator policy and public address type zero.
    stur x12, [x1, #15]
    b set_supervision_timeout
.org 0x10d7d4
mark_target:
    mov w8, #8
    strb w8, [x9, #wake_create_reply + 16]
submit_create:
    b .text + 0xb8e50
.org 0x10d8c4
mask_target:
    and x11, x11, #0xffffffffffff
    b load_target
.ifndef WAKE_RELEASE
.org 0x1118b4
record_disconnect:
    ldrb w12, [x9, #1]
    cmp w12, #4
    b check_disconnect_length
.org 0x111a34
check_disconnect_length:
    b.lo event_done
    adrp x12, wake_trace_page
    b read_disconnect
.org 0x111b24
read_disconnect:
    ldrb w13, [x9, #5]
    strb w13, [x12, #wake_create_reply + 17]
    b disconnect_phase
.org 0x111fd4
disconnect_phase:
    ldrb w13, [x12, #wake_create_reply + 8]
    tbz w13, #7, before_critical_sleep
    b merge_event
.org 0x1120f4
before_critical_sleep:
    orr w11, w11, #16
    b merge_event
.endif
.org 0x1123f4
set_supervision_timeout:
    // Bound the lifetime of a silent wake link after switching back to USB.
    mov w8, #200
    strh w8, [x1, #30]
    b mark_target
.else
    b .text + 0xb8e50
.endif
.endif
.ifdef LEGACY_SLOTS
le_complete_handler
.else
.ifdef COMBINED_WAKE
    .subsection 1
.else
.org 0x114d84
.endif
.endif
.ifdef BACKGROUND_TRACE
wake_slot 0xe3184, 0, 0x86b94
trace_initiator:
    sub sp, sp, #0x50
    tst w0, #0xff
wake_slot 0xe4374, 1, 0x86cd4
    b.eq resume_initiator
    adrp x9, btm_state_pointer_page
wake_slot 0xe5034, 1, 0x86e34
    ldr x9, [x9, #0xe0]
    mov w8, #0x1530
wake_slot 0xe52f4, 1, 0x86ea4
    ldrb w8, [x9, x8]
    adrp x9, wake_trace_page
.ifdef WAKE_RELEASE
    // Direct cancellation needs the prior state, but no diagnostic counters.
wake_slot 0xe5ce4, 1, 0x87304
    strb w8, [x9, #wake_early_cancel + 1]
.else
combined_slot 0x87304
    ldrb w10, [x9, #wake_early_cancel + 1]
    add w10, w10, #0x10
combined_slot 0x87454
    bfi w10, w8, #0, #4
    strb w10, [x9, #wake_early_cancel + 1]
.endif
.ifdef RECOVER_CANCEL
    b check_stalled_cancel
.else
resume_initiator:
    b .text + 0xa2114
.endif

// Count actual transport submissions separately from BTM initiation attempts.
wake_slot 0xe5ef4, 0, 0x87764
trace_background_create:
    adrp x9, wake_trace_page
.ifndef WAKE_RELEASE
    ldrb w8, [x9, #wake_early_cancel]
combined_slot 0x879f4
    add w8, w8, #1
    strb w8, [x9, #wake_early_cancel]
.endif
wake_slot 0xe5f04, 1, 0x87be4
    mov w8, #reply_awaiting
    str w8, [x9, #wake_create_reply]
wake_slot 0xe6124, 1, 0x884d4
.ifdef TRACE_SLEEP_READY
    b reset_events
.else
    strh wzr, [x9, #wake_connection_complete]
.endif
    b .text + 0xb8e50
wake_slot 0xe71e4, 0, 0x88954
trace_background_cancel:
    adrp x9, wake_trace_page
    mov w8, #reply_awaiting
wake_slot 0xe7274, 1, 0x88e04
    strh w8, [x9, #wake_cancel_reply]
    b .text + 0xb8e50
.else
acknowledge_with_ble_wake:
    sub w8, w1, #2          // ReadySleep, ReadySleepCritical, and ReadyAwakenCritical.
    cmp w8, #2
    b.hi finish_acknowledgement
    stp x0, x1, [sp, #-0x20]!
    stp x2, x30, [sp, #0x10]
    adr x0, update_ble_wake
    bl queue_bta_action     // Keep controller list and HCI updates on the Bluetooth stack thread.
    ldr w0, [sp, #8]
    bl wait_for_le_wake
    ldp x2, x30, [sp, #0x10]
    ldp x0, x1, [sp], #0x20
finish_acknowledgement:
    b acknowledge_psc

update_ble_wake:
    stp x29, x30, [sp, #-0x20]!
    mov x29, sp
    b load_wake_address

.org 0x114dc8
load_wake_address:
    // The builder inserts the six bytes of the saved address into these immediates.
    movz x8, #0
    movk x8, #0, lsl #16
    movk x8, #0, lsl #32
    cbz x8, wake_action_done
    str x8, [sp, #0x10]
    b handle_wake_phase
wake_action_done:
    ldp x29, x30, [sp], #0x20
    ret
.endif

wake_slot 0xe75e4, 0, 0x890d4
trace_create_reply:
    cmp w2, #4
    b.lo finish_command_status
wake_slot 0xe7854, 1, 0x89194
    ldrh w8, [x1, #2]
    mov w9, #0x200d
wake_slot 0xe7a84, 1, 0x8a454
    cmp w8, w9
    b.ne finish_command_status
wake_slot 0xe80d4, 1, 0x8aba4
    adrp x9, wake_trace_page
    ldrh w8, [x9, #wake_create_reply]
wake_slot 0xe8474, 1, 0x8af14
    cmp w8, #reply_awaiting
    b.ne finish_command_status
wake_slot 0xe90a4, 1, 0x8b0f4
    ldrb w8, [x1]
    orr w8, w8, #reply_received
wake_slot 0xe9254, 1, 0x8b164
    strh w8, [x9, #wake_create_reply]
finish_command_status:
    b handle_hci_command_status

.ifndef WAKE_RELEASE
.ifndef COMBINED_WAKE
.org 0x114e20
.endif
combined_slot 0x8b264, 0
append_inactive_wake_snapshot:
    stur w8, [x19, #2]      // Preserve the original adapter address write.
    mov x11, x19
combined_slot 0x8b314
    bl append_wake_snapshot
    b finish_inactive_adapter_address

combined_slot 0x8b3c4, 0
append_active_wake_snapshot:
    stur w8, [x20, #2]
    mov x11, x20
combined_slot 0x8b524
    bl append_wake_snapshot
    b finish_active_adapter_address

combined_slot 0x8bca4, 0
append_wake_snapshot:
    movz w8, #0x574e
.ifdef STATE_ONLY
    movk w8, #0x314b, lsl #16 // NWK1 reports live stack state only.
.else
.ifdef BACKGROUND_TRACE
    movk w8, #0x344b, lsl #16 // NWK4: live state, HCI results and background counters.
.else
    movk w8, #0x334b, lsl #16 // "NWK3" in the unused tail of the address response.
.endif
.endif
combined_slot 0x8bd24
    str w8, [x11, #0x10]
    adrp x9, btm_state_pointer_page
combined_slot 0x8c104
    ldr x9, [x9, #0xe0]
    add x9, x9, #1, lsl #12
.ifdef TRACE_SLEEP_READY
combined_slot 0x8c5f4
    adrp x10, wake_trace_page
.ifdef EXACT_PEER
    b snapshot_wake_code
combined_slot 0x8c624, 0
snapshot_wake_code_done:
.else
    ldrb w8, [x10, #wake_create_reply + 9]
.endif
.else
    ldrb w8, [x9, #0x293]
.endif
    strb w8, [x11, #0x14]   // LE feature byte.
    ldrb w8, [x9, #0x530]
combined_slot 0x8c9e4
    strb w8, [x11, #0x15]   // Initiator state.
.ifdef EXACT_PEER
    ldr w8, [x10, #wake_create_reply + 16]
combined_slot 0x8ca84
    orr w8, w8, w8, lsr #16
.else
.ifdef TRACE_SLEEP_READY
    ldrb w8, [x10, #wake_create_reply + 16]
.else
    ldrb w8, [x9, #0x4b8]
.endif
.endif
    strb w8, [x11, #0x16]   // Free Filter Accept List entries.
.ifdef EXACT_PEER
combined_slot 0x8cb14
    ldrb w8, [x10, #wake_create_reply + 17]
.else
.ifdef TRACE_SLEEP_READY
    adrp x8, wake_trace_page
    ldrb w8, [x8, #wake_create_reply + 11]
.else
    ldrb w8, [x9, #0x593]
.endif
.endif
    strb w8, [x11, #0x17]
.ifndef STATE_ONLY
combined_slot 0x8cbb4
    adrp x9, wake_trace_page
    ldr x8, [x9, #wake_create_reply]
.ifdef TRACE_SLEEP_READY
combined_slot 0x8d794
    ldrb w9, [x9, #wake_create_reply + 8]
    orr x8, x8, x9, lsl #40
.endif
combined_slot 0x8db24
    str x8, [x11, #0x18]    // Command replies, connection result and early cancel source.
.endif
    ret

.ifndef TRACE_SLEEP_READY
.org 0x114e88
.endif
.endif
.ifndef BACKGROUND_TRACE
handle_wake_phase:
    cmp w0, #4
    b.eq cancel_wake_connection
    add x1, sp, #0x10
    bl get_wake_peer_state
    cmp w0, #2
    b.eq wake_action_done   // A different peer already uses the shared list.
    cbnz w0, arm_wake_connection
    mov w0, #1
    add x1, sp, #0x10
    bl update_filter_peer
    cbz w0, wake_action_done
arm_wake_connection:
    adrp x8, btm_state_pointer_page
    ldr x8, [x8, #0xe0]
    add x8, x8, #1, lsl #12
    ldrb w9, [x8, #0x530]
    cmp w9, #2
    b.eq wake_action_done   // Preserve initiation started in the preceding sleep phase.
    adrp x9, wake_trace_page
    mov w8, #reply_awaiting
    str x8, [x9, #wake_create_reply]
    mov w0, #1
    bl start_auto_connect
    cbnz w0, wake_action_done
    b remove_wake_address

cancel_wake_connection:
    add x1, sp, #0x10
    bl get_wake_peer_state
    cmp w0, #1
    b.ne wake_action_done
    adrp x9, wake_trace_page
    mov w8, #reply_awaiting
    strh w8, [x9, #wake_cancel_reply]
    mov w0, wzr
    bl start_auto_connect   // Cancel even when the chip has yet to confirm the list update.
remove_wake_address:
    mov w0, wzr
    add x1, sp, #0x10
    bl update_filter_peer
    b wake_action_done

// Return 0 for an empty list, 1 for the wake peer, or 2 for any other occupied entry.
get_wake_peer_state:
    adrp x8, btm_state_pointer_page
    ldr x8, [x8, #0xe0]
    add x8, x8, #1, lsl #12
    add x8, x8, #0x4bc
    mov w9, #10
    ldr w10, [x1]
    ldrh w11, [x1, #4]
    mov w0, wzr
check_filter_entry:
    ldrb w12, [x8, #8]
    cbz w12, next_filter_entry
    ldr w12, [x8]
    cmp w12, w10
    ldrh w12, [x8, #4]
    ccmp w12, w11, #0, eq
    b.ne unrelated_filter_entry
    mov w0, #1
next_filter_entry:
    add x8, x8, #9
    subs w9, w9, #1
    b.ne check_filter_entry
    ret
unrelated_filter_entry:
    mov w0, #2
    ret

wait_for_le_wake:
    cmp w0, #4
    b.eq wait_done
    stp x19, x30, [sp, #-0x10]!
    mov w19, #30
wait_for_arming:
    adrp x8, btm_state_pointer_page
    ldr x8, [x8, #0xe0]
    add x8, x8, #1, lsl #12
    ldrb w9, [x8, #0x530]
    cmp w9, #2
    b.ne wait_for_radio_reply
    ldrb w9, [x8, #0x4b8]
    ldrb w10, [x8, #0x4b9]
    cmp w9, w10
    b.lo wake_arm_finished
wait_for_radio_reply:
    movz w0, #0x9680
    movk w0, #0x98, lsl #16  // 10 ms. The Bluetooth stack thread can run during this wait.
    bl sleep_thread
    subs w19, w19, #1
    b.ne wait_for_arming
wake_arm_finished:
    ldp x19, x30, [sp], #0x10
wait_done:
    ret
.endif

wake_slot 0xe9964, 0, 0x8dde4
trace_cancel_reply:
    cmp w2, #4
    b.lo finish_command_complete
wake_slot 0xea224, 1, 0x8de64
    ldurh w8, [x1, #1]
    mov w9, #0x200e
wake_slot 0xea754, 1, 0x8e074
    cmp w8, w9
.ifdef TRACE_SLEEP_READY
.ifdef OBSERVE_PEER
    b.ne power_reply
.else
    b.ne filter_reply
.endif
.else
    b.ne finish_command_complete
.endif
wake_slot 0xeaa34, 1, 0x8e084
    adrp x9, wake_trace_page
    ldrh w8, [x9, #wake_cancel_reply]
wake_slot 0xead64, 1, 0x8e204
    cmp w8, #reply_awaiting
    b.ne finish_command_complete
wake_slot 0xeaef4, 1, 0x8e3a4
    ldrb w8, [x1, #3]
    orr w8, w8, #reply_received
wake_slot 0xeb564, 1, 0x8e834
    strh w8, [x9, #wake_cancel_reply]
finish_command_complete:
    b handle_hci_command_complete

.ifdef RECOVER_CANCEL
// A late connection event can still arrive after Command Disallowed. Reconcile
// only at the next mode-NONE background open, never inside the HCI callback.
wake_slot 0xebe94, 0, 0x8e884
check_stalled_cancel:
    cmp w8, #3
    b.ne resume_initiator
wake_slot 0xed334, 1, 0x900e4
    .ifdef LEGACY_SLOTS
    adr x10, .text + 0x10d7ac
    .else
    .ifdef COMBINED_WAKE
    adr x10, .text + 0xa339c  // LR from start_auto_connect in the combined wrapper.
    .else
    adr x10, .text + 0x112c74
    .endif
    .endif
    cmp x30, x10
wake_slot 0xed474, 1, 0x90104
    b.ne resume_initiator
    ldr w10, [x9, #wake_create_reply]
wake_slot 0xee0f4, 1, 0x90154
    mov w11, #0x200
    movk w11, #0x20c, lsl #16
wake_slot 0xee2b4, 1, 0x90eb4
    cmp w10, w11
    b.ne resume_initiator
wake_slot 0xef7d4, 1, 0x91484
    ldrh w10, [x9, #wake_connection_complete]
    cbnz w10, resume_initiator
wake_slot 0xef864, 1, 0x91494
    stp x0, x30, [sp, #0x10]
    mov w0, wzr
wake_slot 0xef9b4, 1, 0x915b4
    bl .text + 0xa22c0       // Stock BTM idle transition also releases the LE topology bit.
    ldp x0, x30, [sp, #0x10]
wake_slot 0xefaa4, 1, 0x91644
resume_initiator:
    b .text + 0xa2114
.endif

.ifdef CANCEL_WAKE_DIRECT
// A short resume can start a direct LE request before the next background
// open. The stock filter removal only cancels state 2. On successful removal
// let the stock direct-cancel routine compare all six address bytes and
// release its own link record and timer. Never force a direct request idle.
wake_slot 0xefc44, 0, 0x92204
finish_background_cancel:
    strb wzr, [sp, #0x2b0]
    adrp x9, wake_trace_page
wake_slot 0xf0184, 1, 0x94224
    ldrb w8, [x9, #wake_early_cancel + 1]
    and w8, w8, #0xf
wake_slot 0xf0ab4, 1, 0x942a4
    cmp w8, #1
    b.ne return_background_cancel
wake_slot 0xf1304, 1, 0x94324
    ldr w8, [x9, #wake_create_reply]
    cmp w8, #reply_received
wake_slot 0xf1964, 1, 0x94684
    b.ne return_background_cancel
    ldrh w8, [x9, #wake_connection_complete]
wake_slot 0xf1bb4, 1, 0x94be4
    cbnz w8, return_background_cancel
    adrp x9, btm_state_pointer_page
wake_slot 0xf1de4, 1, 0x94cc4
    ldr x9, [x9, #0xe0]
    add x9, x9, #1, lsl #12
wake_slot 0xf1e74, 1, 0x95db4
    ldrb w8, [x9, #0x4a8]
    cbnz w8, return_background_cancel
wake_slot 0xf1f84, 1, 0x96ce4
    ldrb w8, [x9, #0x530]
    cmp w8, #1
wake_slot 0xf2234, 1, 0x96f44
    b.ne return_background_cancel
    ldr w8, [x20]
wake_slot 0xf2314, 1, 0x96f54
    and w8, w8, #0xffffff
    mov w9, #0x0000
wake_slot 0xf2ce4, 1, 0x99274
    movk w9, #0x00, lsl #16
    cmp w8, w9
wake_slot 0xf34c4, 1, 0x99454
    b.ne return_background_cancel
    mov x0, x20
wake_slot 0xf37a4, 1, 0x996b4
    bl .text + 0xd4620
return_background_cancel:
    b .text + 0x75148
.endif

.ifdef TRACE_SLEEP_READY
// Sample before the Bluetooth driver's critical sleep acknowledgement.
// Keep this separate from live HCI fields used to decide whether to recover.
combined_slot 0x99a64, 0
snapshot_sleep_ready:
    adrp x9, wake_trace_page
.ifdef OBSERVE_PEER
    b track_resume
.else
    b retain_phase
.endif
combined_slot 0x9a034, 0
snapshot_phase:
    cmp w1, #2
    b.ne check_critical_sleep
combined_slot 0x9af44
.ifndef WAKE_RELEASE
    strb wzr, [x9, #wake_create_reply + 8]
.endif
    strb wzr, [x9, #wake_create_reply + 9]
    b forward_psc
combined_slot 0x9b664, 0
check_critical_sleep:
    cmp w1, #3
    b.ne forward_psc
combined_slot 0x9b844
    adrp x10, btm_state_pointer_page
    ldr x10, [x10, #0xe0]
combined_slot 0x9bcd4
    add x10, x10, #1, lsl #12
.ifndef WAKE_RELEASE
    ldrb w8, [x10, #0x530]
combined_slot 0x9be84
    lsl w8, w8, #2
    orr w8, w8, #0x80
combined_slot 0x9cbd4
    ldr w11, [x9, #wake_create_reply]
    cmp w11, #reply_received
combined_slot 0x9cf14
    cset w11, eq
    orr w8, w8, w11, lsl #6
combined_slot 0x9cf34
    ldrb w11, [x10, #0x4b8]
    ldrb w12, [x10, #0x4b9]
combined_slot 0x9d8c4
    cmp w11, w12
    cset w11, lo
combined_slot 0x9e1e4
    orr w8, w8, w11, lsl #5
    ldrb w11, [x10, #0x593]
combined_slot 0x9ea14
    cmp w11, #0
    cset w11, ne
combined_slot 0x9ea34
    orr w8, w8, w11, lsl #4
    strb w8, [x9, #wake_create_reply + 8]
combined_slot 0x9ec24
.endif
    b sample_filter_peer
combined_slot 0x9f274, 0
forward_psc:
    b acknowledge_psc
.endif
