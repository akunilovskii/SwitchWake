#pragma once

// The forwarded stream includes BTM's own registrations and has no request ID.
// Drain startup traffic before sending our request. Never reuse a system client.
static bool registration_window(unsigned attempt, bool submitted, u64 duration, bool *retry) {
    u64 start = now(), deadline = start + duration;
    u32 rejected = 0;
    unsigned candidate = 0;
    for (;;) {
        u64 time = now();
        if (time >= deadline) break;
        Result rc = eventWait(&ble, deadline - time);
        if (R_VALUE(rc) == KERNELRESULT(TimedOut)) break;
        if (R_FAILED(rc)) { report("registration-wait", rc); return false; }
        BtdrvBleEventInfo info;
        BtdrvBleEventType type;
        rc = btdrvGetBleManagedEventInfo(&info, sizeof(info), &type);
        if (R_FAILED(rc)) { report("registration-read", rc); return false; }
        if (type != BtdrvBleEventType_ClientRegistration) continue;
        unsigned id = info.client_registration.client_if;
        unsigned status = info.client_registration.status;
        u32 result = info.client_registration.result;
        trace_registration(submitted, attempt, result, id, status);
        if (!submitted) {
            u64 quiet = now() + SECOND;
            if (quiet > start + duration + 6 * SECOND) { report("registration-busy", 0); return false; }
            if (quiet > deadline) deadline = quiet;
            continue;
        }
        if (candidate || rejected) { report("registration-ambiguous", result); return false; }
        if (result) {
            if (result != 0x37 || status != 0 || id != 0xff) {
                report("registration-rejected", result);
                return false;
            }
            rejected = result;
        } else if (status == 1 && id && id != 0xff) {
            candidate = id;
        } else {
            report("registration-unconfirmed", 0);
            return false;
        }
        // Reject a burst of competing replies instead of guessing which ID is ours.
        deadline = now() + SECOND;
    }
    if (!submitted) return true;
    if (candidate) { client = candidate; return true; }
    if (rejected) {
        *retry = true;
        report("registration-rejected", rejected);
    } else report("registration-timeout", KERNELRESULT(TimedOut));
    return false;
}

static bool register_client(void) {
    const BtdrvGattAttributeUuid uuid = {16, {0x53,0x57,0x41,0x4b,0x45,0x2d,0x42,0x4c,
                                             0x85,0x08,0x71,0x5b,0x61,0xab,0x78,0x13}};
    // A synchronous driver refusal means that no registration was queued.
    // Space retries out while BTM brings its own clients online.
    const unsigned windows[] = {6, 10, 20};
    for (unsigned attempt = 1; attempt <= 3; ++attempt) {
        bool retry = false;
        if (!registration_window(attempt, false, windows[attempt - 1] * SECOND, &retry)) return false;
        if (!idle_radio(true)) {
            trace_request(attempt, radio_stage, radio_result, radio_detail);
            report(radio_stage, radio_result);
            continue;
        }
        Result rc = btdrvRegisterGattClient(&uuid);
        trace_request(attempt, "register", rc, radio_detail);
        if (R_FAILED(rc)) {
            report("registration-error", rc);
            if (R_VALUE(rc) == 0x29e71) continue;
            return false;
        }
        if (registration_window(attempt, true, 5 * SECOND, &retry)) return true;
        if (!retry) return false;
    }
    return false;
}
