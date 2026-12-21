#pragma once

#include <stdarg.h>

static bool redirected;
static char trace[2048];
static size_t used;
static unsigned cycle;

static void record(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(trace + used, sizeof(trace) - used, format, args);
    va_end(args);
    if (n > 0 && (size_t)n < sizeof(trace) - used) used += n;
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
    if (R_FAILED(btdrvGetBleManagedEventInfo(&info, sizeof(info), &type))) {
        client = 0;
        return;
    }
    if (type == BtdrvBleEventType_ClientRegistration && info.client_registration.client_if == client) {
        client = 0;
        return;
    }
    if (!pending || type != BtdrvBleEventType_ClientConnection ||
        info.client_connection.client_if != client || memcmp(&peer, &info.client_connection.address, 6)) return;
    record("connection status=%u result=0x%x id=%u\n", (unsigned)info.client_connection.status,
           (unsigned)info.client_connection.result, (unsigned)info.client_connection.conn_id);
    if (!info.client_connection.status && !info.client_connection.result)
        link = info.client_connection.conn_id;
    else if (link == UINT32_MAX || link == info.client_connection.conn_id) {
        pending = false;
        link = UINT32_MAX;
    }
}

static Result release_request(void) {
    cleanup = 0;
    if (!client || !pending) return 0;
    Result rc = link == UINT32_MAX ? btdrvCancelConnectGattServer(client, peer, false)
                                   : btdrvDisconnectGattServer(link);
    if (R_SUCCEEDED(rc)) {
        pending = false;
        link = UINT32_MAX;
    }
    return rc;
}

static void run(void) {
    Result last = 0;
    bool attempted = false, skipped = false, draining = false;
    bool prepared = false;
    PscPmState previous = PscPmState_Awake;
    const char *failure_stage = "arm-error";
    for (;;) {
        int index;
        u64 time = now();
        if (cleanup && time >= cleanup) {
            bool closing = pending && client && !draining;
            Result rc = release_request();
            if (closing && R_SUCCEEDED(rc)) {
                // The driver posts the final cancellation/disconnect asynchronously.
                draining = true;
                cleanup = now() + SECOND / 4;
                continue;
            }
            draining = false;
            Result restored = route_events(false);
            if (R_FAILED(restored)) {
                report("restore-error", restored);
                cleanup = now() + SECOND;
                continue;
            }
            if (R_FAILED(rc)) client = 0;
            record("release=0x%x restore=0x%x client=%u\n", (unsigned)rc, (unsigned)restored, (unsigned)client);
            save_sleep(trace);
            attempted = false;
            if (skipped && client) report(radio_stage, radio_result);
            else report(R_FAILED(rc) ? "release-error" : !client ? "client-lost" :
                   R_FAILED(last) ? failure_stage : "awake", R_FAILED(rc) ? rc : last);
            continue;
        }
        Result rc = waitMulti(&index, cleanup ? cleanup - time : UINT64_MAX,
                              waiterForEvent(&power.event), waiterForEvent(&ble));
        if (R_VALUE(rc) == KERNELRESULT(TimedOut)) continue;
        if (R_FAILED(rc)) break;
        if (index == 1) { handle_ble(); continue; }
        PscPmState state;
        u32 flags;
        if (R_FAILED(pscPmModuleGetRequest(&power, &state, &flags))) break;
        // No SD I/O or waits for BLE callbacks while PSC is waiting on us.
        if (previous == PscPmState_Awake && state != PscPmState_Awake) {
            used = 0;
            record("cycle=%u client=%u\n", ++cycle, (unsigned)client);
            prepared = false;
            skipped = false;
            last = 0;
        }
        record("psc=%u flags=0x%x\n", (unsigned)state, (unsigned)flags);
        // MinimumAwake also occurs on resume. Snapshot links only on the way down.
        if (state == PscPmState_ReadyAwaken && previous == PscPmState_Awake) {
            cleanup = 0;
            draining = false;
            prepared = client && !pending;
            skipped = prepared && !prepare();
        } else if (state == PscPmState_ReadySleep ||
                   (state == PscPmState_ReadySleepCritical && attempted && !pending)) {
            cleanup = 0;
            draining = false;
            attempted = pending;
            if (!prepared && client && !pending) {
                prepared = true;
                skipped = !prepare();
            }
            if (client && !pending && !skipped) {
                attempted = true;
                failure_stage = "redirect-error";
                last = route_events(true);
                record("redirect=0x%x\n", (unsigned)last);
                if (R_SUCCEEDED(last)) {
                    failure_stage = "arm-error";
                    last = btdrvConnectGattServer(client, peer, false, 0);
                    record("connect=0x%x\n", (unsigned)last);
                    pending = R_SUCCEEDED(last);
                    if (!pending) route_events(false);
                }
            }
        } else if (state == PscPmState_Awake && (attempted || skipped || !client)) {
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
