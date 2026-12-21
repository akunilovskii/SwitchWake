#pragma once

// Stock MissionControl mirrors BTM registrations. Use only the last confirmed
// client in this boot's final burst. Never register or unregister a BTM client.
static bool select_client(void) {
    u64 start = now(), deadline = start + 6 * SECOND;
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
        trace_registration(result, id, status);
        if (!result && status == 1 && id && id != 0xff) candidate = id;
        else if (id == candidate) candidate = 0;
        u64 quiet = now() + 2 * SECOND;
        if (quiet > start + 18 * SECOND) { report("registration-busy", 0); return false; }
        if (quiet > deadline) deadline = quiet;
    }
    if (!candidate) { report("no-btm-client", 0); return false; }
    client = candidate;
    return true;
}
