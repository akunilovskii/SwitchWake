#pragma once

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
    bool attempted = false, skipped = false;
    for (;;) {
        int index;
        u64 time = now();
        if (cleanup && time >= cleanup) {
            Result rc = release_request();
            attempted = false;
            if (skipped && client) report(radio_stage, radio_result);
            else report(!client ? "client-lost" : R_FAILED(rc) ? "release-error" :
                   R_FAILED(last) ? "arm-error" : "awake", R_FAILED(rc) ? rc : last);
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
        if (state == PscPmState_ReadySleep) {
            cleanup = 0;
            attempted = pending;
            skipped = client && !pending && !idle_radio(false);
            if (client && !pending && !skipped) {
                attempted = true;
                last = btdrvConnectGattServer(client, peer, false, 0);
                pending = R_SUCCEEDED(last);
            }
        } else if (state == PscPmState_Awake && (attempted || skipped || !client)) {
            cleanup = now() + 4 * SECOND;
        }
        if (R_FAILED(pscPmModuleAcknowledge(&power, state)) || state == PscPmState_ReadyShutdown) break;
    }
}
