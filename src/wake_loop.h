#pragma once

#include <stdarg.h>

// The pinned driver's connect and cancel guards share this result.
// See busy_result in radio/bluetooth-background-20.1.0.s.
#define GATT_BUSY 0x29e71u
#define HCI_FAILED_TO_ESTABLISH 0x3eu

static enum { Idle, Opening, Linked, Disconnecting, Disconnected, FailedOpen } request;
static u32 link_id;
static u64 cleanup, retry_at;
static bool redirected;
static char trace[2048];
static size_t used;
static unsigned cycle;
static unsigned boot_client;
static const char *client_event;
static Result client_result;
static unsigned event_cycle;

static void note_client(const char *event, Result rc) {
    client_event = event;
    client_result = rc;
    event_cycle = cycle;
}

static void invalidate_client(const char *event, Result rc) {
    note_client(event, rc);
    client = 0;
    retry_at = 0;
    request = Idle;
}

static void record(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(trace + used, sizeof(trace) - used, format, args);
    va_end(args);
    if (n > 0 && (size_t)n < sizeof(trace) - used) used += n;
    else trace[used] = 0; // Keep a complete last line for the history reader.
}

static bool prepare(void) {
    bool ok = idle_radio(false);
    record("btm=%u links=%u stage=%s rc=0x%x\n", radio_state, radio_links,
           ok ? "idle" : radio_stage, (unsigned)radio_result);
    return ok;
}

static Result route_events(bool enable) {
    if (redirected == enable) return 0;
    Result rc = redirect_ble(enable);
    if (R_SUCCEEDED(rc)) redirected = enable;
    return rc;
}

static void handle_ble(void) {
    BtdrvBleEventInfo info;
    BtdrvBleEventType type;
    Result rc = btdrvGetBleManagedEventInfo(&info, sizeof(info), &type);
    if (R_FAILED(rc)) {
        // A missed forwarded event is not an explicit client deregistration.
        note_client("event-read", rc);
        return;
    }
    if (type == BtdrvBleEventType_ClientRegistration) {
        if (info.client_registration.client_if != boot_client) return;
        rc = info.client_registration.result;
        if (R_SUCCEEDED(rc) && info.client_registration.status == 1) {
            note_client(client ? "confirmed" : "recovered", rc);
            client = boot_client;
        } else {
            invalidate_client("invalidated", rc);
        }
        return;
    }
    if (request == Idle || type != BtdrvBleEventType_ClientConnection ||
        info.client_connection.client_if != client || memcmp(&peer, &info.client_connection.address, 6)) return;
    u32 id = info.client_connection.conn_id;
    if ((request == Linked || request == Disconnecting) && link_id != id) return;
    record("connection status=%u result=0x%x id=%u reason=0x%x\n", (unsigned)info.client_connection.status,
           (unsigned)info.client_connection.result, (unsigned)id, (unsigned)info.client_connection.reason);
    if (info.client_connection.status == 2) {
        // Losing the physical link does not prove that the background open
        // was retired. Never disconnect the old (potentially reused) ID.
        if (request == Opening && !info.client_connection.result &&
            info.client_connection.reason == HCI_FAILED_TO_ESTABLISH)
            request = FailedOpen;
        else request = Disconnected;
    } else if (!info.client_connection.status && !info.client_connection.result) {
        if (request != Disconnecting) {
            link_id = id;
            request = Linked;
        }
    } else if (request == Opening) {
        request = Idle;
    }
}

static bool link_closed(void) {
    return request == Disconnected || request == FailedOpen;
}

static Result release_request(void) {
    if (!client || request == Idle || request == Disconnecting) return 0;
    if (request == Linked) {
        Result rc = btdrvDisconnectGattServer(link_id);
        record("disconnect=0x%x\n", (unsigned)rc);
        if (R_SUCCEEDED(rc)) request = Disconnecting;
        return rc;
    }
    Result rc = btdrvCancelConnectGattServer(client, peer, false);
    record("%s=0x%x\n", link_closed() ? "cancel-after-close" : "cancel", (unsigned)rc);
    // Cancel is only allowed while connecting. If the close already cleared
    // the request, a refusal here is not a lost GATT registration.
    if (link_closed() && rc == GATT_BUSY) rc = 0;
    if (R_SUCCEEDED(rc)) request = Idle;
    return rc;
}

static void retry_link(void) {
    retry_at = 0;
    if (!client || !redirected || request != Idle || now() + SECOND >= cleanup) return;
    if (!idle_radio(false) || (radio_state != BtmState_Working && radio_state != BtmState_Initialized)) {
        record("resume-skip state=%u links=%u rc=0x%x\n", radio_state, radio_links, (unsigned)radio_result);
        return;
    }
    Result rc = btdrvConnectGattServer(client, peer, false, 0);
    record("resume-connect=0x%x\n", (unsigned)rc);
    if (R_SUCCEEDED(rc)) request = Opening;
}

static void run(void) {
    boot_client = client;
    client_event = "startup";
    client_result = event_cycle = 0;
    Result last = 0;
    unsigned connects = 0;
    bool attempted = false, skipped = false;
    bool prepared = false, retried_cancel = false, retried_link = false;
    PscPmState previous = PscPmState_Awake;
    const char *failure_stage = "arm-error";
    for (;;) {
        int index;
        u64 time = now();
        if (cleanup && time >= cleanup) {
            cleanup = retry_at = 0;
            if (request == Disconnecting) request = Idle;
            bool closing = request != Idle && client;
            Result rc = release_request();
            if (closing && R_FAILED(rc) && request != Linked && !retried_cancel) {
                // Let a late connection event arrive before retrying cancellation once.
                retried_cancel = true;
                record("cancel-retry=0x%x\n", (unsigned)rc);
                cleanup = now() + SECOND / 4;
                continue;
            }
            if (closing && R_SUCCEEDED(rc)) {
                // The driver posts the final cancellation/disconnect asynchronously.
                cleanup = now() + SECOND / 4;
                continue;
            }
            Result restored = route_events(false);
            if (R_FAILED(restored)) {
                report("restore-error", restored);
                cleanup = now() + SECOND;
                continue;
            }
            if (R_FAILED(rc)) invalidate_client("release-failed", rc);
            record("client-event=%s cycle=%u id=%u result=0x%x\n", client_event,
                   event_cycle, boot_client, (unsigned)client_result);
            record("connects=%u last=%s:0x%x restore=0x%x client=%u\n", connects,
                   R_FAILED(last) ? failure_stage : "ok", (unsigned)last, (unsigned)restored, (unsigned)client);
            save_sleep(trace);
            attempted = false;
            if (skipped && client) report(radio_stage, radio_result);
            else report(R_FAILED(rc) ? "release-error" : !client ? "client-lost" :
                   R_FAILED(last) ? failure_stage : "awake", R_FAILED(rc) ? rc : last);
            continue;
        }
        // The radio may wake the console before either side receives data.
        // After the Awake acknowledgement, make one attempt within the
        // existing cleanup window, leaving time for the old cancel callback.
        if (previous == PscPmState_Awake && request == FailedOpen && !retried_link &&
            client && redirected && time + 2 * SECOND < cleanup) {
            retried_link = true;
            if (R_SUCCEEDED(release_request())) retry_at = now() + SECOND / 4;
            continue;
        }
        if (retry_at && time >= retry_at) {
            retry_link();
            continue;
        }
        u64 deadline = retry_at && retry_at < cleanup ? retry_at : cleanup;
        Result rc = waitMulti(&index, deadline ? deadline - time : UINT64_MAX,
                              waiterForEvent(&power.event), waiterForEvent(&ble));
        if (R_VALUE(rc) == KERNELRESULT(TimedOut)) continue;
        if (R_FAILED(rc)) break;
        if (index == 1) { handle_ble(); continue; }
        PscPmState state;
        u32 flags;
        if (R_FAILED(pscPmModuleGetRequest(&power, &state, &flags))) break;
        retry_at = 0;
        // No SD I/O or waits for BLE callbacks while PSC is waiting on us.
        if (previous == PscPmState_Awake && state != PscPmState_Awake) {
            used = 0;
            record("cycle=%u client=%u\n", ++cycle, (unsigned)client);
            retried_cancel = false;
            retried_link = false;
            prepared = false;
            skipped = false;
            last = 0;
            connects = 0;
        }
        // Repeated partial resumes can fill the log. Keep space for cleanup.
        bool verbose = used < sizeof(trace) - 512;
        if (verbose) record("psc=%u flags=0x%x\n", (unsigned)state, (unsigned)flags);
        // MinimumAwake also occurs on resume. Snapshot links only on the way down.
        if (state == PscPmState_ReadyAwaken && previous == PscPmState_Awake) {
            cleanup = 0;
            prepared = client && request == Idle;
            skipped = prepared && !prepare();
        } else if (state == PscPmState_ReadySleep ||
                   (state == PscPmState_ReadySleepCritical && attempted &&
                    (request == Idle || link_closed()))) {
            cleanup = 0;
            // An intermediate resume can go back to sleep before full
            // wake cleanup runs. Retire only our own disconnected open.
            if (request == Disconnecting) request = Idle;
            if (link_closed()) release_request();
            attempted = request != Idle;
            if (!prepared && client && request == Idle) {
                prepared = true;
                skipped = !prepare();
            }
            if (client && request == Idle && !skipped) {
                attempted = true;
                failure_stage = "redirect-error";
                last = route_events(true);
                if (verbose) record("redirect=0x%x\n", (unsigned)last);
                if (R_SUCCEEDED(last)) {
                    failure_stage = "arm-error";
                    ++connects;
                    last = btdrvConnectGattServer(client, peer, false, 0);
                    if (verbose || R_SUCCEEDED(last)) record("connect=0x%x\n", (unsigned)last);
                    if (R_SUCCEEDED(last)) request = Opening;
                    else route_events(false);
                }
            }
        } else if (state == PscPmState_Awake && (attempted || skipped || !client || redirected)) {
            cleanup = now() + 4 * SECOND;
        }
        previous = state;
        if (R_FAILED(pscPmModuleAcknowledge(&power, state)) || state == PscPmState_ReadyShutdown) break;
    }
    if (redirected) {
        release_request();
        route_events(false);
    }
}
