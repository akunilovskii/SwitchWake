#pragma once

// Only IPC failures have a Result. For a valid but busy radio, record the
// state or connection count separately from the IPC result.
static const char *radio_stage;
static Result radio_result;
static unsigned radio_detail, radio_state, radio_links;

static bool idle_radio(bool startup) {
    BtmState state;
    BtdrvBleConnectionInfo connections[4];
    u8 count = 0;
    radio_detail = 0;
    radio_state = radio_links = UINT32_MAX;
    radio_stage = "btm-state";
    radio_result = btmGetState(&state);
    if (R_FAILED(radio_result)) return false;
    radio_state = radio_detail = state;
    radio_stage = "radio-state";
    if (state == BtmState_Initialized) {
        // Initialized is not proof that the user has enabled Bluetooth.
        static bool have_system;
        bool on = false;
        radio_stage = "radio-service";
        if (!have_system) {
            if (!startup) return false;
            radio_result = btmsysInitialize();
            if (R_FAILED(radio_result)) return false;
            have_system = true;
        }
        radio_stage = "radio-query";
        radio_result = btmsysGetRadioOnOff(&on);
        if (R_FAILED(radio_result)) return false;
        if (!on) { radio_stage = "radio-off"; return false; }
    } else if (state != BtmState_Working &&
               (startup || (state != BtmState_MinorSlept && state != BtmState_Slept))) return false;

    radio_stage = "ble-connections";
    radio_result = btmBleGetConnectionState(connections, 4, &count);
    if (R_FAILED(radio_result)) return false;
    radio_links = count;
    if (count) {
        radio_stage = "ble-busy";
        radio_detail = count;
        return false;
    }
    return true;
}

static bool start_radio(void) {
    bool have_btm = false, have_driver = false, have_event = false;
    for (unsigned attempt = 1; attempt <= 25; ++attempt) {
        if (attempt > 1) svcSleepThread(5 * SECOND);
        radio_detail = 0;
        if (!have_btm) {
            radio_stage = "btm-init";
            radio_result = btmInitialize();
            have_btm = R_SUCCEEDED(radio_result);
        }
        if (have_btm && idle_radio(true)) {
            if (!have_driver) {
                radio_stage = "driver-init";
                radio_result = btdrvInitialize();
                have_driver = R_SUCCEEDED(radio_result);
            }
            if (have_driver && !have_event) {
                radio_stage = "ble-event";
                radio_result = btdrvInitializeBle(&ble);
                have_event = R_SUCCEEDED(radio_result);
            }
            if (have_event) {
                radio_stage = "ble-enable";
                radio_result = btdrvEnableBle();
                if (R_SUCCEEDED(radio_result)) {
                    report_probe("radio-ready", 0, radio_detail, attempt);
                    return true;
                }
            }
        }
        report_probe(radio_stage, radio_result, radio_detail, attempt);
    }
    return false;
}
